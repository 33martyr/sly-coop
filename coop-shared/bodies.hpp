// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Which engine objects are friends' solid bodies. Set by the puppets, read by the hit hook and the ground tests.
#include <array>
struct LO;
namespace slycoop::body {
inline std::array<const LO*,8> roots{};
inline bool solid=true;      // off while friends should be passed through
inline bool name_tags=true;  // the host's switch
inline bool is(const LO* p){if(p)for(auto* r:roots)if(r==p)return true;return false;}
}
