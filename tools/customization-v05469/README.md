# Appearance and character-selection model for 0.5.469

This module is original C++20, independent of the Bandwidth of Thieves binary, protocol and services. It provides only an in-memory selection record, local availability validation, canonical serialization and replay-safe per-player replicas. It is not the native character selector, a material renderer, an editor UI, online matchmaking, shop, an outfit pack or a playable game build.

## Run the tests

From this directory, compile using a C++20 toolchain:

```powershell
g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 test.cpp -o appearance-test.exe
.\appearance-test.exe
```

On Windows, GCC 16.2.0 (w64devkit) completed the test program with **218 checks passed**, zero compiler warnings (warnings as errors), exit code 0. The output executable is not included. No SafeHouse binary, game save, original mod or game asset is needed for the test.

## Integration contract

- Character IDs are logical and pinned to our own catalog contract: 1–3 native hero classes, 4–6 Carmelita model variants, 7 Sly Tango, and 0x100–0x11e optional native-catalog guards/bosses. The backend builds an immutable local table of available characters, logical cosmetic slots and supported material regions, and rejects unavailable models. An ID in range is **not evidence of availability**, not a native object index, and not a permission to equip an item.
- The adapter only includes models, textures, materials and accessories it can legitimately use from each user's own local compatible installation or appropriately licensed content. Add no automatically extracted assets, filepaths, arbitrary URLs or native object IDs to the wire. Slots 0 refer to the normal locally selected outfit and no optional custom logo/mask. Nonzero slots resolve through the character-specific local allowlist. No paid/protected store or ownership state is implemented.
- Optional per-part tint uses a byte RGB and strength, where strength zero restores the base material. There are nine logical channels in this independent design: shirt, pants, boots, jacket, gloves, headwear, skin, belt, name label. A renderer may expose **only** the subset validated for its specific locally available model. The first proposed model is Sly's blue garment tint; that atlas may also tint cap or gloves, so label it accordingly rather than pretending all nine regions work. Do not mutate a shared material or another actor's appearance. Restore base values upon character changes, unequip or disconnect. A name-label tint controls the independent label, not a game mesh.
- Only a record from the admitted player's connection may update that player's profile. The connection/session layer supplies the peer slot; the wire body intentionally has no player ID. The host checks character/slot availability and session policy before accepting a request, then forwards its own accepted complete record tagged with that admitted peer's slot to other participants. All replicas re-resolve handles locally; incompatible catalog or asset availability must reject with a clear message. Connect-time catalog version/digest and native readiness checks remain to be implemented with the shared session protocol. A record is not a request to change a host's progress or save.
- `ReplicaBook::join(peer, generation)` is called from trusted lifecycle only. `ingest(peer, bytes, catalog)` rejects stale, malformed, unavailable, wrong-generation or disconnected records without advancing revision. `latest(peer)` is the accepted complete record until a newer revision or disconnection. `snapshot()` is a bounded array suitable for sending latest accepted records to a late joiner; disconnected slots are empty. `leave(peer, generation)` invalidates the slot. Never carry data from an old room into a new room; construct a fresh book for a new admitted session. Network transport, reliable ordering/forwarding and game/load readiness are not in this model.

## Wire record (independently designed, not interoperable with original mod)

Fixed 56 bytes, network byte order. UTF-8 paths, remote models, floats, native object references, dynamic lengths and arbitrary data are deliberately absent.

| Offset | Length | Field |
|---:|---:|---|
| 0 | 4 | Magic S C A, version byte 1 |
| 4 | 4 | Peer generation (nonzero; from session lifecycle) |
| 8 | 4 | Profile revision (nonzero; strictly increases within generation, no wrap) |
| 12 | 2 | Logical character ID |
| 14 | 2 | Logical outfit slot (0–255) |
| 16 | 2 | Logical belt-emblem slot (0–255) |
| 18 | 2 | Logical mask slot (0–255) |
| 20 | 36 | Nine fixed tint records: r, g, b, strength; disabled channels must all be zero |

These fields are defined solely by the new module. The parser does not grant any rights or trust incoming object or asset identifiers.
