// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Cops & Robbers on any map. The host's rules (cops-robbers-v05469/rules.hpp) decide; here is what players see and
// feel: the jail (a ring of beams where the host stood), the key somewhere else, the catch by a real hit.
#include "engine.hpp"
#include "build.hpp"
#include "fight.hpp"
#include "looks.hpp"
#include "cops-robbers-v05469/rules.hpp"
namespace slycoop::cops {
using namespace slycoop::share;namespace rules=slycoop::cnr05469;namespace mo=slycoop::motor05469;
inline constexpr U8 arena_type=17;inline constexpr float ring=170.f;
struct Arena{U32 round{};float jail[3]{},key[3]{};bool operator==(const Arena&)const=default;};
inline Bytes encode(Header h,const Arena& a){h.type=Type(arena_type);auto o=share::detail::head(h);o.u(a.round);for(float f:a.jail)o.f(f);for(float f:a.key)o.f(f);return o.b;}
inline std::optional<Arena> arena(std::span<const U8> b){share::detail::In i{share::body(b)};Arena a;a.round=i.u<U32>();bool ok=true;for(float& f:a.jail){f=i.f();ok&=share::detail::pos_ok(f);}for(float& f:a.key){f=i.f();ok&=share::detail::pos_ok(f);}return ok&&i.ok&&i.b.empty()&&a.round?std::optional(a):std::nullopt;}
inline Arena now_{};inline U64 told=0,over_at=0,call_at=0;inline U32 round_seen=0;inline int looked=-1;inline glm::vec3 waits{0};inline bool held=false;inline std::string call;inline std::vector<glm::vec3> trail;   // places somebody has stood: good for a key
inline glm::vec3 vec(const float* p){return {p[0],p[1],p[2]};}
inline void shout(std::string s,U64 now){call=std::move(s);call_at=now;std::fprintf(stderr,"[Cops] %s\n",call.c_str());}
inline void put(LO* me,const glm::vec3& at){if(STEP* s=PstepFromLo(me)){SetStepPos(s,at);SetAloVelocityTo(s->palo,glm::vec3(0));}}
inline void walked(const glm::vec3& p){for(const auto& t:trail)if(glm::length(t-p)<400.f)return;if(trail.size()>=120)trail.erase(trail.begin());trail.push_back(p);}
inline const rules::Member* self_of(const rules::Snapshot& s,U8 self){return self<rules::max_players&&s.members[self].connected?&s.members[self]:nullptr;}
// Once a step while the room is up.
inline void step(mo::Runtime& motor,const Header& h,SW* sw,U8 self,U64 now){
    const auto s=motor.cnr_snapshot();LO* me=PloPoCurrent(sw);const auto* m=self_of(s,self);const bool on=rules::active_round(s.phase)&&m&&m->team!=rules::Team::none;
    STEP* st=me?PstepFromLo(me):nullptr;const glm::vec3 at=me?PosLoWorld(me):glm::vec3(0);if(st&&st->pxpFloor)walked(at);
    if(!self){   // the host lays out the round, passes on its events, and starts the next one
        if(rules::active_round(s.phase)&&now_.round!=s.round_id){
            now_={};now_.round=s.round_id;glm::vec3 key=at;float best=-1;for(const auto& t:trail)if(const float d=glm::length(t-at);d<4500.f&&d>best)best=d,key=t;
            if(best<1200.f){float off=1e9f;   // nobody has walked far yet: beside a guard or a crate, about 2500 away
                for(const auto& o:sw->aploAll)if(o&&o->fInWorld&&(FBreakableIntact(o.get())||PguardFromLo(o.get()))){const auto p=PosLoWorld(o.get());const float d=glm::length(p-at);if(d>900.f&&d<4500.f&&std::fabs(p.z-at.z)<700.f&&std::fabs(d-2500.f)<off)off=std::fabs(d-2500.f),key=p+glm::vec3(0,0,70);}}
            // A map somebody made with the builder comes first.
            glm::vec3 jail=at;if(const auto v=build::marked(build::Kind::jail);!v.empty())jail=v.front();if(const auto v=build::marked(build::Kind::key);!v.empty())key=v.front();
            for(int i=0;i<3;++i)now_.jail[i]=jail[i],now_.key[i]=key[i];told=0;motor.cnr_arena(jail.x,jail.y,jail.z,key.x,key.y,key.z);
        }
        if(rules::active_round(s.phase)&&now-told>=1000&&motor.share_send(encode(h,now_)))told=now;
        if(s.phase!=rules::Phase::intermission)over_at=0;else if(!over_at)over_at=now+8000;else if(now>=over_at){over_at=0;(void)motor.cnr_start_match();}
    }
    fight::chase=on;fight::role=!on?0:m->team==rules::Team::cops?1:2;fight::may=on&&s.phase==rules::Phase::active&&!m->jailed;
    static rules::Phase phase{};static bool jailed=false;static U32 keyed=99;
    if(s.phase!=phase){if(s.phase==rules::Phase::active)shout("GO!",now);
        if(s.phase==rules::Phase::intermission||s.phase==rules::Phase::finished)shout(std::string(s.round_winner==rules::Team::cops?"The police win the round":"The robbers win the round")+(s.phase==rules::Phase::finished?" and the match!":"."),now);phase=s.phase;}
    if(on&&round_seen!=s.round_id){round_seen=s.round_id;held=false;shout(m->team==rules::Team::cops?"You are the police. Catch them all: two hits each.":"You are a robber. Run! The key opens the jail.",now);}
    const unsigned key=on&&s.key_owner?s.key_owner->slot:99;if(on&&key!=keyed)shout(key==self?"You have the key. Touch the jail to free the others.":key==99?"The key is back in its place.":chat::room.name(key)+" has the key.",now);keyed=key;
    if(on&&m->jailed!=jailed)shout(m->jailed?"You are in jail. A friend with the key can free you.":"You are free again!",now);jailed=on&&m->jailed;
    // Police play as Carmelita where the game has her; afterwards everyone is themselves again.
    if(looks::guests){if(on&&m->team==rules::Team::cops){if(looked<0){looked=looks::wanted;if(!looks::wanted)looks::wanted=looks::police;}}else if(looked>=0){looks::wanted=looked;looked=-1;}}
    if(!on||!me||!st||now_.round!=s.round_id)return;const auto jail=vec(now_.jail);
    if(!held){held=true;waits=at;const auto own=build::marked(m->team==rules::Team::cops?build::Kind::police:build::Kind::robbers);
        if(!own.empty()){int n=0,mine=0;for(unsigned i=0;i<rules::max_players;++i)if(s.members[i].connected&&s.members[i].team==m->team){if(i==self)mine=n;++n;}   // each their own place, or side by side
            const int ring_=mine/int(own.size());waits=own[std::size_t(mine)%own.size()]+(ring_?glm::vec3(std::cos(float(mine))*90.f,std::sin(float(mine))*90.f,0.f):glm::vec3(0));put(me,waits);std::fprintf(stderr,"[Cops] starts at a marked place %d of %zu\n",mine,own.size());}
        else if(glm::length(at-jail)>3000.f){const float a=float(self)*.8f;waits=jail+glm::vec3(std::cos(a)*230.f,std::sin(a)*230.f,30.f);put(me,waits);}}
    if(s.phase==rules::Phase::countdown&&m->team==rules::Team::cops&&glm::length(glm::vec2(at-waits))>60.f)put(me,waits+glm::vec3(0,0,5));
    if(m->jailed&&(glm::length(glm::vec2(at-jail))>ring-35.f||std::fabs(at.z-jail.z)>260.f)){const float a=float(self)*.8f;put(me,jail+glm::vec3(std::cos(a)*60.f,std::sin(a)*60.f,20.f));}
}
inline void hit_seen(mo::Runtime& motor,U8 from,U8 to){motor.cnr_caught(from,to);}   // host: a player's hit reached another
template<class Clear> inline void draw(const rules::Snapshot& s,U8 self,const CAMERA& view,int w,int h,U64 now,Clear clear){
    const bool on=rules::active_round(s.phase)&&now_.round==s.round_id;const auto* font=PfontHud();if(!font||(!on&&now-call_at>4500))return;
    const auto shape=ProjectionForDisplay(glm::radians(view.fovY));CAMERA cam=view;cam.fovY=glm::degrees(shape.radFovY);const auto m=cam.MatWorldToClip(shape.rAspect);
    const auto on_screen=[&](const glm::vec3& p,float& x,float& y,float& d){const auto c=m*glm::vec4(p,1);d=c.w;if(!(c.w>10.f&&c.z>=0&&c.z<=c.w))return false;x=320.f*(1.f+(c.x/c.w-g_display.uiOffset.x)/g_display.uiScale.x);y=224.f*(1.f-(c.y/c.w-g_display.uiOffset.y)/g_display.uiScale.y);return x>-200&&x<840&&y>-300&&y<750;};
    const auto words=[&](const std::string& t,float x,float y,float size,glm::vec4 c){g_hud.DrawTextBox(*font,nullptr,t,x-520.f,(y-224.f)*1.1f,size,1.f,1.f,400.f,0.f,1,0,c,{1,1,1,1},{0,0,0,0},16765200.f,false);};
    g_hud.Begin();
    if(on){
        const auto jail=vec(now_.jail),key=vec(now_.key);
        for(int i=0;i<14;++i){const float a=2*build::pi*float(i)/14;const auto foot=jail+glm::vec3(std::cos(a)*ring,std::sin(a)*ring,-70.f),top=foot+glm::vec3(0,0,240.f);float x0,y0,d0,x1,y1,d1;
            if(!on_screen(foot,x0,y0,d0)||!on_screen(top,x1,y1,d1)||clear(view.pos,(foot+top)*.5f)<.97f)continue;const float k=std::clamp(1500.f/d0,.5f,3.5f);
            for(auto [f,c]:{std::pair{2.6f,glm::vec4(255,40,60,26)},std::pair{1.3f,glm::vec4(255,60,80,70)},std::pair{.5f,glm::vec4(255,210,215,120)}}){const glm::vec2 t[]={{x0-k*f,y0},{x0+k*f,y0},{x1+k*f,y1},{x0-k*f,y0},{x1+k*f,y1},{x1-k*f,y1}};g_hud.FillScreenTris(t,6,c);}}
        float x,y,d;const auto name=[&](const glm::vec3& p,const char* t,glm::vec4 c){if(!on_screen(p,x,y,d))return;const float r=std::clamp(9000.f/d,3.f,16.f);const glm::vec2 q[]={{x,y-r},{x+r*.7f,y},{x,y+r},{x,y-r},{x-r*.7f,y},{x,y+r}};g_hud.FillScreenTris(q,6,c);c.w=0;words(std::string(t)+"  "+std::to_string(int(glm::length(p-view.pos)/50.f))+" m",x,y-r-16.f,11.f,c);};
        const auto* me=self_of(s,self);if(me&&!me->jailed)name(jail+glm::vec3(0,0,200),"JAIL",{255,90,100,110});if(!s.key_owner)name(key+glm::vec3(0,0,60),"KEY",{255,215,70,120});
        if(me&&me->team==rules::Team::robbers&&!me->jailed)words("Hits left: "+std::to_string(std::max(0,int(s.rules.hits_to_jail)-int(me->hits))),320.f,62.f,13.f,{120,100,60,0});
    }
    if(!call.empty()&&now-call_at<=4500)words(call,320.f,96.f,19.f,{128,118,70,0});
    g_hud.Flush(w,h);
}
inline void reset(){now_={};fight::chase=false;fight::role=0;held=false;trail.clear();if(looked>=0){looks::wanted=looked;looked=-1;}}
}
