#pragma once
struct SW;
// Host integration point: sole caller must be the authoritative guest input/physics simulation, on the game thread.
// Never pass raw network positions or avatars used only for drawing. Coordinates native world units; radius <= 45.
bool OpenSlyWorldSyncHostContact(SW* world, unsigned nativeGeneration, unsigned peerId,
                                 float centerX,float centerY,float centerZ,float radius);
// Call upon leaving RunGame, before starting another profile/session in the same process.
void OpenSlyWorldSyncReset();
void OpenSlyWorldSyncTick(SW* world);
bool OpenSlyWorldSyncBlockClue(struct LO* object);
