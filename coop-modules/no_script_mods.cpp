// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Co-op build: SafeHouse's Lua script mods are left out, so every player in a room runs the same game.
#include "../modlua.h"
#include <cstdio>
namespace sly3mod {
void LoadScripts(const std::vector<std::pair<std::string, std::string>>& sources) {
    if (!sources.empty()) std::printf("[co-op] %zu script mod(s) ignored\n", sources.size());
}
void WorldReady(int, const std::string&, const char*) {}
void DrawHudMessages() {}
} // namespace sly3mod
