// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original local-only authorization gate between the actual unified SessionBus roster,
// native Puppet ContactStamp and shared-world contact validator.
// These types never cross the network. A contact diagnostic or pose marker is NOT a solid-contact stamp.
#include "session_bus.hpp"
#include "peer_lifecycle.hpp"
#include "native_api.hpp"
#include <optional>

namespace opensly::sharedworld::puppet_contact {
namespace sb=slycoop::bus05469;
namespace pp=slycoop::puppet05469;
enum class Verdict {
    approved, invalid_request, wrong_context, wrong_peer, unsupported_capability,
    no_handle, wrong_handle, no_stamp, wrong_stamp, unverified
};
struct Decision {
    Verdict verdict{Verdict::invalid_request};
    U64 action_stamp{};
    explicit operator bool()const{return verdict==Verdict::approved&&action_stamp!=0;}
};
struct Gate {
    Context context;
    U32 native_serial{};
    U64 host_tick{};
    bool valid()const{return context.valid()&&native_serial&&host_tick;}
};
inline pp::Identity puppet_id(const sb::Identity& id){
    return pp::Identity::from_bus(id);
}
inline sb::Identity actual_bus_peer(Context c,Peer peer){
    return {c.session,peer.slot,peer.generation,c.world_epoch};
}
inline Verdict preliminary(const sb::SessionContext& live,const Gate& g,const Request& q,Peer actor){
    if(!q.valid()||q.action!=Intent::collect||q.target.kind!=Kind::pickup||q.target.spawn!=1)return Verdict::invalid_request;
    if(!g.valid()||q.context!=g.context||!live.self||live.self.slot!=0||live.world!=g.context.world||
       live.self.session!=g.context.session||live.self.world_epoch!=g.context.world_epoch||
       live.peers[0].identity!=live.self)return Verdict::wrong_context;
    if(!actor.valid()||actor.slot==0)return Verdict::wrong_peer;
    const auto expected=actual_bus_peer(g.context,actor);
    const auto& row=live.peers[actor.slot];
    if(!row||row.identity!=expected)return Verdict::wrong_peer;
    constexpr U64 need=sb::world|sb::native_clone|sb::solid_contact;
    if((live.peers[0].capabilities&need)!=need||(row.capabilities&need)!=need)return Verdict::unsupported_capability;
    return Verdict::approved;
}
// Public purely structural check for QA. The native resolver below obtains the handle AND stamp
// directly from Roster::find and NativePuppet::contact_stamp; this helper does not grant gameplay effects.
template<class Handle> Decision approve(const sb::SessionContext& live,const Gate& g,const Request& q,Peer actor,
                                         const std::optional<Handle>& h,const std::optional<pp::ContactStamp>& stamp){
    const auto gate=preliminary(live,g,q,actor);
    if(gate!=Verdict::approved)return {gate,0};
    const auto id=puppet_id(actual_bus_peer(g.context,actor));
    if(!h)return {Verdict::no_handle,0};
    if(h->id!=id||h->world!=g.context.world||h->native_serial!=g.native_serial||h->host_tick!=g.host_tick||
       !h->pose_sequence||h->root_oid<0||!h->local_native_root||!h->detached_controller)return {Verdict::wrong_handle,0};
    // In particular, do NOT substitute candidate_status() here; the stamp is deliberately absent
    // in the current native puppet implementation until positive opposing-contact validation exists.
    if(!stamp)return {Verdict::no_stamp,0};
    if(stamp->id!=id||stamp->world!=g.context.world||stamp->native_serial!=g.native_serial||
       stamp->host_tick!=g.host_tick||stamp->pose_sequence!=h->pose_sequence||
       stamp->root.sequence!=stamp->pose_sequence||stamp->root.host_tick!=stamp->host_tick)
        return {Verdict::wrong_stamp,0};
    if(!h->visual_ready||!h->native_contact_candidate||!h->solid_contact_verified||
       !stamp->native_candidate_registered||!stamp->solid_contact_verified||
       !stamp->root.valid()||!stamp->root.host_validated||!stamp->root.grounded)
        return {Verdict::unverified,0};
    // For ordinary pickups only, one actual host physics tick and an exact target-native overlap
    // (checked separately by NativeHost) identify an occurrence. Client input/pose counters cannot
    // mint a new proof. Hits/steals/mechanisms require an action-specific native receipt, so are refused.
    return {Verdict::approved,g.host_tick};
}
}
