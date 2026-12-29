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
#if COOP_SLY3
// Sly 3's free roam always starts complete, so only what was earned there is kept: coins, loot and bought gadgets.
inline bool purse(){return kind()=="free";}
inline int number(const std::vector<std::string>& at){const CRef r=RefGetProgress(at);return r.m_tagk==TAGK_S32?r.m_n:r.m_tagk==TAGK_F32?int(r.m_g):r.m_tagk==TAGK_Bool?int(r.m_bool):0;}
inline bool write_purse(){
    std::string t="coins "+std::to_string(number({"loot","ccoin"}))+"\n";for(int i=0;i<0x40;++i)if(const int n=number({"loot","mplootkc",std::to_string(i)});n>0)t+="loot "+std::to_string(i)+" "+std::to_string(n)+"\n";
    for(int i=0;i<0x43;++i)if(number({"powerUps","mppukfAcquired",std::to_string(i)}))t+="gadget "+std::to_string(i)+"\n";t+="end\n";
    static std::string was;if(t==was){last=Clock::now();return true;}std::error_code e;std::filesystem::create_directories(file().parent_path(),e);const auto fresh=beside(".new");
    {std::ofstream f(fresh,std::ios::binary|std::ios::trunc);f<<t;f.flush();if(!f)return false;}if(!kept){kept=true;if(!going)(void)replace(file(),beside(".earlier"));}if(!replace(fresh,file()))return false;was=t;last=Clock::now();return true;}
inline void read_purse(){
    const char* c=std::getenv("S2COOP_CONTINUE");if(!c||*c!='1')return;std::ifstream f(file(),std::ios::binary);const std::string t((std::istreambuf_iterator<char>(f)),{});if(t.size()>20000||!t.ends_with("end\n"))return;
    int coins=0,things=0;const auto set=[](const std::vector<std::string>& at,int n,bool flag){CRef r;if(flag)r.SetBool(n!=0);else r.SetS32(n);FSetProgress(at,r);};
    for(std::size_t i=0;i<t.size();){const auto j=t.find('\n',i);const std::string l=t.substr(i,j-i);i=j+1;int a=0,b=0;
        if(std::sscanf(l.c_str(),"coins %d",&a)==1&&a>=0&&a<100000000){coins=a;set({"loot","ccoin"},a,false);}else if(std::sscanf(l.c_str(),"loot %d %d",&a,&b)==2&&a>=0&&a<0x40&&b>0&&b<10000)set({"loot","mplootkc",std::to_string(a)},b,false);
        else if(std::sscanf(l.c_str(),"gadget %d",&a)==1&&a>=0&&a<0x43){set({"powerUps","mppukfAcquired",std::to_string(a)},1,true);++things;}}
    going=true;std::fprintf(stderr,"[Save] continues free: %d coins, %d gadgets\n",coins,things);}
#endif
inline void step(SW* sw){
    if(kind().empty()||!sw)return;LO* me=PloPoCurrent(sw);ACTOR* a=me?PactorFromLo(me):nullptr;
    const bool calm=me&&!g_transition.fPending&&g_transition.wipes==WIPES_Idle&&g_transition.iwrecCur>0&&(!a||!a->dmg.pcount||*a->dmg.pcount>0);
    static Clock::time_point since{};if(!calm){since={};seen=false;return;}const auto now=Clock::now();if(since==Clock::time_point{})since=now;
    seen=now-since>std::chrono::seconds(4);if(static bool told=false;seen&&!told){told=true;list(sw,"at first");}
#if COOP_SLY3
    if(purse()){static bool first=true;if(first&&now-since>std::chrono::milliseconds(500)){first=false;read_purse();}if(!first&&seen&&now-last>=std::chrono::seconds(5)&&write_purse()){static unsigned n=0;if(!n++)std::fprintf(stderr,"[Save] keeps free\n");}return;}
#endif
    if(!seen||now-last<std::chrono::seconds(10))return;list(sw,"now");
    if(write()){static unsigned n=0;if(!n++)std::fprintf(stderr,"[Save] keeps %s, map %d\n",kind().c_str(),hub());}
}
inline void finish(){
#if COOP_SLY3
    if(purse()){if(seen&&write_purse())std::fprintf(stderr,"[Save] kept at the end\n");seen=false;return;}
#endif
    if(seen&&write())std::fprintf(stderr,"[Save] kept at the end, map %d\n",hub());seen=false;}
}
