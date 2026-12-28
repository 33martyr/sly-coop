// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "wire.hpp"
#include "../session-bus-v05469/session_bus.hpp"

namespace slycoop::life05469 {
namespace bus=slycoop::bus05469;
inline Scope scope_of(const bus::SessionContext& c){return {c.self.session,c.world,c.self.world_epoch};}
inline bool mission_peer(const bus::SessionContext& c,unsigned i){
    if(i>=slots||!c.peers[i])return false;
    const auto& p=c.peers[i];
    return p.identity.session==c.self.session&&p.identity.world_epoch==c.self.world_epoch&&p.identity.slot==i&&p.identity.generation&&(p.capabilities&bus::mission);
}
// The caller's ONE shared SessionBus owns roster and world_epoch, and one
// main-thread coordinator alone calls set_world() after NativeLoadObserver's
// new_load event. This adapter does not open sockets or independently advance it.
class HostBridge {
    Authority life_;
    bool aligned_{};
    bool roster(const bus::SessionContext& c){
        for(unsigned i=0;i<slots;i++)if(c.peers[i]&&!mission_peer(c,i))return false;
        for(unsigned i=0;i<slots;i++){
            const auto before=life_.view().members[i];
            const auto want=mission_peer(c,i)?c.peers[i].identity.generation:0;
            if(before.connected&&before.generation!=want)
                if(!life_.leave({c.self.session,static_cast<std::uint8_t>(i),before.generation,c.self.world_epoch}))return false;
            if(want&&!life_.view().members[i].connected)
                if(!life_.join(from_bus(c.peers[i].identity)))return false;
        }
        return mission_peer(c,0);
    }
public:
    Authority& authority(){return life_;} // ONLY main thread trusted local engine/mover authority
    const Authority& authority()const{return life_;}
    void disconnect(){*this=HostBridge{};}
    bool align(const bus::SessionContext& c,const NativeFrame& n,const NativeLoadObserver& confirm){
        if(!c.self||c.self.slot!=0||!valid(scope_of(c))||!mission_peer(c,0)||c.peers[0].identity!=c.self){life_.set_pause(transition);aligned_=false;return false;}
        if(n.transition_busy||!n.serial||n.serial!=confirm.serial()||n.world!=confirm.world()||n.world!=c.world){
            life_.set_pause(transition);
            if(life_.view().scope==scope_of(c)&&aligned_)roster(c);
            return false;
        }
        if(!life_.bind_world(scope_of(c),n)||!roster(c)){life_.set_pause(transition);aligned_=false;return false;}
        aligned_=true;return life_.observe(n);
    }
    bool can_publish(const bus::SessionContext& c)const{return aligned_&&scope_of(c)==life_.view().scope&&mission_peer(c,0);}
    Bytes publish(const bus::SessionContext& c)const{return can_publish(c)?encode(snapshot(life_.view())):Bytes{};}
    Result receive(const bus::SessionContext& c,const bus::Message& m){
        // No incoming host snapshots, relay, arbitrary native OID or script.
        // This consumes only mission-channel SCL1 submessages; other job payload
        // families can be handed to the corresponding host-owned validator.
        if(!can_publish(c)||m.channel!=bus::Channel::mission||m.world!=c.world||m.from.slot==0||!mission_peer(c,m.from.slot)||m.from!=c.peers[m.from.slot].identity||!is_lifecycle(m.data))return Result::stale;
        if(auto r=decode_intent(m.data))return life_.intent(from_bus(m.from),m.world,m.sequence,*r);
        if(auto r=decode_menu(m.data))return life_.menu_intent(from_bus(m.from),m.world,m.sequence,r->mission_epoch,r->open);
        return Result::invalid;
    }
};
class GuestBridge{
    Replica replica_;
    bus::Identity self_{};
    U32 world_{};
public:
    bool align(const bus::SessionContext& c,U32 observed_world,bool native_ready){
        if(!c.self||c.self.slot==0||c.self.slot>=slots||!mission_peer(c,c.self.slot)||!mission_peer(c,0)||c.peers[c.self.slot].identity!=c.self){
            disconnect();return false;
        }
        if(self_&&(self_.session!=c.self.session||self_.slot!=c.self.slot||self_.generation!=c.self.generation))replica_.disconnect();
        self_=c.self;world_=c.world;return replica_.scope(scope_of(c),observed_world,native_ready);
    }
    bool receive(const bus::SessionContext& c,const bus::Message& m){
        return self_==c.self&&world_==c.world&&m.channel==bus::Channel::mission&&m.from.slot==0&&mission_peer(c,0)&&m.from==c.peers[0].identity&&is_lifecycle(m.data)&&replica_.receive(from_bus(m.from),m.world,m.data);
    }
    const std::optional<Snapshot>& latest()const{return replica_.latest();}
    Bytes menu(bool open)const{
        const auto& s=latest();if(!self_||!s||self_.slot>=slots||s->players[self_.slot].generation!=self_.generation)return {};
        return encode(MenuIntent{s->mission_epoch,open});
    }
    Bytes hold(unsigned target=255,bool pressed=false)const{
        const auto& s=latest();if(!self_||!s||self_.slot>=slots||s->players[self_.slot].generation!=self_.generation)return {};
        if(!pressed)return encode(HoldIntent{s->mission_epoch,no_slot,0,false});
        if(s->paused||s->stage!=Stage::job||target>=slots||target==self_.slot||s->players[self_.slot].life!=Life::alive||s->players[target].life!=Life::down)return {};
        return encode(HoldIntent{s->mission_epoch,static_cast<std::uint8_t>(target),s->players[target].generation,true});
    }
    void disconnect(){replica_.disconnect();self_={};world_=0;}
};
// Satellite Sabotage's currently verified stock seam: the real Paris world is
// record 2 (room world ID 3), job 1760, task progression within current mission
// epoch. No packet authorizes starting an arbitrary job/warping/advancing task.
// The independent native SCM1 validator still must confirm its baseline and
// locally authored dish/interaction before an engine mutation is considered.
inline bool satellite_scope(const View& v,Scope room,U32 mission_epoch,U32 local_job){
    return v.scope==room&&v.scope.world==3&&v.mission_epoch==mission_epoch&&v.stage==Stage::job&&v.paused==running&&v.job==1760&&local_job==1760;
}
} // namespace slycoop::life05469
