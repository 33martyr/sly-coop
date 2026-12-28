// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Actual native adapter. Include only in a private exact SafeHouse 0.5.469 source build.
// NativePuppet::contact_stamp() currently returns nullopt. We deliberately refuse gameplay until it changes
// after an independently verified real opposing-contact test. No fallback to a visual/diagnostic root.
#include "contact_policy.hpp"
#include "native_puppet.hpp"
#include "activate.h"
#include "clock.h"
#include "po.h"
#include "savedata.h"
#include "sw.h"
#include "transition.h"

namespace opensly::sharedworld::puppet_contact {
class Resolver {
    SW* world_{};
    Gate gate_{};
    sb::Identity host_identity_{};
    const sb::SessionContext* live_{}; // actual HostBus/Core::context() object; valid only on the game thread
    const pp::Roster* roster_{};
    Verdict last_{Verdict::wrong_context};
    bool native_world()const noexcept {
        return world_&&world_==g_psw&&gate_.valid()&&world_->serial==gate_.native_serial&&g_fSavesReadOnly&&
            !g_transition.fPending&&world_->filter>=0&&world_->filter==g_transition.iwrecCur&&
            U32(world_->filter)+1==gate_.context.world&&g_clock.dt>0;
    }
    bool live_host()const noexcept {
        return live_&&bool(live_->self)&&live_->self==host_identity_&&live_->self.slot==0&&live_->self.session==gate_.context.session&&
            live_->self.world_epoch==gate_.context.world_epoch&&live_->world==gate_.context.world&&
            live_->peers[0].identity==live_->self;
    }
public:
    // Rebind after bus poll and host-native physics, with the exact current fixed host tick.
    // The coordinator owns both referenced objects; reset BEFORE destroying them or the old native world.
    bool bind(SW* sw,const sb::SessionContext& live,const pp::Roster& roster,U64 hostTick)noexcept{
        reset();
        if(!sw||sw!=g_psw||!live.self||live.self.slot!=0||!hostTick)return false;
        world_=sw;gate_={{live.self.session,live.self.world_epoch,live.world},sw->serial,hostTick};
        host_identity_=live.self;live_=&live;roster_=&roster;
        if(!native_world()||!live_host()){reset();return false;}
        return true;
    }
    void reset()noexcept{world_=nullptr;gate_={};host_identity_={};live_=nullptr;roster_=nullptr;last_=Verdict::wrong_context;}
    Verdict last_rejection()const noexcept{return last_;}
    bool resolve(const Request& req,Peer actor,ContactWitness& out)noexcept{
        // Never leak/reuse a previous successful witness on a failing call.
        out={};last_=Verdict::wrong_context;
        try{
            if(!native_world()||!live_host()||!roster_)return false;
            last_=preliminary(*live_,gate_,req,actor);
            if(last_!=Verdict::approved)return false;
            const auto pid=puppet_id(actual_bus_peer(gate_.context,actor));
            // READ-ONLY lookup. No creation, enable, pose update, controller mutation or ensure() on a request.
            const auto* puppet=roster_->find(world_,pid);
            if(!puppet){last_=Verdict::no_handle;return false;}
            auto h=puppet->handle(world_,pid);
            if(!h){last_=Verdict::no_handle;return false;}
            auto stamp=puppet->contact_stamp(world_,pid,gate_.host_tick);
            auto approved=approve(*live_,gate_,req,actor,h,stamp);last_=approved.verdict;
            if(!approved)return false;
            // Belt and braces: revalidate local object ownership and actual live native context. A stale
            // pointer can't pass just because it had a valid identity in an earlier pose sample.
            if(!native_world()||!live_host()){last_=Verdict::wrong_context;return false;}
            const ALO* raw=h->local_native_root;LO* owned=nullptr;
            for(const auto& item:world_->aploAll)if(item.get()==raw){owned=item.get();break;}
            if(!owned||owned==PloPoCurrent(world_)||owned->oid!=h->root_oid||!owned->fInWorld||owned->fRemoved||
               !FLoActive(owned)||!FCidDerivedFrom(owned->Cid(),S3CID(0x30))||h->detached_controller->plo!=owned){
                last_=Verdict::wrong_handle;return false;
            }
            const auto at=PosLoWorld(owned);
            const auto& root=stamp->root;
            const auto delta=at-glm::vec3(float(root.x),float(root.y),float(root.z));
            const float distance=glm::length(delta);
            if(!std::isfinite(distance)||distance>0.04f){last_=Verdict::wrong_stamp;return false;}
            // Source-specific output: native owned actor ONLY. No caller/marker supplied position or radius.
            // NativeHost subsequently checks the exact target through FPickupTouched and revalidates
            // this witness on commit; even a valid solid-contact capability alone awards nothing.
            out.context=gate_.context;out.peer=actor;out.native_serial=gate_.native_serial;
            out.host_tick=gate_.host_tick;out.action_stamp=approved.action_stamp;
            out.source=ContactSource::native_owned_actor;out.native_owned_actor=owned;
            out.solid_contact_verified=true;out.geometry_current=true;out.grounded=true;
            last_=Verdict::approved;return true;
        }catch(...){out={};last_=Verdict::wrong_stamp;return false;}
    }
    static bool callback(void* user,const Request& req,Peer actor,ContactWitness& out)noexcept{
        out={};return user&&static_cast<Resolver*>(user)->resolve(req,actor,out);
    }
};
}
