// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The missions of both games behind one face: a job is made of steps (tasks) with a state:
// -1 none, 0 locked, 1 available, 2 done, 3 done and closed (4 asks the engine to start it).
#include "engine.hpp"
#include "sw.h"
#include "task.h"
#include "transition.h"
#include "savedata.h"
#include "ai.h"
#include <cstdint>
#include <unordered_map>
#if COOP_SLY3
#include "game/task3.h"
#endif
namespace slycoop::jobs {
using I32=std::int32_t;
#if COOP_SLY3
inline I32 job(SW*){return g_tasks3.pjobCur?g_tasks3.pjobCur->oid:-1;}
inline I32 task(SW*){return g_tasks3.ptaskActive?g_tasks3.ptaskActive->oid:-1;}
// A finished mission shows its stamp, then starts the step that leads out of it: only its own game may do that step.
inline bool ending(SW*){for(const auto& j:g_tasks3.ajob)if(j&&(j->nEnd==1||j->nEnd==2||j->nEnd==8))return true;return false;}
inline bool busy(){return g_tasks3.fBusy;}
inline bool unpaused(){return true;}   // c84 only stops the guards; Sly 3 missions keep it on in normal play
template<class F> void each(SW*,F f){for(const auto& p:g_tasks3.atask)if(p&&p->oid>0&&p->nState>=-1&&p->nState<=3)f(p->oid,p->nState);}
// The mission again from its last checkpoint, as after losing.
inline void again(SW* sw){
    const I32 at=g_gametasks3.oidChk>0?g_gametasks3.oidChk:task(sw);if(at>0)RequestTaskStart(sw,sw->filter,at);
}
inline void take(SW* sw,const std::unordered_map<I32,int>& want,I32 job,I32 task){
    const auto num=[](const std::vector<std::int16_t>& k,int v){if(!k.empty()){CRef c;c.SetS32(v);FSetProgressKey(k,c);}};
    const auto flag=[](const std::vector<std::int16_t>& k,bool v){if(!k.empty()){CRef c;c.SetBool(v);FSetProgressKey(k,c);}};
    (void)sw;
    for(const auto& p:g_tasks3.atask)if(p)if(auto i=want.find(p->oid);i!=want.end()){
        const int n=i->second<0?0:i->second;num(p->akeyState,n);flag(p->akeyDoneBool,n>=2);flag(p->akeyAbandoned,false);num(p->akeyDone,n>=2);num(p->akeyActivated,n>=2);
    }
    for(const auto& j:g_tasks3.ajob)if(j&&j->ptaskLast)if(auto i=want.find(j->ptaskLast->oid);i!=want.end())flag(j->akeyDoneBool,i->second>=2);
    g_gametasks3.oidJob=job;g_gametasks3.oidTask=task;g_gametasks3.oidChk=task;g_gametasks3.fQueued=false;
}
#else
inline I32 job(SW* sw){return sw&&sw->tasks.pjobCur?sw->tasks.pjobCur->oid:-1;}
inline I32 task(SW* sw){return sw&&sw->tasks.ptaskCur?sw->tasks.ptaskCur->oid:-1;}
inline bool ending(SW* sw){for(LO* lo:sw->mpcidaplo[0x84])if(auto* j=dynamic_cast<JOB*>(lo);j&&j->nSeq)return true;return false;}
inline bool busy(){return g_taskmgr.fBusy;}
inline bool unpaused(){return g_gamepause.c84==0;}
template<class F> void each(SW* sw,F f){for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo);p&&p->oid>0&&!p->fMission&&p->nState>=-1&&p->nState<=3)f(p->oid,p->nState);}
inline void again(SW* sw){if(sw->tasks.pjobCur)RestartJobAtCheckpoint(sw,sw->tasks.pjobCur);}
inline void take(SW* sw,const std::unordered_map<I32,int>& want,I32 job,I32 task){
    const auto num=[](const PROGREF& p,int v){if(p.F()){CRef c;c.SetS32(v);FSetProgressKey(p.akey,c);}};
    const auto flag=[](const PROGREF& p,bool v){if(p.F()){CRef c;c.SetBool(v);FSetProgressKey(p.akey,c);}};
    for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo))if(auto i=want.find(p->oid);i!=want.end()){
        const int n=i->second<0?0:i->second;num(p->prE0,n);flag(p->prD8,n>=2);flag(p->prE8,false);num(p->prD0,n>=2);num(p->prC8,n>=2);
    }
    for(LO* lo:sw->mpcidaplo[0x84])if(auto* j=dynamic_cast<JOB*>(lo);j&&j->ptaskLast)if(auto i=want.find(j->ptaskLast->oid);i!=want.end())flag(j->prD8,i->second>=2);
    g_taskmgr.oidJob=job;g_taskmgr.oidTask=task;g_taskmgr.oidQueued=-1;
}
#endif
}
