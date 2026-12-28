# Validation: what a passing test actually proves

Run these checks against **this repository's own program**, not the original mod, its public lobbies or Epic services. No ISO, installer, credentials or game save is needed. Distinguish the level of evidence:

| Level | Evidence | Claim it supports |
|---|---|---|
| A: state | Synthetic inputs, host snapshots and assertions | The independent C++ rules behave as tested. |
| B: local transport | Real local sockets; preferably two independently launched processes | The standalone peers exchange state on this machine. |
| C: game integration | Two compatible game installations visibly sharing the same session and outcome | Only the specific in-game scenes and actions recorded. |
| D: Internet/load | Separate devices/networks and a supported online transport | Only the tested player count, topology and session duration. |

A/B **do not** establish C/D. Upstream said eight simultaneous instances exchanged game data and explicitly did not claim a long run on eight PCs. Its [v2.20 release note](https://github.com/Jedebiah/Sly-2-Bandwidth-of-Thieves-Multiplayer-Mod/releases/tag/v2.20) also distinguishes an isolated cosmetics check from an online game test. Neither is evidence about this implementation.

## Repeat the standalone checks

From the repository root with a C++20 compiler and CMake 3.20+:

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release -N
ctest --test-dir build -C Release --output-on-failure
```

Look for `state`, `transport_loopback`, `game_bridge` and (with Python 3 available) `cli_room_smoke`; “No tests were found” is **not** a pass. The CLI smoke scenario exercises a host plus two guest processes, rejects an incorrect code, and checks guest motion and departure. The bridge test uses a mock game, not Sly 2. See [build and test notes](build.md) for toolchain details and the actual observed results. To check a process boundary, launch the built executable twice (path varies by generator): first `sly2-open-coop host RACCOON 7777 30`, then, in a second terminal, `sly2-open-coop join RACCOON 127.0.0.1 7777 10`. Start the guest before the host's deadline. Expect an admitted guest and advancing snapshots on both sides; do not score this as a game session. Use loopback: a room code alone does not make the prototype safe to expose publicly.

## Acceptance checklist, not a results log

| Case | Action | Observable pass condition |
|---|---|---|
| Room and capacity | On loopback, use the same code, then a different code. Fill seven guest seats and attempt an eighth guest. Disconnect one admitted guest, then join again. | Correct code works; incorrect code and ninth total player do not displace anyone. A released seat is reusable. The host still counts as a player. |
| Identity and world changes | In a fixture, release and reuse a player slot, change the world, then submit an action captured before either change. Deliver an older snapshot after a newer one. | No old action credits the newly joined player or modifies the new world. A replica does not roll back. |
| Motion and live objects | In a synthetic world, publish two distinct poses/animation IDs and change a guard's health; join a new peer after the update. | Matching positions, IDs and health in the host and guest snapshot. No claim about the visual result or AI until a game adapter displays it. |
| Pickup race | Put two players within reach of the same pickup. Both claim it; replay the winning request; then join late. Attempt a different pickup from out of range. | Only one winner and one increment. Everyone sees the first pickup as collected, including the late peer. The distant pickup remains available. |
| Mission and revival | Start a synthetic job. Down one player while a teammate is alive. Help for 89 ticks at 30 Hz; finish the 90th. Repeat with an interrupted hold, an out-of-range helper and an unassisted 450-tick timeout. | No early revive; a continuous three-second hold restores half health. Interruption resets progress. After 15 seconds without help, the downed player is out rather than revived. |
| Whole team and free roam | Down the remaining active member of a job; separately down a player in free roam. | Job wipe produces a terminal failure/reset signal, not a stuck active job. Free roam is not given the job-only revive window. Restarting a real checkpoint and spectate-camera behavior remain integration tests. |

## Gates before calling this playable

1. **Game adapter:** use documented, permitted integration points in a specifically identified build. In two separate user-owned, disposable test profiles, show both players moving and the same pickup disappearing once. Confirm no writes to the original profiles. Show a transition, revive and wipe before claiming those features.
2. **Two PCs:** record build identifier, OS, topology, player count and duration. Join mid-session, disconnect once, join again, and compare the final score and mission state across peers. Record which behavior was not tested.
3. **Internet:** wait for a supported transport and deployment plan. Test remote friends on separate networks and record reachability, latency and reconnect behavior. Do not submit a loopback screenshot or a manually forwarded unprotected prototype port as proof of public matchmaking.
