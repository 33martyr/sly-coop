# Sly Co-op R18: Sly 2 and Sly 3 in one project (28 December 2026)

- Launcher: `Sly Co-op Launcher.exe` (source in `launcher/`, 141 checks in `tests.cpp`). Pick the game at the top; "Game options" edits SafeHouse's options and the debug menu switch in the co-op profile only. A game that SafeHouse has not installed is unpacked from the ISO into `local/games/<game>`.
- To share: `release/Sly Co-op R18.zip` (no ISO, no game data).
- Game files: Sly 2 `dist/safehouse-v05469-r17` (unchanged since R17), Sly 3 `dist/sly3-s2`. Notes on Sly 3: `README-SLY3.md`.
- Profiles: `local/profiles/coop[-N]` (Sly 2), `sly3[-N]` (Sly 3). Sly 3 rooms carry the prefix `S3-`, so the two games cannot meet by mistake.

## Still missing compared with the original mod
| Feature | Sly 2 | Sly 3 |
|---|---|---|
| Hitting other players (host switch, lock-on, protection after a hit) | no | no |
| Solid players (no walking through each other) | no | no |
| Customising: colours per part and strength | Sly only | no |
| Customising Bentley, Murray, Carmelita; name colours, belt logo, mask, outfits, wardrobe | no | no |
| Playing as Carmelita | no | no |
| Bentley and Murray together with friends | yes | untested |
| Shared missions, rescues | yes | no |
| Shared coins and loot | no | no |
| Clues | yes | Sly 3 has none |
| Friends' bombs, gadgets and effects | no | no |
| Cops & Robbers | Sly only, experimental | no |
| Object builder, teleporters, bounce pads | no | no |
| Chat, room list | no | no |
| Internet play | no | no |
| Keeping co-op progress | no | no |
