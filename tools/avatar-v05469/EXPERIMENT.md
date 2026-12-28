# Optional native visual-avatar experiment

This is **not** the existing distributed presence executable. It is also **not gameplay co-op** or a second local controller. Keep the existing marker launchers intact.

The tagged source-level experiment creates a render-only Sly model from local scene geometry and uses the bridge's validated remote coordinates and heading. The model uses separate rigid transforms and bone palettes, not a shallow duplicate of the local player's live native actor. No new LO/PO is registered, no native script runs in response to a packet, and this work writes neither the installed game nor its existing profiles. No game assets are shipped.

## Scope of the first experiment

* Optical model of a **single remote Sly**, only when the local player model is also Sly and the current world matches the peer's current world.
* Old adapters with no hero/motion tag and other heroes continue to have a HUD marker only.
* Approximated locomotion pose: bounded samples of the locally observed native Sly mesh, with a matching-motion cache and idle/still-pose fallback. It is possible to see a moving but idle-posed peer if the receiver has not yet observed the requested motion. It is **not** an independent native clip evaluator or exact animation-state replication.
* Separate visual bone palette and transforms; the existing renderer's extra-draw path receives those palettes, so the geometry does not remain at the template's origin. Lighting is borrowed from the already-loaded local mesh rather than separately rebaked. No added collisions, physics, shadows or combat. HUD markers remain visible for identification.
* All rendering work is opt-in via `S2COOP_AVATAR=1`; visual entries exist only during the synchronous main-world draw call. Local model and world lifecycle guard the pose cache. No model or animation parameters are accepted from a remote peer other than the allowlisted hero/approximate motion, root position and heading.

## Building the candidate separately

`stage_experiment.py` verifies the exact known SHA-256 fingerprints of the already-built tagged presence-modified `game.cpp`, original renderer and presence adapter. It emits two separately staged translation units with local headers into a **new directory**, without writing to the original build or touching its executable. Provide the full source directory as `--source` and your new candidate-only source folder as `--stage`.

Use the existing pinned native build's exact LLVM compiler flags, adding quoted-header include paths for the staged source directory and the original source's Sly2-Release directory. Compile the two staged files as private game.cpp.obj and render.cpp.obj. Link using `../build-v05469/link-candidate.mjs`, substituting only the two object paths in the baseline build link response. The link helper refuses to overwrite an existing output. Keep the result outside `dist/safehouse-v05469`.

## Validation as of 2026-12-27

- Offline C++20 fixtures against the tagged headers passed: exhaustive wire action validation (65,536 values), independent transformed skin matrices, rig/world, geometry lifetime and malformed-value guards.
- Windows x64 separate translation units successfully compiled using the locked native build. Full incremental link succeeded. Candidate product version 0.5.469. SHA-256 `A676A50611AFA8C15DF1B9394D0C2E7869F2819ED0746505E0325EB27636F3D0` (14,585,856 bytes). The existing marker binary is unchanged.
- `hidden_smoke.py` is prepared to test two separate local Paris instances with user-owned installed data, loopback, hidden windows, separate fresh profiles, SDL dummy audio, scripted guest movement, bounded test frame counts and no captures. It verifies successful connection, native renderer initialization, stage outputs containing bone palettes, render record acceptance for skinned groups, and normal exits. It refuses to open games while one is already active. The first attempted test stopped **before launching anything** because Sly 2 was already running.
- Actual in-game visual appearance, independent motion, native animation accuracy, clean transition/rejoin, and shared gameplay remain unverified. A linked executable or accepted renderer record alone is not evidence that the remote character looks correct.

Run the hidden test only once the owner has finished playing:

```powershell
python hidden_smoke.py --exe "<candidate>/Sly2-Release.exe" --bin "<installed SafeHouse>/bin" --data "<installed user-owned Sly 2 directory>" --root "<candidate>/fresh-smoke"
```

The test directory must not already exist. It will keep the generated logs and temporary profiles in the candidate-specific workspace only.
