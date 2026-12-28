// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "job_sync.hpp"
#include "../mission-sync-v05469/native.hpp"
#include "../lifecycle-v05469/native_lifecycle.hpp"

namespace slycoop::jobs12 {
struct NativeEvents{
    U32 serial{},job{};life::OutcomeTap outcome{};U32 loss_serial{},loss_job{};
    enum class Event{started,completed,ended};
    void job_event(SW* sw,JOB* j,Event e){
        if(!observe_enabled()||!sw||!sw->serial||!j||j->oid<=0||!g_fSavesReadOnly)return;
        if(serial!=sw->serial||job!=static_cast<U32>(j->oid)){serial=sw->serial;job=static_cast<U32>(j->oid);outcome={};outcome.job=job;}
        if(e==Event::started)outcome.started=true;
        if(e==Event::completed){outcome.completed=true;outcome.abandoned=false;}
        if(e==Event::ended&&!outcome.completed)outcome.abandoned=true;
    }
    void native_loss(SW* sw,LO* p){
        // Observes only the real local player's loss path. Never suppress the
        // engine's death event or write health/actor/controller state.
        if(!observe_enabled()||!sw||sw!=g_psw||!g_fSavesReadOnly||!p||PloPoCurrent(sw)!=p)return;
        loss_serial=sw->serial;loss_job=sw->tasks.pjobCur?life::native_id(sw->tasks.pjobCur->oid):0;
    }
    life::OutcomeTap peek(SW* sw)const{return sw&&serial==sw->serial?outcome:life::OutcomeTap{};}
    void consume(SW* sw){if(sw&&serial==sw->serial){outcome={};serial=job=0;}}
    bool loss_pending(SW* sw)const{return sw&&loss_serial&&sw->serial==loss_serial;}
    bool observed_restart(const life::NativeFrame& n)const{return loss_serial&&n.serial!=loss_serial&&loss_job&&n.job==loss_job;}
    void acknowledge_load(U32 current_serial){if(loss_serial&&current_serial!=loss_serial)loss_serial=loss_job=0;}
};
inline NativeEvents events{};
inline std::optional<Graph> native_graph(SW* sw){
    if(!life::stock_readonly(sw)||life::changing(sw)||g_taskmgr.fBusy)return {};
    Graph g{};g.episode=life::native_id(IepisodeCur());
    const JOB* j=sw->tasks.pjobCur;
    if(!j)return g;
    if(j->oid<=0||j->fMission)return {};
    g.job=life::native_id(j->oid);g.task=sw->tasks.ptaskCur?life::native_id(sw->tasks.ptaskCur->oid):0;
    g.checkpoint=sw->tasks.ptaskChk?life::native_id(sw->tasks.ptaskChk->oid):0;
    std::vector<const TASK*> tasks;
    // Observes ALL authored tasks of this loaded stock job, including cross-map
    // dependency placeholders if local engine actually defines them. No task
    // outside the verified local job receives a network-authorized operation.
    for(const LO* lo:sw->mpcidaplo[0x85]){
        auto* t=dynamic_cast<const TASK*>(lo);if(!t||t->pjob!=j)continue;
        if(t->oid<=0||t->nState< -1||t->nState>3||tasks.size()>=max_tasks)return {};
        tasks.push_back(t);
    }
    std::sort(tasks.begin(),tasks.end(),[](auto* a,auto* b){return a->oid<b->oid;});
    U64 h=14695981039346656037ULL;auto mix=[&](U32 n){for(unsigned k=0;k<4;++k){h^=(n>>(8*k))&255U;h*=1099511628211ULL;}};
    mix(469);mix(201);mix(g.episode);mix(g.job);mix(static_cast<U32>(sw->filter+1));
    mix(j->ptaskFirst?life::native_id(j->ptaskFirst->oid):0);mix(j->ptaskLast?life::native_id(j->ptaskLast->oid):0);
    for(const TASK* t:tasks){
        if(!g.rows.empty()&&g.rows.back().id==static_cast<U32>(t->oid))return {};
        g.rows.push_back({static_cast<U32>(t->oid),static_cast<std::uint8_t>(t->nState+1)});
        mix(static_cast<U32>(t->oid));mix(life::point_id(t->iwrec));mix(life::point_id(t->idChk));mix(life::point_id(t->oidPo));
        auto links=[&](const std::vector<TASK*>& edges){
            if(edges.size()>max_tasks)return false;
            std::vector<U32> ids;for(const TASK* x:edges){if(!x||x->oid<=0)return false;ids.push_back(static_cast<U32>(x->oid));}
            std::sort(ids.begin(),ids.end());mix(static_cast<U32>(ids.size()));for(U32 id:ids)mix(id);return true;
        };
        if(!links(t->aptaskPrereq)||!links(t->aptaskNext))return {};
    }
    if(!g.rows.empty())g.fingerprint=h?h:1;
    // Existing proven vertical slice uses ALL unrelated task states to reject
    // different episode progress. Generic catalogues remain observation-only.
    if(auto s=sat::inspect(sw)){g.baseline=s->state.baseline;g.dishes=s->state.stage;g.complete=s->state.done;}
    return valid_graph(g)?std::optional<Graph>(std::move(g)):std::nullopt;
}
}

