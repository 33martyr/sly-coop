Co-op for **Sly 2** and **Sly 3** on SafeHouse 0.5.469, with one launcher for both.

**You need:** Windows 10 or 11, [SafeHouse](https://github.com/FridiNaTor1/SafeHouse), and your own **European** disc image (Sly 2 `SCES-52529`, Sly 3 `SCES-53409`). No game data is included.

**Start:** unpack `Sly-Co-op-R29.zip`, open `Sly Co-op Launcher.exe` and choose your ISO. One player uses **Host a room** and sends the code to the others, who paste it in **Join a room**.

**Fixed in R29: missions, in both games.** Every story mission of Sly 2 and Sly 3 was run from its opening to its end with two games in one room, and what went wrong was repaired:
- **Together through doors.** Whoever goes first into another map of the mission, the others come along, by the same door. Before, a friend who went first was pulled back, or stayed behind when the mission ended.
- **No more stuck scenes.** A guest could stand without controls for ever: when somebody finished a step while their scene still ran, when a scene was written for another thief than the one they play, when a guard of the scene was run by a friend's game, or when the host began a mission while they were still choosing in the safe house. If a scene still can not end, that player starts again from where the room is.
- **One wins, all win.** If a friend finishes the mission while you have failed or fallen, it counts for you too.
- Steps finished while the host was loading, talking or in another map are no longer lost.
- With several ways open at once (a heist), each player can take their own.
- A rare crash when a scene made a thief walk where no path was found is gone.

**Updating:** your progress, looks and unpacked games are in the folder `local` next to the old launcher. Close the game and the launcher, then move that `local` folder into the new `Sly Co-op R29` folder before you open the new launcher.

**Everybody in the room should update.** R26 to R28 can still join, but the repairs need R29 on both sides.

**Good to know:** the missions were run by an automatic player that finishes each step, with two games on one PC; nobody has yet played all of them by hand. In vehicles, hacking and conversations each player has their own screen, and the first to finish finishes it for everybody. It was played on two PCs on two networks, joined by code. The open list with strangers has not been tried yet. A mission left half-way starts again. Windows may warn about the files because they are not signed.

Made on [SafeHouse](https://github.com/FridiNaTor1/SafeHouse) by FridiNaTor1 and contributors: the game files are SafeHouse 0.5.469 with our co-op added. The features are modelled on [Bandwidth of Thieves](https://github.com/Jedebiah/Sly-2-Bandwidth-of-Thieves-Multiplayer-Mod) by Jedebiah. An unofficial fan project, not associated with Sony.
