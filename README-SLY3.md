# Sly 3 co-op (S2, 28 December 2026)

Two or more games in one room, each player visible in the others' games. European disc (SCES-53409), SafeHouse 0.5.469.

- Play: `Sly Co-op Launcher.exe`, Sly 3 at the top. Game file: `dist/sly3-s2/Sly3-Release.exe`.
- Shared: bodies, moves, guards (walking, chasing, knockouts, pickpocketing; `coop/guards3.hpp`), following the host to another map.

## For developers
- Source: `local/sly3/safehouse-source` (official repository, commit 41f2b459, partial clone). Changes to SafeHouse's files: `git diff` there. Ours: `Sly3-Release/coop`; `room3.hpp` is the entry point.
- `local/sly3/tools/port_headers.py` and `port_engine.py`: how the Sly 2 co-op code was carried over. Later fixes were made directly in `coop/`.
- Build: `bash local/sly3/build.sh` (setup in `local/sly3/driver`). It uses the compiler, CMake and libraries in %LOCALAPPDATA%\Temp from the Sly 2 build.
- Test: `node local/sly3/tools/pairs3.mjs EXE NEW_FOLDER [alone together moving panel pause travel leave three guards knockout knockout_host_runs pocket pocket_host_runs]`.
- Left out of this build: SafeHouse's script mods, WebAssembly mods, map editor and Vulkan.
- Sly 3 numbers: classes Sly 0x34, Murray 0x35, Bentley 0x36; objects 24, 26, 25; Venice is world record 3. `S3CID(n)` translates Sly 2 class numbers.

- Patrols appear only just out of sight in the direction a player looks, and Sly 3 removes a guard its player has not seen for 8 s; `OpenShareWatched` keeps those that a friend is near.

What is missing: see `README-R18.md`. Sly 3 has no clue bottles, so there is nothing to share there.
