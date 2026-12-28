# Sly 2 Co-op R17: rescues, and any PC

Start `Sly Co-op Launcher.exe` and choose your own Sly 2 ISO (European disc, SCES-52529). SafeHouse must have Sly 2 installed from the same ISO (made for SafeHouse 0.5.469; another version gets a warning). The game opens straight in Paris: free roam with everything completed, or, with the launcher's "Paris: missions", with the first mission ready.

## New in R17
- **Rescues in missions:** a player who loses all health is down for 15 seconds. A friend beside them holds Circle for 3 seconds: they stand up with half health. If nobody comes, they watch the others (L1/R1 changes player, right stick looks). When everyone is down, the mission restarts for all. When the mission ends, everyone stands up. Free roam is unchanged.
- Someone who goes down in water is put on the last safe ground, so a friend can reach them. Guards leave a downed player for whoever is still standing.
- **Runs on other PCs:** Node.js is no longer needed, SafeHouse is found wherever it is installed, and folders with accents work.
- A guest keeps trying to join for 10 minutes, so it does not matter who starts first, and freezes of up to 10 seconds no longer drop anyone.
- `release/Sly 2 Co-op R17.zip` is the folder to give to a friend. It holds no game data and no ISO.

## New in R16
- **Bentley and Murray:** friends see your real character, moving and animated. Pick them in the safe house, as in the normal game.
- Clues, guards and missions stay shared as any of the three. Bentley's projectiles, and Murray lifting a guard, take control of that guard.
- **You keep your character:** when the host's mission is made for someone else, a guest goes back to their own character once the briefing ends.

## New in R15
- **Clues:** a bottle collected by one player counts for the room.
- **Guards:** one game runs each guard and the others show it. A guard goes to the player who hits it, or to the clearly nearer player while it is calm. Players close together share one spawner.
- **Missions:** each step either player finishes counts for both. A guest who joins with different progress takes the host's in one reload. If the host restarts a job or changes map during one, guests follow.
- A guest who dies comes back into the room. A chosen starting point is applied once, so changing map keeps mission progress.

## Limits
- Progress made in a session is not written to a save.
- Coins and pickpocketed loot are not shared. Bosses and special guards run separately in each game.
- Sharing pauses for a player who is inside the safe house.
- Thrown bombs, darts and other effects of another player are not shown. A Sly seen by a Bentley or Murray player may show stock colours.
- Cops & Robbers scoring works for Sly only.
- No player combat, solid player contact or internet play. Loopback and private networks only.
- Tested with scripted input on one PC. No play test by people, and none across two PCs.

## Files
- `dist/safehouse-v05469-r17/Sly2-Release.exe`, SHA-256 `25fdba7cd298cf7d8156a50faf9365aaab2de0800e978dc16e7063e8345cb870`
- `tools/r17-share-v05469/`: message format and rules (`wire.hpp`), game side (`runtime.hpp`, `rescue.hpp`, `hooks.hpp`), tests, and the engine edits as `build/engine-hooks.patch` on top of the R14 common merge
- `tools/r16-heroes-v05469/`: the character models and their stream, from Dot's work, adapted to run beside everything else
- `launcher/`: launcher source, `build.sh`, tests
- `local/r17/stage`: the complete source this build was made from. `local/backup-20261228`: compiler, SafeHouse source and earlier work copied out of Temp. Neither is in Git.

## Tests
`node tools/r17-share-v05469/tests/pairs.mjs EXE NEW_FOLDER [scenario ...]` plays pairs of real games. All 26 scenarios passed in one run on this build, with the two earlier two-game tests, 8 joins on two processor cores, 110 launcher checks, 2,526 format checks and 51 rescue-rule checks. Host and guest were also started from the packed folder, in a path with accents and without Node.js.
