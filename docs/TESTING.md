# Testing

## Running

```sh
cmake -P scripts/check.cmake -- tests   # Catch2 tests under llvm-cov
cmake -P scripts/check.cmake            # every gate, as CI and the factory run it
```

## Tests that exist

- `tests/fixed_loop_test.cpp`: tick updates zero or more times and renders once; a 10 ms step with a 25 ms frame gives 2 updates and alpha 0.5; one million frames of 1 000 003 ns keep the update count and remainder exact; a 1 s frame with `max_steps = 5` drops 912 ms; a frame over one hour is truncated; a clock going back counts as `clock_errors`; time scale, pause and `step_once`; invalid scales and configurations with error codes; `replay_hash` equality for equal frame lists; `interpolate`; clocks.
- `tests/frame_profiler_test.cpp`: nearest-rank p95 of 1 to 100 is 95; the report covers only the last window; nested `scope()` measurements; a moved scope records once and a backwards clock records zero; a phase without samples reports zeros; profiler input validation and the 256-phase limit. A hidden `[.timing]` case prints timing numbers and asserts none.
- `tests/loop_properties_test.cpp`: with fixed seeds, `updates * step + remainder + dropped_time == scaled_time` and `0 <= alpha < 1` over random frames and scales; without drops the update count and remainder match a plain division model.

## Policy

- Line coverage of the library (`include/` and `src/`, measured by llvm-cov) must stay at or above 80 %; the gate fails below it.
- Tests exercise the public API and assert returned values and thrown exceptions.
- Tests are deterministic: they use `ManualClock` and fixed seeds, with no network and no dependence on test order.

## Layout

Tests live in `tests/`, one `*_test.cpp` file per area, all linked into one Catch2 executable.
