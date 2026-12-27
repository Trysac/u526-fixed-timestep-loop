# Project record

## Objective

Provide a C++20 fixed timestep simulation loop with interpolation, catch-up limits and a per-phase frame profiler, driven by an injected clock, so that updates do not depend on the frame time of each machine and a slow frame cannot start an unbounded catch-up.

## Scope

- In scope: the fixed-step loop (`FixedLoop`, `LoopConfig`, `LoopStats`), the per-phase `FrameProfiler`, the clocks `ManualClock` and `SteadyClock`, and `interpolate`; integer nanosecond time, catch-up limits, pause and single step, and a replay hash.
- Out of scope: windows, input, rendering and waiting for vertical sync.

## Timeline

| Date | Event                                                 |
| ---- | ----------------------------------------------------- |
| 2026 | Repository created from the factory utility template. |

## Effort metrics

Measured values only; a value that has not been measured stays "pending measurement".

| Metric                  | Value               |
| ----------------------- | ------------------- |
| Tokens (input / output) | 169806 / 43444      |
| Hours (human)           | pending measurement |
| Cost (USD)              | 0.3135              |
