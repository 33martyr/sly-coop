# Optional game integration: live teammate markers

This is **a source patch for SafeHouse's native Sly 2 port**, not an installable replacement for Bandwidth of Thieves. With two patched instances in the same room and world, each instance samples its own active player. An off-screen teammate is not drawn; an on-screen teammate gets a coloured, numbered HUD badge anchored above their position. There is no separate relay to run. The standalone CLI is a **different protocol** and is not a game client.

**Validated here:** the adapter applied to the exact upstream files; the patched real `game.cpp`, the networking source and the bridge compiled to Windows x64 object files with GCC 16.2.0 and upstream's real headers. The project's `game_bridge` CTest exercised two callbacks over loopback, world filtering, coordinate conversion and disconnect. Applying/removing twice was idempotent; a changed source was rejected without changes; removing restored an empty Git diff. **Not validated here:** a full linked upstream executable, a game-data render, two live game instances, or Internet play. No screenshots of real multiplayer or gameplay parity are claimed.

## Apply (in a separate, local source checkout)

1. Obtain the upstream [v0.1.94 tag](https://github.com/FridiNaTor1/SafeHouse/tree/v0.1.94) and keep it outside this repository. Do not copy the existing mod's DLLs or replacement EXE into it. If you already have the upstream Git repository, an isolated worktree is a convenient target:
   ```powershell
   git -C C:\dev\SafeHouse worktree add --detach C:\dev\SafeHouse-presence v0.1.94
   ```
2. In this **co-op project** directory, with Node.js 18+:
   ```powershell
   node .\tools\apply_safehouse_bridge.mjs --check C:\dev\SafeHouse-presence
   node .\tools\apply_safehouse_bridge.mjs --apply C:\dev\SafeHouse-presence
   ```
   The script checks the exact original `game.cpp` and Sly 2 CMake file (allowing CRLF line endings). It modifies only those files and adds `Sly2-Release/open-sly-presence/` with our original sources. It makes no network requests and does not run build tools. It refuses to modify another revision or an already-customized target.
3. Build the **upstream** `Sly2-Release` target with the prerequisites and generator for your platform. Building our standalone CMake project does **not** rebuild the game. With a configured SafeHouse top-level build directory, the target invocation is:
   ```powershell
   cmake --build C:\dev\SafeHouse-presence\build --config Release --target Sly2-Release
   ```
   Use upstream's platform setup to configure that directory first. Preserve its Windows compatibility header and normal renderer/SDL/GLFW dependencies. Use your own legitimate game data with the resulting executable; don't overwrite your working installation. Keep separate profile/save directories for local tests. An existing unmodified release binary cannot activate this patch through environment variables alone.

## Try it with a friend

Both players need the rebuilt executable and their own game data. Use a trusted LAN or private network, **not an Internet-exposed port**. This prototype's TCP transport has no encryption or account authentication. A room code selects a room; it is not a security boundary. Do not use a credential for the code.

**Host** (PowerShell; replace the example address with the host's real LAN IPv4). Run from the folder containing the rebuilt game or use its full path:

```powershell
$env:S2COOP_ROLE = 'host'
$env:S2COOP_ADDRESS = '192.168.1.23'
$env:S2COOP_PORT = '42642'
$env:S2COOP_ROOM = 'PARIS-42'
.\Sly2-Release.exe --disc 'D:\MyGames\Sly2.iso' --user-dir 'D:\SlyTest\host' --world 2
```

**Guest** (on the other PC; use the **host's** LAN address, the same port, room and world, and your own local file paths):

```powershell
$env:S2COOP_ROLE = 'guest'
$env:S2COOP_ADDRESS = '192.168.1.23'
$env:S2COOP_PORT = '42642'
$env:S2COOP_ROOM = 'PARIS-42'
.\Sly2-Release.exe --disc 'D:\MyGames\Sly2.iso' --user-dir 'D:\SlyTest\guest' --world 2
```

For two instances on one computer, use separate PowerShell windows, set the address to `127.0.0.1` on both, and keep the two `--user-dir` paths separate. If the port already has a listener, choose another port on both clients. Room codes use the transport's 4–32 ASCII letters/digits/hyphens. The host can admit seven guests. With `S2COOP_ROLE` unset or set to `off`, the patch does not open a socket. The adapter does not open router/firewall rules, move anyone to another level, or select a save.

**Manual acceptance:** load the same level; leave the spawn point; face the other player's location. Watch an actual peer move across the camera; walk behind the camera (badge disappears); move one player to another level (badge disappears); disconnect (badge clears). With no player present, no badge should appear at the origin. A badge can appear over a wall: it is a HUD waypoint, not an occluded 3D character.

To return the checkout to its original state, stop the test processes and use the same co-op project revision:

```powershell
node .\tools\apply_safehouse_bridge.mjs --remove C:\dev\SafeHouse-presence
```

Removal verifies the added files and the upstream source before deleting the installer's own known files. If you have edited those files, keep your edits and use a separate clean checkout instead.

## What connects to what

| Part | Native source location / behavior |
| --- | --- |
| Tick | The main game simulation calls [`UpdateSw` in `RunGame`](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/game.cpp#L1590-L1598). The adapter samples **after** it, not from a guessed process offset. |
| Local actor | [`PloPoCurrent`](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/po.cpp#L397) selects the current playable object. [`PosLoWorld`](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/activate.cpp#L250-L263) resolves its world position, including the actor's object transform. A missing, removed or unloaded actor emits no pose. |
| Level | [`g_transition.iwrecCur` and `fPending`](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/transition.h#L30-L40) gate local and remote samples. Two copies of the same level number are **not** proof of synchronized mission progress. |
| Display | The adapter projects marker positions with the native [camera/display projection](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/render.cpp#L3554-L3565), accounts for the HUD canvas scale, and draws via [native screen primitives](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/hud.h#L79-L93) after the [HUD pass](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/game.cpp#L1985-L1992). No fonts, models or textures are supplied. |
| Build | [Upstream C++20 target](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/Sly2-Release/CMakeLists.txt#L1-L22). Public source availability is not a blanket license; that tag has [third-party notices](https://github.com/FridiNaTor1/SafeHouse/blob/91f7dad30b786bb675f0923fe75e42ee9919f0be/THIRD_PARTY_NOTICES.md) but no root LICENSE granting redistribution of the port. The patch contains only original bridge code plus calls to the external interfaces; do not redistribute upstream code, copyrighted game data, original binaries or credentials. |

### API and boundaries

- `include/game_bridge.hpp` exposes host/guest `PresenceRoom`, `LocalSample`, `Marker`, and capture/draw callbacks. Call `update` (or `capture`) on the game thread. `markers` (or `render`) only returns other connected players in the current level. No pointers cross the network.
- The independent marker protocol carries level + fixed-width pose at up to about 15 Hz. The host assigns source identity from the accepted connection. It cannot trust client-reported poses for damage, pickups, world progression or collision; these cosmetic packets **never** mutate the authoritative gameplay simulation. Unknown types, malformed sizes and duplicate slots are ignored. Stale samples age out after two seconds without receipt.
- Native X/Y/Z maps to wire X/Z/−Y (wire Y is height). Conversion defaults to 100 native units per metre on both ends; that's a bridge convention, not a measured physical scale from the game. The sample adapter uses the real position and leaves yaw/animation unspecified (zero). The marker is not an animated actor.
- The portable core's command/health/revival/mission/ownership features have **no native game bindings here**. To make full co-op, a separately tested native adapter must implement additional local actors and their lifecycle, host-side movement/collision, per-player animation/input, enemies, mission scripts, world transitions and save isolation. Do not replace these with arbitrary client-supplied state.

Files to review: [adapter source](../tools/safehouse_presence_adapter.inc), [local patcher](../tools/apply_safehouse_bridge.mjs), [portable bridge](../src/game_bridge.cpp), and [real socket/mock game tests](../tests/game_bridge_test.cpp).
