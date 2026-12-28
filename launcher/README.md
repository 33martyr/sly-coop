# Sly Co-op launcher

One native Windows launcher for Sly 2 and Sly 3 co-op. It holds no game files.

- **Play** starts a game alone. **Host a room** and **Join a room** start one together: same code, same game, same version.
- **Play with other PCs** allows addresses beyond this PC. **Search** on the Join page asks the home network for rooms; a room answers with its host's name and player count, never its code.
- **Also over the internet** (off by default) asks the router, by UPnP, to open one port while you play, for four hours at most, and closes it afterwards. Tested against a pretend router only.
- **Game options** changes SafeHouse's options in the co-op profile, never in your own SafeHouse settings.
- If SafeHouse has not installed the chosen game, the launcher unpacks your own ISO with SafeHouse's own tool.

`build.sh LLVM_BIN OUT_EXE SLY2_EXE SLY3_EXE` builds it and stores the fingerprints of the two game files it may start.
`tests.cpp` checks plans, options and addresses; `test_net.cpp` checks the room list and the router part.
