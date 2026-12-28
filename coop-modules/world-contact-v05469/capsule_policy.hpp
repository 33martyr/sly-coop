// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original R12 private source experiment. The only possible pickup centre is the host-simulated Body.
// A reported native root is a deny-only consistency check, NEVER the source of a gameplay contact.
#include "../shared-world-v05469/native_api.hpp"
#include "../session-bus-v05469/session_bus.hpp"
#include "../session-runtime-v05469/native_roots.hpp"
#include "../session-runtime-v05469/sweep.hpp"
#include <optional>

namespace opensly::sharedworld::capsule_contact {
namespace sb=slycoop::bus05469;
namespace mo=slycoop::motor05469;
struct Gate {
    Context context;U32 native_serial{};U64 host_tick{};bool mode_confirmed{};
    bool valid()const{return context.valid()&&native_serial&&host_tick&&mode_confirmed;}
};
enum class Verdict {approved,disabled,wrong_context,wrong_peer,capability,unsupported_intent,
    no_canonical,untrusted_sample,bad_geometry,far,blocked};
struct Probe {
    Context context;Peer actor;Key target;U32 native_serial{};U64 host_tick{};
    mo::V canonical_center{},clue_center{};float radius{},agreement{};
    mo::V ray_start{},ray_delta{};mo::Shape ray_shape{2.,4.}; // 2 native units, exact local solid sweep
};
struct Decision {Verdict verdict{Verdict::disabled};std::optional<Probe> probe;explicit operator bool()const{return verdict==Verdict::approved&&probe.has_value();}};
inline Verdict preliminary(const sb::SessionContext& live,const Gate& g,const Request& q,Peer actor){
    if(!g.mode_confirmed)return Verdict::disabled;
    if(!g.valid()||q.context!=g.context||!live.self||live.self.slot!=0||live.world!=g.context.world||
       live.self.session!=g.context.session||live.self.world_epoch!=g.context.world_epoch||
       live.peers[0].identity!=live.self)return Verdict::wrong_context;
    if(!actor.valid()||actor.slot==0)return Verdict::wrong_peer;
    const auto& row=live.peers[actor.slot];
    if(!row||row.identity!=sb::Identity{g.context.session,actor.slot,actor.generation,g.context.world_epoch})return Verdict::wrong_peer;
    if(!q.valid()||q.action!=Intent::collect||q.target.kind!=Kind::pickup||q.target.spawn!=1)return Verdict::unsupported_intent;
    constexpr U64 need=sb::world|sb::native_roots|sb::controls;
    if((live.peers[0].capabilities&need)!=need||(row.capabilities&need)!=need)return Verdict::capability;
    // Never downgrade an advertised native-solid actor to a capsule. This is a separate opt-in local test mode.
    if((live.peers[0].capabilities&sb::solid_contact)||(row.capabilities&sb::solid_contact))return Verdict::capability;
    return Verdict::approved;
}
inline Decision plan(const sb::SessionContext& live,const Gate& g,const Request& q,Peer actor,
                     const std::optional<mo::Body>& canonical,const std::optional<mo::rootsync::Root>& observation,
                     const std::optional<ClueGeometry>& native){
    const auto gate=preliminary(live,g,q,actor);if(gate!=Verdict::approved)return {gate,{}};
    if(!canonical||!canonical->grounded||!mo::bounded(canonical->foot)||
       !mo::valid_shape(canonical->shape)||canonical->shape.radius>45.||
       !std::isfinite(canonical->originHeight)||canonical->originHeight<0||canonical->originHeight>180)
        return {Verdict::no_canonical,{}};
    if(!observation||observation->generation!=actor.generation||!observation->sample||
       !mo::rootsync::valid_pose(observation->pose)||observation->pose.animation>0xA013)
        return {Verdict::untrusted_sample,{}};
    const auto physical_root=canonical->foot+mo::V{0,0,canonical->originHeight};
    const auto agreement=mo::norm(physical_root-mo::rootsync::origin(observation->pose));
    if(!std::isfinite(agreement)||agreement>35.)return {Verdict::untrusted_sample,{}};
    if(!native||native->context!=g.context||native->target!=q.target||native->native_serial!=g.native_serial||
       !native->local_model||!(native->collect_radius>0.f&&native->collect_radius<=300.f))
        return {Verdict::bad_geometry,{}};
    const auto center=canonical->foot+mo::V{0,0,canonical->shape.height*.5};
    mo::V target{native->x,native->y,native->z};if(!mo::bounded(center)||!mo::bounded(target))return {Verdict::bad_geometry,{}};
    const auto distance=mo::norm(target-center);
    if(!std::isfinite(distance)||distance>=300.||distance>=native->collect_radius+canonical->shape.radius)
        return {Verdict::far,{}};
    Probe p{g.context,actor,q.target,g.native_serial,g.host_tick,center,target,
         float(canonical->shape.radius),float(agreement),center-mo::V{0,0,2.},target-center,{2.,4.}};
    return {Verdict::approved,p};
}
inline std::optional<ContactWitness> authorize(const Decision& candidate,const mo::Hit& actual_reach){
    if(!candidate||!actual_reach.valid||actual_reach.embedded||actual_reach.hit)return {};
    const auto& p=*candidate.probe;
    ContactWitness w{};w.context=p.context;w.peer=p.actor;w.native_serial=p.native_serial;
    w.host_tick=w.action_stamp=p.host_tick;w.source=ContactSource::canonical_capsule;
    w.geometry_current=true;w.grounded=true;w.reach_clear=true;w.root_agreement=p.agreement;
    w.center_x=float(p.canonical_center.x);w.center_y=float(p.canonical_center.y);w.center_z=float(p.canonical_center.z);w.radius=p.radius;
    return w;
}
}
