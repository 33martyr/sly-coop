# Modified Sly2-Release.exe — Zword gameplay evidence and parity requirements

**27 December 2026.** This report concerns only the original modified `Sly2-Release.exe` supplied inside Bandwidth of Thieves v2.20. It supplements the independent DLL reports, [functional roadmap](functional-replacement-roadmap.md) and [character/customization manifest](character-customization-parity.md). The target of our independently authored replacement remains the official SafeHouse v0.5.469 pinned revision and the user's own compatible PS2 data.

## Method and coverage

- Source: exact member `SafeHouse-Sly2-Coop-Mods-v3/bin/Sly2-Release.exe` from the locally supplied embedded ZIP; 62,390,272 bytes; SHA-256 `e67da5fa6fdd5443424d30236347f98a59b5574bc3aa867e4408a0dc6301c89b`. Extracted **only** the binary as bytes into a temporary isolated Zword research workspace. The original executable/installer/DLLs have **not** been executed or loaded as code, and no game session, server, paid/privileged mechanism, account, key material, external media, or service was investigated.
- Analyst: [verified Zword 0.2.6 x64](zword-evidence.md), local static string queries and exact string xrefs, plus callers and callees, and targeted structural flow recovery. All sections below refer only to selected benign gameplay features. The local tool returned a **partial reference index** covering 15,978 function candidates, not a complete binary call graph. Name-based symbol discovery for the twenty-eight queried engine operations did not recover named functions (the string xrefs are not addresses of the corresponding named APIs).
- Exact string search evidence is a literal at a byte-backed address plus observed referencing instruction(s) in a candidate function. References from one function to multiple labels support a **shared subsystem candidate**, but do not alone prove branch semantics, runtime reachability, input/packet layout or exact order. Direct caller/callee results refer to Zword's recovered graph, not an observed running call stack.
- For selected gameplay regions, the Zword native control-flow and decompilation passes also ran. The analysis returned partial IR/SSA and unresolved instructions. We kept only aggregate analysis metadata and a diagnostic cross-reference, not proprietary pseudocode, raw code bytes, original field/packet layouts or copied algorithms. Any newly implemented rules use independent, explicitly documented choices where the exact original behavior is still unknown.

## 1. Player root, peer copies and the reported overlap bug

Observed exact evidence:

| Evidence | Zword region | Notes |
|---|---:|---|
| Original regression diagnostic concerning overlapping co-op player bodies without solid contact | 0x1404a5070 | Text at 0x143613c50, code xref at 0x1404a5d4b. Two direct callers identified: 0x1400db870, 0x140543200. 21 direct callees in partial graph. |
| Engine binding names SetPoCurrent, EnablePo, PloPoCurrent and SetAloPos; diagnostic about hiding the friend from view for a test | 0x1402872f0 | One exact code reference for each selector. Parent candidate directly calling this region: 0x14027c5f0. |
| Engine transform names SetAloPos, SetAloRotation, SetAloVelocityTo | 0x1406d5cd0 | Distinct shared region. No inbound direct caller recovered by partial index. Five outbound direct callees. Does not itself establish transform interpolation or packets. |
| Friend placement/join-context messages (friend already nearby, don't join or let them play alone, accept their existing running job, cutscene ended) | 0x140238240 | Shared parent 0x14027c5f0 directly calls this candidate, player lifecycle candidate, and wardrobe candidate. |
| Friend-copy label | 0x140379460 | Direct parent 0x14037f0c0 also calls role-mode UI and mirror control candidates. |
| Friend-character label | 0x1402be780 | Multiple shared-context callers (14 direct calls among 16 observed inbound relationship targets). |
| Sly8LinkRemote reference | 0x140424980 | One direct calling parent 0x140424a90; additional non-call relation and three outbound direct calls; transport semantics not recovered. |

The focused Zword analysis of 0x1404a5070 recovered 157 blocks, 735 instructions, with a matching string reference on a sourced decompiler line. The pass is **partial** (12 unknowns, 7 unmodeled instructions). The diagnostic is within a branch-heavy region (five conditional rows in the selected surrounding 25-line partial representation); neither the exact conditional path nor its runtime result can be established solely this way. It is concrete evidence that an original diagnostic concerns **solid contact between player bodies**, rather than simply a mislabeled cosmetic or menu. It does not show that the original passed that check.

**Implementation consequence:** distinguish local engine-controlled player, each independent remote gameplay body used by authority/contact solver, and each visual replica. A peer can have the correct animation model and still share the wrong root/transform with the local actor. A collision capsule alone can also misbehave without separation resolution. Source-level integration must bind independently owned matrix/pose, collision, controls, animation and lifecycle on admitted peer generation and world epoch, not alias the current player or apply the local pose to all peers. Any visual-only interpolation scheme must never feed back into physics or replace a legitimate host-authoritative transform. No interpolation frequency, extrapolation window, packet field, collision radius or exact engine switch was recovered here.

**Targeted acceptance to address the user's reported overlap:**

1. Host and guest spawn at distinguishable valid points in the same scene. Assert separate identities, roots, colliders and locally controlled actor. Both screens must show the same two independent positions, and input from one only moves that player.
2. Keep host still, move guest away, stop guest, move host past guest. Repeat roles. Observe that native and remote positions follow their respective owners; no model follows another player's root, teleports into their body, or sticks when the other is idle.
3. Approach head-on and from a perpendicular direction, cross while running, then try against a static wall. The host's scene contact solver must resolve ordinary collidable peer overlap in the chosen campaign mode, and both machines must receive the corrected positions. Validate against appropriate per-character collider shape, not one guessed radius. If a deliberately non-solid special state exists, test that policy separately.
4. Trigger jump, landing, camera movement, menu open/close, map exit/re-entry, idle transitions, disconnect/rejoin and actor-slot reuse, plus asymmetric latency. Assert no duplicate player or wrong-head/limb transform, no permanent frozen root, no stale collision. These are new-project acceptance criteria, **not** recovered internal algorithms of the original.

These observations and tests were sent to the responsible bug/control worker. No R8 changes or game launch by this workstream.

## 2. Character selection and material appearance

| Observed exact label group | Region | Meaning / limitation |
|---|---:|---|
| PC Extras: Characters, PC Extras: Guards, PC Extras: Guards/Episode, PC Extras: Carmelita; teleport within the current world | 0x1402aabb0 | Xrefs from one shared menu-related candidate. Parent candidates 0x1402aa650 and 0x1402b0c10. Three named Carmelita variants and Paris selection hint exist as strings, with no xref resolved in this partial index. |
| Mirror interact, reset color, colors apply as well | 0x140280740 | Same region: interaction prompt, reset and reuse of colors. 41 direct outgoing calls of 42 observed relationship targets. Parent 0x14037f0c0. |
| Colors selected via mirror | 0x14042f3b0 | Another candidate references the colors selected there (32 outgoing calls; inbound relationship in partial result not a confirmed call). |
| Wardrobe | 0x140138d70 | Code ref; same parent as lifecycle and friend-placement candidates. 27 direct outgoing calls. |
| Color-strength text; shirt, pants, boots, jacket, gloves, hats, skin, belt, mask, name colors, outfit/wardrobe names | Several data literals; most have no resolved xref in partial graph | Identify UI concepts, **not** proven original per-material fields, tint order or every locally/online playable asset. |

The stock v0.5.469 local selector contains a bounded legitimate model table: 38 logical choices (base heroes, three Carmelita variants, Sly Tango, 27 guard rows, four boss rows), as described in the companion manifest. That **does not** prove the original's 38 entries function in co-op. The independent character registry/model and appearance record are implemented and unit-tested by separate agents. Model IDs, asset/material bindings and capability catalogs are local validated selections only. The original executable has not yielded a recoverable protocol field layout for transmitting those features, and our implementation must not copy one.

**Acceptance:** each native choice admitted by the new catalog, independent body/control and remotely visible model including correct variant, native load/readiness, correct collision/camera/actions, no forced switch of another player's hero, return/restart from a mission, per-local profile. For every advertised appearance region, equip on one client, see same result on the other, vary tint strength, reset, change model and reconnect. Ensure materials are instance-specific; preserve untouched regions, restore defaults on exit, no shared model corruption, and activate only appropriately licensed local assets. Show a clear unsupported/incompatible message for unavailable choices. Do not equate method names, UI labels, or 38 logical IDs with verified online support. See [character/customization manifest](character-customization-parity.md) for per-choice/per-feature status.

## 3. Lobby, room joining, progression isolation and reconnection

Exact code-backed messages group around 0x140440390: trying to join, friend returns and joining again, friend disappears and own save returns. This shared region supports a user-facing join/rejoin/restore flow. A separate region 0x140238240 has the context-sensitive friend-placement, accept-or-decline joining a friend's job, and end-of-cutscene labels. The README documents host settings (public/private room, capacity, kick/ban, display name, host progression) and name/PvP policy. A static EXE hint confirms the host can choose name tags and PvP through the online menu; its xref was not resolved, and the original link/transport DLL evidence describes the remainder. No original provider authentication, service impersonation, original network contract, or private access mechanism was investigated.

**Acceptance:** in-game discover and join an independent room, code-based private access, explicit validation of supported version/region and capability catalog, capacity and leave; host-only global controls. Trial reconnection must restore only current admitted session/epoch, never carry someone else's actor or stale commands. Test guest declining mission join, guest already in same job, transition after cutscene, host loss during join/mission, restoring guest's existing local save/profile afterward. If automatic rejoin is implemented, verify it does not overwrite that local save, admit a ghost slot or resume stale mission data. Actual public Internet matchmaking and relay require independently authorized infrastructure and two-network validation.

## 4. Gameplay updates, guards, pickups, PvP, job progression, revive

Exact string-reference observations:

- 0x140230650 contains both the three-second held-Circle revival prompt (two refs) and the message that a player respawns when the mission restarts or ends (three refs).
- 0x14022b690 references the checkpoint fallback diagnostic when no standing friend is available; 0x14022d920 references the revived notice. The source README independently documents the 15-second rescue window, half-health revive, job-only behavior and defeat handling. Duration other than the literal three-second prompt was not recovered from EXE code.
- 0x14022ba50 refers to a friend's job ending/restarting; 0x140238240 refers to a cutscene ending. Confirms gameplay state changes concern session join/placement candidates, not only drawing a marker.
- 0x1407481c0 refers to refusing another player as PvP fight target without the L2 condition; 0x140196bd0 refers to a laser blocking a PvP shot. 0x140194840 refers to PvP disabled and dual-canes off. These align with the README's optional host PvP policy and lock-on/collision behavior. No damage calculation, exact invulnerability time or hit detection algorithm recovered.
- Guard/pickup operations are identified in DLL analysis; EXE contains guard stats, native pickup/state-related textual names, guard/boss menus and guard/contact-related diagnostics. These do not identify authoritative ownership strategy without further evidence.
- 0x140696aa0 references the dual-canes feature. A light-hit diagnostic has three refs over three functions. 0x1401cc860 references guard-kill statistics. 0x1401b6960 references the mission-completion label. Chat UI and a chat-input regression label have refs in two distinct candidate functions (0x1401af3b0 and 0x1401a4df0).

**Acceptance checklist:** 
- Host/guest control separate characters in the same world, with synchronized actions, AI/guard reactions and game collision/animation; lock-on works only under enabled session policy, exactly one accepted hit/outcome and no duplicated loot. Test local and remote contact before/after a blocker visibly changes; disable drawing alone must not count.
- Simultaneous coin/item request yields one winner, shared disappearance and personal inventory difference; late join, leave, retry and map change never resurrect or double award claimed state. Keep host campaign progress and guest's own coin/gadget/profile state separate.
- Start, fail, restart and complete an actual job from either role as supported. Distinct selected heroes remain selected wherever supported; wait through briefings and cinematics without black screens or losing control. Test host and guest with a world transition/reloaded scene.
- Down a host or guest during a job, exercise timed rescue with early-release and out-of-range cancellation, expires to spectator, all-out checkpoint restart, free-roam behavior unchanged. Check same accepted outcome on both clients. Capture proof for **each** implemented feature, not just state-model assertions.
- Host-only toggle PvP/name labels; optional L2 targeting; names and label color are corrected through relevant visibility rules. Global chat open/send/cancel from both sides with sane length/UTF-8/rate limits; typing does not move actor; no activation in unsafe overlay state.

See existing [feature matrix](../docs/feature-matrix.md), [functional acceptance roadmap](functional-replacement-roadmap.md) and the latest integrated-build validation for implementation status. These checks are new-project proof requirements. No real-game result was generated by this EXE analysis.

## 5. Object builder, editor, teleporters and independently authorized media

Original EXE code-backed cluster: 0x140628a50 references teleporter appearance selection/search, teleporters category and configurable bounce height. Related color and DJ table names exist as literals; no xrefs were recovered for these two labels in the partial tool run. The roadmap/README supplies placement, paired portals, scaling, collision, bounce height and local unloading/loading around distance/teleports.

**Acceptance:** independent placement with trusted local eligible asset IDs; sync create/update/delete and persistent layouts, identical size and collision plus ledge/bounce/lighting on peers; load late-join snapshot, teleport only when valid linked destination ready, validate actual floor/contact, editor closes cleanly. Test original/authorized local visuals only. Only synchronize permitted user-provided or independently authored media state; no original music, clips, protected media/pack or external protected music retrieved or reproduced. Current object-state modules must not be described as a completed editor or authorized media system.

## 6. Cops n Robbers role mode — stronger EXE evidence

The exact references establish distinct selected subsystem candidates, not arbitrary unrelated strings:

| Candidate region | Evidence cluster | Recovered graph |
|---|---|---|
| 0x14025ed80 | Join either cops or robbers, both roles needed, prompts for carrying key/freeing prisoners, locked-up player's help prompt and release countdown | One direct parent 0x14037f0c0; 37 direct outgoing calls (partial index). |
| 0x140251d40 | Match begin, all robbers imprisoned gives cops score, **both** cops-win and robbers-win timeout notices, collecting jail key, robbers freed, cops can pass lasers, blocked shot, host quiet ends match | One direct parent 0x140387ce0; 114 direct outgoing calls among 116 relationship targets. |
| 0x140250c60 | A cop's attempted hit is not counted during temporary protection after a hit | Direct parent 0x14024fb70; eight direct outgoing calls. |
| 0x14024b110 | Special Mega Jump disabled in this mode | Direct parent 0x14036fb30; four direct outgoing calls. |

Other literals mention full role teams, release from custody, Canada-map readiness and termination when everyone leaves. Taken together, these messages support a genuine distinct mode with role teams, score, role-specific route barriers, custody/key/rescue, timeout/release and cleanup. The earlier preliminary manifest was **too narrow**: original text contains both timeout victors, and all imprisoned robbers score a point for cops, not necessarily immediate match victory. Do not guess its round length, exact team size/hit threshold, point target, timing, jail-key reuse, variant-dependent rules or the conditions behind the two timeout outcomes.

**Independent rules plan:** separate mode session/arena context, explicitly chosen teams/capacities and permitted locally available characters (Carmelita is identified as police role), at least one of each role, start/release state, trusted host-observed contact/rescue and per-event monotonic IDs, bounded explicit round timers and scoring policy, host validates actual authored world geometry/barriers and role eligibility, no stale/replayed capture/key pickup/rescue, one result per round, host/peer departure rebuild/cleanup and restore default campaign control. Treat both timeout-message outcomes as a selectable policy in the independent design until original conditions can be established. Tests must include blocked/invalid/duplicate hit, invulnerability, custody and key-based rescue, role laser contacts, team-full, release timer, round score versus match finish, opposite timeout outcomes, disconnect/no host, late join without stale actor, and real two-machine role-mode game outcomes. Do not use proprietary formats, copied maps, protected or paid content. The header draft in `tools/cops-robbers-v05469/rules.hpp` now has a standalone C++ model test program passing 262 checks (Windows GCC 16.2.0); see [independent rules contract](../tools/cops-robbers-v05469/README.md). No native mode, SessionBus codec, actual arena, collision, role avatar or menu integration is claimed; this does not demonstrate any mode being playable.

## 7. Structural confidence: what native analysis did (and did not) recover

The following is aggregated Zword native structural/decompilation output (no pseudocode or raw instructions shown). Every selected recovery was **partial**; it should not be used as if it were the original source or a complete control-flow/data-flow proof.

| Region | Blocks | Analyzed instructions | Unknown constructs |
|---|---:|---:|---:|
| Player body/contact diagnostic | 157 | 735 | 12 |
| Remote lifecycle / friend visibility | 563 | 3059 | 5 |
| Transform-binding candidate | 14 | 134 | 1 |
| Character-menu candidate | 3 | 37 | 2 |
| Mirror candidate | 252 | 2536 | 31 |
| Wardrobe candidate | 287 | 1141 | 13 |
| Join/own-save candidate | 326 | 1529 | 10 |
| Revive presentation | 149 | 1088 | 5 |
| PvP target gating candidate | 34 | 133 | 1 |
| Role-mode menu | 382 | 3067 | 14 |
| Mode update | 888 | 4132 | 65 |
| Mode hit protection | 34 | 115 | 1 |

Notice that even a large partial reference-graph candidate may only have a much smaller recovered body/flow, as seen with the character menu region. These metrics characterize the analyzer's recovery, not exact original function size, timing, protocol or sequence of operations. Static signatures/names alone do not prove a specific field is sent in an original packet. Our evidence disambiguates functional groups and test obligations, not individual proprietary implementation details.

**Conclusion:** the modified EXE contains code-backed behavioral clues for substantially more functionality than the DLL export surface alone, including peer solid contact, restoration of guest's own save on host disappearance, character/menu groups, appearance, revive, PvP, builder operations and the separate role mode. The correct standard is independent implementation plus concrete gameplay tests item by item. A shipped running EXE, connected peers, a visual avatar or passing standalone model tests alone do not establish full replacement or Internet play. No original binary was executed, no reverse-engineered proprietary code or media copied, and no game build or saves changed during this analysis.
