# Sly Co-op

Play **Sly 2: Band of Thieves** and **Sly 3: Honour Among Thieves** together on PC. One launcher for both games, up to eight players in a room.

It adds co-op to [SafeHouse](https://github.com/FridiNaTor1/SafeHouse). **You need SafeHouse and your own legally obtained disc image**: see [REQUIREMENTS.md](REQUIREMENTS.md). No game files are included.

**[Download](https://github.com/33martyr/sly-coop/releases)** · **[Install and play](docs/INSTALL.md)** · **[What works and what is missing](docs/status.md)**

> This is a pre-release. It has been tested with two and three games on one PC. Playing from two PCs and over the internet has not been tried yet.

## What it does

- See each other move, with names, your own colours and ten outfits
- Shared guards, knockouts, pickpocketing, coins, crates and thrown bombs
- Missions together; help a friend up when they fall
- Play as Sly, Bentley or Murray, and as Carmelita in Sly 2
- PvP that the host can switch off, and Cops and Robbers with a jail and a key
- Object builder: place, resize and light things for everyone to see
- Chat, room codes, and a host who can remove or ban players

## Quick start

1. Install SafeHouse 0.5.469 and have your European ISO ready.
2. Unpack the release and open `Sly Co-op Launcher.exe`.
3. One player: **Host a room → Host and play**. The others: **Join a room**, same code.

| Key in the game | |
|---|---|
| F4 | Room menu: players, options, clothes, Cops and Robbers |
| T | Chat |
| End | Object builder |
| F1 | SafeHouse's debug menu, when switched on in the launcher's Game options |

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

## Legal

An unofficial fan project. It is not made, approved or supported by Sony Interactive Entertainment, Sucker Punch Productions or the makers of any other mod.

We talked to the developer of SafeHouse, who is OK with this project. Sly Co-op is still separate from SafeHouse: please report co-op problems here, not to them.

Sly Cooper and its characters belong to their owners. There are no game files, music or images from the discs here, and none may be added.

Our own code is under the [MIT licence](LICENSE). That licence covers neither SafeHouse nor the games. See [CREDITS.md](CREDITS.md).
