#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "trysac/fixed_timestep_loop/fixed_timestep_loop.hpp"

namespace ftl = trysac::fixed_timestep_loop;
using namespace std::chrono_literals;
using ftl::Duration;

namespace {

struct Counts {
  int updates{0};
  int renders{0};
  double alpha{-1.0};
};

Counts run_tick(ftl::FixedLoop& loop) {
  Counts c;
  loop.tick([&c](Duration) { ++c.updates; },
            [&c](double a) {
              ++c.renders;
              c.alpha = a;
            });
  return c;
}

std::pair<std::vector<int>, std::uint64_t> replay(const std::vector<Duration>& frames) {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 10ms, .max_steps = 3}, clock);
  std::vector<int> seq;
  for (const Duration f : frames) {
    clock.advance(f);
    seq.push_back(run_tick(loop).updates);
  }
  return {seq, loop.replay_hash()};
}

}  // namespace

TEST_CASE("tick updates zero or more times and renders once", "[loop]") {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 16ms, .max_steps = 5}, clock);
  clock.advance(10ms);
  const Counts a = run_tick(loop);
  CHECK(a.updates == 0);
  CHECK(a.renders == 1);
  clock.advance(40ms);
  const Counts b = run_tick(loop);
  CHECK(b.updates == 3);
  CHECK(b.renders == 1);
  CHECK(loop.stats().ticks == 2);
}

TEST_CASE("a step of 10 ms and a frame of 25 ms gives 2 updates and alpha 0.5", "[loop]") {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 10ms, .max_steps = 5}, clock);
  clock.advance(25ms);
  const Counts c = run_tick(loop);
  CHECK(c.updates == 2);
  CHECK(c.alpha == 0.5);
  CHECK(loop.stats().remainder == 5ms);
}

TEST_CASE("one million frames do not accumulate an error", "[loop]") {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 16ms, .max_steps = 10000}, clock);
  const std::int64_t frame = 1'000'003;
  double min_alpha = 0.0;
  double max_alpha = 0.0;
  for (int i = 0; i < 1'000'000; ++i) {
    clock.advance(Duration(frame));
    loop.tick([](Duration) {},
              [&](double a) {
                min_alpha = std::min(min_alpha, a);
                max_alpha = std::max(max_alpha, a);
              });
  }
  const std::int64_t total = frame * 1'000'000;
  const std::int64_t step = Duration(16ms).count();
  CHECK(static_cast<std::int64_t>(loop.stats().updates) == total / step);
  CHECK(loop.stats().remainder.count() == total % step);
  CHECK(loop.stats().dropped_time == Duration::zero());
  CHECK(min_alpha >= 0.0);
  CHECK(max_alpha < 1.0);
}

TEST_CASE("a frame of 1 s with max_steps = 5 drops the rest", "[loop]") {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 16ms, .max_steps = 5}, clock);
  clock.advance(1s);
  const Counts c = run_tick(loop);
  CHECK(c.updates == 5);
  CHECK(loop.stats().dropped_time == 912ms);
  CHECK(loop.stats().remainder == 8ms);
  CHECK(c.alpha == 0.5);
  CHECK((loop.stats().updates * 16'000'000ULL) + 8'000'000ULL + 912'000'000ULL == 1'000'000'000ULL);
}

TEST_CASE("a frame longer than one hour is truncated to one hour", "[loop]") {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 1s, .max_steps = 1}, clock);
  clock.advance(std::chrono::hours(5));
  run_tick(loop);
  CHECK(loop.stats().scaled_time == std::chrono::hours(1));
}

TEST_CASE("a clock that goes back counts as 0 ns and is reported", "[loop]") {
  ftl::ManualClock clock(100ms);
  ftl::FixedLoop loop({.step = 10ms, .max_steps = 5}, clock);
  clock.set(50ms);
  const Counts a = run_tick(loop);
  CHECK(a.updates == 0);
  CHECK(loop.stats().clock_errors == 1);
  CHECK(loop.stats().scaled_time == Duration::zero());
  clock.set(70ms);
  const Counts b = run_tick(loop);
  CHECK(b.updates == 2);
  CHECK(loop.stats().clock_errors == 1);
}

TEST_CASE("time scale pause and single step", "[loop]") {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 10ms, .max_steps = 5}, clock);
  CHECK(loop.time_scale() == 1.0);
  loop.set_time_scale(0.5);
  CHECK(loop.time_scale() == 0.5);
  clock.advance(40ms);
  CHECK(run_tick(loop).updates == 2);
  CHECK_THROWS_AS(loop.step_once([](Duration) {}), ftl::InvalidStateError);

  loop.set_time_scale(0);
  clock.advance(100ms);
  const Counts paused = run_tick(loop);
  CHECK(paused.updates == 0);
  CHECK(paused.renders == 1);
  const auto before = loop.stats().updates;
  Duration seen = Duration::zero();
  loop.step_once([&seen](Duration s) { seen = s; });
  CHECK(seen == 10ms);
  CHECK(loop.stats().updates == before + 1);
  CHECK_THROWS_AS(loop.step_once(ftl::UpdateFn{}), ftl::InvalidArgumentError);
}

TEST_CASE("invalid time scales are rejected", "[loop]") {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({}, clock);
  CHECK_THROWS_AS(loop.set_time_scale(-1.0), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(loop.set_time_scale(std::numeric_limits<double>::quiet_NaN()), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(loop.set_time_scale(std::numeric_limits<double>::infinity()), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(loop.set_time_scale(1001.0), ftl::InvalidArgumentError);
  CHECK(loop.time_scale() == 1.0);
}

TEST_CASE("invalid configuration and callbacks are rejected with a stable code", "[loop]") {
  ftl::ManualClock clock;
  CHECK_THROWS_AS(ftl::FixedLoop({.step = 0ns, .max_steps = 5}, clock), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(ftl::FixedLoop({.step = -1ms, .max_steps = 5}, clock), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(ftl::FixedLoop({.step = std::chrono::hours(2), .max_steps = 5}, clock), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(ftl::FixedLoop({.step = 1ms, .max_steps = 0}, clock), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(ftl::FixedLoop({.step = 1ms, .max_steps = 10001}, clock), ftl::InvalidArgumentError);
  ftl::FixedLoop loop({}, clock);
  CHECK_THROWS_AS(loop.tick(ftl::UpdateFn{}, [](double) {}), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(loop.tick([](Duration) {}, ftl::RenderFn{}), ftl::InvalidArgumentError);
  try {
    loop.tick(ftl::UpdateFn{}, ftl::RenderFn{});
    FAIL("expected an error");
  } catch (const ftl::FixedLoopError& e) {
    CHECK(e.code() == "invalid_argument");
    CHECK(std::string(e.what()).size() <= 200);
  }
  try {
    loop.step_once([](Duration) {});
    FAIL("expected an error");
  } catch (const ftl::FixedLoopError& e) {
    CHECK(e.code() == "invalid_state");
  }
  const ftl::FixedLoopError long_error("x", std::string(500, 'a'));
  CHECK(std::string(long_error.what()).size() == 200);
}

TEST_CASE("the same list of frame times gives the same updates and replay_hash", "[loop]") {
  const std::vector<Duration> frames{5ms, 17ms, 40ms, 1000ms, 3ms, 9ms};
  const auto a = replay(frames);
  const auto b = replay(frames);
  CHECK(a.first == b.first);
  CHECK(a.second == b.second);
  const auto c = replay({5ms, 17ms, 41ms, 1000ms, 3ms, 9ms});
  CHECK(c.second != a.second);
}

TEST_CASE("interpolate blends and validates alpha", "[interpolate]") {
  CHECK(ftl::interpolate(0.0, 10.0, 0.25) == 2.5);
  CHECK(ftl::interpolate(4.0, 8.0, 0.0) == 4.0);
  CHECK(ftl::interpolate(4.0, 8.0, 1.0) == 8.0);
  CHECK_THROWS_AS(ftl::interpolate(0.0, 1.0, -0.1), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(ftl::interpolate(0.0, 1.0, 1.5), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(ftl::interpolate(0.0, 1.0, std::numeric_limits<double>::quiet_NaN()), ftl::InvalidArgumentError);
}

TEST_CASE("clocks", "[clock]") {
  ftl::ManualClock manual(5ms);
  CHECK(manual.now() == 5ms);
  manual.advance(2ms);
  CHECK(manual.now() == 7ms);
  manual.set(1ms);
  CHECK(manual.now() == 1ms);
  ftl::SteadyClock steady;
  const Duration a = steady.now();
  const Duration b = steady.now();
  CHECK(b >= a);
  ftl::FixedLoop loop({}, steady);
  CHECK(run_tick(loop).renders == 1);
}
