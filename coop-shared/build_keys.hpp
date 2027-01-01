// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The window code tells the builder which of its keys went down, by number (the order of build::Keys).
void OpenBuildKey(int key,bool down);   // build.hpp
bool OpenBuildOpen();   // its keys are not the game's while it is open
