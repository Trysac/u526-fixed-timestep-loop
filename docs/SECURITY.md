# Security notes

## Threat model

`fixed-timestep-loop` is a pure library without I/O.

Defended:

- **Catch-up spirals**: at most `max_steps` updates run per tick; the excess is counted in `stats().dropped_time`.
- **Overlong frames**: a frame longer than one hour is truncated to one hour; a non-finite or out-of-range time scale and an out-of-range alpha are rejected with `InvalidArgumentError`.
- **Backwards clocks**: counted as 0 ns and reported in `stats().clock_errors`.
- **Unbounded profiler memory**: window in [1, 10000], at most 256 phases, names up to 64 characters; error messages are truncated to 200 characters.
- **Supply chain**: standard library only; vcpkg ports pinned by `vcpkg.json`'s `builtin-baseline` with exact overrides for direct dependencies; OSV advisories and OSV-Scanner in the gates; Dependabot weekly updates; actions pinned by commit SHA; minimal workflow permissions.
- **Leaked secrets**: `gitleaks` runs in the local gates and in CI; `.env` files are git-ignored.
- **Memory and injection bugs**: clang-tidy (bugprone, cert, clang-analyzer, cppcoreguidelines) and warnings as errors; Semgrep rules in `.semgrep/factory-rules.yml` (no `system`/`popen`, no unbounded `strcpy`/`sprintf`, no non-literal format strings).

Not defended:

- The library does not authenticate or validate the content of the simulation; callbacks are trusted code and exceptions thrown by them propagate to the caller.
- Timing is not protected against side channels; `SteadyClock` reads the process steady clock and is not a secure time source.
- `replay_hash()` is FNV-1a, a fast checksum for comparing runs; it is not a cryptographic hash and gives no tamper resistance.

## Publishing

Releases are git tags; publishing to a vcpkg registry or ConanCenter needs a maintainer account and a reviewed port, which are never stored in the repository.

To report a vulnerability, see [SECURITY.md](../SECURITY.md).
