// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Read-only stock local player root witness against pinned public headers.
// Caller supplies confirmed actual scene serial and an actual accepted model
// record. It does NOT force PloPoCurrent, controller, script or actor state.
#include "hero_observation.hpp"
#include "avatar-v05469/motion.hpp"
#include "session-runtime-v05469/native.hpp"
#include "shared-include/game_bridge.hpp"
namespace slycoop::heroobs05469 {
struct NativeObservation {
    const LO* native{};int cid{},oid{};
    custom::Character character{};
    st::Pose pose{};
};
inline std::optional<NativeObservation> observe(SW* sw,std::uint32_t serial){
    if(!slycoop::motor05469::live_world(sw,serial))return {};
    auto* actor=PloPoCurrent(sw);if(!actor||!actor->fInWorld||actor->fRemoved)return {};
    const auto hero=from_native(actor->Cid());if(!hero||NPoEnabled(actor)!=1)return {};
    const auto* pd=PpodataFromLo(actor);
    if(!pd||!pd->ppadctl||pd->ppadctl->plo!=actor||pd->ppadctl->nControl!=1)return {};
    const auto observed=slycoop::avatar05469::observe_local(actor);
    if(!observed||!from_action(observed->animation)||from_action(observed->animation)->character!=hero->character)return {};
    const auto p=PosLoWorld(actor);
    const auto wire=slycoop::bridge::to_wire({p.x,p.y,p.z,observed->yaw,observed->animation});
    if(!wire)return {};
    return NativeObservation{actor,actor->Cid(),actor->oid,hero->character,*wire};
}
}
