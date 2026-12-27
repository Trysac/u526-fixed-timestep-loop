#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <iostream>
#include <string>

#include "trysac/fixed_timestep_loop/fixed_timestep_loop.hpp"

namespace ftl = trysac::fixed_timestep_loop;
using namespace std::chrono_literals;
using ftl::Duration;

namespace {

// Prints timing numbers of the loop; no test asserts a time. Run with the hidden tag [.timing].
void print_timing() {
  ftl::SteadyClock steady;
  ftl::ManualClock manual;
  ftl::FixedLoop loop({.step = 16ms, .max_steps = 5}, manual);
  const Duration begin = steady.now();
  for (int i = 0; i < 1'000'000; ++i) {
    manual.advance(17ms);
    loop.tick([](Duration) {}, [](double) {});
  }
  const Duration spent = steady.now() - begin;
  std::cout << "1000000 ticks took " << spent.count() << " ns" << '\n';
}

}  // namespace

TEST_CASE("p95 of the values 1 to 100 is 95", "[profiler]") {
  ftl::ManualClock clock;
  ftl::FrameProfiler profiler(clock, 100);
  for (int i = 1; i <= 100; ++i) {
    profiler.record("physics", Duration(i));
  }
  const ftl::PhaseReport r = profiler.report("physics");
  CHECK(r.count == 100);
  CHECK(r.p95 == Duration(95));
  CHECK(r.p50 == Duration(50));
  CHECK(r.mean == Duration(50));
  CHECK(r.max == Duration(100));
}

TEST_CASE("the report covers only the last window frames", "[profiler]") {
  ftl::ManualClock clock;
  ftl::FrameProfiler profiler(clock, 10);
  for (int i = 1; i <= 100; ++i) {
    profiler.record("physics", Duration(i));
  }
  const ftl::PhaseReport r = profiler.report("physics");
  CHECK(r.count == 10);
  CHECK(r.max == Duration(100));
  CHECK(r.p50 == Duration(95));
  CHECK(r.mean == Duration(95));
}

TEST_CASE("FrameProfiler::scope(\"physics\") measures nested phases", "[profiler]") {
  ftl::ManualClock clock;
  ftl::FrameProfiler profiler(clock);
  {
    const auto outer = profiler.scope("frame");
    clock.advance(2ms);
    {
      const auto inner = profiler.scope("physics");
      clock.advance(3ms);
    }
  }
  const auto all = profiler.report();
  REQUIRE(all.size() == 2);
  CHECK(all.at("physics").count == 1);
  CHECK(all.at("physics").max == 3ms);
  CHECK(all.at("frame").max == 5ms);
}

TEST_CASE("a moved scope records once and a backwards clock records zero", "[profiler]") {
  ftl::ManualClock clock(10ms);
  ftl::FrameProfiler profiler(clock);
  {
    auto first = profiler.scope("x");
    const auto second = std::move(first);
    clock.advance(4ms);
  }
  CHECK(profiler.report("x").count == 1);
  CHECK(profiler.report("x").max == 4ms);
  {
    const auto back = profiler.scope("y");
    clock.set(1ms);
  }
  CHECK(profiler.report("y").max == Duration::zero());
}

TEST_CASE("a phase without samples reports zeros", "[profiler]") {
  ftl::ManualClock clock;
  ftl::FrameProfiler profiler(clock);
  {
    const auto s = profiler.scope("idle");
    static_cast<void>(s);
    CHECK(profiler.report("idle").count == 0);
    CHECK(profiler.report("idle").p95 == Duration::zero());
  }
}

TEST_CASE("the profiler validates its input", "[profiler]") {
  ftl::ManualClock clock;
  CHECK_THROWS_AS(ftl::FrameProfiler(clock, 0), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(ftl::FrameProfiler(clock, 10001), ftl::InvalidArgumentError);
  ftl::FrameProfiler profiler(clock, 4);
  CHECK_THROWS_AS(profiler.record("", 1ns), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(profiler.record(std::string(65, 'a'), 1ns), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(profiler.record("a", -1ns), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(profiler.scope(""), ftl::InvalidArgumentError);
  CHECK_THROWS_AS(profiler.report("missing"), ftl::InvalidArgumentError);
  for (int i = 0; i < 256; ++i) {
    profiler.record("p" + std::to_string(i), 1ns);
  }
  CHECK_THROWS_AS(profiler.record("one-too-many", 1ns), ftl::InvalidArgumentError);
  CHECK(profiler.report().size() == 256);
}

TEST_CASE("timing comparison prints numbers", "[.timing]") { print_timing(); }
