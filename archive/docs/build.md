# Build and test

This is a standalone C++20 project. The demo and its tests do not require a game, an ISO, SDL, EOS, a public lobby account or a network service. Use [the validation checklist](validation.md) to distinguish a local protocol test from a tested playable mod.

## Prerequisites

- CMake 3.20 or newer and a native C++20 toolchain. On Windows, use an x64 Visual Studio C++ developer prompt with MSVC, or put a compatible MinGW-w64 compiler and Ninja on the current shell's path. On Linux, use GCC or Clang with a suitable standard library.
- Python 3.8+ is only used as a standard-library process runner for the 3-process CLI test. It is not a runtime dependency of the C++ program. Use `-DSLYCOOP_REQUIRE_ALL_TESTS=ON` to make configuration fail if the interpreter is missing, rather than silently testing fewer paths.
- Tests use real TCP on loopback (`127.0.0.1`) with ephemeral ports. No firewall opening or router change is needed.

## Build and repeat

From the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DSLYCOOP_REQUIRE_ALL_TESTS=ON
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release -N
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

With a Visual Studio multi-config generator the binary is usually `build/Release/sly2-open-coop.exe`; with single-config Ninja it is `build/sly2-open-coop.exe` on Windows or `build/sly2-open-coop` on Linux. If PowerShell's `python` resolves to the Microsoft Store alias, pass `-DPython3_EXECUTABLE=C:/path/to/your/installed/python.exe` at configure time. To build just the C++ demo without any tests, use `-DBUILD_TESTING=OFF` for a separate build directory.

Temporary CTest output for a run is in `build/Testing/Temporary/LastTest.log` (not source; not for publication). The CI recipe in `.github/workflows/build.yml` builds and runs the same suite on Windows and Ubuntu, with no release, upload or publishing step. A workflow file is not proof of a hosted CI run.

| CTest name | Exercised path |
|---|---|
| `state` | Host state, simulation rules and the original command/snapshot codec, independently of any game binary. |
| `transport_loopback` | Real TCP loopback, framing, capacity of 1 host + 7 guests, room-code rejection, bounded queues and slot reuse. |
| `game_bridge` | Axis/unit conversion and two independent presence-room instances with mock game-thread callbacks: remote markers, world isolation, disconnect. No renderer or original game. |
| `cli_room_smoke` | The built CLI as separate host + 2 guest processes. Wrong room is rejected; both guests observe both guests moving in the same authoritative world and leave. |

## Local verification

Windows x64, CMake 4.5.2, GNU C++ 16.2.0 (MinGW-w64), Ninja 1.13.2, Python 3.14.0, Release:

- All **4/4 CTest tests passed**: `state`, `transport_loopback`, `game_bridge` and `cli_room_smoke` (10.42 seconds total).
- A second configure, build and test from a clean, source-only directory named `Sly 2 Co-op Mod` with spaces in both source and output paths also passed **4/4** (9.49 seconds).
- The local demo executable was copied to `dist/win-x64/sly2-open-coop.exe` (2,691,670 bytes). It showed its help and passed the independent host + two guest process test with only Windows system folders in PATH. Its PE imports are `KERNEL32.dll`, `msvcrt.dll`, and `WS2_32.dll`. This is a local convenience copy outside the source distribution, not an installer or the full game.
- Local demo SHA-256: `dcf0ed3c9175fcd912be2a3b59792bca6de37862c55a9b1e9c0e3658055c1456` (applies only to this built file, not to arbitrary rebuilds).

No full game, official service, remote Internet client, or eight-PC session was tested by these checks. Linux and MSVC are configured in the CI workflow, not claimed as executed here.
