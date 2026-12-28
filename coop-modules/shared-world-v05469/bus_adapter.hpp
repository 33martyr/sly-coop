// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Adapter over coordinator's frozen slycoop::bus05469 Message/SessionContext shape.
// Templates avoid pulling a changing native transport runtime into this independently tested core.
#include "wire.hpp"
namespace opensly::sharedworld::bus {
template<class Identity> Context context(const Identity& id,U32 world){return {id.session,id.world_epoch,world};}
template<class Identity> Peer peer(const Identity& id){return {id.slot,id.generation};}
template<class Msg> bool envelope(const Msg& m,const Context& c){
    return static_cast<unsigned>(m.channel)==wire::channel&&m.sequence&&context(m.from,m.world)==c&&peer(m.from).valid();
}
// SessionContext provided by the single authenticated SessionBus session. Never derive membership from request content.
template<class Session> bool configure_host(HostRegistry& registry,const Session& s){
    const auto c=context(s.self,s.world);const auto self=peer(s.self);
    if(!self.valid()||self.slot!=0||!registry.start(c,self.generation))return false;
    for(U8 slot=1;slot<max_peers;++slot){
        const auto id=s.peers[slot].identity;const auto p=peer(id);
        bool connected=p.valid()&&p.slot==slot&&context(id,s.world)==c;
        if(connected){if(!registry.set_peer(p,true))return false;}
        else if(auto old=registry.connected_peer(slot);old)registry.set_peer(*old,false);
    }
    return true;
}
template<class Msg> Result host_request(HostRegistry& registry,const Msg& m,NativeValidator& native){
    const auto c=registry.snapshot().context;
    if(!envelope(m,c))return Result::wrong_context;
    auto q=wire::request(m.data);if(!q)return Result::invalid;
    return registry.request(peer(m.from),m.sequence,*q,native);
}
template<class Msg> bool snapshot_requested(const HostRegistry& registry,const Msg& m){
    const auto c=registry.snapshot().context;
    if(!envelope(m,c)||m.from.slot==0||!registry.known(peer(m.from)))return false;
    auto v=wire::refresh(m.data);return v&&*v==c;
}
template<class Session> bool configure_guest(Replica& replica,const Session& s){
    const auto c=context(s.self,s.world);const auto me=peer(s.self);
    const auto host=s.peers[0].identity;const auto hp=peer(host);
    if(!c.valid()||!me.valid()||me.slot==0||hp.slot!=0||!hp.valid()||context(host,s.world)!=c){replica.disconnect();return false;}
    return replica.bind_peer(c,hp.generation,me);
}
template<class Msg> Receipt guest_message(Replica& replica,const Msg& m){
    if(!envelope(m,replica.context())||m.from.slot!=0||m.from.generation!=replica.host_generation())return Receipt::wrong_context;
    if(auto s=wire::snapshot(m.data))return replica.accept(std::move(*s));
    if(auto e=wire::event(m.data))return replica.accept(*e);
    return Receipt::invalid;
}
template<class Bus,class Channel> bool send_snapshot(Bus& b,Channel ch,U8 slot,const HostRegistry& r){
    if(static_cast<unsigned>(ch)!=wire::channel||slot==0||slot>=max_peers)return false;
    auto bytes=wire::encode(r.snapshot());return !bytes.empty()&&b.send_to(slot,ch,bytes);
}
template<class Bus,class Channel> bool broadcast_last(Bus& b,Channel ch,const HostRegistry& r){
    if(static_cast<unsigned>(ch)!=wire::channel||!r.last_event())return false;
    auto bytes=wire::encode(*r.last_event());return !bytes.empty()&&b.broadcast(ch,bytes);
}
}
