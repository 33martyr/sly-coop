# Sly Co-op — native Windows launcher

Original Win32 C++ front end, x64, designed to be shared by Sly 2 and a future Sly 3 implementation. **Sly 3 is intentionally unavailable.** No game assets, game executables or proprietary installer content included here.

## Integration and use

Copy only `Sly Co-op Launcher.exe` to the root of the user's existing Sly 2 Co-op Mod checkout alongside the existing launchers, or to the ignored local/launcher-preview folder (both paths are supported and tested). No CMD window is needed. The launcher finds the current project's `tools/r11-unified-v05469/launch-r11.mjs`, local Node.js, official SafeHouse root and installed Sly 2 data, using executable ancestors and Windows known-folder paths. Browse for custom paths if needed. It calls the existing script, which remains authoritative for exact candidate hash, official SafeHouse version and dependency checks. This means a later *verified* script/build update can be used without recompiling the GUI. No hash bypass, installer, firewall or router changes.

- **In-game F4**: launch the existing room UI and configure Host or Join in the game. Direct mode fields are inactive.
- **Host a room** / **Join a room**: matching room code (4-28 letters/digits/hyphens) and port. Default 127.0.0.1:42950. Port 42642 is reserved.
- **Trusted private LAN**: explicit opt-in for specific RFC1918 IPv4 addresses. Public, wildcard, noncanonical and broadcast/network endpoint addresses are rejected. This is not a public matchmaking server and does not guarantee WAN/internet traversal.
- **Check setup / dry run**: invokes the actual launcher with `--dry-run`. Verifies current release hash, official SafeHouse version and paths without opening the game or creating a profile.
- **Launch Sly 2**: invokes the existing launcher with safe direct process args and displays combined stdout/stderr and exit status; the current launcher creates isolated profiles according to its own policy. Keep the hub open during game play (minimize if desired). Closing while the child is active minimizes; it does not kill a game.
- Sly 3 card is disabled until a separately verified implementation exists.

The GUI does not execute a shell, interpolate user values into commands, install anything, make network changes, modify the game's installation or handle user saves. CreateProcessW uses a canonical absolute Node path and a Windows-policy quoting function, explicit per-child inherited pipe handles, hidden Node console, and Windows system cwd. The child environment drops ambient NODE_OPTIONS/NODE_PATH and stale S2COOP_/SLY2N_ QA flags. Existing script remains in trusted project; its own validation controls the game binary. No external dependencies for the GUI besides Windows 10/11 system DLLs; Node and the installed game remain requirements.

## Source and build

- `launcher_core.hpp`: validation, discovery, argument planning, direct process runner.
- `launcher.cpp`: native dark Win32 UI, asynchronous diagnostics, file picker, DPI awareness.
- `launcher.rc`, `launcher.manifest`, `launcher.ico`: original app resources, asInvoker (no elevation), PerMonitorV2.
- `tests.cpp`: independent console fixture (does not launch a game). Actual dry-run mode is optional and requires explicit paths.

From this directory, using the existing LLVM-MinGW x64 toolchain:

```powershell
llvm-rc.exe /fo launcher.res launcher.rc
x86_64-w64-mingw32-clang++.exe -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror -static -municode -mwindows -D_WIN32_WINNT=0x0A00 launcher.cpp launcher.res -o "Sly Co-op Launcher.exe" -lcomctl32 -lshell32 -lole32 -luuid -lgdi32 -luser32
x86_64-w64-mingw32-clang++.exe -std=c++20 -O2 -Wall -Wextra -Wpedantic -static -municode -D_WIN32_WINNT=0x0A00 tests.cpp -o launcher-tests.exe -lshell32 -lole32 -luuid
.\launcher-tests.exe
# Optional real, dry-only setup test: supply this machine's exact trusted paths.
.\launcher-tests.exe --actual-dry-run "<project root>" "<node.exe>" "<SafeHouse root>" "<Sly 2 data dir>"
```

Do not copy the temporary fixture directory, tests executable or any user-specific paths into a distribution. Release source may be built from the included files independently.

## Verification

- Executable x64 PE, Windows GUI subsystem, 2,068,480 bytes. SHA256: 44f05780a0df1b696990c62db0782c972de8ca0b56045e6f03ccc23fdbfc4e11.
- Static C++ runtime, no libstdc++/libc++/libunwind/libwinpthread dependency; PE imports Windows system DLLs and UCRT only. No shell required.
- Warning-clean compile with -Werror. 92/92 pure/path/process assertions; 102/102 with actual dry run. Both fixture and actual project ancestor discovery verified for local/launcher-preview.
- Direct child fixture verifies Windows argv quoting (spaces, quotes, backslashes, Unicode, metacharacters), captured stdout/stderr, nonzero exit, NODE_OPTIONS removal, invalid fields, safe path and LAN policy.
- Real dry runs UI/Host/Guest passed with existing `launch-r11.mjs` SHA c092ffcf43d5675a9239980f862e4819853c3b20aa8ee97f6d7103c902123e1c, actual R13b candidate SHA fe5416c57795ff20699c1d3dbddb5dc75534dfd049d463e41e0643fc7799e2b2, installed SafeHouse 0.5.469. Script reported no profile/no game each time; observed profile count unchanged 16 -> 16. No game launched or shared project files modified.
- Actual GUI interaction and play must be separately tested by the coordinator/user when permitted. This branch builds only the launcher and does not claim additional co-op features.

