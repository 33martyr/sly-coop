# Sly Co-op R20 (28 December 2026)
Game files: `dist/sly2-r20` (Sly 2 build d24), `dist/sly3-r20` (Sly 3 build t12). Launcher source `launcher/` (149 checks, network part 12). To share: `release/Sly Co-op R20.zip`.
Shared code: `coop-shared/` with its tests. Fixed in R20: players lost each other when the host respawned in Sly 2 (session.hpp `roaming`).

## Still missing compared with the original mod
- Carmelita in Sly 3; dual cane fighting / dual canes with combos, belt logos, masks, clothing shop.
- DJ table and TVs. Public room list on the internet (the list covers the home network only).
- Cutscenes: hiding everyone but the starter; one mission end for everybody.
- Keeping co-op progress after closing the game.
- Never tried: two real PCs, internet play, opening a port on a real router.
- Each game draws its own number of prizes per guard pocket, so the last prize can differ by one (share_runtime.hpp, `p.i=g.pocket`).
