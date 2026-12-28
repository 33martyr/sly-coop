# Sly 2 Co-op Mod — R11 Unified (SafeHouse v0.5.469)

Single-Bus C++20 co-op candidate uniting the four verified foundations against pinned SafeHouse v0.5.469 (`41f2b459de3a3154715b363acc5fa35119e57ddb`):

1. **SessionBus (`session-bus-v05469` + `session-runtime-v05469`)**: single loopback TCP socket (`127.0.0.1`), up to 8 seats (slot 0 host + 7 guests), monotonic identities/epochs, dynamic `open_room` / `close_room` lifecycle, and `Channel::lobby` option sync (`SLO1`).
2. **F4 Native Room UI (`native-room-ui-v05469` + `lobby-menu-v05469`)**: in-game HUD overlay toggled with `F4` (keyboard or controller navigation), host/join/leave/cancel intents, room code/address/port editor, honest capability-gated options, and a local input release fence so held keys don't leak back into gameplay.
3. **Esc Soft-Pause (`esc-native-v05469`)**: keeps the world clock and network pump running while the local root Pause menu is open in an admitted co-op session, neutralizes only the local player's `PADCTL` until released, and falls back to stock hard pause on submenus, wipes, cutscenes, save/card prompts, or lost sessions.
4. **Native Neutral Puppet (`native-puppet-v05469` + `avatar-v05469` + `BSP1`)**: engine-owned neutral ALO (`CID 0x30`) visual rigs per remote peer with isolated `XF` / skin-bind tables, `iglobTemplate` resolution matching SafeHouse `scenesw.cpp`, and direct real-time `BSP1` skeleton transform replication (~30 Hz, 143/143 matched joints) over `Channel::pose` (`S2COOP_NATIVE_PUPPET=1`). Eliminates the mixed-frame contortion from guessing local `ASEG` clips. Solid peer-to-peer collision remains disabled until bidirectional native contact is proven.

## Launchers

- **Dynamic UI mode**: run `Launch R11 Co-op.cmd` twice (two isolated profiles), then press **F4** in each window to Host or Join on `127.0.0.1` (default port `42950`, room `PARIS-R11`).
- **Preconfigured loopback pair**: run `Launch R11 Host.cmd` first, then `Launch R11 Guest.cmd`.
- Add `--dry-run` to validate executable hash, SafeHouse v0.5.469 DLLs, and converted game data without starting the game.

## Build Record (R13b — Per-Slot Texture Cache Fix + Per-Part Surface Recoloring)

- Executable: `dist/safehouse-v05469-r13b/Sly2-Release.exe`
- Size: `14,990,848` bytes
- SHA-256: `fe5416c57795ff20699c1d3dbddb5dc75534dfd049d463e41e0643fc7799e2b2`
- Stage script: `tools/r11-unified-v05469/stage.mjs` (53 staged files)
- Build script: `tools/r11-unified-v05469/build.mjs`
- Compiler: LLVM/MinGW Clang `22.1.8` (`x86_64-w64-mingw32-clang++.exe`), Ninja baseline edge flags, 10 compiled units (8 replaced, 2 extra), 251 link inputs.
- **Fix in R13b**: replaced R13's `s_openTintTex` map (hard-capped at 256 entries, causing customization to snap back to Default after ~32 clicks) with per-`(slot, origTex)` `s_openSlotTex` (at most `9 * 8 = 72` live entries, retiring replaced textures into `s_atexRetired` and draining `s_atexFreed` before new allocations; skips `s_mptexsize` so `g_fGlobArrays` binds tinted textures directly).
- Previous builds retained: `dist/safehouse-v05469-r13/Sly2-Release.exe`, `r12`, `r11f`.

## Added in R13 (True Per-Part Surface/Texture Recoloring)

- **Replaced R12 single-color cel-outline tint** with real luminance-preserving **surface/texture recoloring** across **both** `SHDK2_Lit` passes (greyscale ambient pass + color additive pass, preserving shading, tail stripes, black ink outlines, tongue, and eyes).
- **Measured Paris Sly texture classification (`render.cpp`)**:
  - `kind=1` **Cane** (`128x64_5e1e8f85b55b48e4.png` / `128x64_500f0a39c192bac4.png`) → `Part::jacket`
  - `kind=2` **Tail** (`128x128_e35f9fc987aa48bc.png` / `128x128_bf80e1e56119fa75.png`) → `Part::pants`
  - `kind=3` **Head / Face / Ears / Fur** (`128x128_ff01edba32066d23.png` / `128x128_b757220bd7150aee.png`) → `Part::skin` (ears follow `Part::headwear` when set; skips tongue and black mask lines)
  - `kind=4` **Body / Outfit Atlas** (`256x128_c61d9640d9b9b3b2.png` / `256x128_b3cc4260cbd751ff.png`) → UV-masked into `Hat` (`headwear`), `Gloves` (`gloves`), `Boots` (`boots`), `Belt/Pouch/Buckle/Red Straps` (`belt`), `Leg Fur` (`skin`), and `Shirt` (`shirt`), using bottom-up row order (`y_png = dy - 1 - yb`).
  - **Eyes** (`32x32_1813aede8df88b84.png` / `32x32_e211f31043f4ca58.png`) left untouched.
- **Per-peer OID isolation (2–8 players)**: `NativePuppet::collect_part_oids()` maps each remote peer's own built part OIDs to that peer's slot in `render.cpp` (`OpenAvatarSetSlotTints` / `OpenAvatarBindOidSlot`), fixing R12's shared `puppet_.entries()` loop. Local Sly customization also works offline (slot 8 fallback).
- **Bounded texture cache**: `s_openTintTex` (max 256 entries, cleared & retired into `s_atexFreed` on `ResetTextureCache()`); never mutates shared `GLOBSET`/`SHD`/`BMP`/`CLUT` records.
- **Expanded `F4 -> Customize Sly` menu (`panel.hpp`)**: 9 regions (`Skin / Fur`, `Tail`, `Hat / Ears`, `Shirt`, `Gloves`, `Boots`, `Belt / Pouch`, `Cane`, `Name Tag`) × 10 presets (`Default`, `Black`, `Purple`, `Neon Green`, `Cyan`, `Crimson`, `Blue`, `Gold`, `Orange`, `White`) + `Color Strength` (`0/50/75/100%`) + `Reset All Colors`.
- **Known limits vs. original *Bandwidth of Thieves***:
  - Original in-world safehouse mirror trigger (`Press circle to customize`), custom `.cmesh` outfits/emblems/masks, shop/wardrobe economy, particle effects, eye color channel, and EOS relays are not yet included.
  - Solid peer-to-peer collision remains disabled (`self_sweep_excluded=false`).

## Added in R12 (Cops & Robbers + Character Customization)

- **Cops & Robbers (`CNR1`, `Channel::mode`)**: host-authoritative rounds integrated into `session.hpp` and `runtime.hpp`, using `tools/cops-robbers-v05469/{rules,bus_adapter}.hpp`. Includes proximity capture/rescue logic, guest snapshot replication (`cnr_.revision=0` reset on reconnect/stop), F4 **Cops & Robbers** page (Team: Cops / Robbers / Spectate, host-only Start / Next Round & Stop / Reset Match), top HUD bar (`COUNTDOWN` / `COPS & ROBBERS` / `ROUND OVER` / `MATCH OVER`, timer, score, role/jailed status), and team-colored overhead markers (blue=Cop, orange=Robber, gray=Jailed).
- **Character Customization (`SCA1`, tagged `APR1` on `Channel::appearance`)**: F4 **Customize Sly** page with 8 color presets (`Default`, `Cyan`, `Crimson`, `Emerald`, `Gold`, `Violet`, `Orange`, `White`), tint strength presets, and independent Name Tag color. Uses safe per-`oid` cel-outline tinting in `render.cpp` (`OpenAvatarSetOidTint` / `OpenAvatarClearTints`) without mutating shared `GLOBSET` meshes.
- **Known limits vs. original *Bandwidth of Thieves***:
  - Custom `.cmesh` outfits/emblems/masks and proprietary *Bandwidth of Thieves* shop/assets/EOS relays are not included.
  - Per-peer tint application currently iterates `puppet_.entries()` (exact for 2 players; in 3–8 player rooms with mixed colors it should be scoped to each peer's owned entry OIDs in a follow-up).
  - Solid peer-to-peer collision remains disabled (`self_sweep_excluded=false`).

## Fixes in R11f (`dot` review hardening + RFC1918 private LAN opt-in)

- **BSP1 hardening (`skeleton_pose.hpp`)**: rejects duplicate `(owner_oid, xf_index)` keys in both `encode()` and `decode()`, and enforces plausible rig bounds (`|lin| <= 16.0f`, `|pos| <= 5000.0f`). Verified with 220-joint max frame and 221-joint reject.
- **Per-peer remote joint cache (`puppet_stage.hpp`)**: on a missing `BSP1` joint (such as `oid=316` stowed during pipe climb), reuses that peer's own last valid remote transform (1.5 s TTL, cleared on suspend/depart/world teardown) instead of falling back to the local player's live matrix. Logs `cached=%zu` alongside `matched=%zu total=%zu miss=(%d,%u)`.
- **Stowed-part geometry check (`native_puppet.hpp`)**: verifies `part.source->pglobset != nullptr && part.source->pglobset->aglob.size() == part.geometry->aglob.size()` even when `row == source.end()`.
- **Separate pose quotas (`session.hpp`)**: `AuthorityHost::poll()` splits `rootQuota` (`NSR1`), `skelQuota` (`BSP1`), and `inputQuota` (`Channel::input`) at `<= 12` each so `BSP1` bursts cannot starve root updates or controls.
- **Explicit private LAN opt-in**: `tcp_bus.hpp`, `session.hpp`, `runtime.hpp`, `stage.mjs`, and `launch-r11.mjs` keep `127.0.0.1` loopback as default and allow canonical RFC1918 unicast IPv4 only when opted in (`--address <ip> --private-lan` or F4 Room UI toggle). Public IPs and wildcards remain rejected.

## Fixes in R11e (exact `oid=316` / `ensure_failed` climb fix)

- **Measured in R11d live logs**: host logged `suspend ... reason=ensure_failed`, and guest logged `remoteSkelJoints=143 matched=141 total=143 miss=(316,0)` on every climb/airborne frame. While Sly climbs a pipe, child part `oid=316` (2 `XF` records) is stowed/reparented via `RemoveLo` (`fRemoved=true` or `!detail::under`), while staying alive in `SW::aploAll` (`FBasicLive` remains true).
- **Fix**: removed `!detail::under(...)` and `part.source->fRemoved` from `NativePuppet::source_still_valid()` (still keeping strict `source_root_` liveness, `FBasicLive`, matching `axf` size/pointers, and matching `pglobset` when present).

## Fixes in R11d (from live climb logs)

- **Climb disappearance (`source_still_valid` / `stage` / `capture_local_skeleton`)**: live logs showed the host suspending the guest puppet for ~6.7 s while climbing (`tick=805→1015`, `z=897.9→1076.7`, `reason=no valid pose/rig`) even though the guest stayed still sending valid samples. Fixed by removing the strict `source.size() == parts_.size()` check (checking live ALO/XF identity of built parts instead), caching `last_visible` masks with direct geometry+bone fallback when local camera/climb hides or filters a part, and relaxing `capture_local_skeleton`'s `fTransform`/`fForeground` filter so outgoing `BSP1` keeps sending all 143 joints.
- **Per-channel host poll quota**: split `inputQuota` and `poseQuota` (`<= 12` each) in `AuthorityHost::poll()` so `BSP1` bursts cannot starve `Channel::input` (controls/jump/menu).
- **Exact diagnostics**: `withdraw()` now logs the specific failure reason string, and `[Native puppet] stage` logs `miss=(oid,idx)` when any skeleton joint fails to match (to diagnose the 15 `matched=141/143` airborne frames observed in the guest log).
- **Note**: `smoke-headless.mjs` and hidden OpenGL tests for R11d were skipped in this turn because two live user `Sly2-Release.exe` windows (PIDs `79056`/`78828`) were still running; close them before running automated QA or launching R11d.

## Verified vs. Not Yet Verified

**Verified in R12:**
- Unit tests (GCC C++20 `-Wall -Wextra -Werror` / `-Wpedantic`): `cops-robbers` rules (262 checks), `SCN1` wire codec (293 checks), `cnr_bus_integration` (PASS), `customization` appearance (218 checks), `native-room-ui` (111 checks), `session-runtime` 30 s / 8-socket loopback with `SCA1` + `CNR1` integrated (96,420 checks, 50,904 exact root samples, 6,363 input enqueues).
- Launcher dry-runs (`tools/r11-unified-v05469/launch-r11.mjs --dry-run`): `host`, `guest`, and `host --address 192.168.1.10 --private-lan` all exited 0 and verified R12 SHA-256 + SafeHouse v0.5.469 DLLs.
- Earlier R11b baseline (before R12 `CNR1`/`SCA1` additions) passed `smoke-headless.mjs` (9/9, 347 exact / 0 mismatch) and hidden OpenGL 480-frame puppet check (143/143 matched joints, clean teardown). R12 headless/OpenGL smoke tests were **skipped** because two live user `Sly2-Release.exe` windows (PIDs `65248`/`77220`) were still open.

**Not yet verified in-game (R12 manual / OpenGL visual test required):**
- Interactive F4 **Customize Sly** and **Cops & Robbers** pages, cel-outline tint rendering on both local and remote Sly, CnR HUD bar, and proximity capture/rescue live in Paris.
- Interactive F4 Room UI typing, Host/Join/Leave lifecycle, and controller navigation in live OpenGL windows.
- Esc soft-pause while mid-jump and during submenu fallback with two live players.
- R11f/R12 automated headless & hidden OpenGL smoke tests (run once the open `Sly2-Release.exe` windows are closed).
- Shared-world pickups/guards/pockets, mission sync, revive/spectate/wipe lifecycle, hero swapping, object editor, PvP damage, custom `.cmesh` outfits, and WAN/relay networking (still separate modules or not implemented).
