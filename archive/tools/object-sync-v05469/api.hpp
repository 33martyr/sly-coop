#pragma once
struct SW;
// Integration points on the simulation thread BEFORE native UpdateSw.
// Closes every session resource on RunGame exit; new use rereads config.
void OpenSlyObjectSyncTick(SW*);
void OpenSlyObjectSyncReset();
