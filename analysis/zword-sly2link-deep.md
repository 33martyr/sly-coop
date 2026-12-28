# sly2link.dll: per-link ownership, lifecycle and replication parity

Static research only, Zword 0.2.6. Scope is **only original sly2link.dll**, locally provided by the user in the Bandwidth of Thieves archive. Sample 794,624 bytes, SHA-256 `331180a94420f62dcd67c3866ca71899d4ae41ab17e0f9d3693671239cb68f62`. Original DLL was read as an inert file, never loaded, executed or patched. No proprietary pseudocode, binary bytes, authentication/service logic, wire-packet reconstruction, or original mod assets are included in this report or the replacement project. Address references identify observed functions of this exact sample, not offsets for our implementation.

## Layer responsibility

The major positive finding is that this DLL orchestrates **distinct link identities and module copies**. It does not itself establish a skeletal actor implementation. Native clone/skin/root manipulation belongs to a game-side per-link module in the architecture; other independently assigned analysis covers that module. A static ASCII diagnostic search in this DLL primarily found link/roster/module-copy lifecycle descriptions, not evidence of direct per-bone or native actor operation. Absence of strings is not proof of absence of functionality. In particular, do not claim that this DLL implements the exact native animation loop merely because the top-level frame export is present.

## Verified named PE exports

| Symbol | Address in supplied image | Independently observed behavior/role |
|---|---|---|
| Sly8Init | 0x10003080 | Hub setup diagnostic; runtime per-link infrastructure initialization. |
| Sly8Frame | 0x10003990 | Top-level frame management; roster/lifecycle handler and dynamic slot allocator calls. |
| Sly8Preload | 0x10008590 | Preloads module copies with timing diagnostic and protected state. |
| Sly8LinkModule | 0x100089c0 | Bounded lookup from one of eight logical link slots to its own module identity; invalid slot rejected. |
| Sly8LinkSocket | 0x100089e0 | Slot-to-connection lookup, primary and separate per-link handles; invalid/unavailable entry rejected. |
| Sly8LinkRemote | 0x10008a30 | Access to remote link endpoint state under a critical section. |
| Sly8PeerSocket | 0x10008aa0 | Checks whether a peer connection belongs to an active link. |
| Sly8LinkOfModule | 0x10008b00 | Complete small-function analysis: compares eight module identities, rejects null/unknown, returns matching logical slot. |
| Sly8LinkOfSocket | 0x10008b90 | Inverse connection lookup, distinguishes primary and virtual per-link connection identities, rejects invalid/unknown. |
| Sly8On | 0x10008be0 | Named enabling-state entry exists; do not infer game actor semantics from export name. |
| Sly8PeerGone | 0x10009160 | Explicit peer departure; diagnostic reports immediate removal on lobby departure. |

No module or connection address/handle arithmetic from the original is used or needed in the replacement. The evidence supports a stable **logical connection identity**, not a native actor pointer and not a local player character ID, as the primary key. Our independent implementation uses authority-session player IDs with connection generations and world epochs.

## Call graph and independent copies

The following edges were obtained from direct-transfer indices with declared unwind-table extents where available:

- Named `Sly8Preload` at 0x10008590 calls a native module-copy loader candidate at 0x10008680. The preload function has an observed count/time diagnostic.
- Named `Sly8Frame` at 0x10003990 directly calls a roster/lifecycle candidate at 0x10001c80 once and the dynamic link allocation candidate 0x10007050 at two sites.
- Candidate 0x10007050 directly calls the module-copy loader at 0x10008680. Complete analysis describes searching available nonprimary preloaded module slots and loading a missing instance if necessary. This differs from selecting a character or borrowing the current local actor.
- Named `Sly8StopOnline` (0x10003890) directly invokes Sly8Frame. The precise indirect cleanup order is not established by this index.
- 0x10008680 references the module-copy load diagnostic, the compatibility check on an expected game-side build, and the explicit test diagnostic that a friend is shown in its own copy for each link. Its verified import-backed edges include LoadLibraryW, FreeLibrary (rollback/compatibility path), GetTickCount64 (loading duration), and profile-related read/write APIs. This is evidence of **separate loaded module instances/configuration**, not of eight OS game processes or of a visible actor being created by LoadLibrary itself.
- Native `Sly8Frame` uses protected shared link-state updates (observed EnterCriticalSection/LeaveCriticalSection). `Sly8Preload` and `Sly8LinkRemote` likewise use protected state. The original's explicit module/connection lookup API is an important ownership boundary.

Selected byte-backed diagnostic references used to establish the call roles:

| Diagnostic, paraphrased | String address | Referencing function |
|---|---|---|
| Individual link's game-side copy loaded; elapsed ms | 0x10097cc9 | 0x10008680 |
| Explicit own-copy representation in each link's diagnostic mode | 0x10097d24 | 0x10008680 |
| Count and elapsed time for preloaded copies | 0x10097424 | Sly8Preload |
| Eight-player hub startup | 0x100971c6 | Sly8Init |
| Host roster reports other players | 0x1009752f | 0x10001c80 |
| New arrival waits for an assigned link | 0x100974ec | 0x10001c80 |
| Link not present in the host list | 0x100972ea | Sly8Frame, eight observed referencing sites |
| Link silence of 15 seconds | 0x10097301 | Sly8Frame, eight observed referencing sites |
| Peer departure immediately drops the affected link | 0x1009748f | Sly8PeerGone |
| Friend timeout configuration in each separately loaded copy | 0x10097568/0x10097592 | 0x100033e0 |

The original has explicit per-copy timeout handling. This is **lifecycle**, not pose freshness or motion interpolation cadence; do not reproduce the original binary patch or its private memory operations. The frame function accesses GetTickCount64, and the silence diagnostic plus repeated references show individual link status is examined. The exact animation publish rate and native root snap/movement algorithm are not established by this link-layer sample. A long link timeout does not imply a long valid pose age. The separately inspected game-side module's root/pose cadence and correction evidence should inform that independently.

### Analysis coverage and limits

Zword observed complete raw string indexing over this 794,624-byte image (8,961 indexed strings), but its quick-decode reference index is explicitly partial (2,810 discovered/scanned function candidates, 13,634 reference rows). Named export lookup is from the PE export table itself. Decompilation statuses for Sly8LinkModule, Sly8LinkOfModule, Sly8LinkOfSocket, Sly8LinkSocket, Sly8PeerSocket and dynamic allocator were complete; Sly8Frame, Sly8Init-related larger control flow, Sly8Preload and Sly8LinkRemote have partial/inferred paths. Direct call graphs can omit indirect dispatch. Conclusions are limited to positively observed diagnostics, named exports, and bounded identity/lifecycle behavior, not an asserted exact original wire dispatch protocol.

## Replacement requirements relevant to the user's repeated overlap/unsync report

1. **One identity boundary from admission to rendering and gameplay.** Use the same admitted logical player identity/generation across pose, motor input, appearance, world events and missions. Do not equate ids allocated by independent sockets that happen to admit players in the same order. Host and guest roles do not identify a particular peer after reconnect. Reject invalid, self, duplicate, stale and previous-generation identities.
2. **Own native root versus remote root.** A verified initial separated spawn alone is insufficient. The local guest's actual native physics/controller root and the authority's guest root must agree over sustained control and world transitions. Send actual native pose from the admitted owner with host validation or implement continuous correction so only one usable authoritative state exists. Render snapshots must correspond to this same state. Do not create two unrelated simulated copies of the guest's movement and expect their positions to stay equal. The remote visual object's root must not inherit the receiver's current native position merely because it reuses local mesh data.
3. **Own transforms, local templates and local controller isolation.** Reuse read-only geometry, textures and locally resolved animation data if appropriate, but remote root, transform arrays, native clip time, skin matrices, visibility and any gameplay collision proxy must be independent per peer/epoch. Never assign the peer copy as the current native local player when only rendering it. Do not mutate the local current player's material, position, animation state or input on behalf of the remote.
4. **Lifecycle and reconnection.** Match a known live link to a specific current world/character template and actor stage. While the model/scene is not ready, defer it rather than show a stale local clone. Immediately invalidate the exact departed/stale generation and release or safely retire its view; the next use of a slot needs fresh state. Do not permanently displace or hide real overlapping players.
5. **Explicit frame/freshness model.** Poll admitted state regularly on the game's normal update thread. Timestamp pose sample production separately from connection liveness; interpolate validated positions as desired but retain authoritative root ownership. A heartbeat or transport-ready result doesn't imply a recent complete pose and doesn't prove a visible actor. Use the original game-side cadence/correction evidence as behavior reference, not copied implementation.
6. **Same-PC inputs.** Native isolated user profiles must avoid polling the same gamepad when unfocused. This is independent of link identity and must not be used to fake correct multi-PC behavior. Manual visible tests should preserve real keyboard/pad behavior and log which instance received input.

## Acceptance checklist, especially current R8→R9 regression

- Run two distinct native SafeHouse instances with original game data and new isolated profiles, no unrelated user session interrupted, no test-only visual or movement probes. Record own and remote logical slot/generation, own actual native position, admitted remote reported position, authority state, rendered remote root and matrix translation invariant. Both views must agree on counterpart's actual current root.
- Begin with distinct legitimate spawn points. Then sustain host-only movement, guest-only movement, reversing/turning/camera changes, stop-and-go, jump/land/double jump, crossing each other, and continuous ordinary movement long enough that accumulated simulation drift would be exposed. Do not only photograph the initial 145-unit offset. Record native position delta over time, including divergence and verified correction events.
- Test while going from an initial interior to exterior in the same world and during world transitions/re-joins (explicit world epoch). Verify local player selection remains correct throughout and no stale or self copy is rendered. Different character selections, if implemented, must resolve their own local asset templates and not trigger the receiver's own native character swap.
- Inspect both actual camera views at useful positions while each receives the friend's pose. Show two separate coherent bodies with correct root/scale/orientation; confirm that when local player moves alone, the friend's model doesn't move with the local root. Genuine close/overlapping player positions should not cause an artificial offset.
- Native control and replicated gameplay state (collisions, interactions, damage, pickups, missions) must use the same validated actor root. Report which are real gameplay and which are visual only. Successful socket joins, draw counts, and mathematically valid palette shifts are insufficient if the host and guest's actual native positions disagree over time.

This report is independent functional evidence from the original link module. It deliberately avoids naming or reproducing internal network message formats, offsets, loader patches, or original service features. It guides our own C++ architecture and regression tests; it is not original source reconstruction.
