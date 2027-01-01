// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Player combat for both games. A friend's body is solid here, so this game's own attacks touch it like any other
// thing; the touch is passed to the friend's game, whose own damage code answers it. The host's PvP switch rules.
#include "engine.hpp"
#include "bodies.hpp"
#include "fight_wire.hpp"
#include "card.hpp"
#include "session-runtime-v05469/runtime.hpp"
#include "actor.h"
#include "aihit.h"
#include "damage.h"
#include "guard.h"
#include "projectile.h"
#include "so.h"
#include "skipcut.h"
#include "menu.h"
#include "joy.h"
#include "stepphys.h"
LO* PloProjectileLauncher(LO* plo);
int OpenDualBlow(const LO* ploSender,const LO* ploVictim);   // sly.cpp
namespace slycoop::fight {
namespace mo=slycoop::motor05469;
inline bool pvp=false;                               // the host's switch, as this game last heard it
inline bool chase=false,may=false;inline int role=0;  // Cops & Robbers: a round runs, this player may hit; 1 police, 2 robber
inline auto& bodies=slycoop::body::roots;            // the solid bodies of friends (owned by the puppets)
inline std::vector<Hit> waiting;                     // struck here, not sent yet
inline U16 serial=0;inline unsigned struck=0,taken=0;
inline std::array<U64,max_slots> again{};            // a body cannot be struck twice by one swing
inline Seen seen;
inline int slot_of(const LO* p){if(p)for(unsigned i=0;i<max_slots;++i)if(bodies[i]==p)return int(i);return -1;}
// The local player struck with their own body or gadget, or threw what struck.
inline bool mine(LO* sender){
    LO* me=PloPoCurrent(g_psw);if(!me||!sender)return false;
    for(LO* p=sender;p;p=p->paloParent)if(p==me)return true;
    LO* by=PloProjectileLauncher(sender);for(LO* p=by;p;p=p->paloParent)if(p==me)return true;
    return false;
}
// From the engine's contact offer. False: the contact ends here (nothing breaks, nobody is hurt).
inline bool touched(LO* receiver,CTMSG* m){
    const int slot=slot_of(receiver);if(slot<0)return true;
    if(!mine(m->ploSender)){
        static std::array<int,16> told{};static unsigned n=0;const int cid=m->ploSender?m->ploSender->Cid():-1;
        if(n<told.size()&&std::find(told.begin(),told.begin()+n,cid)==told.begin()+n){told[n++]=cid;std::fprintf(stderr,"[Fight] class 0x%X touches a friend, kind 0x%X: not a player's hit\n",cid,m->grfFilter);}
        return false;
    }
    if((chase?!may:!pvp)||!m->nState)return false;
    if(OpenDualBlow(m->ploSender,receiver)==-1)return false;   // a roll, or this swing struck them already
    const U64 now=mo::bus::steady_ms();if(now<again[unsigned(slot)])return false;
    again[unsigned(slot)]=now+250;
    const glm::vec3 from=PosLoWorld(PloPoCurrent(g_psw)),to=PosLoWorld(receiver);glm::vec3 d(to.x-from.x,to.y-from.y,0.f);
    const float l=glm::length(d);d=l<1.f?glm::vec3(1,0,0):d/l;const U8 power=power_of(m->nState);
    const float push=power>10?800.f:450.f,up=power>10?800.f:520.f;   // light: a stumble; heavy: thrown
    waiting.push_back({U8(slot),++serial?serial:++serial,power,d.x*push,d.y*push,up});++struck;
    std::fprintf(stderr,"[Fight] strikes slot=%d kind=0x%X state=%d power=%u\n",slot,m->grfFilter,m->nState,power);
    return true;   // the engine goes on as for any accepted hit: the sound, the sparks, the swing's follow-up
}
inline bool can_be_hit(ACTOR* a){return a&&a->palo&&a->palo->fInWorld&&!FCutsceneActive()&&!g_transition.fPending&&g_transition.wipes==WIPES_Idle&&NPoEnabled(a->palo)==1;}
inline void receive(const Hit& v,U8 from,U8 self){
    if(v.target!=self||!seen.fresh(from,v.serial))return;
    LO* me=PloPoCurrent(g_psw);ACTOR* a=me?PactorFromLo(me):nullptr;
    if(chase){   // a catch hurts nobody: a push, and the host counts it
        if(!role||!can_be_hit(a))return;if(auto* p=dynamic_cast<ALO*>(me))SetAloVelocityTo(p,glm::vec3(v.x*.6f,v.y*.6f,v.z*.6f));std::fprintf(stderr,"[Fight] caught by slot=%u\n",from);return;}
    if(!pvp||!can_be_hit(a))return;
    CTMSG m;m.grfFilter=0x200;m.nState=-int(v.power);m.vec=glm::vec3(v.x,v.y,v.z);m.pos=PosLoWorld(me);m.ploReceiver=me;
    m.ploSender=nullptr;const int before=a->dmg.pcount?*a->dmg.pcount:-1;
    const bool took=FAcceptDamage(a,&m);if(took)++taken;if(took&&before>0&&a->dmg.pcount&&*a->dmg.pcount<=0&&from<max_slots)card::more(card::mine.by[from]);
    std::fprintf(stderr,"[Fight] hit by slot=%u power=%u: %s, health %d -> %d\n",from,v.power,took?"taken":"shrugged off",before,a->dmg.pcount?*a->dmg.pcount:-1);
}
// L2 held: face the nearest friend in sight. With PvP on and friends here, the L2 gadget is R1 + L2.
inline int locked=-1;inline bool holding=false;
inline constexpr unsigned L2=1,R1=8;inline constexpr float reach=1300.f;
inline bool anyone(){for(const LO* b:bodies)if(b)return true;return false;}
inline void pad(){   // before the game reads this step's buttons
    holding=(pvp||chase)&&anyone()&&(g_joyps2.grfbtn&L2)&&!(g_joyps2.grfbtn&R1)&&(g_grfjoyt&2)&&!FMenuShown();
    if(holding)SetJoyPs2BtnHandled(&g_joyps2,L2);
}
template<class Clear> void aim(Clear clear){   // clear(a,b): nothing solid between them
    LO* me=PloPoCurrent(g_psw);ACTOR* a=me?PactorFromLo(me):nullptr;
    if(!holding||!a||a->nSubDF4!=-1||NPoEnabled(me)!=1){locked=-1;return;}
    const glm::vec3 at=PosLoWorld(me);const auto good=[&](int i,float r){
        if(i<0||!bodies[unsigned(i)])return -1.f;const auto to=PosLoWorld(const_cast<LO*>(bodies[unsigned(i)]));const float d=glm::length(to-at);
        return d<r&&clear(at,to)?d:-1.f;};
    if(good(locked,reach*1.2f)<0.f){locked=-1;float best=reach;for(int i=0;i<int(max_slots);++i)if(const float d=good(i,best);d>=0.f){best=d;locked=i;}
        if(locked>=0)std::fprintf(stderr,"[Fight] locks onto slot=%d\n",locked);}
    if(locked<0)return;
    const auto to=PosLoWorld(const_cast<LO*>(bodies[unsigned(locked)]))-at;if(std::hypot(to.x,to.y)>5.f)SetStepPhysHeading(a->palo,std::atan2(to.y,to.x));
}
inline void send(mo::Runtime& motor,const Header& h){for(const auto& v:waiting)(void)motor.share_send(encode(h,v));waiting.clear();}
inline void reset(){locked=-1;waiting.clear();again={};seen={};}
}
// tests: S2COOP_TESTFIGHT="STEP;STEP": at those steps the player stands right in front of a friend, facing them
namespace slycoop::fight {
inline void test_step(){
    static const char* t=std::getenv("S2COOP_TESTFIGHT");if(!t)return;
    static int step=0;++step;bool now=false;for(const char* q=t;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr)now|=std::atoi(q)==step;
    if(!now)return;LO* me=PloPoCurrent(g_psw);STEP* s=me?PstepFromLo(me):nullptr;if(!s)return;
    for(const LO* f:bodies)if(f){
        const glm::vec3 a=PosLoWorld(const_cast<LO*>(f));glm::vec3 d=PosLoWorld(me)-a;d.z=0;d=glm::length(d)<1.f?glm::vec3(1,0,0):glm::normalize(d);
        const glm::vec3 at=a+d*85.f;const float h=std::atan2(-d.y,-d.x),c=std::cos(h),k=std::sin(h);
        SetStepPos(s,at-glm::vec3(s->vecBase)+glm::vec3(0,0,-75.f+75.f));SetStepRotation(s,glm::mat3(c,k,0,-k,c,0,0,0,1));SetAloVelocityTo(s->palo,glm::vec3(0));
        std::fprintf(stderr,"[Fight] test: stands before a friend\n");return;}
    std::fprintf(stderr,"[Fight] test: no solid friend\n");
}
}
bool OpenShareBodyHit(LO* plo,CTMSG* pctm){return slycoop::fight::touched(plo,pctm);}
