// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Rescuing a downed friend in a mission: the rules alone, no engine types. Each game decides about its own player:
// the downed one keeps its own clock, the helper measures its own hold, and both tell the room.
#include "wire.hpp"
#include <algorithm>

namespace slycoop::share {
inline constexpr U32 down_ms=15000,hold_ms=3000,wipe_ms=1000,wait_host_ms=8000,grant_ms=3000;
inline constexpr float rescue_range=300.f;
enum class Act:U8{none,get_up,restart};
struct Friend{bool here{};Life life{};float distance{1e9f};};   // here: in the room and heard from lately
class Rescue {
    Life me_{};U8 slot_{};U32 wiped_{},granted_{},ended_{};bool sent_{};
    bool with_me(const Friend& f)const{return f.here&&f.life.job==me_.job&&me_.job>0;}
    static U16 less(U16 v,U32 by){return U16(v>by?v-by:0);}
public:
    const Life& me()const{return me_;}
    bool lying()const{return me_.state!=Stand::up;}
    void reset(){const U16 e=me_.episode;me_=Life{};me_.episode=e;wiped_=granted_=ended_=0;sent_=false;}
    // The player lost all health. True: they lie here and wait. False: alone or in free roam, the game's own death.
    bool fall(U8 slot,I32 job,std::span<const Friend> all){
        if(lying())return true;
        slot_=slot;me_.job=job;bool any=false;
        for(const auto& f:all)any|=with_me(f);   // if they are down too, the host restarts for everyone
        if(!any)return false;
        me_.state=Stand::down;me_.left=U16(down_ms);++me_.episode;me_.target=no_target;me_.held=0;me_.target_episode=0;wiped_=granted_=ended_=0;sent_=false;
        return true;
    }
    // The nearest friend this player could help now.
    int candidate(std::span<const Friend> all)const{
        int best=-1;if(lying())return -1;
        for(unsigned i=0;i<all.size();++i)
            if(with_me(all[i])&&all[i].life.state==Stand::down&&all[i].distance<=rescue_range&&(best<0||all[i].distance<all[unsigned(best)].distance))best=int(i);
        return best;
    }
    // dt: game time. still: a cutscene or a loading screen, every clock waits. free: this player can act.
    Act tick(U8 slot,U32 dt,I32 job,bool still,bool free,bool button,std::span<const Friend> all){
        slot_=slot;
        if(lying()){
            if(job!=me_.job){reset();return Act::get_up;}   // the mission is over: everyone stands again
            for(const auto& f:all)
                if(with_me(f)&&me_.state==Stand::down&&f.life.target==slot_&&f.life.target_episode==me_.episode&&f.life.held>=hold_ms){reset();me_.job=job;return Act::get_up;}
            bool standing=false,host=false;
            for(unsigned i=0;i<all.size();++i){standing|=with_me(all[i])&&all[i].life.state==Stand::up;host|=i==0&&slot_!=0&&all[i].here;}
            // The host has left this mission: it ended there, and here a moment later.
            if(host&&all[0].life.job!=me_.job){if((ended_+=dt)>=wipe_ms){reset();me_.job=job;return Act::get_up;}}else ended_=0;
            if(still){wiped_=0;return Act::none;}
            if(standing)wiped_=0;
            else if((wiped_+=dt)>=(host?wait_host_ms:wipe_ms))return Act::restart;   // the host restarts for all
            if(me_.state==Stand::down&&(me_.left=less(me_.left,dt))==0)me_.state=Stand::out;
            return Act::none;
        }
        me_.job=job;
        if(sent_){   // the hold is complete: say so until the friend stands
            granted_+=dt;const auto& f=me_.target<all.size()?all[me_.target]:Friend{};
            if(granted_>=grant_ms||!f.here||f.life.state!=Stand::down||f.life.episode!=me_.target_episode){sent_=false;me_.target=no_target;me_.held=0;me_.target_episode=0;}
            return Act::none;
        }
        const int c=still||!free||!button?-1:candidate(all);
        if(c<0){me_.target=no_target;me_.held=0;me_.target_episode=0;return Act::none;}
        const auto& f=all[unsigned(c)];
        if(me_.target!=c||me_.target_episode!=f.life.episode){me_.target=U8(c);me_.target_episode=f.life.episode;me_.held=0;}
        me_.held=U16(std::min<U32>(hold_ms,me_.held+dt));
        if(me_.held>=hold_ms){sent_=true;granted_=0;}
        return Act::none;
    }
};
}
