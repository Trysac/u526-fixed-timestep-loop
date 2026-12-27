# Architecture

`fixed-timestep-loop` is a small C++20 library in namespace `trysac::fixed_timestep_loop`.

## Components

- `Clock` (`ManualClock`, `SteadyClock`): an injected time source. The loop and the profiler never read a global clock, so tests are deterministic.
- `FixedLoop`: accumulates scaled frame time in integer nanoseconds, runs `floor(accumulator / step)` updates up to `max_steps`, drops the whole steps above the limit into `stats().dropped_time` and renders once with `alpha = remainder / step`, which is always in `[0, 1)`.
- `FrameProfiler`: one bounded ring buffer per phase (window 1 to 10000, at most 256 phases, names up to 64 characters). `scope()` is RAII and nests.
- `interpolate`: linear blend, validates `alpha`.

## Invariant

`updates * step + remainder + dropped_time == scaled_time` after every tick and every `step_once()`. A frame is scaled with one rounding per frame (`llround(raw * scale)`), a frame longer than one hour is truncated to one hour, and a clock that goes back counts as 0 ns and increments `clock_errors`.

## Errors

`FixedLoopError` is the base class (with a stable `code()`); `InvalidArgumentError` has code `invalid_argument` and `InvalidStateError` has code `invalid_state`.

## Replay

`replay_hash()` is FNV-1a over the counters and the accumulator; two runs over the same frame times give the same hash.
