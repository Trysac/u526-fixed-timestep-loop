/// @file
/// @brief Fixed timestep simulation loop, interpolation and a per-phase frame profiler.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

/// @brief The public API of this library.
namespace trysac::fixed_timestep_loop {

/// @brief Time unit of the whole library: integer nanoseconds.
using Duration = std::chrono::nanoseconds;

/// @brief Base class of every error of this library; `code()` is a stable machine-readable identifier.
class FixedLoopError : public std::invalid_argument {
 public:
  /// @brief Creates the error.
  /// @param code Stable identifier.
  /// @param message Human-readable text, truncated to 200 characters.
  FixedLoopError(std::string code, const std::string& message);
  /// @brief The stable machine-readable code.
  /// @return The code.
  [[nodiscard]] const std::string& code() const noexcept;

 private:
  /// @brief The code.
  std::string code_;
};

/// @brief An argument is out of range or malformed; code `invalid_argument`.
class InvalidArgumentError : public FixedLoopError {
 public:
  /// @brief Creates the error.
  /// @param message Human-readable text.
  explicit InvalidArgumentError(const std::string& message);
};

/// @brief An operation is not allowed in the current state; code `invalid_state`.
class InvalidStateError : public FixedLoopError {
 public:
  /// @brief Creates the error.
  /// @param message Human-readable text.
  explicit InvalidStateError(const std::string& message);
};

/// @brief A source of monotonic time; injected so tests are deterministic.
class Clock {
 public:
  /// @brief Default constructor.
  Clock() = default;
  /// @brief Copying is disabled.
  Clock(const Clock&) = delete;
  /// @brief Copying is disabled.
  /// @return Never.
  Clock& operator=(const Clock&) = delete;
  /// @brief Moving is disabled.
  Clock(Clock&&) = delete;
  /// @brief Moving is disabled.
  /// @return Never.
  Clock& operator=(Clock&&) = delete;
  /// @brief Virtual destructor.
  virtual ~Clock() = default;
  /// @brief The current time since an arbitrary origin.
  /// @return Nanoseconds.
  virtual Duration now() = 0;
};

/// @brief A clock driven by hand.
class ManualClock : public Clock {
 public:
  /// @brief Creates the clock.
  /// @param start The initial time.
  explicit ManualClock(Duration start = Duration::zero());
  /// @brief The current time.
  /// @return Nanoseconds.
  Duration now() override;
  /// @brief Sets the time; going backwards is allowed to simulate a faulty clock.
  /// @param time The new time.
  void set(Duration time);
  /// @brief Moves the time by `delta` (may be negative).
  /// @param delta The change.
  void advance(Duration delta);

 private:
  /// @brief Current time.
  Duration time_;
};

/// @brief A clock over `std::chrono::steady_clock`.
class SteadyClock : public Clock {
 public:
  /// @brief The current steady time.
  /// @return Nanoseconds.
  Duration now() override;
};

/// @brief Configuration of a FixedLoop.
struct LoopConfig {
  /// @brief Simulation step, in (0, 1 hour].
  Duration step{std::chrono::milliseconds(16)};
  /// @brief Maximum updates per tick, in [1, 10000]; the rest of the time is dropped.
  int max_steps{5};
};

/// @brief Counters of a FixedLoop.
struct LoopStats {
  /// @brief Number of ticks.
  std::uint64_t ticks{0};
  /// @brief Number of updates run (including step_once).
  std::uint64_t updates{0};
  /// @brief Number of times the clock went backwards.
  std::uint64_t clock_errors{0};
  /// @brief Whole-step time discarded by the catch-up limit.
  Duration dropped_time{0};
  /// @brief Time left in the accumulator, in [0, step).
  Duration remainder{0};
  /// @brief Total scaled simulated time: updates * step + remainder + dropped_time.
  Duration scaled_time{0};
};

/// @brief Callback run once per simulation step.
using UpdateFn = std::function<void(Duration)>;
/// @brief Callback run once per tick with the interpolation factor in [0, 1).
using RenderFn = std::function<void(double)>;

/// @brief Fixed timestep loop with a catch-up limit and a time scale.
class FixedLoop {
 public:
  /// @brief Creates the loop; reads the clock once.
  /// @param config The configuration.
  /// @param clock The clock; must outlive the loop.
  /// @throws InvalidArgumentError when the configuration is out of range.
  FixedLoop(const LoopConfig& config, Clock& clock);
  /// @brief Measures the elapsed frame, runs zero or more updates and renders once.
  /// @param update Called with the step for each update.
  /// @param render Called once with alpha in [0, 1).
  /// @throws InvalidArgumentError when a callback is empty.
  void tick(const UpdateFn& update, const RenderFn& render);
  /// @brief Runs exactly one update while paused.
  /// @param update Called with the step.
  /// @throws InvalidStateError when the time scale is not 0.
  /// @throws InvalidArgumentError when the callback is empty.
  void step_once(const UpdateFn& update);
  /// @brief Sets the simulation speed: 0 pauses updates, 0.5 halves time.
  /// @param scale A finite value in [0, 1000].
  /// @throws InvalidArgumentError when out of range.
  void set_time_scale(double scale);
  /// @brief The current time scale.
  /// @return The scale.
  [[nodiscard]] double time_scale() const noexcept;
  /// @brief The counters.
  /// @return A reference valid while the loop lives.
  [[nodiscard]] const LoopStats& stats() const noexcept;
  /// @brief A 64-bit FNV-1a hash of the loop state, used to compare replays.
  /// @return The hash.
  [[nodiscard]] std::uint64_t replay_hash() const noexcept;

 private:
  /// @brief Configuration.
  LoopConfig config_;
  /// @brief The clock.
  Clock* clock_;
  /// @brief Time of the previous tick.
  Duration last_;
  /// @brief Unconsumed scaled time.
  Duration accumulator_{0};
  /// @brief Time scale.
  double scale_{1.0};
  /// @brief Counters.
  LoopStats stats_;
};

/// @brief Linear interpolation between two states.
/// @param previous State at the previous update.
/// @param current State at the latest update.
/// @param alpha Factor in [0, 1].
/// @return previous + (current - previous) * alpha.
/// @throws InvalidArgumentError when alpha is outside [0, 1] or not finite.
[[nodiscard]] double interpolate(double previous, double current, double alpha);

/// @brief Statistics of one profiled phase over its last `window` samples.
struct PhaseReport {
  /// @brief Samples in the window.
  std::size_t count{0};
  /// @brief Mean (integer division).
  Duration mean{0};
  /// @brief Median by the nearest-rank method.
  Duration p50{0};
  /// @brief 95th percentile by the nearest-rank method.
  Duration p95{0};
  /// @brief Largest sample.
  Duration max{0};
};

/// @brief Per-phase timing with RAII scopes and a bounded window.
class FrameProfiler {
 public:
  /// @brief RAII measurement of one phase; records on destruction.
  class [[nodiscard]] Scope {
   public:
    /// @brief Moves the measurement; the source records nothing.
    /// @param other The source.
    Scope(Scope&& other) noexcept;
    /// @brief Copying is disabled.
    Scope(const Scope&) = delete;
    /// @brief Assignment is disabled.
    /// @return Never.
    Scope& operator=(const Scope&) = delete;
    /// @brief Assignment is disabled.
    /// @return Never.
    Scope& operator=(Scope&&) = delete;
    /// @brief Records the elapsed time.
    ~Scope();

   private:
    friend class FrameProfiler;
    /// @brief Creates a running scope.
    /// @param profiler Owner.
    /// @param name Phase name.
    /// @param start Start time.
    Scope(FrameProfiler* profiler, std::string name, Duration start);
    /// @brief Owner, null when moved from.
    FrameProfiler* profiler_;
    /// @brief Phase name.
    std::string name_;
    /// @brief Start time.
    Duration start_;
  };

  /// @brief Creates the profiler.
  /// @param clock The clock; must outlive the profiler.
  /// @param window Samples kept per phase, in [1, 10000].
  /// @throws InvalidArgumentError when the window is out of range.
  explicit FrameProfiler(Clock& clock, std::size_t window = 120);
  /// @brief Starts measuring a phase; scopes may nest.
  /// @param name Phase name, 1 to 64 characters; at most 256 phases exist.
  /// @return The running scope.
  /// @throws InvalidArgumentError for a bad name or too many phases.
  [[nodiscard]] Scope scope(std::string_view name);
  /// @brief Adds one sample.
  /// @param name Phase name.
  /// @param value A non-negative duration.
  /// @throws InvalidArgumentError for a bad name, a negative value or too many phases.
  void record(std::string_view name, Duration value);
  /// @brief The statistics of every phase, ordered by name.
  /// @return The reports.
  [[nodiscard]] std::map<std::string, PhaseReport, std::less<>> report() const;
  /// @brief The statistics of one phase.
  /// @param name Phase name.
  /// @return The report.
  /// @throws InvalidArgumentError when the phase is unknown.
  [[nodiscard]] PhaseReport report(std::string_view name) const;

 private:
  /// @brief Ring buffer of samples of one phase.
  struct Phase {
    /// @brief Storage of `window` samples.
    std::vector<Duration> ring;
    /// @brief Next write index.
    std::size_t head;
    /// @brief Valid samples.
    std::size_t count;
  };
  /// @brief Finds or creates a phase.
  /// @param name Phase name.
  /// @return The phase.
  Phase& ensure_phase(std::string_view name);
  /// @brief Appends a sample without allocating.
  /// @param phase The phase.
  /// @param value The sample.
  void push(Phase& phase, Duration value) const noexcept;
  /// @brief Called by Scope on destruction.
  /// @param name Phase name.
  /// @param start Start time.
  void finish(const std::string& name, Duration start) noexcept;
  /// @brief Computes a report.
  /// @param phase The phase.
  /// @return The report.
  [[nodiscard]] static PhaseReport compute(const Phase& phase);

  /// @brief The clock.
  Clock* clock_;
  /// @brief Window size.
  std::size_t window_;
  /// @brief Phases by name.
  std::map<std::string, Phase, std::less<>> phases_;
};

}  // namespace trysac::fixed_timestep_loop
