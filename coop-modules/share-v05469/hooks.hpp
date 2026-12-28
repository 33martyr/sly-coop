// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The engine calls these from guard.cpp / guardphys.cpp; game.cpp owns the state behind them.
#include <cstdint>
#include <cstdlib>
struct GUARD;struct LO;
extern bool g_fSavesReadOnly;   // savedata.cpp
// Progress is shared into a run that writes no saves, or into the co-op profile (its own copy of the saves), nowhere else.
inline bool OpenShareProgress(){static const bool own=[]{const char* v=std::getenv("S2COOP_PROFILE");return v&&v[0]=='1'&&!v[1];}();return own||g_fSavesReadOnly;}
bool OpenShareMirror(GUARD* pg);                 // true: another game runs this guard, its own AI is skipped here
void OpenShareGuardHit(GUARD* pg,LO* sender);    // a hit on a mirrored guard gives this game control of it
int OpenSharePeerHero(unsigned slot);
bool OpenShareWatched(const LO* plo);           // Sly 3's spawner: a friend is with this guard
// damage.cpp: the player lost all health and the fall has played. True: they lie there for a friend.
struct ACTOR;
bool OpenShareFallen(ACTOR* pa);
void OpenRescueGetUp(ACTOR* pa);     // damage.cpp: half health, the game's own getting-up, its usual moment of safety
bool OpenRescueLost(ACTOR* pa);      // damage.cpp: went down in water or the like, where no friend could reach them
void OpenRescueRestart(ACTOR* pa);   // damage.cpp: the game's own "player down", which restarts the mission
void OpenRescueAshore(ACTOR* pa);    // damage.cpp: put on the last safe ground, lying
void OpenRescueTestFall(ACTOR* pa);  // damage.cpp: tests only, a deadly hit
bool OpenShareClues(std::uint8_t& count,std::uint32_t& mask);   // pickup.cpp
bool OpenShareApplyClues(std::uint32_t mask);                   // pickup.cpp: true when something changed
