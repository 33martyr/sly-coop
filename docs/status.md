# What works and what is missing (R24)

Everything in the [README](../README.md) works with two or three games on one PC, checked by automatic tests for both games.

In the code, coming in R25:
- One code to join: no address, no port, nothing to install. The connection goes straight between the players and is sealed. Radmin VPN and Hamachi are used by themselves when they are open. Tested on one PC with pretend routers and lost packets, and once with the real message service; not yet between two homes.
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
- Belt logos, masks, clothing shop.
- DJ table and TVs. Public room list on the internet (the list covers the home network only).
- One mission end for everybody.
- Never tried: two real PCs, internet play between two homes.
