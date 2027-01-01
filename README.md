# Sly Co-op: online multiplayer mod for Sly 2 and Sly 3 on PC

Sly Co-op is a free, open-source **Sly Cooper co-op mod**. It lets up to eight players play **Sly 2: Band of Thieves** and **Sly 3: Honour Among Thieves** (*Honor Among Thieves* in the USA) together online on a Windows PC, with one launcher for both games and one code to join.

If you are looking for Sly Cooper 2 online multiplayer or Sly Cooper 3 online multiplayer, this adds it: 8-player rooms, shared missions, free roam, PvP and Cops and Robbers.

It adds co-op to [SafeHouse](https://github.com/FridiNaTor1/SafeHouse). **You need SafeHouse and your own legally obtained disc image**: see [REQUIREMENTS.md](REQUIREMENTS.md). No game files are included.

**[Download](https://github.com/33martyr/sly-coop/releases)** · **[Install and play](docs/INSTALL.md)** · **[What works and what is missing](docs/status.md)**

> It is tested with two and three games on one PC, and was played once on two PCs on two networks, joined by code.

## What it does

- See each other move, with names, your own colours and ten outfits
- Shared guards, knockouts, pickpocketing, coins, crates and thrown bombs
- Missions together; help a friend up when they fall
- Play as Sly, Bentley, Murray, Carmelita, or one of many guards and bosses, each with their own colours
- Your co-op progress is kept when you close the game
- PvP that the host can switch off, and Cops and Robbers with a jail and a key, also on maps you mark yourself
- Murray can lift and throw a friend who plays Bentley
- Dual canes for Sly in both games, and nine emotes
- Belt emblems, masks and effects, drawn for this mod
- Object builder: place, resize and light things for everyone to see, and bring out guards; also a DJ table, TVs with the game's own films, and a mirror to change your look
- One code to join, over the home network or the internet
- A list of open rooms for those who want to play with anybody; off unless the host turns it on
- Chat, and a host who can remove or ban players

## Quick start

1. Install SafeHouse (tried with 0.5.469 and 0.6.531) and have your European ISO ready.
2. Unpack the release and open `Sly Co-op Launcher.exe`.
3. One player: **Host a room → Host and play**, and sends the room code to the others. They paste it in **Join a room**. No address, no port, nothing else to install.

| Key in the game | |
|---|---|
| F4 | Room menu: players, options, characters, travel, clothes and their shop, Cops and Robbers |
| T | Chat |
| G | Emotes |
| Tab (hold) | Player card |
| End | Object builder |
| F10 | SafeHouse's debug menu, when switched on in the launcher's Game options (F1 is then a free camera) |

## Questions

**Is there online multiplayer for Sly Cooper 2 and Sly Cooper 3?**
Yes, on PC, with this mod. The original games have no online co-op. One player hosts a room and sends a code; the others paste it.

**How many players?**
Up to eight in a room. So far it is tested with two and three.

**Is it free?**
Yes, and there is no server to pay for or port to open. If two routers do not let you through, see [Friends on another PC](docs/INSTALL.md#friends-on-another-pc).

**Does it work on PCSX2, PS2, PS3 or Steam Deck?**
It does not run on PCSX2 or on a console: it is made for SafeHouse, the PC versions of the games, on Windows 10 and 11. Steam Deck and Linux have not been tried.

**Does it work with the first Sly Cooper or Thieves in Time?**
No, only Sly 2 and Sly 3.

**Do I need the games?**
Yes, your own European disc image of each game you want to play. USA discs do not work with co-op yet. See [REQUIREMENTS.md](REQUIREMENTS.md).

**Is it the same as Bandwidth of Thieves?**
No. That is Jedebiah's original multiplayer mod for Sly 2. This one is a separate project modelled on it, and it also covers Sly 3. The dual cane animations are by Jedebiah.

## In this repository

| Folder | |
|---|---|
| `coop-shared/` | Co-op code both games share, with its tests |
| `coop-modules/` | Session, network, player bodies and room menu |
| `patches/` | Our changes to SafeHouse's engine files |
| `launcher/` | The launcher |
| `build-tools/` | Build and test scripts |
| `src/`, `include/`, `tests/` | The first standalone network demo, still built by CI |
| `archive/` | Older versions and notes |

## Credits

This mod runs on **[SafeHouse](https://github.com/FridiNaTor1/SafeHouse)**, the PC versions of Sly 2 and Sly 3 by FridiNaTor1 and contributors. Without their work this mod would not exist.

The features are modelled on **[Bandwidth of Thieves](https://github.com/Jedebiah/Sly-2-Bandwidth-of-Thieves-Multiplayer-Mod)** by Jedebiah, the original Sly 2 multiplayer mod. Dual cane animations credits go to Jedebiah; the other code and art here are our own.

Everyone else is in [CREDITS.md](CREDITS.md).

## Legal

An unofficial fan project, not associated with Sony. Sly Cooper and its characters belong to their owners. There are no game files, music or images from the discs here, and none may be added.

Our own code is under the [MIT licence](LICENSE). That licence covers neither SafeHouse, nor the games, nor the dual cane animations (`coop-shared/dual_clips.hpp`). See [CREDITS.md](CREDITS.md).
