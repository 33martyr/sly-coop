# Sly 2 Open Co-op

An independent C++20 multiplayer research project for use with a locally installed, legitimately obtained copy of Sly 2 and a compatible SafeHouse build. This repository is unofficial, not affiliated with Sony, Sucker Punch, SafeHouse, Epic Games or Bandwidth of Thieves.

## Experimental R13b source snapshot

The current local native candidate targets SafeHouse 0.5.469. See [R13b status and release contents](docs/release-r13b.md), [native build record and instructions](README-R11.md) and [pinned local build prerequisites](docs/full-build-v05469.md). The downloadable standalone demo is separate from the game. Native integration remains experimental; no game files or upstream executable are included.

## Historical foundation status

The project implements a new networking and game-state foundation. It is not a source-code release of Bandwidth of Thieves, does not speak its proprietary wire protocol, and does not connect to its public lobbies. Game integration must be validated against a compatible local game installation before claiming playable co-op. The standalone command-line demo exercises the network and state protocol without the game. Verified on Windows x64: four automated tests passed, including a real host and two guests running as separate processes; the transport test also validates all eight seats. The optional source-level presence adapters for SafeHouse v0.1.94 and v0.5.469 draw teammate markers, not remotely controlled in-game actors. Both patched native game translation units compiled against their pinned upstream headers on Windows. The 0.5.469 presence build was also fully linked and launched two connected game instances in Paris (headless and rendered OpenGL); actual marker visibility and complete playable multiplayer remain unverified. See [v0.1.94](docs/safehouse-integration.md) and [v0.5.469](docs/safehouse-integration-v05469.md).

## Native Windows launcher preview

The original [Windows launcher](launcher/README.md) provides room configuration, local launch and dry-run validation of the separately built native candidate. Sly 3 is listed but disabled. The CI builds the GUI separately; it does not contain game code or assets.

## Build

Use a C++20 compiler and CMake (3.20+). Python 3.8+ is used only for the process-level automated test.

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DSLYCOOP_REQUIRE_ALL_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

The locally built portable Windows demo (not tracked by Git) is in `dist/win-x64/sly2-open-coop.exe`. In two terminals, run the built `sly2-open-coop` executable with `host RACCOON 7777 30` and `join RACCOON 127.0.0.1 7777 10`. Both should print evolving snapshots. A room admits seven guests in addition to the local host. The positions in this demo are a toy simulation, not game state.

See the documents in `docs/` for the supported features, validation procedure and integration limits. Use localhost by default; LAN use is at your own discretion. This research transport is not authenticated or encrypted beyond a room-code admission check and must not be exposed directly to the public internet.

## Provenance

This implementation is original code, informed by the visible behavior documented in the Bandwidth of Thieves release README and high-level static executable metadata. The ZIP is not redistributed. The SafeHouse repository is a publicly visible reference, not a blanket grant to copy its code; any future integration must comply with the applicable source licenses. Obtain SafeHouse and your own game files separately; do not commit extracted or modified original binaries, game assets, keys, or third-party audio.

- SafeHouse: https://github.com/FridiNaTor1/SafeHouse
- Bandwidth of Thieves author: https://github.com/Jedebiah/Sly-2-Bandwidth-of-Thieves-Multiplayer-Mod (public README and release binaries, no demonstrated open-source license)

## License

The proposed license for newly written code is MIT (see `LICENSE`). It does not grant any rights to SafeHouse, the original game, Bandwidth of Thieves or other third-party code or assets. The native integration is not yet a verified complete playable mod.






