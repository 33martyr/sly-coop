# Native clip evaluation (isolated R5 experiment)
    
Use this only in a separately compiled combined candidate, preserving R4. In addition to `S2COOP_AVATAR=1`, set `S2COOP_NATIVE_CLIP=1` to opt in.

## Engine-native, read-only animation

The v0.5.469 Sly2 source already has a pure evaluator, [CalculateAsegMatrices](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/Sly2-Release/asega.cpp): it resolves native clip position channels and calculates a chain transform at an independent time. [MatXfWithValue](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/Sly2-Release/xf.cpp) supplies the game-specific transform record math. The native [bone bindings](https://github.com/FridiNaTor1/SafeHouse/blob/v0.5.469/Sly2-Release/bone.cpp) define skin matrices as bone world transforms multiplied by their bind transforms.

`native_clip.hpp` selects only the locally controlled Sly's loaded idle, walk, run, rising and falling clips through the named engine model fields. It resolves positional track channels locally and evaluates them with the native track/transform math, memoizes parent chains for this frame, and places the resulting bone groups at the validated peer position and heading. No remote command specifies a local pointer, object ID or native clip number. No animation script, scalar parameter binding, native clip controller, physics state, save write, actor spawn, damage or mission event is triggered by rendering a remote pose.

Independent motion time begins on a remote action change; idle and gaits loop, jump/fall clamp at the resolved clip's end. At most 2048 channels and 4096 evaluated nodes with bounded chain depth are accepted. Invalid or incomplete palettes keep the earlier visual-only fallback instead of replacing individual bones of a driven group incorrectly. An optional diagnostic comparison against native `CalculateAsegMatrices` checks one root-anchored bone's evaluated matrix. Logs include the locally chosen clip, sample time, track/palette counts, number of new matrices, and a root-relative matrix signature so independent motion can be checked separately from translation.

## Limitations

This is **not** the retail actor controller or an exact animation-state multiplayer model. A clip can drive pose tracks while non-animated supporting records still retain valid local transforms. Walk/run choose a locally loaded gait component rather than reproducing the retail motion's dynamic blend, footstep events, procedural IK, interaction-specific states or exact remote rate. There is no remote clip/event packet, no animation asset transfer and no independently controlled hitbox. The visual fallback remains when the necessary local source rig is missing or a palette cannot safely be evaluated. Only a single matching-world Sly proxy is currently supported. The current native recompiled geometry and receiver's local clip data are neither extracted nor redistributed.

The separate `stage_native_clip.py` generator pins the R3/R4 merged visual header fingerprint and writes only the replacement visual header and the new evaluator into a fresh staging directory. Compile the merged candidate's game translation unit separately and use the R4 renderer, keeping every earlier executable intact.

## Verification to require before enabling by default

* Existing R4 actual hidden OpenGL pair passed native skinned record acceptance (30 submitted groups, 11 skinned, on both instances). R4 additionally confirmed valid host motor input in the complete Paris preset; this is not visual appearance inspection.
* A native-enabled R5 pair must show logged `skinned>0`, `matrices>0` for the relevant remote motions, independent clip phase and root-relative signature changes, plus actual renderer acceptance. A `native_error` of zero or small floating-point difference means the sampled diagnostic bone matches the native reference calculation, not every bone and pose.
* Native clip flag off must preserve the stable R4 path. Compare local game input, saves and state without introducing any guest actor/scripting.
* Actual visual inspection must distinguish both models and check geometry/scale/orientation; logs alone do not prove appearance. Test transition/disconnect and unsupported states with fallback and no crash.

## R6 verified native clip revision

The first R5 actual pair safely fell back on all tested actions. The next **R6** revision permits reading a current local Sly's loaded concrete ASEG data without requiring the animation-data object itself to be an active world object; it rejects generated blend-controller objects. It adds precise readiness and filter diagnostics. No native controller is activated. Select this exact source variant using `stage_native_clip.py --native-revision validated`; the original mode remains available for reproduction. A separate regenerated directory matched the tested R6 header fingerprints:

- `native_clip.hpp`: `C9696751D8CAF062863EF6BCCFF960AC9B00D4F99667E923913FF1E7E8414160`
- `visual_adapter.hpp`: `C607B352518AB6BDC6333914C0B837C7EB26BDFAC6EF82AB9F0327F0BCA904F4`

R6 fully linked on Windows x64; candidate SHA-256 `258BCD0E47CFB37514FC384256510B9E2F5FBE80B2A3DA5124D9F748B1BA657C`, 14,728,704 bytes. This is the isolated locally tested candidate, not an uploaded binary.

Actual 2026-12-27 hidden silent OpenGL pair in Paris complete state: 900 host + 780 guest frames, real room connection and actor movement. The host received the guest motor input and remote motion. Native idle 4580 (duration 1.517s, 51 tracks), walk 125 (1.000s, 64 tracks), and run 276 (1.333s, 44 tracks) were evaluated into 13 skin palettes / 163 bone matrices per sample, with distinct phase and root-relative signatures. One diagnostic root-anchored bone matched `CalculateAsegMatrices` with logged max absolute matrix difference 0.000000. Renderer accepted skinned geometry on both instances. Host run loop advanced through 1.300s then wrapped to 0.233s. Jump command reached the guest motor but did not yet yield a host rising or falling action, so this test does not prove a native multiplayer jump.

A second isolated pair rendered one private temporary 960x540 host diagnostic frame. Internal visual inspection confirmed two recognizable complete Sly bodies in the same scene, the guest marked ahead and the local one in the foreground, with plausible perspective scale, orientation, arms, tail and cane rather than only a HUD marker. The snapshot is not in this project and is not published. It verifies appearance in that frame, not collision/animation/quest parity.

The test-only `stage_clip_probe.py` creates a new diagnostic header pair over the exact R6 hashes. With `S2COOP_CLIP_PROBE=1`, it additionally evaluates locally selected rising/falling animations at 0.0, 0.2 and 0.4 seconds into temporary pose palettes and discards them. Its logs are explicitly `[Avatar clip probe]`, not real remote motion. Never enable this probe in a normal launcher. This tests jump/fall visual data independently of a working gameplay jump.

