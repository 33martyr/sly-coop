// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Source-only, read-only visual staging from the guest's own installed model assets.
// No game actor, AI state, script, pocket table, collision or source SCENE is changed.
#include "guard_view.hpp"
#include "../avatar-v05469/skin.hpp"
namespace opensly::sharedworld::guard_view {
namespace av=slycoop::avatar05469;
inline std::optional<SCENEGLOBSET> relocate(const SCENEGLOBSET& src,av::Root local,const Pose& host,U32 serial,U16 part_index){
    // Host camera visibility is telemetry, not a remote player's frustum. Only an observed active root is required.
    if(!serial||!host.valid()||!(host.flags&observed)||!(host.flags&active))return {};
    // SkinFrame generically stages local root-relative rigid and palette transforms. Hero tag is just
    // a local cache discriminator here, not a declaration that this authored guard is a Sly actor.
    av::RigKey key{serial,av::Hero::sly,part_index};auto frame=av::SkinFrame::capture(key,local,src);
    if(!frame)return {};
    return frame->place(key,{{host.x,host.y,host.z},host.yaw});
}
}
