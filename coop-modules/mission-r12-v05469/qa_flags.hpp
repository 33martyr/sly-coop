// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include <cstdlib>
namespace slycoop::jobs12 {
inline bool enabled_value(const char* x) noexcept{return x&&x[0]=='1'&&x[1]=='\0';}
inline bool observe_enabled() noexcept{static const bool flag=enabled_value(std::getenv("S2COOP_MISSION_QA"));return flag;}
inline bool mutation_enabled() noexcept{static const bool flag=observe_enabled()&&enabled_value(std::getenv("S2COOP_SATELLITE_MUTATION_QA"));return flag;}
}
