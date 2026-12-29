// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// A light, fireflies, a halo or a trail for every player who wants one, in the colour they chose. Our own, drawn as soft
// spots of light at their place in the world; a wall hides them.
#include "engine.hpp"
#include "looks.hpp"
#include "build_wire.hpp"
#include "hud.h"
#include "view.h"
#include <array>
#include <cmath>
#include <deque>
void OpenShareLight(const void* id,const glm::vec3& at,const glm::vec3& rgb,float reach,bool on);   // lightsw.cpp
namespace slycoop::aura {
using U64=std::uint64_t;
struct Seen{glm::vec3 at{0};int kind=0;float top=80;paint::Tint tint{};bool here=false,lit=false;std::deque<std::pair<glm::vec3,U64>> path;};
inline std::array<Seen,9> who{};   // the room's slots; 8: this player when alone
inline paint::Tint colour(const paint::Tint& t){return t.strength?t:paint::Tint{255,190,70,255};}
inline void put(unsigned n,const glm::vec3& at,int kind,const paint::Tint& t,float top,U64 now){   // once a step for everybody in sight
    auto& s=who[n];if(s.here&&glm::length(at-s.at)>400.f)s.path.clear();if(s.kind!=kind)std::fprintf(stderr,"[Share] effect of %u: %s\n",n,looks::auras[kind]);s.here=true;s.at=at;s.kind=kind;s.tint=colour(t);s.top=top;
    if(kind==4){if(s.path.empty()||glm::length(at-s.path.back().first)>14.f)s.path.push_back({at-glm::vec3(0,0,30),now});while(!s.path.empty()&&(now-s.path.front().second>1300||s.path.size()>40))s.path.pop_front();}else s.path.clear();
    if(kind==1){OpenShareLight(&s,at+glm::vec3(0,0,40),glm::vec3(s.tint.r,s.tint.g,s.tint.b)/255.f,520.f,true);s.lit=true;}else if(s.lit){OpenShareLight(&s,at,glm::vec3(0),1,false);s.lit=false;}
}
inline void gone(unsigned n){auto& s=who[n];if(s.lit)OpenShareLight(&s,s.at,glm::vec3(0),1,false);s={};}
inline void forget(){for(auto& s:who)s={};}   // the world is gone, its lights with it
template<class Clear> inline void draw(const CAMERA& view,U64 now,Clear clear){
    bool any=false;for(const auto& s:who)any|=s.here&&s.kind>0;if(!any)return;
    const auto shape=ProjectionForDisplay(glm::radians(view.fovY));CAMERA cam=view;cam.fovY=glm::degrees(shape.radFovY);const auto m=cam.MatWorldToClip(shape.rAspect);const float t=float(now%3600000)/1000.f;
    const auto spot=[&](const glm::vec3& p,float size,const paint::Tint& c,float strength){
        const auto q=m*glm::vec4(p,1);if(!(q.w>20.f&&q.z>=0&&q.z<=q.w))return;const float x=320.f*(1.f+(q.x/q.w-g_display.uiOffset.x)/g_display.uiScale.x),y=224.f*(1.f-(q.y/q.w-g_display.uiOffset.y)/g_display.uiScale.y),r=std::clamp(size*480.f/q.w,.8f,60.f);
        constexpr int n=12;constexpr float ring[]={1.f,.6f,.3f},ink[]={14.f,34.f,90.f};for(int k=0;k<3;++k){std::array<glm::vec2,n*3> v;for(int i=0;i<n;++i){const float a=6.2831853f*float(i)/n,b=6.2831853f*float(i+1)/n;v[std::size_t(i*3)]={x,y};v[std::size_t(i*3+1)]={x+r*ring[k]*std::cos(a),y+r*ring[k]*std::sin(a)};v[std::size_t(i*3+2)]={x+r*ring[k]*std::cos(b),y+r*ring[k]*std::sin(b)};}
            const float w=k==2?.65f:0.f;g_hud.FillScreenTris(v.data(),int(v.size()),glm::vec4(c.r+(255-c.r)*w,c.g+(255-c.g)*w,c.b+(255-c.b)*w,ink[k]*strength));}
    };
    g_hud.Begin();
    for(std::size_t n=0;n<who.size();++n){const auto& s=who[n];if(!s.here||s.kind<=0||glm::length(s.at-view.pos)>4000.f||clear(view.pos,s.at+glm::vec3(0,0,30))<.96f)continue;const glm::vec3 to=glm::normalize(view.pos-s.at);
        if(s.kind==2)for(int i=0;i<7;++i){const float a=t*(.9f+.17f*float(i))+float(i)*.9f;const glm::vec3 off(std::cos(a)*(52.f+6.f*float(i%3)),std::sin(a)*(52.f+6.f*float(i%3)),std::sin(t*1.3f+float(i)*1.7f)*48.f+10.f);
            if(glm::dot(glm::vec3(off.x,off.y,0),to)<-18.f)continue;   // behind the player
            spot(s.at+off,7.f,s.tint,.55f+.45f*std::sin(t*5.f+float(i)*2.1f));}
        else if(s.kind==3)for(int i=0;i<14;++i){const float a=6.2831853f*float(i)/14+t*.8f;spot(s.at+glm::vec3(std::cos(a)*24.f,std::sin(a)*24.f,s.top+14.f+2.f*std::sin(t*2.f)),6.f,s.tint,.8f);}
        else if(s.kind==4)for(const auto& [p,at]:s.path){const float k=1.f-float(now-at)/1300.f;if(k>0&&glm::length(p-s.at)>38.f)spot(p+glm::vec3(0,0,6.f*std::sin(t*6.f+float(at%97))),9.f*k+2.f,s.tint,k);}
    }
}
}
