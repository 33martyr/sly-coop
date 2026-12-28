// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Co-op's own progress: written while playing and when the game closes, read when the player continues.
// SafeHouse's saves are never touched. S2COOP_SAVE names the kind of game (missions, free); S2COOP_CONTINUE=1 goes on.
#include "engine.hpp"
#include "jobs.hpp"
#include "savedata.h"
#include "transition.h"
#include "platform.h"
#include "po.h"
#include "actor.h"
#include "damage.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
namespace slycoop::save {
using Clock=std::chrono::steady_clock;
inline bool seen=false,going=false,kept=false;inline Clock::time_point last{};
inline std::string kind(){const char* k=std::getenv("S2COOP_SAVE");std::string s=k?k:"";for(char c:s)if(c<'a'||c>'z')return {};return s.size()<=16?s:std::string{};}
inline std::filesystem::path file(){return cane::userDirectory()/"Saves"/("coop-"+kind());}
inline std::filesystem::path beside(const char* end){auto p=file();p+=end;return p;}
inline bool good(const std::filesystem::path& p){std::error_code e;return std::filesystem::file_size(p,e)==std::uintmax_t(CB_GAMESAVE)&&!e;}
// Before the game reads its save: the co-op one instead, and the map it was in.
inline bool begin(std::string& save,std::string& world){
    const char* c=std::getenv("S2COOP_CONTINUE");if(kind().empty()||!c||*c!='1')return false;
    auto p=file();if(!good(p)){p=beside(".before");if(!good(p))return false;}
    int w=-1;std::ifstream f(beside(".map"));if(!(f>>w)||w<1||w>200)w=-1;
    save=cane::utf8(p);if(w>0)world=std::to_string(w);going=true;std::fprintf(stderr,"[Save] continues %s in map %d\n",kind().c_str(),w);return true;
}
inline bool replace(const std::filesystem::path& from,const std::filesystem::path& to){std::error_code e;std::filesystem::rename(from,to,e);return !e;}
inline int hub(){   // the map to come back to: this one when it is an episode's own, else that episode's
    const int now=g_transition.iwrecCur,ep=IepisodeCur();const WREC* w=ep>=0&&ep<9?PwrecEpisodeMain(ep):nullptr;
    if(w)for(std::size_t i=0;i<AwrecWorlds().size();++i)if(&AwrecWorlds()[i]==w)return int(i);return now;}
inline bool write(){
    if(kind().empty())return false;std::error_code e;std::filesystem::create_directories(file().parent_path(),e);
    static GAMESAVE gs;CopyGameSaveForSlot(gs);const auto fresh=beside(".new");
    {std::ofstream f(fresh,std::ios::binary);f.write(reinterpret_cast<const char*>(gs.ab),CB_GAMESAVE);f.flush();if(!f){std::fprintf(stderr,"[Save] cannot write\n");return false;}}
    // Starting over keeps the earlier game once, under another name; later the last good copy.
    if(!kept){kept=true;if(!going&&good(file()))(void)replace(file(),beside(".earlier"));}
    if(good(file()))(void)replace(file(),beside(".before"));
    if(!replace(fresh,file()))return false;
    {std::ofstream f(beside(".map"),std::ios::trunc);f<<hub()<<'\n';}
    last=Clock::now();return true;
}
inline void list(SW* sw,const char* when){static const bool on=std::getenv("S2COOP_SAVE_TRACE")!=nullptr;if(!on)return;std::fprintf(stderr,"[Save] steps %s:",when);slycoop::jobs::each(sw,[](std::int32_t o,int st){if(st!=0)std::fprintf(stderr," %d=%d",o,st);});std::fputc('\n',stderr);}   // tests
inline void step(SW* sw){
    if(kind().empty()||!sw)return;LO* me=PloPoCurrent(sw);ACTOR* a=me?PactorFromLo(me):nullptr;
    const bool calm=me&&!g_transition.fPending&&g_transition.wipes==WIPES_Idle&&g_transition.iwrecCur>0&&(!a||!a->dmg.pcount||*a->dmg.pcount>0);
    static Clock::time_point since{};if(!calm){since={};seen=false;return;}const auto now=Clock::now();if(since==Clock::time_point{})since=now;
    seen=now-since>std::chrono::seconds(4);if(static bool told=false;seen&&!told){told=true;list(sw,"at first");}
    if(!seen||now-last<std::chrono::seconds(10))return;list(sw,"now");
    if(write()){static unsigned n=0;if(!n++)std::fprintf(stderr,"[Save] keeps %s, map %d\n",kind().c_str(),hub());}
}
inline void finish(){if(seen&&write())std::fprintf(stderr,"[Save] kept at the end, map %d\n",hub());seen=false;}
}
