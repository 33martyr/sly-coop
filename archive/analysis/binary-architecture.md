# Bandwidth of Thieves: static component map

**What this is:** observations from one supplied Windows build, to guide an independent implementation. This is not the author's source, a reconstruction of its wire protocol, or a claim that the new project works with the released mod.

## Package and method

The outer archive contained a README and one 264,621,209-byte Windows installer (SHA-256: **41a1e42140979745b5fa8cde6191ac608f9352ba2abacc80be7c5fd72e853a2e**). A read-only archive listing found an embedded ZIP with 530 entries, including game and companion executables, DLLs, resources, notices and third-party libraries. These are not source files for a public reimplementation. No game assets or original executable code accompany this report.

Four PE files were inspected as bytes, not loaded as DLLs. A PE table reader validated the headers and bounded the tables to the corresponding file sections; it read the named-export table, forwarding entries and ordinary import descriptors. Windows Get-FileHash independently reproduced all four hashes. A separate PE-format reader (7-Zip) also identified the co-op DLL as an x64 executable DLL, 1,302,528 bytes long. None of these checks ran the installer, an entry point or the game.

## Direct observations

All four samples are PE32+ for AMD64. Export counts below are **named entries**, not necessarily distinct functions: some are data, aliases, forwarded names or runtime-library symbols. Import counts are normal import **modules**, not a list of all possible dynamically loaded dependencies.

| File | Bytes | Named exports | Imported modules | Evidence and narrow interpretation |
|---|---:|---:|---:|---|
| SDL2.dll | 278,016 | 845 | 7 | All 845 names begin with SDL_ and all 845 forward to SDL2_real. It presents an SDL-compatible interface; the package also lists SDL2_real.dll. This finding does not establish initialization order. |
| sly2coop.dll | 1,302,528 | 110 | 13 | Imports OpenGL and Windows sockets, including sendto and recvfrom. Named exports include menu-state symbols and a text-rendering library symbol. This is consistent with in-game UI and networking, but does not locate mission logic, rendering callbacks or specify a supported API. |
| sly2link.dll | 794,624 | 133 | 13 | Names such as Sly8Frame, Sly8StartOnline, Sly8StopOnline, Sly8SetTransport and Sly8PeerGone group around frame updates, session lifecycle, peer state and transport selection. It imports the Windows sockets library. |
| slyeos_transport.dll | 2,335,744 | 50 | 16 | Imports 59 names from EOSSDK-Win64-Shipping.dll. These include the Epic lobby create/join/leave operations, P2P send/receive and platform ticking. Exports concerning lobby rows, members and status corroborate the lobby/transport boundary. |

### Sample fingerprints

| File | SHA-256 |
|---|---|
| SDL2.dll | 92021c15ca7adf8e76d3de270d1dd00270be2cd8a78a8c437e58f4333963b3da |
| sly2coop.dll | fcfec037d12fc5fcf4b5e3833b50137e6491d5208fa7b268f0144be274612bc8 |
| sly2link.dll | 331180a94420f62dcd67c3866ca71899d4ae41ab17e0f9d3693671239cb68f62 |
| slyeos_transport.dll | 1d96ed350089aaf734bcd8277ec37e6457b04523e60e0156bcb3b7501dcdee00 |

## What the mod is advertised to do

The bundled README describes co-op for the SafeHouse Sly 2 port: the host shares mission progress, players see one another and shared pickups, and players keep their own coins and gadgets. It describes public and private lobbies, direct or relayed connections, and up to eight participants. The runtime dependencies are consistent with that description, but the README is the mod author's account, **not an independent playtest**. Eight copies on one machine and eight players across eight Internet connections are not the same test. The README itself calls out the latter as unverified for long sessions.

## Consequences for an independent C++ project

1. **Keep the host-game boundary explicit.** A host-specific adapter should capture approved scene/player state and apply accepted remote events via supported source-level interfaces. The four binaries' export names do not prove that SafeHouse for Sly 2 provides such an SDK. Document the concrete game version and integration entry points actually built/tested; if unavailable, label the standalone build as a demo.
2. **Keep simulation separate from transport.** A peer can join or leave a session independently of how state is serialized or drawn. A local adapter/transport can validate ordering, scene transitions, late joins and duplicate pickups without communicating with the original service.
3. **Define a new protocol.** Use explicit versions, limits, lifecycle rules and independently chosen message formats. Source and field names, C++ signatures, ownership rules and packet layouts cannot be inferred reliably from PE symbol names. Do not promise compatibility with original mod lobbies.
4. **Do not bundle these inputs.** Source the new implementation independently and keep the installer, DLLs, SDK binaries, artwork, meshes, recordings, game data and user settings out of the repository. The archive's third-party notices cover identified dependencies, not all contents of this mod. The new project needs its own dependencies, permissions and attribution.

**Not established by this pass:** source-level ABI; actual frame schedule or call graph; transport fallback conditions; on-wire field layout; compatibility with other versions; in-game behavior; malware safety; or permission to relicense the original mod. No game, online service or real user session was tested.