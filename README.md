# fixed-timestep-loop

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![CI](https://github.com/Trysac/u526-fixed-timestep-loop/actions/workflows/ci.yml/badge.svg)](https://github.com/Trysac/u526-fixed-timestep-loop/actions/workflows/ci.yml)

Fixed timestep simulation loop with interpolation, catch-up limits and a per-phase frame profiler, driven by an injected clock

## Problem

Describe in two or three sentences the concrete problem this utility solves, who hits it, and what
they do today without it. Replace this paragraph when the first real feature lands.

## Install

A C++20 library built with CMake. Until it is published to a vcpkg registry, add this repository
at a release tag as a subdirectory (or through `FetchContent`) and link its target:

```cmake
add_subdirectory(u526-fixed-timestep-loop)
target_link_libraries(app PRIVATE trysac::fixed_timestep_loop)
```

Requires a C++20 compiler and CMake 3.29 or newer. No dependencies outside the C++ standard
library.

## Usage

```cpp
#include <trysac/fixed_timestep_loop/text.hpp>

// normalize trims surrounding whitespace and lower-cases the text.
auto name = trysac::fixed_timestep_loop::normalize("  Hello World ");  // "hello world"

// Blank input is rejected explicitly instead of returning an empty string.
trysac::fixed_timestep_loop::normalize("   ");  // throws BlankInputError ("input is blank")
```

## Documentation

- [Architecture](docs/ARCHITECTURE.md) and [decisions](docs/decisions/)
- [Testing](docs/TESTING.md) and [security](docs/SECURITY.md)
- [Project record](docs/PROJECT.md) and [stack](docs/STACK.md)
- [Changelog](CHANGELOG.md) and [contributing guide](CONTRIBUTING.md)

## How to verify

Run `make ci` from the repository root. It runs the same gate as the factory and CI, and it must pass before a pull request.

## License

[MIT](LICENSE) (c) 2026 Miguel Gomez
