# What works and what is missing (R34)

Everything in the [README](../README.md) works with two or three games on one PC, checked by automatic tests for both games.

New in R34, tried with two games on one PC, not yet between two PCs:
- Both games: a clothing shop in F4, 16 hats and 8 pairs of glasses of our own for Sly, Bentley and Murray. On Bentley, his helmet covers part of some of them.
- Both games: YouTube films on the TVs, with two programs of others that the player adds (yt-dlp and deno). Not included; each player's PC gets the film itself.

From R33, tried with two and three games on one PC:
- Both games: a loading screen with the name of the next map and a tip. It stays as long as the map takes to load, from about one to six seconds here. The launcher shows a tip while the game opens.

From R32, tried with two and three games on one PC, not yet between two PCs:
- Both games: F4 has a page with every character that can be played on the map. In Sly 3 friends also see the Guru, the Panda King and Penelope.
- Both games: F4 has a page to travel to another map in free roam. The host's choice takes the room along, a friend's goes to the chat as a wish.
- Both games: in free roam a player always comes out of the safe house.

From R31, tried with two and three games on one PC, not yet between two PCs:
- Both games: a player card (hold Tab), guards placed with the builder (not kept in a layout, twelve at most), places for Cops and Robbers marked with the builder, and Murray lifting and throwing Bentley.

From R30:
- Both games: the dual canes move like those of Bandwidth of Thieves; animations credits go to Jedebiah. In Sly 2 the two short canes are the game's own, read from your disc.
- Both games: Murray's skin takes the colour you choose, and his mask, gloves and shoes have a row of their own.
- Both games: nine emotes on G, for Sly, Bentley and Murray. The colour of the eyes can be chosen for Sly, Murray and Carmelita.
- The launcher has a new icon and says when a newer version is out. A newcomer to a room gets one tip in the chat.
- R29 was tried with SafeHouse 0.6.531, one mission in each game: it runs.

From R29. Every story mission of both games was run from its opening to its end by an automatic player (`S2COOP_TESTWALK`), two games in one room. It finishes the steps; nobody has played them all by hand.
- Whoever goes first through a mission's door, host or guest, the others come along by the same door. The room is in a map as soon as that map runs, also during a talk or a hacking game.
- A scene that runs is never closed under a player. Its guards act in that player's own game, its thief is the one it was written for, and a friend who was still choosing in the safe house is taken along. If it still can not end, that player starts again from the host's progress.
- Whoever wins the mission wins it for everybody, also for a host who has just failed or fallen.
- What a friend has finished stays finished for the room, also when the host was loading, in another map, or failed and went back to a checkpoint. With several ways open, each player stays on their own.

New in R28:
- Both games: nobody stays stuck at "Job complete!" when a friend leaves the finished mission a moment earlier.

New in R27:
- Sly 3: Carmelita in Cops and Robbers no longer shows her line of sight and her kick streaks as plates around her.
- Friends no longer vanish when the police turn back into Sly (Stop, or the end of a match).
- Characters, cutscene faces and houses no longer wear another one's paint after somebody tries many colours.
- Sly 3: free roam has no missions, also after a fall or in another map. If the host plays missions, a friend who chose free roam loads the host's progress and takes part.
- Sly 2: friends follow the host to another map in free roam too, as in Sly 3.

New in R26:
- DJ table, TV and mirror, in the builder (End, then K). Walk up and press Circle. The table plays the game's own songs or yours (mp3, m4a, wma, flac, wav, from the folder "DJ Music"); friends hear your song while it plays, the file stays with you. The TVs show the game's own films, the same moment for everybody. Nothing is taken from the internet: there is no YouTube.
- Belt emblems and masks for Sly in both games, nine and six, and four effects for everybody (light, fireflies, halo, trail). All drawn by us, each in any colour.
- Open rooms: a host may turn on "Let everybody join" in the launcher; the room is then in a list that everybody can search from Join a room. Off unless you turn it on. Strangers see your name, and you and they can see each other's internet address. Tested with one made-up room on the real service, not yet with strangers.
- What you build and keep with F6 comes back by itself the next time the map starts.
- The F4 page to change your look works again: in R21 to R25 it showed no rows. The camera now stands in front of you while you choose.
- Sly 3: dual canes, with their shop and their switch in the gadget menu, as in Sly 2.
- Sly 3: free roam keeps coins, loot and gadgets.
- A rare crash while a map loads again, after somebody falls, is gone: SafeHouse kept cameras of the old map until the new one was in.
- A finished mission step reaches friends whose message was lost. The end of a mission shows for everybody, whoever finishes it, tested in both games.

New in R25:
- One code to join: no address, no port, nothing to install. The connection goes straight between the players and is sealed. Tested on one PC with pretend routers and lost packets, and once between two PCs on two networks.
- About seven times less data: a player's pose takes some 450 bytes instead of 3300, without loss.
- Friends keep moving when the line stands still for a moment, and no longer freeze and jump. Tested with a simulated line of 120 ms each way and half-second stalls.
- Sly 2: own poses for the dual canes while jumping, falling and rolling.
- Friends step out of the picture while a cutscene plays.

New in R24:
- Sly 2: the dual canes have their own animations: standing, running, right, left and crossed swings, strong blows with both canes, and the spin. The left hand now closes round its cane. Jumping, falling, rolling and climbing still use the game's own poses.
- Both games: friends no longer blink while they move (new in R23).
- Co-op progress is kept: coins, purchases, finished missions and the map. A mission left half-way starts again. Sly 3's free roam starts complete and keeps nothing.
- Play as guards and bosses: 22 in Sly 2; 26 and Carmelita in Sly 3. Friends see them, with their colours, and feel their blows. Some names of Sly 3's guards are only descriptions. Four of its models are left out because they do not show properly.

New in R23:
- Both games: friends move smoothly. Their places were drawn as they arrived, about 30 times a second; now they are shown about 0.1 s late and without steps.
- Sly 2: the dual canes' moves follow Bandwidth of Thieves. Square: quick swings, one hand and then the other, that wear a guard down. Three swings, then Triangle: a spin on the move. Triangle again: the torpedo. Triangle alone: a strong blow. Circle while running: a roll.
- Sly 2: Escape leaves the laptop shop and the gadget menu; the doubled Cops and Robbers line is gone.

New in R22:
- Sly 2: dual canes. 1500 coins on the laptop, each player buys their own; on and off in Sly's gadget menu. Other players and guards cannot hurt you during the spin and the torpedo. Speed, reach and damage are not final.

Fixed in R21:
- Sly 3: friends no longer slide or copy your own animation.
- Sly 2: players see each other again after the host respawns.
- A guard you are dealing with no longer disappears when the connection stutters or the host looks away.

## Still missing compared with the original mod
- YouTube on the TVs. A shop where clothes cost coins: here every outfit, colour, emblem and mask is free, in F4 or at a mirror.
- Tried once by the author on two PCs on two networks (Sly 3, by code): they met and played. The open list with strangers has not been tried yet.
