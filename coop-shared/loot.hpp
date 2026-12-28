// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Shared loot: what falls in one game falls in all, and what one player picks up is gone for all.
// The money goes to the player who picked it up: everyone has their own purse.
#include "engine.hpp"
#include "loot_wire.hpp"
#include "pickup.h"
#include "session-runtime-v05469/runtime.hpp"
#include <map>
LO* OpenShareThrowDrop(int kind,const glm::vec3& pos,const glm::vec3& vel,float delay);   // pickup.cpp
namespace slycoop::loot {
namespace mo=slycoop::motor05469;
using Id=std::pair<U8,U16>;
inline std::map<Id,LO*> lying;inline std::map<const LO*,Id> known;
inline std::vector<Drop> fresh;inline std::vector<Picked> gone;
inline U16 serial=0;inline U8 self=0;inline bool active=false,theirs=false;inline unsigned shown=0,removed=0;
inline void forget(const LO* p){if(auto i=known.find(p);i!=known.end()){lying.erase(i->second);known.erase(i);}}
inline void note(LO* p,Id id){forget(p);if(auto i=lying.find(id);i!=lying.end())known.erase(i->second);lying[id]=p;known[p]=id;}
inline void dropped(LO* p,int kind,const glm::vec3& at,const glm::vec3& v,float delay){
    if(!active||theirs||fresh.size()>=max_drops)return;if(!++serial)++serial;note(p,{self,serial});
    fresh.push_back({serial,U8(kind),{at.x,at.y,at.z},{v.x,v.y,v.z},delay});
}
inline void state(const LO* p,int n){   // the engine changes a pickup's state: 1 taken, 2 put away
    if(theirs)return;const auto i=known.find(p);if(i==known.end())return;
    if(n==1)gone.push_back({i->second.first,i->second.second});
    if(n==1||n==2)forget(p);
}
inline void receive(const std::vector<Drop>& v,U8 from){
    const LO* me=PloPoCurrent(g_psw);if(!me)return;const auto at=PosLoWorld(const_cast<LO*>(me));
    for(const auto& d:v){
        const glm::vec3 p(d.p[0],d.p[1],d.p[2]);if(lying.count({from,d.serial})||glm::length(p-at)>7000.f)continue;
        theirs=true;LO* lo=OpenShareThrowDrop(d.kind,p,{d.v[0],d.v[1],d.v[2]},d.delay);theirs=false;if(lo){note(lo,{from,d.serial});++shown;}
    }
}
inline void receive(const Picked& p){
    const auto i=lying.find({p.owner,p.serial});if(i==lying.end())return;LO* lo=i->second;forget(lo);
    theirs=true;SetPickupState(lo,2);theirs=false;++removed;
}
inline void send(mo::Runtime& motor,const Header& h){
    if(!fresh.empty()&&motor.share_send(encode(h,std::span<const Drop>(fresh))))fresh.clear();
    for(const auto& g:gone)(void)motor.share_send(encode(h,g));gone.clear();
}
inline void reset(){lying.clear();known.clear();fresh.clear();gone.clear();}
}
void OpenShareDropped(LO* p,int kind,const glm::vec3& at,const glm::vec3& v,float delay){slycoop::loot::dropped(p,kind,at,v,delay);}
void OpenSharePickup(const LO* p,int n){slycoop::loot::state(p,n);}
