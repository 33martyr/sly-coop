# Sly 2 avatar integration preflight (SafeHouse 0.5.469)

This optional module is not installed or linked by the waypoint build. Nothing in this directory launches the game, spawns an actor, touches saves, reads a disc or ships game assets. A working two-player campaign is **not** claimed.

## What the pinned source actually adds

The [v0.5.469 guest implementation](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/Sly2-Release/modguests.cpp) can instantiate local Sly, Murray or Bentley as a level guest, held in place with a native idle animation. Its load callback creates an engine clone; its step callback reassigns the configured spot each frame. This is good evidence of a separate character body; it isn't a live remote controller. The [world loader](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/Sly2-Release/pcloader.cpp) also starts gameplay scripts for live clones; removing a clone from the world initially isn't a guarantee of no effects. Do not hijack a user's existing guest, the current protagonist or the global guest puppet.

The normal [render path](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/Sly2-Release/render.cpp) supplies per-group bone matrices from SCENEGLOBSET. The particle/ghost EXTRADRAW path does not populate that palette, so a relocated extra mesh isn't an independently posed Sly. [bone.h](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/Sly2-Release/bone.h) specifies that skin matrices already include world placement. Moving only the model matrix leaves weighted vertices behind.

## Implemented here

- `motion.hpp`: the optional sender can set the existing bridge's yaw and animation fields using `observe_local(PloPoCurrent(world))` after a simulation step. Reads the current player class, verified native heading/velocity and floor-contact presence. Emits only 15 defined combinations (three heroes x idle/walk/run/rise/fall). The wire field is never a native clip ID. An old peer sends zero, an unknown/unsupported actor returns no observation: use the existing marker. Motion is a visual approximation, not an attack/climb/action or exact clip/phase.
- `skin.hpp`: `SkinFrame::capture` accepts **one evaluated local template part** and converts the rigid group transforms, all skin matrices, bounding center and light sampling point to a local root frame. `place` builds an independent native scene entry at a peer's root. Only locally resolved mesh geometry is shared; no game object pointers/GPU cache/actor controllers are copied. The native mesh identity is weak until placement. Rejects invalid matrices, size mismatches, excessive palettes and stale world/hero/part keys. World serials are **local** lifetime guards, not network IDs.
- The inputs and output use the actual v0.5.469 headers, with all coordinates in engine units; Z is up and headings are radians. Sender and renderer must use the same reference point (current actor root, not sometimes feet and sometimes the pivot). Template visibility is from the independently evaluated pose **before main-camera culling**; otherwise an off-screen local hero can make a visible remote peer disappear. The module owns no permanent render slots and has no gameplay side effects.

## Remaining integration and acceptance test

1. On the game thread enrich the presence capture with `observe_local`. On receipt resolve the allowlisted hero/motion via local owned data only. Provide a per-peer clip evaluator/phase with read-only clips and independent mutable pose/palettes, with script/audio/event dispatch disabled throughout. **Do not just sample the local player's live phase**: a stationary local player must see the peer run while their own Sly remains idle.
2. Maintain a remote-only render list in the normal skinned pass with persistent per-peer/per-part resources. Allocate and release each entry's instance lighting/GPU resources using the renderer lifecycle. Keep them out of PO, ALO registration, collision, saves, missions, camera, cutscene targets and the current player's draw selection. Do not continuously append transient entries to the main scene or reuse local GPU caches. Keep colour labels for players; if a model/clip or new world isn't ready, show only the marker.
3. Drop the render entry, cached local frames and phase on a remote peer disconnect, model switch or local world-serial change. Build an identity/generation boundary for a reused network slot; world index alone isn't a lifetime token. Coordinate pause/transition and handle stale input. Implement per-frame work with reused storage after profiling (this staging helper allocates output for inspection).
4. With two separate processes using legitimately installed data, visually test two Slys in one level: idle on one, run/jump on the other, change camera/free-look, turn in place, change level, disconnect/rejoin. Check skinned body and rigid accessory align, no local character swap, camera side effects or duplicate events. Then test shared game state separately. The offline fixtures cannot validate these.
5. The public level `guests` facility is a useful independent smoke test of native assets, but enabling arbitrary network-selected objects or scripts is not the integration.

## Standalone check

Use a C++20 compiler and a checkout of SafeHouse tag `v0.5.469` (`41f2b459de3a3154715b363acc5fa35119e57ddb`). With PowerShell from this directory, substituting the checkout path:

```powershell
$sh = 'C:\path\to\SafeHouse'
g++ -std=c++20 -iquote "$sh\Sly2-Release" "-I$sh\Libraries\include" -iquote "$sh\platform" -iquote "$sh\platform\render" test.cpp -o "$env:TEMP\sly-avatar-test.exe"
if ($LASTEXITCODE -eq 0) { & "$env:TEMP\sly-avatar-test.exe" }
```

Everything in the test uses synthetic blank meshes and transforms. It checks every 16-bit wire value, rotations, independent per-peer poses, matching rig keys and epoch, visibility, geometry ownership, malformed data, and unloaded geometry. It is not a GPU draw, live gameplay or in-game co-op test.
