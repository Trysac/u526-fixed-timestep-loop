#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <cstdint>
#include <random>

#include "trysac/fixed_timestep_loop/fixed_timestep_loop.hpp"

namespace ftl = trysac::fixed_timestep_loop;
using namespace std::chrono_literals;
using ftl::Duration;

TEST_CASE("updates * step + remainder + dropped_time equals the scaled time", "[property]") {
  const std::uint64_t seed = GENERATE(1U, 2U, 3U, 4U, 5U);
  std::mt19937_64 rng(seed);
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 7ms, .max_steps = 4}, clock);
  const std::array<double, 7> scales{0.0, 0.25, 0.5, 1.0, 1.5, 2.0, 3.0};
  const std::int64_t step = Duration(7ms).count();
  for (int i = 0; i < 2000; ++i) {
    if (rng() % 5 == 0) {
      loop.set_time_scale(scales.at(rng() % 7));
    }
    if (loop.time_scale() == 0.0 && rng() % 3 == 0) {
      loop.step_once([](Duration) {});
    }
    clock.advance(std::chrono::microseconds(static_cast<std::int64_t>(rng() % 200000)));
    double alpha = -1.0;
    loop.tick([](Duration) {}, [&alpha](double a) { alpha = a; });
    const auto& s = loop.stats();
    REQUIRE((static_cast<std::int64_t>(s.updates) * step) + s.remainder.count() + s.dropped_time.count() ==
            s.scaled_time.count());
    REQUIRE(alpha >= 0.0);
    REQUIRE(alpha < 1.0);
  }
}

TEST_CASE("without drops the loop matches a plain division model", "[property]") {
  const std::uint64_t seed = GENERATE(11U, 12U, 13U);
  std::mt19937_64 rng(seed);
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 3ms, .max_steps = 10000}, clock);
  std::int64_t total = 0;
  for (int i = 0; i < 1000; ++i) {
    const auto frame = static_cast<std::int64_t>(rng() % 20'000'000);
    total += frame;
    clock.advance(Duration(frame));
    loop.tick([](Duration) {}, [](double) {});
  }
  const std::int64_t step = Duration(3ms).count();
  CHECK(static_cast<std::int64_t>(loop.stats().updates) == total / step);
  CHECK(loop.stats().remainder.count() == total % step);
}
