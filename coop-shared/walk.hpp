// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Tests only (S2COOP_TESTWALK=host|guest|both): a room that goes through a whole mission by itself. The steps are begun
// and finished the way the game's own scripts ask for it, by the player whose turn it is, and every second is written down.
#include "jobs.hpp"
#include "clock.h"
#include "joy.h"
#include "skipcut.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <vector>
void RequestTaskStartThere(SW* psw,int iwrec,OID oidTask);
extern uint16_t g_grfAutoplay;   // autoplay.cpp, joined to the pad
#if COOP_SLY3
bool FCardMessageShown3();
#else
bool FCardMessageActive();
#endif
namespace slycoop::walk {
using I32=std::int32_t;using U32=std::uint32_t;using U64=std::uint64_t;
struct Step{I32 oid;int state;bool here,exit;int world;};
#if COOP_SLY3
inline std::vector<Step> steps(SW* sw){std::vector<Step> v;const auto* j=g_tasks3.pjobCur;if(j)for(const auto& p:g_tasks3.atask)if(p&&p->pjob==j)
    v.push_back({p->oid,p->nState,p->iworld<0||p->iworld==sw->filter,p->ploExit!=nullptr,p->iworld});return v;}
inline I32 first(SW*,I32 job){for(const auto& j:g_tasks3.ajob)if(j&&j->oid==job&&j->ptaskFirst)return j->ptaskFirst->oid;return -1;}
inline void there(SW* sw,int world,I32 oid){RequestTaskStart(sw,world,oid);}
inline LO* place(SW*,I32 oid){for(const auto& p:g_tasks3.atask)if(p&&p->oid==oid)return p->ploShown;return nullptr;}
// The story as it is just before that mission: everything it needs is done.
inline bool ready_for(SW* sw,I32 job){
    TASK3* f=nullptr;for(const auto& j:g_tasks3.ajob)if(j&&j->oid==job)f=j->ptaskFirst;if(!f)return false;
    std::unordered_map<I32,int> want;std::vector<TASK3*> todo{f};want[f->oid]=1;
    while(!todo.empty()){auto* t=todo.back();todo.pop_back();for(auto* p:t->aprereq)if(!want.contains(p->oid)){want[p->oid]=3;todo.push_back(p);}}
    for(const auto& p:g_tasks3.atask)if(p&&p->pjob&&p->pjob->oid==job&&p.get()!=f)want[p->oid]=0;
    jobs::take(sw,want,-1,-1);std::fprintf(stderr,"[Walk] before %d: %zu steps set\n",job,want.size());return true;
}
inline int where(SW*,I32 oid){for(const auto& p:g_tasks3.atask)if(p&&p->oid==oid)return p->iworld;return -1;}
#else
inline std::vector<Step> steps(SW* sw){std::vector<Step> v;const auto* j=sw->tasks.pjobCur;if(j)for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo);p&&p->pjob==j)
    v.push_back({p->oid,p->nState,!p->fMission,false,jobs::map_of(p)});return v;}
inline I32 first(SW* sw,I32 job){for(LO* lo:sw->mpcidaplo[0x84])if(auto* j=dynamic_cast<JOB*>(lo);j&&j->oid==job&&j->ptaskFirst)return j->ptaskFirst->oid;return -1;}
inline void there(SW* sw,int world,I32 oid){RequestTaskStartThere(sw,world,oid);}
inline LO* place(SW* sw,I32 oid){for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo);p&&p->oid==oid)return p->ploShown;return nullptr;}
inline bool ready_for(SW*,I32){return false;}   // the game's own --map-state does it
inline int where(SW* sw,I32 oid){for(LO* lo:sw->mpcidaplo[0x85])if(auto* p=dynamic_cast<TASK*>(lo);p&&p->oid==oid)return p->fMission?jobs::map_of(p):-1;return -1;}
#endif
struct Seen{U64 at{};int asked{};};
inline std::map<I32,Seen> seen;inline U64 actAt=0,logAt=0,beginAt=0,frameAt=0;inline int inJob=-1,frames=0,slow=0;inline U64 worst=0;
inline const char* mode(){static const char* t=std::getenv("S2COOP_TESTWALK");return t;}
inline int env(const char* n,int d){const char* p=std::getenv(n);return p?std::atoi(p):d;}
// Pages and calls that wait for a button are answered, as a player would.
inline int circle=0;   // frames left of pressing Circle beside a mission's place
inline void answer(){
#if COOP_SLY3
    const bool card=FCardMessageShown3();const uint16_t yes=BTN_Select;
#else
    const bool card=FCardMessageActive();const uint16_t yes=BTN_Square;
#endif
    static unsigned n=0;if(!card&&!FCutsceneActive()){n=0;if(circle)--circle;g_grfAutoplay=circle&&circle%20<4?uint16_t(BTN_Circle):0;return;}
    ++n;g_grfAutoplay=n>60&&n%45<5?(card?yes:uint16_t(BTN_Cross)):0;
}
inline void frame(U64 now){if(!mode())return;answer();if(frameAt){const U64 d=now-frameAt;++frames;worst=std::max(worst,d);slow+=d>34;}frameAt=now;}
inline void step(SW* sw,unsigned self,unsigned friends,bool shared,bool quiet,U64 now){
    if(!mode()||!sw)return;
    const I32 job=jobs::job(sw),task=jobs::task(sw);const auto v=steps(sw);
    if(now-logAt>=1000){logAt=now;std::fprintf(stderr,"[Walk] ms=%llu slot=%u world=%d job=%d task=%d quiet=%d end=%d shared=%d friends=%u po=%x pad=%x frames=%d worst=%llu slow=%d scene=%d open:",static_cast<unsigned long long>(now),self,int(sw->filter),job,task,int(quiet),int(jobs::ending(sw)),int(shared),friends,PloPoCurrent(sw)?unsigned(PloPoCurrent(sw)->Cid()):0u,unsigned(g_grfjoyt),frames,static_cast<unsigned long long>(worst),slow,int(FCutsceneActive()));
        frames=slow=0;worst=0;for(const auto& s:v)if(s.state==1)std::fprintf(stderr," %d%s",s.oid,s.here?"":"x");std::fprintf(stderr,"\n");}
    static const bool alone=std::getenv("S2COOP_TESTWALK_ALONE")!=nullptr;   // the same way with nobody else, to compare
    static U64 failAt=0;if(!jobs::failed(sw))failAt=0;else if(!failAt)failAt=now;else if(now-failAt>2500&&quiet){failAt=0;std::fprintf(stderr,"[Walk] slot=%u failed, tries again\n",self);jobs::again(sw);return;}
    if((!friends&&!alone)||!quiet||jobs::ending(sw)){return;}
    static const int wait=env("S2COOP_TESTWALK_MS",2500);static const I32 want=env("S2COOP_TESTWALK_JOB",-1);
    if(job<0){
        // The episode is over and its chooser shows: the host picks the next one ("WORLD:STEP").
        if(static const char* next=std::getenv("S2COOP_TESTWALK_NEXT");next&&!self&&inJob>=0&&sw->filter<2){static U64 at=0;int w=0,oid=0;if(!at)at=now;else if(now-at>6000&&std::sscanf(next,"%d:%d",&w,&oid)==2){at=now+60000;std::fprintf(stderr,"[Walk] host picks world %d step %d\n",w,oid);there(sw,w,oid);}return;}
        if(inJob<0&&!self&&want>0){if(!beginAt)beginAt=now+2500;if(now>=beginAt){beginAt=now+20000;const I32 f=first(sw,want);
            if(ready_for(sw,want)){there(sw,std::max(2,where(sw,f)),f);return;}
            // The mission's own place in the map, as a player who walks there: some openings wait for the thief to stand on it.
            bool put=false;if(LO* at=place(sw,f);at&&at->fInWorld)if(LO* me=PloPoCurrent(sw)){
#if !COOP_SLY3
                // Each thief has a place of their own kind: 17472 Sly, 28271 Murray, 28072 Bentley.
                const int who=at->oid==28271?9:at->oid==28072?8:7;
                if(me->oid!=who)if(LO* p=PloFindSwObjectByOid(sw,who)){if(!p->fInWorld)AddLo(sw,p);EnablePo(sw,p,1);beginAt=now+1500;std::fprintf(stderr,"[Walk] plays as %d\n",who);return;}
#endif
                TeleportActor(me,at);put=true;}
            if(put){std::fprintf(stderr,"[Walk] stands at the place of %d (step %d)\n",want,f);beginAt=now+3500;circle=150;static int tries=0;if(++tries<=2)return;}
            beginAt=now+20000;const int w=where(sw,f);if(w>=0&&w!=sw->filter){std::fprintf(stderr,"[Walk] begins %d with %d in world %d\n",want,f,w);there(sw,w,f);return;}std::fprintf(stderr,"[Walk] begins %d with %d: %d\n",want,f,int(FRequestTaskStateOid(f,4)));}}
        return;
    }
    if(inJob!=job){inJob=job;seen.clear();actAt=now;}
    static U32 serial=0;if(serial!=sw->serial){serial=sw->serial;actAt=now+800;return;}   // nobody plays in the first moment of a map
    if(now<actAt)return;
    if(now-actAt<700)return;
    static U64 sceneAt=0;if(!FCutsceneActive()||(g_grfjoyt&2))sceneAt=0;else{if(!sceneAt)sceneAt=now;if(now-sceneAt<15000)return;}   // a player does nothing during a scene
    const bool both=!std::strcmp(mode(),"both"),mine=both||(self==0)==!std::strcmp(mode(),"host");
    for(const auto& s:v){
        if(s.state!=1){seen.erase(s.oid);continue;}
        auto& e=seen[s.oid];if(!e.at)e.at=now;
        const bool turn=mine&&(!both||(unsigned(s.oid)&1u)==(self?1u:0u));const U64 late=turn?0:mine?6000:20000;
        const U64 been=now-e.at;
        if(!s.here){   // the way to another map: the game's own exit gets its chance, then the host goes there
            if(self||been<U64(wait)+9000||e.asked>1)continue;++e.asked;e.at=now;actAt=now+4000;
            if(s.world>=0){std::fprintf(stderr,"[Walk] slot=%u step %d waits in world %d: goes there\n",self,s.oid,s.world);there(sw,s.world,s.oid);}
            return;
        }
        const bool busy=task>0&&task!=s.oid&&std::any_of(v.begin(),v.end(),[&](const Step& o){return o.oid==task&&o.state==1&&o.here;});
        if(busy)continue;   // one thing at a time
        static const bool only=std::getenv("S2COOP_TESTWALK_NOBEGIN")!=nullptr;   // steps are only finished, as in a mission whose scenes begin them
        if(!only&&!e.asked&&task!=s.oid&&been>=600+late){e.asked=1;actAt=now;std::fprintf(stderr,"[Walk] slot=%u begins step %d\n",self,s.oid);(void)FRequestTaskStateOid(s.oid,4);return;}
        if(been>=U64(wait)+late&&e.asked<8){e.asked=std::max(e.asked,1)+1;e.at=now-U64(wait)-late+1500;actAt=now;std::fprintf(stderr,"[Walk] slot=%u finishes step %d (pad %x)\n",self,s.oid,unsigned(g_grfjoyt));(void)FRequestTaskStateOid(s.oid,2);return;}
    }
}
}
