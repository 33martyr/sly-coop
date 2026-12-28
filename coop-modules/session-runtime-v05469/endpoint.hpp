// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "coop-shared/net_guard.hpp"
namespace slycoop::motor05469 {
inline bool private_motor_endpoint(std::string_view ip,bool optIn){return guard::usable(ip,optIn);}
}
