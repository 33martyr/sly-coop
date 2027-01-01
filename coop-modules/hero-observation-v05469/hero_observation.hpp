// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Original stock-native visual observation contract. No hero selection, motor,
// contacts, damage, world effects or assets; no unsupported Carmelita projection.
#include "session-bus-v05469/session_bus.hpp"
#include "customization-v05469/appearance.hpp"
#include "shared-include/coop_state.hpp"
#include <optional>
#include <cstdint>
namespace slycoop::heroobs05469 {
namespace bus=slycoop::bus05469;
namespace custom=slycoop::custom05469;
namespace st=slycoop::state;
struct StockHero {int native_cid;custom::Character character;std::uint8_t wire_id;};
inline constexpr StockHero stock[]={
    {S3CID(0x35),custom::Character::sly,1},
    {S3CID(0x36),custom::Character::murray,2}, // logical cosmetic IDs differ!
    {S3CID(0x37),custom::Character::bentley,3},
    {sly3::CID_GURU,custom::Character::sly,1},{sly3::CID_PANDA_KING,custom::Character::sly,1},{sly3::CID_PENELOPE,custom::Character::sly,1}   // told as Sly with their model
};
constexpr std::optional<StockHero> from_native(int cid){
    for(auto h:stock)if(h.native_cid==cid)return h;
    return {};
}
constexpr std::optional<StockHero> from_action(std::uint16_t action){
    if((action&0xFFC8u)!=0xA000u||(action&7u)<1||(action&7u)>5)return {};
    const auto id=(action>>4u)&3u;
    for(auto h:stock)if(h.wire_id==id)return h;
    return {};
}
constexpr std::uint16_t wire_action(StockHero h,unsigned m){
    auto known=from_native(h.native_cid);
    return known&&known->character==h.character&&known->wire_id==h.wire_id&&m>=1&&m<=5?
        static_cast<std::uint16_t>(0xA000u|(h.wire_id<<4u)|m):0;
}
// Carmelita is drawn over Sly, who goes on doing the moving.
constexpr bool may_look(custom::Character body,custom::Character model){
    return body==model||(body==custom::Character::sly&&((model>=custom::Character::carmelita_prologue&&model<=custom::Character::carmelita_tango)||(model>=custom::Character::first_extra&&model<=custom::Character::penelope)));
}
struct RigProof {
    bus::Identity source{};
    custom::Character character{};
    std::uint32_t appearance_revision{};
    std::uint64_t locally_resolved_layout{};
};
// Validated transport identity and local rig/appearance mapping authorize
// a VISUAL observation only. A peer can still report a pose; it cannot grant
// a body, native health, controls, PvP, world events or mission progression.
inline bool permit_visual(const bus::SessionContext& c,const RigProof& rig,
                          const custom::Record& record,const st::Pose& pose){
    if(!c.self||!c.world||c.self.slot>=bus::slots||c.peers[c.self.slot].identity!=c.self||
       !(c.peers[c.self.slot].capabilities&bus::native_roots)||!rig.source||rig.source.slot>=bus::slots||
       c.peers[rig.source.slot].identity!=rig.source||
       rig.source.session!=c.self.session||rig.source.world_epoch!=c.self.world_epoch||
       !rig.appearance_revision||!rig.locally_resolved_layout||
       record.peer_generation!=rig.source.generation||record.revision!=rig.appearance_revision||
       record.appearance.character!=rig.character||!record.appearance.canonical()||
       record.appearance.outfit||record.appearance.emblem||record.appearance.mask||
       !(c.peers[rig.source.slot].capabilities&bus::native_roots))return false;
    const auto hero=from_action(pose.animation);
    return hero&&may_look(hero->character,rig.character);
}
inline bool canonical_sly_allowed(bool visualPilot,const st::Pose& pose){
    const auto hero=from_action(pose.animation);
    return !visualPilot&&hero&&hero->character==custom::Character::sly;
}
class ObservationFence {
    bus::Identity identity_{};std::uint32_t serial_{},revision_{};int oid_=-1,cid_{};
    std::uint64_t layout_{};
public:
    bool bind(bus::Identity id,std::uint32_t serial,int oid,int cid,
              const custom::Record& record,std::uint64_t layout){
        const auto h=from_native(cid);
        if(!id||!serial||oid<0||!h||!layout||record.peer_generation!=id.generation||
           !record.revision||record.appearance.character!=h->character)return false;
        // A rig swap under the same Bus identity must advance the accepted
        // appearance revision; stale A→B→A input cannot reuse a prior rig.
        if(identity_==id&&serial_&&serial_!=serial)return false; // actual new scene needs new Bus epoch
        if(identity_==id&&serial_==serial){
            const bool changed=oid_!=oid||cid_!=cid||layout_!=layout;
            if(record.revision<revision_||(changed&&record.revision<=revision_))return false;
        }
        identity_=id;serial_=serial;oid_=oid;cid_=cid;revision_=record.revision;layout_=layout;return true;
    }
    void reset(){*this={};}
};
}
