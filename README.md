# Sly Co-op

Play **Sly 2: Band of Thieves** and **Sly 3: Honour Among Thieves** together on PC. One launcher for both games, up to eight players in a room.

It adds co-op to [SafeHouse](https://github.com/FridiNaTor1/SafeHouse). **You need SafeHouse and your own legally obtained disc image**: see [REQUIREMENTS.md](REQUIREMENTS.md). No game files are included.

**[Download](https://github.com/33martyr/sly-coop/releases)** · **[Install and play](docs/INSTALL.md)** · **[What works and what is missing](docs/status.md)**

> This is a pre-release. It has been tested with two and three games on one PC. Connections like those between two homes were only simulated: two real PCs have not been tried yet.

## What it does

- See each other move, with names, your own colours and ten outfits
- Shared guards, knockouts, pickpocketing, coins, crates and thrown bombs
- Missions together; help a friend up when they fall
- Play as Sly, Bentley, Murray, Carmelita, or one of many guards and bosses, each with their own colours
- Your co-op progress is kept when you close the game
- PvP that the host can switch off, and Cops and Robbers with a jail and a key
- Dual canes for Sly in both games
- Belt emblems, masks and effects, drawn for this mod
- Object builder: place, resize and light things for everyone to see; also a DJ table, TVs with the game's own films, and a mirror to change your look
- One code to join, over the home network or the internet; Radmin VPN and Hamachi are found by themselves
- A list of open rooms for those who want to play with anybody; off unless the host turns it on
- Chat, and a host who can remove or ban players

## Quick start

1. Install SafeHouse 0.5.469 and have your European ISO ready.
2. Unpack the release and open `Sly Co-op Launcher.exe`.
3. One player: **Host a room → Host and play**, and sends the room code to the others. They paste it in **Join a room**. No address, no port, nothing else to install.

| Key in the game | |
|---|---|
| F4 | Room menu: players, options, clothes, Cops and Robbers |
| T | Chat |
| End | Object builder |
| F10 | SafeHouse's debug menu, when switched on in the launcher's Game options (F1 is then a free camera) |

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

The features are modelled on **[Bandwidth of Thieves](https://github.com/Jedebiah/Sly-2-Bandwidth-of-Thieves-Multiplayer-Mod)** by Jedebiah, the original Sly 2 multiplayer mod. The code and art here are our own.

Everyone else is in [CREDITS.md](CREDITS.md).

## Legal

An unofficial fan project, not associated with Sony. Sly Cooper and its characters belong to their owners. There are no game files, music or images from the discs here, and none may be added.

Our own code is under the [MIT licence](LICENSE). That licence covers neither SafeHouse nor the games. See [CREDITS.md](CREDITS.md).
