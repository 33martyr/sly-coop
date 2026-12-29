// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Sly 2's dual canes: bought once at Bentley's laptop, switched on in Sly's gadget menu. The moves are in sly.cpp.
#include "engine.hpp"
#include "bodies.hpp"
#include "looks.hpp"
#include "dual_pose.hpp"
#include "pccharacter.h"
#include "po.h"
#include "savedata.h"
void OpenDualFriends(std::vector<LO*>& out){for(const LO* p:slycoop::body::roots)if(p)out.push_back(const_cast<LO*>(p));}
extern bool g_fDualCanes;   // sly.cpp: worn now
bool OpenDualOwned(){return slycoop::looks::dual_owned;}
void OpenDualBuy(){slycoop::looks::dual_owned=slycoop::looks::dual_on=true;slycoop::looks::save();}
bool OpenDualOn(){return slycoop::looks::dual_owned&&slycoop::looks::dual_on;}
void OpenDualToggle(){slycoop::looks::dual_on=!slycoop::looks::dual_on;slycoop::looks::save();}
void SetShopPage(int);
namespace slycoop::dual {
inline float(*way)(const glm::vec3&,const glm::vec3&)=nullptr;   // how much of the way is free of walls
template<class Motor> inline void step(Motor& motor,SW* sw){
    if(static bool did=false;!did){did=true;if(const char* t=std::getenv("S2COOP_TESTADORN")){int e=0,m=0;unsigned c=0;std::sscanf(t,"%d,%d,%x",&e,&m,&c);looks::file.clear();looks::emblem=std::uint8_t(e);looks::mask=std::uint8_t(m);if(c)looks::emblem_tint=looks::mask_tint={std::uint8_t(c>>16),std::uint8_t(c>>8),std::uint8_t(c),255};++looks::revision;}}   // tests
    if(static const bool t=std::getenv("S2COOP_TESTDUAL")!=nullptr;t&&!looks::dual_owned){looks::file.clear();looks::dual_owned=looks::dual_on=true;}   // tests
    if(static const char* t=std::getenv("S2COOP_TESTSHOP");t){static int n=0;if(++n==std::atoi(t)){if(const char* c=std::getenv("S2COOP_TESTCOINS")){CRef r;r.SetS32(std::atoi(c));FSetProgress({"loot","ccoin"},r);}SetShopPage(0);}}   // tests
    if(static const bool d=std::getenv("S2COOP_DUALDUMP")!=nullptr;d){static int n=0;if(++n==500)dump(dynamic_cast<ALO*>(sw?PloPoCurrent(sw):nullptr));}   // tests
    const LO* me=sw?PloPoCurrent(sw):nullptr;g_fDualCanes=OpenDualOn()&&me&&me->Cid()==COOPCID(0x35)&&IdefPcCharPuppet()<0;
    grip(dynamic_cast<ALO*>(const_cast<LO*>(me&&me->Cid()==COOPCID(0x35)?me:nullptr)),g_fDualCanes);
    static int told=-1;const int now=g_fDualCanes;if(now==told)return;told=now;std::fprintf(stderr,"[Dual] canes %s\n",now?"on":"off");auto a=motor.local_appearance();a.outfit=now?1:0;motor.set_local_appearance(a);   // friends see the second cane
}
}
bool OpenDualClear(const glm::vec3& a,const glm::vec3& b){return !slycoop::dual::way||slycoop::dual::way(a,b)>=1.f;}
