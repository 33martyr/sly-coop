# Combined native prototype (SafeHouse 0.5.469)

This is a local development branch, not a fully playable Bandwidth of Thieves replacement. It combines the independently scoped presence, visual avatar, clue-world state, Satellite Sabotage mission and motor experiments. The earlier waypoint executable and separate candidate builds remain unchanged. Do not copy upstream game files or executables into the project or publish the experimental runtime.

## Ownership and ordering

* The same source-pinned Sly 2 runtime build and native `net_transport.cpp` are linked once. `coop_state.cpp`, our original authoritative C++ state core, is linked once as an additional object for the motor.
* `RunGame`: the shared config gate refuses ambiguous ports, role or endpoint before any sidecar starts. Presence, mission and motor have separate owned room sessions. A scoped world lease explicitly destroys the native clue owner on every exit. The world module ticks at the beginning of `UpdateSw`; after native update and mod entries, presence samples local actor, motor runs its fixed steps, mission applies only its narrow native objective logic. Avatar/HUD submission runs during capture/render. Engine APIs stay on the game thread.
* IDs belong to their own sockets and are not interchangeable. When `S2COOP_MOTOR_PORT` is configured, both avatar and marker lists use only the motor roster, even if it is empty, disconnected or has failed to spawn. If motor is not configured, ordinary presence supplies both. No raw guest-position callback calls native collection. The optional motor-contact callback is invoked only by trusted grounded host-simulated bodies and the clue adapter independently checks local generation, native state and collision proximity. No world/mission task is interpreted from arbitrary object IDs.
* The world and mission adapters require read-only map-state profiles and matching scoped world/native progress. The mission experiment is confined to the EU 2.01 Paris Satellite Sabotage chain; it does not synchronize the campaign. Motor R2's rest-only local correction is additionally opt-in and gated to grounded free-roam Paris. The remote avatar is a render-only proxy, not a native second playable PO. Local gameplay remains distinct.

## Configuration

Use numeric loopback for the first tests (no firewall changes, discovery service or Internet exposure). The same room code and role apply to each socket, but slots are independent:

| Channel | Environment | Example port |
| --- | --- | --- |
| Presence | `S2COOP_PORT` | 42642 |
| World clues | `S2COOP_WORLD_SYNC=1`, `S2COOP_WORLD_PORT` | 42643 |
| Mission | `S2COOP_MISSION=1`, mandatory `S2COOP_MPORT` | 42644 |
| Motor | mandatory opt-in `S2COOP_MOTOR_PORT`, `S2COOP_AVATAR=1` to exercise visual proxy | 42645 |

Specify `S2COOP_ROLE=host` or `guest`, `S2COOP_ROOM` (4–32 ASCII letters/digits/hyphens), `S2COOP_ADDRESS=127.0.0.1`. R2 allows concrete RFC1918 addresses only with required explicit `S2COOP_MISSION_LAN=1` and `S2COOP_MOTOR_LAN=1` (respectively), not wildcard, DNS, public IP, an Internet service or forwarded port. World defaults base+1; the combined guard rejects all colliding configured ports. Set `S2COOP_MOTOR_CONTACTS=1` only in specifically coordinated read-only native tests of host-simulated contact. Set `S2COOP_MOTOR_RECONCILE=1` only in specifically coordinated reconciliation verification; that behavior is OFF in the smoke runs.

## Rebuild

1. Build the baseline using [the pinned recipe](../../docs/full-build-v05469.md). Create the independent visual source stage with its pinned actor staging script (see [visual experiment](../avatar-v05469/EXPERIMENT.md)). Ensure source hashes match.
2. `node tools/merged-v05469/stage.mjs <baseline-source-root> <avatar-source-folder> <new-private-stage-root>` creates a new local stage in `Sly2-Release/` and a SHA-256 manifest. The actor source is accepted only at the tested pinned stage hashes; clue patching verifies pristine official pickup/update. No test-only contact injection or production binaries are copied.
3. Compile the staged `game.cpp`, `render.cpp`, `pickup.cpp`, `update.cpp` using the respective original Ninja compile commands (`-iquote` candidate source and baseline Sly2 source, distinct candidate object paths). Compile the original `src/coop_state.cpp` once with identical Clang x64 toolchain/headers. Use `tools/build-v05469/link-candidate.mjs` with four `--replace` arguments and `--extra <coop_state.cpp.obj>`, in a separate candidate directory. Do not replace the baseline executable.
4. Confirm executable SHA, import resolution and ProductVersion. Keep build artifacts in ignored `dist/` or private local scratch; keep source stages separate.

## Actual validation and limitations

| Build/validation | Result |
| --- | --- |
| R1 combined link | 14,695,424 B, SHA256 `DB5F85BB64498F1FA21B2813A3FE7E856D5F01914F59FE45ADFCBE5F5DC6CF0A`; 4 recompiled native units + own state core |
| R2 combined link | 14,703,104 B, SHA256 `CE170FB48A7DFFEC379E8E8C297377E2B8C18FDD6D4EC8B45F8949B6D4D0527B`; R2 optional LAN / rest-only reconciliation, pre-tap-latch revision |
| Config gate unit test | 21 checks pass on current R2 source |
| R2 real headless loopback | Exact 1200/1050 frames, both exit 0. Presence Ready, clue native host snapshot of 30 bottles and guest joins, mission guest joins, host-simulated grounded motor body and matching ACK/pose pass. **Motor motion FAIL:** trusted body subsequently disappears during guest movement script; no verified locomotion. |
| R2 real hidden/muted OpenGL | Exact 720/600 frames, both exit 0. Same connection/body/pose passes. Both avatar staging paths create 3 parts/19 independent bone palettes. **Visual acceptance FAIL:** no native renderer skinned-submission evidence, plus motor movement still fails. |

These are deliberately not labeled as full co-op. Independent agents verified native clue collection/masks including join/reset, Satellite Sabotage progress and reverse guest contribution, and asset-free real network/motor tests, but these do not establish end-to-end campaign play, guest control or graphics.

## Guarded combined smoke

Close the working game first. Confirm no other tests are running. The test refuses to launch if `tasklist` reports any unrelated Sly2 process before either launch; it permits only its own host when starting guest. The combined smoke creates fresh internal loopback ports (four distinct), own profiles and logs, and terminates only its own two processes. OpenGL uses hidden game windows and SDL dummy audio. No game recordings or captures are created.

```powershell
node .\tools\merged-v05469\smoke-combined.mjs <candidate-exe> <installed-bin-dir> <user-owned-converted-data-dir> <new-log-dir-inside-candidate-workspace> headless
node .\tools\merged-v05469\smoke-combined.mjs <candidate-exe> <installed-bin-dir> <user-owned-converted-data-dir> <new-log-dir-inside-candidate-workspace> opengl
```

See exact `host.err`, `guest.err`, `host.out`, `guest.out`, and `result.json`. Failure reports each assertion independently; successful startup is not treated as movement or visual success. This harness exercises the production source hooks, no QA-only native fixture. The explicit test input is applied to guest only, not host. Mission scope uses the dedicated mission verification runner for native progress, not the combined Paris free roam smoke (which verifies its channel only). Reconciliation, private LAN network reachability, actual avatar appearance, multiplayer combat, healing/revives, object state/saves and full progression remain separate acceptance work.

## R3/R4 follow-up

R3 diagnostic link: 14,707,712 B, SHA256 `B67EEF110E2A3BDF85EFFDC940192A00E97290B71925E97DBB9A5477FDA32681`. Both real headless processes finished all frames and matched initial stationary body ACKs. Movement failed because the native opening sequence locked pad control (lock=2, mask=4: menus only), then relocated the host beyond the permitted streaming neighborhood; motor rejected unsafe old proxy. No lock/collision guard was bypassed.

R4: distinct original renderer patch removes an incorrect extra-draw filter while retaining geometry/palette validation and normal renderer distance/frustum handling. The patch is staged by `../avatar-v05469/stage_renderer_fix.py` (render source fingerprint checked). R4 uses R3 diagnostic motor game TU and corrected renderer TU, unchanged pickup/update + state objects. Linked 14,709,248 B, SHA256 `5532E4B60FF1190189A131763AE256E9DEBD85AD86BE16C3DAA81F318F3DCB29`. Every imported symbol matched installed DLL exports.

R4 actual hidden/muted OpenGL pair with `--map-state complete` (engine-native read-only free roam, no original saves): **all combined checks PASS**. Both completed exact 720/600 frames, exit 0. All four channels initialize; host's closed free-roam clue state snapshot and guest connect; mission sidecar connects but campaign progression does not run. Host trusted body moved under authenticated guest input; foot `(-2501.7,-3539.8,462.6)` to `(-2409.2,-3696.3,462.5)` to `(-2545.8,-3434.8,462.5)`, guest matched corresponding pose and ACKs. Renderer stages three parts, 19 palettes and accepts 11 skinned groups on BOTH peers. This verifies native renderer submission, not visual inspection of the avatar. Jump, reconciliation, moving objects, campaign and WAN/remote reachability remain unverified. R4 staged separately in ignored `dist/safehouse-v05469-r4/Sly2-Release.exe`; baseline remains byte-for-byte unchanged.

R4 launchers: `Launch R4 Host.cmd`, `Launch R4 Guest.cmd`, and `tools/launch-safehouse-v05469-r4.ps1`. Both launcher roles passed a dry-run, public address and non-opt-in private address rejected; actual launch left to the owner. See [R4 quickstart](../../README-R4.md). Four ports default 42642 through 42645 and profiles are fresh, read-only scenario with separate user dirs. LAN flags are available but not end-to-end LAN-tested.

Combined smoke now accepts optional `start|complete` map state after mode. Example: `node tools/merged-v05469/smoke-combined.mjs <exe> <bin> <data> <new-logs> opengl complete`. No runtime rescue behavior is inferred from this result.

## R5 experimental opt-in native clip / opening lifecycle (not delivered)

R5 linked local-only: 14,728,192 B, SHA256 `34A452FF945D452B59D490D42202D751EFA8E41571095CB6D67AE89F55E8B2C4`. It reuses the known R4 renderer, clue/update/state objects, and compiles fresh `game.cpp` with the tested motor R5 headers and actor's new original `native_clip.hpp`/`visual_adapter.hpp` staged by `avatar-v05469/stage_native_clip.py`. Motor `runtime.hpp` SHA `d3f54bc95445d642278dcc5b650249fc6e6f68aeb81296475cc7bb49a2781411`, motor `motor.hpp` `12ea3ac031b247950c89a1faf3423ad60fd444da2968eba295945fafc8bf5a34`; native clip header `3d4d61bc68198446e59e5656c9e9d738a6494e468addf2f00b4db878ab670367`, visual adapter `c607b352518ab6bdc6333914c0b837c7eb26bdfac6ef82ab9f0327f0bca904f4`. Enable `S2COOP_NATIVE_CLIP=1` only in the R5 candidate. This is a new evaluator beyond R4, opt-in and not certified.

Guarded actual R5 hidden/muted OpenGL complete-state pair (900/780 frames, both exit 0): base presence/world/mission/motor channel, authoritative poses/locomotion and skinned submission assertions pass. Jump acceptance fails (guest CROSS reached native controller with `ctrl=(0,0,1)` and lock0, but no host motion4/5 or guest a014/a015). Native clip acceptance fails: evaluator reports unavailable and safely uses sampled-pose fallback; no positive independent skinned track matrices or phase signature progression recorded. Never label this as successful animation or jump.

Guarded actual R5 opening start-state headless pair (1800/1650 frames, both exit 0): presence, world and mission-channel assertions pass; native gameplay starts locked, both log waiting for normal game control and do not simulate stale bodies. Engine unlocks at t22.172, but no resumed motor body within the bounded run. Full resume/reseed unverified, opening lifecycle assertion not fully passed. No state/physics/lock bypass attempted.

`smoke-r5.mjs` reports each quantitative acceptance separately, including host and guest jump transitions, native clip phase variation/signatures, native error field, renderer acceptance and opening waits. Use actual process inventory before running; the script guards both launches itself. A subsequent experimental build should resolve failures before promotion. Existing staged R4 SHA remains unchanged.

## R6 independent native animation acceptance (not delivered)

R6 local-only linked SHA256 `258BCD0E47CFB37514FC384256510B9E2F5FBE80B2A3DA5124D9F748B1BA657C`, 14,728,704 bytes. Motor lifecycle remains R5 exact; only the actor native clip header changed (SHA256 `c9696751d8caf062863ef6bccff960ac9b00d4f99667e923913ff1e7e8414160`). Native clip resources are locally resolved from typed concrete data even when not active in the world; no engine object/controller/script activated by this evaluator. Added exact fallback diagnostic counts.

Guarded actual two-process hidden/muted OpenGL complete-state pair (900/780 frames, both exit 0): base presence, world, mission-channel, motor locomotion/ACK and renderer checks pass. Native clip checks pass: host 57/57 positive clip records including idle/walk/run (tracks 51/64/44, 13 skinned groups, 163 matrices), guest 50/50 idle clip records because host stood still. Local-matrix signatures change with independent phases; diagnostic comparison of an eligible rooted bone to native evaluator reports exactly zero maximum error in all 107 recorded samples. This is native track playback evidence, not proof of every clip or every bone.

One authorized local-only silent host screenshot was captured in a separate guarded 480/600-frame diagnostic pair, both exit 0 and all relevant connection/motion/render/native clip assertions passed. The actor specialist inspected the actual local image and confirmed two distinct coherent Sly bodies in frame, local foreground and marker-labelled remote ahead, plausible model scale/yaw/cane/tail. No screenshot was uploaded, published or added to this repository.

Jump remains false in the complete-state quantitative tests; opening resume was not established in R5; do not promote R6 as full co-op. Working R4 remains the delivered baseline. Future runtime tests should verify exact jump input sequencing and vertical simulation, opening state recovery, then fuller mission/world behavior.

## R7 verified complete-state free roam (delivered separately)

R7 x64 local link: 14,732,288 B SHA256 `75DE3B27AA953877DE0A678DD7C737A71C14B7CA4D3863CFDA9B7FC27501FC4C`. Exact motor runtime/header hashes: runtime `3d2d1e8a8e3a30f56d8497e8b0f9d311109c39c6f2567323a05acc9721ff443b`, session `6159e27d8872d413ec8d79a68c916d2d156ed6f1211c40b9da639114e1543fb9`, motor `d81f7c7409e918a828651198a2a8c0b830c687abee271e6f7ca8f2664a31bcb9`. Actor clip-probe diagnostic header `11f385eba83585f68238600b5b88875f1f3d4e721b4d81d2b4cb7191129c1032`, visual `5177d5070af0ca0f8446c4c481c320b88f71db0d0233b58acd2fbe4cb9a082e9`. Baseline R4 renderer, world/update/state objects reused; exact source snapshot manifest in isolated candidate. Actual imports all match installed DLL exports.

Guarded actual two-instance hidden/muted OpenGL complete-state pair both exit 0, exact 900/780 frames: **all 11 assertions passed** (presence, world, mission-channel, motor channel, pose, motion, actual jump/landing, native clips, skinned render and separate local rise/fall probe). Guest physical CROSS observed tick97, queued/sent seq26, host accepted tick99 and consumed on grounded tick100. Upward sweep valid/unobstructed and increased foot Z by 21.06; host motion4, next motion5 and subsequent grounded motion, guest a014/a015 then grounded action. Native clip records on host include motion1–5. Both local diagnostic rise and fall clips had 13 skinned groups /163 matrices at phases 0/.2/.4 with varying signatures and zero sampled native error, independent of gameplay jump proof. No claim of exact jump fidelity or campaign support.

R7 staged separately under ignored `dist/safehouse-v05469-r7/Sly2-Release.exe`. `Launch R7 Host.cmd`, `Launch R7 Guest.cmd`, and `tools/launch-safehouse-v05469-r7.ps1` use read-only native complete-state Paris, room PARIS-R7, ports 42742–42745, fresh `local/r7-profiles` and native clip on. Test-only probe, motor contacts and reconciliation are off. Both launchers validated with read-only dry-runs, public address/non-opt-in LAN rejected, prior R4 and marker SHA unchanged. See [R7 quickstart](../../README-R7.md). Opening sequence recovery remains separately tested/in progress; promotion is explicitly complete-state only.

`smoke-r7.mjs` preserves independent acceptance for real gameplay jump/landing and isolated rise/fall clip probe; uses two CROSS sequences and actual frame/exit checks. Never enable the probe in normal launchers.

R7 opening-state separate test: both 3000/2850 frames and exit 0. Presence/world/mission channels pass, both motor sides wait correctly under real lock and game unlocks at t22.172, but no resumed motor body within the bounded run. Full lifecycle failed; delivered launch remains complete-only. No further game tests while the user is playing. 

## R8 overlap regression (R7 manual report reproduced)

After the owner reported overlapping Sly models, a dedicated guarded R7 pair with different local input scripts reproduced the actual native coordinate conflict. Both launched in read-only complete-state Paris, both exited 0 after 480 frames; other connection/motion/render checks passed, but `distinctInitialSpawn` failed. Both native local Sly positions in frames 40–90 were (-2502,-3540,537) while rendered targets were (-2501.7,-3539.8,537.6) on host and (-2501.7,-3539.8,536.9) on guest: XY separation only 0.3606 native units. By frame300 different local controls moved native host to (-2377,-3994,538) and native guest to (-2216,-3304,544). Host proxy for guest was approximately (-2186,-3272,546), while guest saw host near true position. This exposes both same-spawn overlap and some proxy/native divergence; it is not duplicate texture geometry.

Single local silent frame300 screenshots from both independently driven views showed own characters and differing cameras; the remote was off-camera/occluded at the late frame. Coordinate traces directly establish initial overlap. No diagnostic game media is committed or uploaded.

R8 regression harness is `smoke-overlap.mjs`, with separate native local trace and avatar-matrix audit assertions; small different host/guest movements, exact self/peer checks, initial horizontal separation, cross-role target/native correspondence and bounded trajectory deviation. One private local screenshot per view, at frame260 in a 480-frame hidden test. It refuses to launch if any other Sly2 process is active. The intended solution is distinct collision-validated assigned spawns with native guest alignment, not artificially offsetting or hiding legitimate remote models. The delivered R7 remains untouched pending R8 acceptance.

### R8 regression acceptance (delivered)

R8 linked local-only 14,752,256 bytes, SHA256 `22F512B598EC17E3F5F34B0678D677629A71E18B93C1B275250F822C460F4B15`, native imports checked against existing installed DLL exports. Exact new runtime header `ad93d71b5b5ec01096c202495b5a785cda6b592b0be29b97860b3d6b9864f827`, spawn planner `abfb41f774c7d8d7140a177c106bf7ab449cbf347fd0b7413133d0924e84af21`; visual audit `22f2ba44592ee889be5423dd6582192a8acd1434aee32493031509269ef30fb2`, visual adapter `bed6b99d905417eb819e08831c69cb429f74a93c421e2e44d5c5d77d2615821c`, presence adapter `278117c354acc6665ee3784b3fd3946f146c2bacee677f91d448e3369461a874`. Exact source snapshot manifest in local candidate; R7/R4 executables untouched.

Actual controlled R8 two-view hidden/muted OpenGL regression: **all applicable assertions PASS**, both exact 380 frames and exit 0. Host found a distinct full-ground-route spawn 145.00 units away; guest validated same route and native one-shot aligned to position with verified canonical origin. Both role audits distinct self/peer, 65 rigid matrices and 183 bones, zero mismatches; initial expected opposite native position errors 0.16/0.07 units. Independent local controls moved both native Slys and remote targets matched opposite trajectories within acceptance. The stock `Ignore Controller When Unfocused = On` is read back in both fresh profiles. Both local private frame200 screenshots visually confirmed two distinct complete models with marker on the actual remote role. No masking/offset fudge or publishing captures.

R8 is staged only under ignored `dist/safehouse-v05469-r8/Sly2-Release.exe`. `Launch R8 Host.cmd` and `Launch R8 Guest.cmd` actually passed exact `--dry-run` through the new Node launcher (`tools/launch-safehouse-v05469-r8.mjs`), independent of disabled Windows PowerShell script execution policy; public/non-opt-in LAN address rejected. The machine execution policy remains unchanged. Launcher defaults room PARIS-R8, ports 42842–42845, unique fresh isolated profiles, stock focus isolation ON, spawn alignment ON, native clips ON; continuous reconciliation, contacts, clip probe and position audit OFF. The game was not started again through the final wrapper during the owner's manual test window. The actual hidden pair used the same launch settings and stock focus option. R8 acceptance is free-roam overlap regression and basic verified functionality, not full campaign. See [R8 quickstart](../../README-R8.md).
