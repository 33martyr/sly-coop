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
#include <cstring>
#include <unordered_map>
void RequestTaskStartThere(SW* psw,int iwrec,OID oidTask);   // transition.cpp
bool FDebugCompleteJob();   // task.cpp
#if !COOP_SLY3
extern std::unordered_map<int,int> g_mpoidiwrecTask;   // brx.cpp: the first map of a step that is not in this one
#endif
#if COOP_SLY3
#include "game/task3.h"
#endif
namespace slycoop::jobs {
using I32=std::int32_t;
#if COOP_SLY3
inline I32 job(SW*){return g_tasks3.pjobCur?g_tasks3.pjobCur->oid:-1;}
inline I32 task(SW*){return g_tasks3.ptaskActive?g_tasks3.ptaskActive->oid:-1;}
// A finished mission shows its stamp, then starts the step that leads out of it: only its own game may do that step.
// "Job failed" too: the end of a mission that arrives behind that screen is lost.
inline bool ending(SW*){for(const auto& j:g_tasks3.ajob)if(j&&j->nEnd!=0)return true;return false;}
inline bool failed(SW*){for(const auto& j:g_tasks3.ajob)if(j&&j->nEnd==7)return true;return false;}   // "press X to try again"
// An open step of the running mission that is played in another map: -1 when it has none there.
inline I32 step_in(SW*,int world){const auto* j=g_tasks3.pjobCur;if(j)for(const auto& p:g_tasks3.atask)if(p&&p->pjob==j&&p->nState==1&&p->iworld==world)return p->oid;return -1;}
inline bool any_open(SW*){const auto* j=g_tasks3.pjobCur;if(j)for(const auto& p:g_tasks3.atask)if(p&&p->pjob==j&&p->nState==1)return true;return false;}
inline int world_of(const std::uint8_t* chk){return IworldOfChk(chk);}
inline I32 last(SW*){const auto* j=g_tasks3.pjobCur;return j&&j->ptaskLast?j->ptaskLast->oid:-1;}
// The running mission closes as won: its last step is set done with everything before it.
inline void win(SW*){auto* j=g_tasks3.pjobCur;if(j&&j->ptaskLast)QueueTaskRequest3(1,j->ptaskLast,2,0,nullptr);}
inline I32 queued(){return g_gametasks3.fQueued?g_gametasks3.oidTask:-1;}   // the step the next map starts with
inline void start_there(SW* sw,int world,I32 oid){RequestTaskStart(sw,world,oid);}
// A mission that is being won here: its stamp shows.
inline bool won(SW*){for(const auto& j:g_tasks3.ajob)if(j&&(j->nEnd==1||j->nEnd==2))return true;return false;}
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
inline bool failed(SW*){return false;}
inline bool ending(SW* sw){for(LO* lo:sw->mpcidaplo[0x84])if(auto* j=dynamic_cast<JOB*>(lo);j&&j->nSeq)return true;return false;}
inline int map_of(const TASK* p){if(p->iwrec>=0)return p->iwrec;const auto i=g_mpoidiwrecTask.find(p->oid);return i==g_mpoidiwrecTask.end()?-1:i->second;}
inline I32 step_in(SW* sw,int world){const auto* j=sw?sw->tasks.pjobCur:nullptr;if(j)for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo);p&&p->pjob==j&&p->nState==1&&p->fMission&&map_of(p)==world)return p->oid;return -1;}
inline bool any_open(SW* sw){const auto* j=sw?sw->tasks.pjobCur:nullptr;if(j)for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo);p&&p->pjob==j&&p->nState==1)return true;return false;}
inline I32 last(SW* sw){const auto* j=sw?sw->tasks.pjobCur:nullptr;return j&&j->ptaskLast?j->ptaskLast->oid:-1;}
inline int world_of(const std::uint8_t* chk){
    // The game holds two records for the same map when their words 2 and 14 give the same together.
    const auto key=[](const std::uint8_t* b){std::uint32_t x,y;std::memcpy(&x,b+8,4);std::memcpy(&y,b+56,4);return x^y;};
    int n=0,at=-1;for(const auto& w:AwrecWorlds()){if(key(w.abRecord)==key(chk))at=n;++n;}return at;
}
inline void win(SW*){(void)FDebugCompleteJob();}
inline I32 queued(){return g_taskmgr.oidQueued;}
inline void start_there(SW* sw,int world,I32 oid){RequestTaskStartThere(sw,world,oid);}
inline bool won(SW* sw){return ending(sw);}
inline bool busy(){return g_taskmgr.fBusy;}
inline bool unpaused(){return g_gamepause.c84==0;}
template<class F> void each(SW* sw,F f){for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo);p&&p->oid>0&&p->nState>=-1&&p->nState<=3)f(p->oid,p->nState);}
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
