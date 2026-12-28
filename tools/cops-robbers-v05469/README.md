# Cops n Robbers standalone rules

Original bounded state model for an optional separate mode, informed only by [static EXE evidence](../../analysis/modified-exe-zword-deep-evidence.md). **No native integration, live network routing, lobby UI, map, role-controller graphics, game hit test or collision is supplied.** Do not advertise playable mode until real engine validation.

The original executable contains messages for both role teams, required members on each team, release countdown, both possible timeout winners, all jailed as police scoring event, jail key and rescue, special laser behavior, hit protection and disabled special jump in this mode. Exact hit count, score target, release timer, round length and conditions for timeout outcomes are unknown. This project explicitly chooses its own bounded `Rules` at match setup; tests use short synthetic timings, not original settings.

- Up to eight admitted slots, role capacity limits, role availability validated by trusted game/catalog adapter. A room needs at least one cop and robber before starting. Later arrivals are spectators, not automatically assigned mid-match.
- Independent 30 Hz host simulation, countdown/active/intermission/finished/aborted states. A scored round is not necessarily a completed match; configured score target and timeout policy. Role team empties or host loss abort; leaving must not award a capture point. A separate match does not affect campaign saves.
- Peer slot + generation, world context + round ID, monotonic serial. Events come from **host-observed native contact** and geometry, not a client's asserted hit or a raw target pointer. Invalid/replayed/blocked events don't turn into successful events on later frames. Temporary protection and configured hit threshold. Caught robber enters custody; every imprisoned robber awards one point only. Key holder must be a live free robber; permitted native pickup/cell contact; one key, release current prisoners atomically, lose key on capture/exit and reset after accepted rescue.
- Role barrier policy applies only to actual mode participants, not arbitrary geometry. Cop allowed through mode barrier, robber blocked by active barrier; adapter decides real collision and whether valid gameplay hit is blocked. Disable special jump only inside role-mode rounds. Cleanup/fresh context/round returns control to ordinary independent session; no original service or assets.

## Verification

```powershell
g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 test.cpp -o cnr-rules-test.exe
.\cnr-rules-test.exe
```

Actual GCC 16.2.0 Windows run **262 checks passed**, exit 0. Checks cover invalid settings, capabilities/admission/roles/capacity, countdown, generation/context and serial fences, invalid target/range/blocked hit, temporary protection, capture and scoring, key custody/rescue, role barriers, special jump, both explicit timeout policies, match termination, same-map round reuse, host loss/team loss, non-scoring disconnect, and rematch cleanup. No original mod, game executable, live instance, save, network or arena used.

Future integration requires routing the standalone codec below on independently authorized SessionBus mode channel 10, admitted member capabilities, host-only game-loop callbacks, native role bodies/actions, verified scene contacts/laser/jail/keys, a real selected local arena and gated UI. Do not invent extra native ability support from these model tests. See [room menu](../lobby-menu-v05469/README.md).


## SCN1 bounded codec (follow-up)

`wire.hpp` and `test_wire.cpp` add a strict independent SCN1 frame family on SessionBus mode channel (10). Guest only sends a six-byte role preference (untrusted choice), validated against the admitted source identity/session/world/epoch and accepted by a trusted host role-admission adapter. **No client-provided hit/capture/key/laser/collision or native proof packet exists.** Host status projection is 157 bytes exactly: validated bounded Rules, phase/reason/winners, epoch-bound mode context/round/timers, revision/scores, eight projected player states and optional connected free-robber key holder. Host-private event serials deliberately omitted and rejected in typed replica use; clients only render accepted views. The receiver checks authoritative host slot/generation, session/world/epoch, monotonic revision, all field bounds, canonical booleans, phase/score/timer/team/role/custody/key invariants. Bind mode `Game.start_match` context to actual admitted SessionBus world epoch, not world ID; lobby context 0 is allowed in a ready native world, host departure handled by local session loss, not an imaginary host snapshot.

`g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 test_wire.cpp -o cnr-wire-test.exe` plus generated test execution: **293 checks passed** Windows GCC16.2.0. Exact truncation/length, wrong sender/scope/version, invalid state and projection, stale, role preference, actual synthetic capture/custody/key/rescue, countdown, both score outcomes, finish/abort and revision checks. No sockets, game, arena or actual role avatar/hit/collision verified. Existing rules tests remain 262 passed. Do not advertise minigame capability from either test set; only the native role/renderer/gameplay adapter and real match validation can justify that.
