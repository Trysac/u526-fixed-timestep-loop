# Integer nanosecond accumulator with drop-on-limit catch-up

Status: accepted (generated, pending human review)

## Context

A loop that updates with the frame time is not reproducible across machines, and a slow frame can start a spiral of ever more catch-up updates. Floating point time accumulates error over millions of frames.

## Decision

Keep all time as integer nanoseconds. Scale each frame once with llround, add it to an accumulator, run at most max_steps fixed updates and drop whole steps above the limit into dropped_time. The clock is injected and a backwards clock counts as zero. replay_hash (FNV-1a) summarises the state for replay checks.

## Consequences

updates * step + remainder + dropped_time always equals the scaled time and alpha is in [0, 1). Dropped time is lost simulation time by design. Per-frame rounding applies for non-integer scales. Frames longer than one hour are truncated.
