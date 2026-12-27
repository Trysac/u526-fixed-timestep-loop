#include "trysac/fixed_timestep_loop/fixed_timestep_loop.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace trysac::fixed_timestep_loop {

namespace {

constexpr Duration kMaxStep = std::chrono::hours(1);
constexpr Duration kMaxFrame = std::chrono::hours(1);
constexpr int kMaxStepsLimit = 10000;
constexpr double kMaxScale = 1000.0;
constexpr std::size_t kMaxWindow = 10000;
constexpr std::size_t kMaxPhases = 256;
constexpr std::size_t kMaxNameLength = 64;
constexpr std::size_t kMaxMessage = 200;
constexpr std::uint64_t kFnvPrime = 0x100000001b3ULL;
constexpr std::uint64_t kFnvOffset = 0xcbf29ce484222325ULL;

LoopConfig validated(const LoopConfig& config) {
  if (config.step <= Duration::zero() || config.step > kMaxStep) {
    throw InvalidArgumentError("step must be in (0, 1 hour]");
  }
  if (config.max_steps < 1 || config.max_steps > kMaxStepsLimit) {
    throw InvalidArgumentError("max_steps must be in [1, 10000]");
  }
  return config;
}

Duration scale_duration(Duration raw, double scale) {
  return Duration(std::llround(static_cast<double>(raw.count()) * scale));
}

std::uint64_t mix(std::uint64_t hash, std::uint64_t value) {
  for (unsigned i = 0; i < 8U; ++i) {
    hash ^= (value >> (8U * i)) & 0xFFU;
    hash *= kFnvPrime;
  }
  return hash;
}

Duration nearest_rank(const std::vector<Duration>& sorted, std::size_t percent) {
  const std::size_t rank = ((percent * sorted.size()) + 99U) / 100U;
  return sorted.at(rank - 1U);
}

}  // namespace

FixedLoopError::FixedLoopError(std::string code, const std::string& message)
    : std::invalid_argument(message.substr(0, kMaxMessage)), code_(std::move(code)) {}

const std::string& FixedLoopError::code() const noexcept { return code_; }

InvalidArgumentError::InvalidArgumentError(const std::string& message) : FixedLoopError("invalid_argument", message) {}

InvalidStateError::InvalidStateError(const std::string& message) : FixedLoopError("invalid_state", message) {}

ManualClock::ManualClock(Duration start) : time_(start) {}

Duration ManualClock::now() { return time_; }

void ManualClock::set(Duration time) { time_ = time; }

void ManualClock::advance(Duration delta) { time_ += delta; }

Duration SteadyClock::now() {
  return std::chrono::duration_cast<Duration>(std::chrono::steady_clock::now().time_since_epoch());
}

FixedLoop::FixedLoop(const LoopConfig& config, Clock& clock)
    : config_(validated(config)), clock_(&clock), last_(clock.now()) {}

void FixedLoop::tick(const UpdateFn& update, const RenderFn& render) {
  if (!update || !render) {
    throw InvalidArgumentError("callbacks must not be empty");
  }
  const Duration now = clock_->now();
  Duration raw = now - last_;
  if (raw < Duration::zero()) {
    ++stats_.clock_errors;
    raw = Duration::zero();
  }
  raw = std::min(raw, kMaxFrame);
  last_ = now;
  const Duration scaled = scale_duration(raw, scale_);
  stats_.scaled_time += scaled;
  accumulator_ += scaled;
  ++stats_.ticks;

  const std::int64_t available = accumulator_.count() / config_.step.count();
  const std::int64_t steps = std::min<std::int64_t>(available, config_.max_steps);
  const Duration dropped = (available - steps) * config_.step;
  stats_.dropped_time += dropped;
  accumulator_ -= dropped;
  stats_.remainder = accumulator_;

  for (std::int64_t i = 0; i < steps; ++i) {
    accumulator_ -= config_.step;
    stats_.remainder = accumulator_;
    ++stats_.updates;
    update(config_.step);
  }
  const double alpha = static_cast<double>(accumulator_.count()) / static_cast<double>(config_.step.count());
  render(std::min(alpha, std::nextafter(1.0, 0.0)));
}

void FixedLoop::step_once(const UpdateFn& update) {
  if (!update) {
    throw InvalidArgumentError("callback must not be empty");
  }
  if (scale_ != 0.0) {
    throw InvalidStateError("step_once requires a paused loop");
  }
  ++stats_.updates;
  stats_.scaled_time += config_.step;
  update(config_.step);
}

void FixedLoop::set_time_scale(double scale) {
  if (!std::isfinite(scale) || scale < 0.0 || scale > kMaxScale) {
    throw InvalidArgumentError("time scale must be finite and in [0, 1000]");
  }
  scale_ = scale;
}

double FixedLoop::time_scale() const noexcept { return scale_; }

const LoopStats& FixedLoop::stats() const noexcept { return stats_; }

std::uint64_t FixedLoop::replay_hash() const noexcept {
  std::uint64_t hash = kFnvOffset;
  hash = mix(hash, stats_.ticks);
  hash = mix(hash, stats_.updates);
  hash = mix(hash, stats_.clock_errors);
  hash = mix(hash, static_cast<std::uint64_t>(stats_.dropped_time.count()));
  hash = mix(hash, static_cast<std::uint64_t>(stats_.scaled_time.count()));
  hash = mix(hash, static_cast<std::uint64_t>(accumulator_.count()));
  return hash;
}

double interpolate(double previous, double current, double alpha) {
  if (!std::isfinite(alpha) || alpha < 0.0 || alpha > 1.0) {
    throw InvalidArgumentError("alpha must be in [0, 1]");
  }
  return previous + ((current - previous) * alpha);
}

FrameProfiler::Scope::Scope(FrameProfiler* profiler, std::string name, Duration start)
    : profiler_(profiler), name_(std::move(name)), start_(start) {}

FrameProfiler::Scope::Scope(Scope&& other) noexcept
    : profiler_(std::exchange(other.profiler_, nullptr)), name_(std::move(other.name_)), start_(other.start_) {}

FrameProfiler::Scope::~Scope() {
  if (profiler_ != nullptr) {
    profiler_->finish(name_, start_);
  }
}

FrameProfiler::FrameProfiler(Clock& clock, std::size_t window) : clock_(&clock), window_(window) {
  if (window < 1 || window > kMaxWindow) {
    throw InvalidArgumentError("window must be in [1, 10000]");
  }
}

FrameProfiler::Phase& FrameProfiler::ensure_phase(std::string_view name) {
  if (name.empty() || name.size() > kMaxNameLength) {
    throw InvalidArgumentError("phase name must be 1 to 64 characters");
  }
  const auto found = phases_.find(name);
  if (found != phases_.end()) {
    return found->second;
  }
  if (phases_.size() >= kMaxPhases) {
    throw InvalidArgumentError("too many phases");
  }
  const auto inserted =
      phases_.emplace(std::string(name), Phase{.ring = std::vector<Duration>(window_), .head = 0U, .count = 0U});
  return inserted.first->second;
}

void FrameProfiler::push(Phase& phase, Duration value) const noexcept {
  *(phase.ring.begin() + static_cast<std::ptrdiff_t>(phase.head)) = value;
  phase.head = (phase.head + 1U) % window_;
  phase.count = std::min(phase.count + 1U, window_);
}

FrameProfiler::Scope FrameProfiler::scope(std::string_view name) {
  ensure_phase(name);
  return {this, std::string(name), clock_->now()};
}

void FrameProfiler::finish(const std::string& name, Duration start) noexcept {
  const Duration elapsed = std::max(clock_->now() - start, Duration::zero());
  const auto found = phases_.find(name);
  if (found != phases_.end()) {
    push(found->second, elapsed);
  }
}

void FrameProfiler::record(std::string_view name, Duration value) {
  if (value < Duration::zero()) {
    throw InvalidArgumentError("duration must not be negative");
  }
  push(ensure_phase(name), value);
}

PhaseReport FrameProfiler::compute(const Phase& phase) {
  PhaseReport out;
  out.count = phase.count;
  if (phase.count == 0) {
    return out;
  }
  std::vector<Duration> sorted(phase.ring.begin(), phase.ring.begin() + static_cast<std::ptrdiff_t>(phase.count));
  if (phase.count == phase.ring.size()) {
    sorted = phase.ring;
  }
  std::ranges::sort(sorted);
  Duration sum = Duration::zero();
  for (const Duration value : sorted) {
    sum += value;
  }
  out.mean = sum / static_cast<std::int64_t>(sorted.size());
  out.p50 = nearest_rank(sorted, 50);
  out.p95 = nearest_rank(sorted, 95);
  out.max = sorted.back();
  return out;
}

std::map<std::string, PhaseReport, std::less<>> FrameProfiler::report() const {
  std::map<std::string, PhaseReport, std::less<>> out;
  for (const auto& [name, phase] : phases_) {
    out.emplace(name, compute(phase));
  }
  return out;
}

PhaseReport FrameProfiler::report(std::string_view name) const {
  const auto found = phases_.find(name);
  if (found == phases_.end()) {
    throw InvalidArgumentError("unknown phase");
  }
  return compute(found->second);
}

}  // namespace trysac::fixed_timestep_loop
