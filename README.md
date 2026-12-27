# fixed-timestep-loop

A C++20 fixed timestep loop with interpolation, catch-up limits and a per-phase frame profiler, driven by an injected clock. Namespace `trysac::fixed_timestep_loop`, standard library only, MIT licensed.

Problem: a game that updates with the raw frame time behaves differently on each machine, and a slow frame can start a spiral that never ends. This library runs updates in fixed steps of integer nanoseconds, caps the number of updates per frame and reports the time it drops.

## Installation

The package is not published. Add this repository as a CMake subdirectory (or with `FetchContent` from its Git URL) and link `trysac::fixed_timestep_loop`.

## Usage

```cpp
#include <iostream>
#include <trysac/fixed_timestep_loop/fixed_timestep_loop.hpp>
using namespace std::chrono_literals;
namespace ftl = trysac::fixed_timestep_loop;
int main() {
  ftl::ManualClock clock;
  ftl::FixedLoop loop({.step = 10ms, .max_steps = 5}, clock);
  clock.advance(25ms);
  loop.tick([](ftl::Duration) { std::cout << "update" << std::endl; },
            [](double alpha) { std::cout << "alpha " << alpha << std::endl; });
}
```

This prints `update` twice and `alpha 0.5`.

## Public API

- `FixedLoop(LoopConfig, Clock&)`: `tick(update, render)` calls `update(step)` zero or more times and `render(alpha)` once, with `alpha` in `[0, 1)`.
- `set_time_scale(scale)` with `scale` in `[0, 1000]`: `0.5` halves simulated time; `0` pauses updates while `tick` still renders.
- `step_once(update)`: runs exactly one update; allowed only while the scale is `0`.
- `stats()` returns `LoopStats` (`ticks`, `updates`, `clock_errors`, `dropped_time`, `scaled_time`, `remainder`).
- `replay_hash()`: FNV-1a hash of the loop state, to compare two runs.
- `FrameProfiler(Clock&, window)`: `scope(name)` measures a phase by RAII (scopes nest); `record(name, duration)` adds a sample; `report()` and `report(name)` give `count`, `mean`, `p50`, `p95` and `max` of the last `window` samples. Percentiles use the nearest-rank method; the `p95` of the values 1 to 100 is `95`.
- `interpolate(previous, current, alpha)`: linear blend.
- Clocks: `ManualClock` (settable, for tests) and `SteadyClock`.

Limits and options:

- `step` must be in (0, 1 hour]; `max_steps` in [1, 10000].
- After a long frame at most `max_steps` updates run; the whole steps above the limit are added to `stats().dropped_time`.
- A frame longer than one hour is truncated to one hour.
- A clock that goes back counts as 0 ns and increments `stats().clock_errors`.
- Profiler window in [1, 10000]; at most 256 phases; phase names of 1 to 64 characters.

Errors: `FixedLoopError` derives from `std::invalid_argument` and has a stable `code()`. `InvalidArgumentError` has code `invalid_argument` (bad configuration, empty callbacks, bad scale or alpha, unknown phase). `InvalidStateError` has code `invalid_state` (`step_once` while not paused). Messages are truncated to 200 characters.

Security: see [docs/SECURITY.md](docs/SECURITY.md).

## How to verify

```
cmake -P scripts/configure.cmake
cmake -P scripts/check.cmake
```

The timing comparison is a hidden test (`unit_tests "[.timing]"`) that prints its numbers; no test asserts a time and this README quotes none.

## License

MIT.
