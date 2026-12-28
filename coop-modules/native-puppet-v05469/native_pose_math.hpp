// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Shared pure native-transform math for real ALO records and asset-free synthetic XF fixtures.
#include "../avatar-v05469/skin.hpp"
namespace slycoop::puppet05469::pose_math {
using avatar05469::detail::finite4x4;
inline std::optional<glm::mat4> from_relative(const glm::mat4& root,const glm::mat4& relative) {
    if(!finite4x4(root)||!finite4x4(relative))return {};
    const auto world=root*relative;
    return finite4x4(world)?std::optional<glm::mat4>(world):std::nullopt;
}
inline std::optional<glm::mat4> to_parent(const glm::mat4& parent,const glm::mat4& world) {
    if(!finite4x4(parent)||!finite4x4(world))return {};
    const auto inverse=glm::inverse(parent);
    if(!finite4x4(inverse))return {};
    return from_relative(inverse,world);
}
}
