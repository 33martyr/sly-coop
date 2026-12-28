# SafeHouse v0.5.469 compatibility (Windows)

This is the separately pinned source-level integration for [SafeHouse v0.5.469](https://github.com/FridiNaTor1/SafeHouse/releases/tag/v0.5.469), commit [41f2b459de3a3154715b363acc5fa35119e57ddb](https://github.com/FridiNaTor1/SafeHouse/tree/41f2b459de3a3154715b363acc5fa35119e57ddb). It supplements and does not replace the [v0.1.94 integration](safehouse-integration.md).

The same original C++ `PresenceRoom` implementation is used. It connects up to eight participants on a trusted private network and displays numbered HUD waypoints for other players in the same level. This is **not** a playable second character, mission/AI sync, collision replication, an EOS integration or a drop-in replacement for Bandwidth of Thieves. Both peers should use the same patched SafeHouse version. No mixed-version gameplay is claimed. The marker is disabled in VR/stereo paths because the per-eye camera and HUD differ; use ordinary desktop gameplay. With networking unset or disabled, the adapter is inert.

## Verified compatibility

- Exact v0.5.469 source SHA-256 checks for normalized LF source (`game.cpp` and Sly 2 `CMakeLists.txt`).
- Check/apply/check, repeat apply (no duplication), remove/repeat remove and round-trip back to the original Git diff succeeded. An intentionally edited game source and v0.1.94 were rejected. The original v0.1.94 checker remains operational and rejects v0.5.469.
- Three actual Windows x64 object files compiled with GCC 16.2.0: the modified upstream game loop (2,050,014 bytes), the original bridge (342,545 bytes), and the original transport (330,421 bytes). This used the official tagged engine headers and Windows compatibility header, rather than a made-up engine stub.
- Our existing portable project's two-callback loopback test already verifies marker visibility, coordinate conversion, world filtering and disconnect. The protocol and core were not changed for this port.

**Additional Windows runtime verification:** a full independent x64 executable was linked from the pinned source with the presence adapter and matching LLVM/MinGW, FFmpeg and SDL runtime dependencies. The locally built executable (14,561,792 bytes, SHA-256 `c60130975a889f75675961f3481b5fd34e54b543638465b11c3fb3960a73b06f`) is intentionally ignored by Git. Using a legitimate European v2.01 PS2 installation, the native program loaded Paris for 120 headless frames; two separate host/guest processes each ran 10,000 headless frames and connected; two further rendered OpenGL processes each ran 480 frames, both reported Ready, and all exited zero. Isolated test profiles and a no-save map state were used. Remote marker visibility/motion has not been visually confirmed, full remote avatars and gameplay synchronization have not been integrated, and public Internet play has not been tested. The user installation was left unchanged.

## Local experimental launch

If you have the local linked experimental build under `dist/safehouse-v05469/Sly2-Release.exe`, launch `Start Host Test.cmd` then `Start Guest Test.cmd`. These use distinct local test profiles, bind loopback by default and load Paris without writing campaign saves. The launcher checks the installed version, rejects the original executable, and uses the installed runtime DLLs without modifying them. This is a presence test, not a complete co-op mod.

## Use the correct patcher

An installed SafeHouse release is not a source checkout. These instructions need the matching upstream source tree in a separate directory; obtain it under the upstream project's terms and follow its [building guide](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/docs/BUILDING.md). Do not point the tool at your installed game.

From the co-op project directory:

```powershell
node .\tools\apply_safehouse_bridge_v05469.mjs --check C:\dev\SafeHouse-v05469
node .\tools\apply_safehouse_bridge_v05469.mjs --apply C:\dev\SafeHouse-v05469
node .\tools\apply_safehouse_bridge_v05469.mjs --check C:\dev\SafeHouse-v05469
```

The version-specific tool inserts the original local adapter include and three calls at verified source locations; it adds our small C++ bridge and transport sources to the upstream Sly 2 CMake target. It operates offline and makes no binary edits. It rejects different or edited source rather than trying an unsafe best-effort patch. It targets a Windows build, including the upstream Linux-to-Windows cross-build.

The full upstream build requires CMake 3.22+, Ninja, C++20 LLVM/MinGW for the documented Windows cross-build, the usual upstream bundled headers/shaders and their dependencies (GLFW 3.4, FAudio 25.02, SDL2 2.30.11 fallback, FFmpeg and Windows runtime libraries). See the exact tagged building guide; it specifically does not prescribe MSVC for Sly 2. The release preset is `windows-cross`, using `CANE_MINGW_ROOT`. If configured for the whole suite, upstream requires the Sly1 submodule; `CANE_BUILD_GAME=OFF` allows Sly1 to be skipped when focusing on Sly 2.

Run the official documented build from an appropriate Linux cross-toolchain shell after obtaining the required legitimate source/dependencies:

```sh
export CANE_MINGW_ROOT=/path/to/llvm-mingw
cmake --preset windows-cross -DCANE_BUILD_SLY2=ON
cmake --build --preset windows-cross --target Sly2-Release --parallel 4
```

Use the upstream packaging/runtime conventions for the Windows executable's dependent DLLs/data files. Compiling from source does not require the game disc to be present; running the game does require a legitimate, compatible copy. Keep the rebuilt executable and tests separate from the user's working installation. Node.js is needed only for applying/removing the source patch.

After a successful full build, follow the [host/guest launch instructions](safehouse-integration.md#try-it-with-a-friend) using the new **rebuilt** executable. The environment settings are unchanged: `S2COOP_ROLE`, `S2COOP_ROOM`, `S2COOP_ADDRESS`, and `S2COOP_PORT`. Use separate profiles/saves and the same ordinary gameplay level. The transport is cleartext, unauthenticated beyond a room selector and intended for trusted local/private networks; do not expose it directly on the Internet.

Stop test instances, then remove with the **matching** checker and same co-op code revision:

```powershell
node .\tools\apply_safehouse_bridge_v05469.mjs --remove C:\dev\SafeHouse-v05469
```

## Source integration differences

| Hook | v0.5.469 source |
| --- | --- |
| Game entry | [`RunGame(const GAMEOPTS& goIn)`](https://github.com/FridiNaTor1/SafeHouse/blob/41f2b459de3a3154715b363acc5fa35119e57ddb/Sly2-Release/game.cpp#L574-L579) owns one presence session for its lifetime. |
| Player sample | After [`UpdateSw` and `UpdateModEntries`](https://github.com/FridiNaTor1/SafeHouse/blob/41f2b459de3a3154715b363acc5fa35119e57ddb/Sly2-Release/game.cpp#L1694-L1704). Existing `PloPoCurrent`, `PosLoWorld`, world record and transition fields still exist. Read-only; no active actor replacement. |
| Render | After the [native-resolution HUD](https://github.com/FridiNaTor1/SafeHouse/blob/41f2b459de3a3154715b363acc5fa35119e57ddb/Sly2-Release/game.cpp#L2188-L2198). The new render path includes stereoscopic eyes, VR and upscaling; we use the desktop camera and HUD projection and explicitly skip VR/stereo. |
| Target | [`Sly2-Release` CMake target](https://github.com/FridiNaTor1/SafeHouse/blob/41f2b459de3a3154715b363acc5fa35119e57ddb/Sly2-Release/CMakeLists.txt#L1-L42) supports additional mobile targets upstream; this patch is intentionally Windows-only. |

Manual acceptance remains the same as the older version: move two players on the same level, check the on-screen waypoint follows a remote player, test another level, and disconnect. Test at least one widescreen resolution and one upscaling mode. Passing C++ compilation does not establish those runtime results.

The tag has [third-party notices](https://github.com/FridiNaTor1/SafeHouse/blob/41f2b459de3a3154715b363acc5fa35119e57ddb/THIRD_PARTY_NOTICES.md) but no demonstrated root license allowing republication of the port. No upstream source, proprietary mod binary, credentials, or game assets are shipped here. The original adapter is shared from [safehouse_presence_adapter.inc](../tools/safehouse_presence_adapter.inc); the new patcher is [apply_safehouse_bridge_v05469.mjs](../tools/apply_safehouse_bridge_v05469.mjs).

