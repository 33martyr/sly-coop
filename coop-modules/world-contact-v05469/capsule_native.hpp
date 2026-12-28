// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Private source-only native integration with actual R12 Runtime and exact native pickup/terrain types.
// Must run AFTER host native physics. NO game execution, default capability changes, or arbitrary coordinate writes.
#include "capsule_policy.hpp"
#include "../session-runtime-v05469/runtime.hpp"
#include "clock.h"
#include "savedata.h"

namespace opensly::sharedworld::capsule_contact {
inline mo::Hit native_reach(SW* sw,U32 serial,const Probe& p,LO* exact_target){
    mo::Hit fail;fail.valid=false;
    if(!sw||sw!=g_psw||sw->serial!=serial||!mo::live_world(sw,serial)||!exact_target||
       !mo::valid_shape(p.ray_shape)||!mo::bounded(p.ray_start)||!mo::bounded(p.ray_start+p.ray_delta)||
       g_physw.apoxaActive.empty()||g_physw.apoxaActive.size()>8192)return fail;
    const auto* local=mo::local_sly(sw,serial);if(!local)return fail;
    const auto host=mo::v3(PosLoWorld(const_cast<LO*>(local)));
    if(!mo::bounded(host)||mo::norm(p.ray_start-host)>2500.||mo::norm(p.ray_start+p.ray_delta-host)>2500.)return fail;
    mo::Hit result;unsigned boxes=0,entries=0,nodeFuel=40000;
    // Query the actual locally active collision records, not just the static motor terrain. This also
    // refuses unsupported/unknown moving solids rather than treating a closed moving door as empty.
    for(const auto* box:g_physw.apoxaActive){
        if(!box||++boxes>8192)return fail;
        const auto mn=mo::v3(box->posMin),mx=mo::v3(box->posMax);
        if(!mo::finite(mn)||!mo::finite(mx)||mn.x>mx.x||mn.y>mx.y||mn.z>mx.z)return fail;
        if(!mo::touches_box(p.ray_start,p.ray_start+p.ray_delta,p.ray_shape,mn,mx))continue;
        for(const auto* entry:box->apsoe){
            if(++entries>512)return fail;
            if(!entry||!entry->palo)return fail;
            // Native sensor-only entry has f48, matching the motor's collision filter.
            if(entry->f48||!entry->palo->fInWorld||entry->palo->fRemoved)continue;
            if(entry->palo==exact_target)continue; // only the locally resolved target; never an OID guessed by the guest
            // R12 sweep_entry treats unsupported solids as empty for its own motor; a pickup witness may not.
            if(entry->bsp.abspn.empty()&&(!entry->f49||!entry->pxf))return fail;
            auto h=mo::sweep_entry(*entry,p.ray_start,p.ray_delta,p.ray_shape,nodeFuel);
            if(!h.valid||!nodeFuel)return fail;
            mo::earliest(result,h);
            if(result.hit||result.embedded)return result; // no uncertain obstacle may pass
        }
    }
    return result;
}
class Resolver {
    mo::Runtime* runtime_{};
    SW* world_{};
    Gate gate_{};sb::Identity host_{};
    Verdict last_{Verdict::disabled};
    bool still_host()const noexcept{
        if(!runtime_||!world_||world_!=g_psw||!gate_.valid()||world_->serial!=gate_.native_serial||
           !g_fSavesReadOnly||g_transition.fPending||g_clock.dt<=0||!runtime_->room_host()||
           !runtime_->native_ready(gate_.context.world,gate_.native_serial)||runtime_->host_tick()!=gate_.host_tick)return false;
        const auto* c=runtime_->context();
        return c&&c->self==host_&&c->self.slot==0&&c->world==gate_.context.world&&c->self.world_epoch==gate_.context.world_epoch;
    }
public:
    bool bind(mo::Runtime& runtime,SW* world,bool explicitCapsuleExperiment)noexcept{
        reset();
        if(!explicitCapsuleExperiment||!world||world!=g_psw||!runtime.room_host())return false;
        auto* ctx=runtime.context();if(!ctx||!ctx->self||ctx->self.slot!=0)return false;
        runtime_=&runtime;world_=world;host_=ctx->self;gate_={{ctx->self.session,ctx->self.world_epoch,ctx->world},world->serial,runtime.host_tick(),explicitCapsuleExperiment};
        if(!still_host()){reset();return false;}return true;
    }
    void reset()noexcept{runtime_=nullptr;world_=nullptr;gate_={};host_={};last_=Verdict::disabled;}
    Verdict last()const noexcept{return last_;}
    bool resolve(const Request& q,Peer p,ContactWitness& out)noexcept{
        out={};last_=Verdict::wrong_context;
        try{
            if(!still_host())return false;
            const auto* ctx=runtime_->context();
            last_=preliminary(*ctx,gate_,q,p);if(last_!=Verdict::approved)return false;
            // Body is the host simulation output. puppet_root is a visual receipt and is used only
            // as a consistency veto; even a forged matching visual sample cannot move the real canonical body.
            auto body=runtime_->canonical_body(p.slot);auto observed=runtime_->puppet_root(p.slot);
            auto clue=read_native_clue(world_,gate_.context,gate_.native_serial,q.target);
            auto candidate=plan(*ctx,gate_,q,p,body,observed,clue);last_=candidate.verdict;
            if(!candidate||!clue||!still_host())return false;
            auto result=native_reach(world_,gate_.native_serial,*candidate.probe,clue->local_model);
            auto allowed=authorize(candidate,result);
            if(!allowed||!still_host()){last_=Verdict::blocked;return false;}
            out=*allowed;last_=Verdict::approved;return true;
        }catch(...){out={};last_=Verdict::blocked;return false;}
    }
    static bool callback(void* user,const Request& req,Peer actor,ContactWitness& out)noexcept{
        out={};return user&&static_cast<Resolver*>(user)->resolve(req,actor,out);
    }
};
}
