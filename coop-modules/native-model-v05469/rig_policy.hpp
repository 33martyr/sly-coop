// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "../customization-v05469/appearance.hpp"
#include "../session-bus-v05469/session_bus.hpp"
#include <array>
#include <optional>
namespace slycoop::model05469 {
namespace ca=slycoop::custom05469;
namespace bus=slycoop::bus05469;
struct RigStamp {bus::Identity id{};std::uint32_t world{},appearance_revision{};ca::Character character{};std::uint64_t layout{};bool operator==(const RigStamp&)const=default;};
inline bool in_scope(const bus::SessionContext& c,const RigStamp& s) {
    return c.self&&s.id&&s.id.slot<8&&s.id!=c.self&&s.id==c.peers[s.id.slot].identity&&s.id.session==c.self.session&&
        s.id.world_epoch==c.self.world_epoch&&s.world==c.world&&s.world&&s.appearance_revision&&ca::known(s.character)&&s.layout;
}
inline bool valid_pose_rig(const bus::SessionContext& c,const RigStamp& local,const RigStamp& decoded) {
    return in_scope(c,local)&&local==decoded; // exact local loaded topology, not a received object index
}
class RigBook {
    std::array<std::optional<RigStamp>,8> entries_{};
public:
    // Revisions change every accepted appearance write; a previous pose must never fill the new rig.
    bool bind(const bus::SessionContext& c,const RigStamp& local,const ca::Record& record) {
        if(!in_scope(c,local)||!record.canonical()||local.id.generation!=record.peer_generation||local.appearance_revision!=record.revision||local.character!=record.appearance.character)return false;
        auto& old=entries_[local.id.slot];if(old&&old->id==local.id&&old->appearance_revision>local.appearance_revision)return false;
        // Same revision cannot mutate the native character or layout.
        if(old&&old->id==local.id&&old->appearance_revision==local.appearance_revision&&*old!=local)return false;
        old=local;return true;
    }
    bool accept(const bus::SessionContext& c,const RigStamp& frame)const {
        if(!in_scope(c,frame))return false;const auto& own=entries_[frame.id.slot];return own&&valid_pose_rig(c,*own,frame);
    }
    void withdraw(unsigned slot){if(slot<entries_.size())entries_[slot].reset();}
    void align(const bus::SessionContext& c){for(auto& x:entries_)if(x&&!in_scope(c,*x))x.reset();}
};
}
