# sly2coop.dll – deeper Zword functional parity specification

27 December 2026. **Static analysis only**, of the user's local original DLL, SHA-256 `fcfec037d12fc5fcf4b5e3833b50137e6491d5208fa7b268f0144be274612bc8` (1,302,528 bytes, PE x86-64, verified Zword 0.2.6). This complements [zword-player-replication.md](zword-player-replication.md) and [zword-evidence.md](zword-evidence.md). Parent requested one agent per original binary, so this report is **sly2coop.dll only**. All addresses below are evidence coordinates in that exact DLL, not addresses used by our C++ mod. No mod execution, private service/entitlement investigation, protocol or proprietary code reproduction.

## 1. Concrete position, controller and animation evidence

### Per-frame root reconciliation, not merely a visual waypoint

**Verified:** The frame candidate at `0x180027d40` (declared 86,780-byte unwind extent) contains diagnostic paths for a local player, the friend's reported player and the puppet representation; it tracks mean spatial error, maximum error and snap count.

Targeted Zword lifting and subsequent byte-backed checks add substantial evidence beyond a string search:

- The root reader candidate `0x18003f010` is used from the frame, controller, contact, sound and damage routines. It validates actor/transform data and returns a root sample. The direct caller index attributes 24 sites to the frame routine alone. This is native actor-coordinate evidence, not just a marker screen location.
- In the frame correction region, Zword identified a root read of the representation, floating-point differences from the target root, squared-magnitude accumulation, square root, and running discrepancy count, sum and maximum. The latter values feed the frame's geometric-error diagnostics. This is an actual position-error measurement.
- The branch compares that discrepancy against **two native floating-point constants**, verified directly via `read-native-bytes`: 15.0 and 500.0 at preferred addresses `0x1800766e4` and `0x1800766e0`. One branch performs an intermediate proportional translation correction using a target-relative difference. The other invokes a common correction helper with the target's full root information and increments a snap statistic in its normal mode. There are additional mode checks.
- The common write helper `0x18003f1e0` reuses the root reader, computes the three-component positional difference, and makes separate indirect calls for the positional update and an optional additional transform. The intermediate frame correction passes only the position, whereas the large-error correction passes the extra associated target transform as well.
- The exact indirect engine entry point and correction gain were not reconstructed. The evidence supports a small-error deadband, incremental correction for intermediate error and a hard correction for substantial error. The optional additional transform is **consistent with orientation correction**, but its exact type is not established by Zword's incomplete lifting.

**Cadence:** The same frame reads `GetTickCount64` at `0x180027f47`. Zword's decompilation identifies a time-gated region associated with the pose transmission diagnostic. Instruction evidence beginning `0x18002f3c6` verifies elapsed-time subtraction, comparison to 16, conditional skip for a smaller elapsed value, and storing the new timestamp before later eligibility checks. The lifted value traces to a millisecond clock sample. This supports an approximately **16 ms eligibility gate** (about 60 Hz before scheduling/load and additional conditions), **not** a measured wire throughput or guaranteed exact update rate. Other frame branches check pose freshness, elapsed diagnostic windows and friend/level validity; the partial index cannot establish a full latency or timeout contract.

### Local and remote input are separate native paths

- `0x18001a2f0`: actual controller routine with distinct native local and friend-controller paths. Friend-specific native PADCTL identity/mode, update/drive counts and button transitions are observed; separately, local controller button diagnostics occur. The lifted remote branch has conditional updates, temporal checks and mutable controller-state writes. This is stronger evidence than “the mod sees a controller.”
- `0x18001c5c0` and `0x18001c6f0`: compact pressed-event functions. Both test the supplied controller pointer against the tracked friend controller, validate owner/timing guards, and distinguish the friend's pressed events from the ordinary result. This supports identity-scoped edge handling rather than using one global pressed-bit sequence.
- `0x180047b30`, `0x180047cd0`: recording character changes and retaining the local selected character when native state tries to switch it off.

**Interpretation:** The original's friend representation is associated with its own native controller and state. It is not simply a marker or palette copied from the local player's live root. It receives input/pose information, measures actual remote-representation root error, and corrects that root. Remote input must remain distinct from the local player. The original implementation's ownership/authority policy for each possible player/game mode and its exact wire layout are not claimed.

### Copied actor, body parts and skinning

From the targeted `0x18001c820`, `0x18001de50`, `0x18001e1c0`, `0x18001e560` analysis and the earlier xrefs:

- A creation path observes the clone's identifiers, checks original vs copy pointers and the game's own Sly pointer, and reports initialization/activation/update-slot and actor-part ownership.
- Separate smaller routines resolve parts inside the clone, and bind their skins to bones **belonging to that copy**. This explicitly confronts the aliasing risk of two players using the same mesh/species.
- A pose application candidate matches the remote representation's own parts and bone identities and addresses missing/hidden parts and hit-shape state.
- Frame management handles same-character cases, switching a local or the friend's character, dropping cached friend representations on level changes, and reporting pose age. Character species is not sufficient to identify a participant. Exactly when a native actor is reused versus cloned remains uncertain.

**Important for R7/R8 bug:** the original tests both actor-root position and independent bone ownership; merely returning a different self slot or applying a palette offset is not enough. See test checklist below.

## 2. Functional subsystem inventory

These are independently summarized semantic behaviors supported by relevant Zword references / selected lifted function evidence. They are **not** recovered C++ source, a compatible packet schema, or evidence that every case works at runtime.

| Area | Evidence coordinate(s) | Observable behavior/design requirement |
|---|---|---|
| Local/peer frame and representation | `0x180019970` directly calls `0x180027d40`; roots `0x18003f010`, `0x18003f1e0` | Separate actual origin/input per player, validated root sample, incremental/hard correction, pose freshness, visible remote state only in appropriate world/character context. |
| Clone / controller / parts | `0x18001a2f0`, `0x18001c5c0`, `0x18001c6f0`, `0x18001c820`, `0x18001de50`, `0x18001e1c0`, `0x18001e560` | Separate controller identity and button edge consumption; distinct native actor/copy identity; all mutable pose parts resolve under that representation; part/hit-shape visibility and separate skin bones. |
| Task and job lifecycles | `0x18000b1e0`, `0x18000cc20`, `0x180048190`, `0x180048730` | Conditional interpretation of progress/task state; friend starting nearby job, applying or rejecting friend task transitions, synchronized completion/failure screen and restart for matching job/context. Lifted receiver branches explicitly reject mismatched jobs and call a different native path when the checkpoint should restart. Task state is not just a generic completion label. |
| Clue/world progress | `0x18000cc20`, frame `0x180027d40`; initialization references `SetPickupState` | Receiver distinguishes a collected clue in another world, and frame diagnostics identify native pickup interactions, object contacts and state. Recreate ordinary collection and tombstone behavior through authorized native source; do not copy/overwrite whole user saves. |
| Guard control | frame `0x180027d40`, `0x1800453a0`, `0x180048c60`, update/job diagnostics | Distinguishes which game runs a guard, skips duplicate AI, reconciles added/removed guards, state mask, target/mode, collision shapes and parts. Guard-job forwarding and remote-owned operation paths have explicit conditional branches and early returns. The diagnostic record describes authority moving to a friend's game and back to host. Preserve identity and choose one writer; do not run the same AI and effect twice. |
| Guard pockets / stealable prizes | frame `0x180027d40`; initialization references `PloTakePocket` | Replicates pickpocket effects and remaining prizes, matching pocket removal after friend's steal. Need authored guard/prize identity and once-only claim. |
| Contacts and damage | `0x180021630`, `0x18003d730`, `0x180040310`, frame | Distinct actor/guard contact routes; evidence for native damage state, health, immunity and recovery, including separate friend-character contact. Avoid cosmetically duplicating damage; a single native authority applies damage and sends outcome. No proof of a generalized downed/revive protocol from this DLL. |
| Audio/FX events | `0x180023040`, `0x180024430`, `0x180024710`, `0x180025290`, frame | Categorized native event source (own/friend actor, guard, world, effect), counts of sent/applied contacts, pocket, sound, burst, particle and physical debris events. A guest copy's spontaneously emitted sound can be muted; persistent particle emitters are excluded from relaying. Relay event decisions only in a new implementation; use only the authorized installed game's native effects, never reproduce audio assets. |
| World objects/spawning | frame, initialization `0x18000d3b0` references `UpdateSpawner`, `PloAcquireProxyObject`, `PloFindSwObjectByOid`, `RemoveLo` | Native OID and authored object lifecycle concepts present. Pooled instances need stable spawn identity and generation before arbitrary world object replication. Direct guard/mechanism state is more involved than syncing target transforms. |
| Lasers and Cops n Robbers | No matching gameplay text was found in the selected sly2coop.dll searches | Not evidence of absence across all original binaries. Separate agents are analyzing those binaries; avoid inferring their mechanics from this DLL's partial index. |

The initialization candidate `0x18000d3b0` has direct string evidence for engine-facing state operations and code/data references to some dedicated routines. Addresses stored there without direct call edges are evidence of possible callback/registration relationships, **not** a recovered dispatch ABI. Zword did not resolve every indirect call. No private services, original protocol, hardcoded engine addresses or process-injection technique should be used by the independent mod.

## 3. Prioritized independent parity specification and test checklist

**Immediate manual regression (R7/R8)**

1. On *each* machine, capture the **same-frame** native actual own actor root, local controller identity, transport-assigned self identity/session generation, the peer's reported actual root, negotiated authoritative root and the rendered peer root. With players at different positions, assert each view's peer comes from the correct other player. Same character species and default spawn OID must not alias identities. Do not mix sidecar connection identities across independent rooms.
2. Ensure independent movement is visible while holding normal input, not only after releasing controls. Test host-only movement, guest-only movement, simultaneous perpendicular movement, turns, stop, jump/fall, and two players selecting the same Sly character. Compare sender's actual root to receiver copy and measure geometric error over time. Same-world pose updates and fresh controller edges should continue on ordinary simulation frames.
3. If both actual native roots are distinct but avatars coincide, inspect remote matrices/palette placement, and confirm the local actor remains original. A peer translated relative to local root should move every copied bone and rigid matrix exactly once, with its own root and visibility arrays. If actual positions are identical or one native player never reaches its accepted peer pose, fix authority/control and reconciliation rather than offsetting a visual clone. Treat genuine collision/co-location differently from identity bleed.
4. Test spawn separation from real map geometry, but do not assume the original applies any particular hard-coded offset. Test rejoin, changed room/world, character switch, stale/lost samples and reconnect; never leave an old peer visible after invalidation. Log separately why correction is blocked by pause/mission/transition gates.
5. The original's bounded correction evidence supports a **new independently designed** continuous position-control/reconciliation approach; for this project preserve host validation for interactions, native/local control responsiveness and safe world boundaries. Do not replace real movement roots with a synthetic capsule while presenting both as equivalent unless actual convergence is measured.

**Next playable milestones**

6. Two participants can affect the same authored collectible and only one native award occurs; actual host-native and guest-caused control contacts tested separately. Late join and another world receive correct progress, with no transfer of user save files.
7. For each replicated guard choose a single authority; test detection/target switching across both participants, one AI update, once-only contact/damage, removal/respawn, theft/prize count, handoff only when safe, and replay/late join. Do not mark the guard milestone complete from a diagnostic snapshot.
8. Test several distinct jobs (start nearby, both progress, fail/restart/checkpoint, complete), scripted scene/paused state, and joining in progress; same job and world generation only. Mission synchronization should not rely on arbitrary memory writes or replacing the user's progress.
9. Verify native damage, immunity, recovery and only intended peer effect; duplicate and out-of-order events rejected. For presentation, distinguish native persistent effects from one-shot sounds/FX and prevent duplicate emission at the receiving representation. Keep user-owned audio/assets local.

## Limits

The sweep discovered 982 functions/candidates, but 281 decompiled partial and discovery remained partial. The largest frame and some controller/clone/pose routines have unresolved SSE/indirect-call semantics. The recorded read/write-helper and short edge functions have complete pseudocode status, not proof of full binary coverage. Therefore exact source algorithms, unmeasured runtime behavior, record formats, enum values, transport internals, full authority policies, and mode support remain out of scope. Use these behavioral invariants to implement and test the independent source mod, not to reassemble the original DLL.
