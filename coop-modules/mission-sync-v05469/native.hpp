// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
#include "mission.hpp"
#include "activate.h"
#include "disc.h"
#include "po.h"
#include "savedata.h"
#include "sw.h"
#include "task.h"
#include "transition.h"
#include <map>
#include <string_view>

namespace slycoop::mission05469 {
inline constexpr std::array<int,5> objectives{1761,1762,1764,1766,1769};
inline constexpr int paris=2,episode=1,job=1760;
struct NativeView { Sample state{};std::array<const TASK*,5> local{};std::array<std::optional<Point>,3> anchors{};std::optional<Point> player; };
// Called AFTER native UpdateSw, on the owning main thread. No pointer is stored across frames.
// This is a conservative vertical slice, NOT a generic remote invocation of the task manager.
inline std::optional<NativeView> inspect(SW* sw) {
    if(!sw||sw!=g_psw||!g_fSavesReadOnly||!sw->serial||sw->filter!=paris||g_transition.iwrecCur!=paris
       ||g_transition.fPending||g_transition.fWipeReq||g_transition.wipes!=WIPES_Idle
       ||IepisodeCur()!=episode||!g_disc.FIsOpen()||std::string_view(g_disc.SzDisc())!="Europe v2.01 (SCES-52529)"
       ||!g_disc.AidPackages().empty()||g_disc.FCustomTasks()||g_taskmgr.fBusy)return {};
    JOB* j=sw->tasks.pjobCur;
    if(!j||j->oid!=job||j->fMission||j->nMode!=0)return {};
    NativeView v;v.state.serial=sw->serial;
    std::map<int,int> ordinary;
    for(const LO* lo:sw->mpcidaplo[0x85]) {
        auto* task=dynamic_cast<const TASK*>(lo);if(!task||task->oid<=0||task->nState< -1||task->nState>3)return {};
        auto it=std::find(objectives.begin(),objectives.end(),task->oid);
        if(it!=objectives.end()){
            const auto idx=static_cast<std::size_t>(it-objectives.begin());
            if(task->pjob!=j||v.local[idx]||task->fMission||task->nMode!=0)return {};
            // read-only reference, kept in this stack sample; normal API called with locally known ID only.
            v.local[idx]=task;
        } else if(!ordinary.emplace(task->oid,task->nState).second) return {};
    }
    for(auto* t:v.local)if(!t)return {};
    if(j->ptaskFirst!=v.local[0]||j->ptaskLast!=v.local[4])return {};
    // Reject a modified/ambiguous task chain, rather than asking hosts to send a task graph.
    for(std::size_t k=1;k<5;k++)if(std::find(v.local[k]->aptaskPrereq.begin(),v.local[k]->aptaskPrereq.end(),v.local[k-1])==v.local[k]->aptaskPrereq.end())return {};
    if(v.local[0]->nState<2)return {};
    auto code=[&](const TASK* t)->int{if(!t)return 0;for(int k=0;k<5;++k)if(t==v.local[k])return k+1;return -1;};
    const int cur=code(sw->tasks.ptaskCur),chk=code(sw->tasks.ptaskChk);if(cur<0||chk<0)return {};
    v.state.current=static_cast<std::uint8_t>(cur);v.state.checkpoint=static_cast<std::uint8_t>(chk);
    bool gap=false;for(int k=1;k<=3;k++){const int n=v.local[k]->nState;if(n>=2){if(gap)return {};v.state.stage++;}else gap=true;}
    v.state.done=v.local[4]->nState>=2;if(v.state.done&&v.state.stage!=3)return {};
    // Non-security fingerprint of ALL unrelated tasks. Not a game/file identifier, credential or integrity proof.
    U64 f=14695981039346656037ULL;auto mix=[&](U32 n){for(int i=0;i<4;i++){f^=(n>>(i*8))&255U;f*=1099511628211ULL;}};
    mix(469);mix(paris);mix(episode);mix(201);for(auto [id,n]:ordinary){mix(static_cast<U32>(id));mix(static_cast<U32>(n+1));}
    v.state.baseline=f?f:1;
    auto pos=[](const LO* o)->std::optional<Point>{if(!o||o->fRemoved||!o->fInWorld)return {};const auto p=PosLoWorld(o);Point v{p.x,p.y,p.z};if(!point_ok(v))return {};return v;};
    v.player=pos(PloPoCurrent(sw));
    for(std::size_t k=0;k<3;k++){
        // Exactly one local, world-authored interaction point (cid 0x23) is
        // present only while this dish is available. The cosmetic rig object can
        // be an alias or disabled before its first spin: never use its transform.
        const LO* anchor=nullptr;bool ambiguous=false;
        for(const auto& e:v.local[k+1]->aobje){
            if(e.oidA<=0||e.oidB!=-1||e.grf!=2||(e.iwrec!=-1&&e.iwrec!=paris))continue;
            const LO* o=PloFindSwObjectByOid(sw,e.oidA);
            if(!o||o->oid!=e.oidA||o->Cid()!=S3CID(0x23))continue;
            if(anchor&&anchor!=o){ambiguous=true;break;}anchor=o;
        }
        if(!ambiguous&&anchor){
            auto a=pos(anchor);
            if(a&&(a->x!=0||a->y!=0||a->z!=0))v.anchors[k]=a;
        }
    }
    return v;
}
// One ordinary checked task transition. Does not expose debug-complete-job, arbitrary
// states, forced writes, scripts, start-by-address, CRef or disk operations.
// The result is a REQUEST only; always re-read the native graph before telling peers it succeeded.
inline bool apply(SW* sw,const Sample& expected,std::uint8_t target){
    if(target==0||target>3||target!=expected.stage+1)return false;
    auto v=inspect(sw);if(!v||v->state!=expected||v->state.done||!v->player||v->local[target]->nState!=1)return false;
    return FRequestTaskStateOid(objectives[target],2);
}
} // namespace slycoop::mission05469
