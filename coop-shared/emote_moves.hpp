// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Emotes: whole figures, told by where hands and feet are. Our own; no engine types, testable alone. Lengths are measured on Sly
// standing with his arms out: x ahead, y to his left, z up; ankles at -70, shoulders at 57. Others are sized to fit.
#include <algorithm>
#include <cmath>
namespace slycoop::emote {
enum Kind:int{none,wave,bow,cheer,dance,laugh,point,sit,clap,shrug,last=shrug,hold};   // hold: not in the list; the arms alone, a friend on top of them
inline constexpr const char* names[]={"","Wave","Bow","Cheer","Dance","Laugh","Point","Sit down","Clap","Shrug","Hold"};
struct Vec{float x=0,y=0,z=0;};
// Hands are told in the chest's own frame, so they turn with it. way_: where the fingers point.
struct Shape{Vec hip;float yaw=0,pitch=0,roll=0,head=0,nod=0;Vec hand_r,way_r,hand_l,way_l,foot_r,foot_l;};
inline constexpr float pi=3.14159265f;
inline float ease(float u){u=std::clamp(u,0.f,1.f);return u*u*(3-2*u);}
inline constexpr Shape stand{{0,0,0},0,0,0,0,0,{8,-30,6},{.45f,-.1f,-.9f},{8,30,6},{.45f,.1f,-.9f},{0,-14,-70},{4,14,-70}};
inline float length(int k){switch(k){case wave:return 2.4f;case bow:return 2.f;case cheer:return 2.6f;case laugh:return 2.8f;case point:return 1.9f;case clap:return 2.4f;case shrug:return 1.6f;default:return 0;}}   // 0: until the player moves
inline Shape at(int k,float t){
    Shape s=stand;const auto w=[&](float hz){return std::sin(t*hz*2*pi);};const float L=length(k),up=L>0?ease(t/.3f)*ease((L-t)/.3f):1.f;const auto to=[&](Vec& v,Vec q,float u){v={v.x+(q.x-v.x)*u,v.y+(q.y-v.y)*u,v.z+(q.z-v.z)*u};};
    switch(k){
    case wave:to(s.hand_l,{10,44+9*w(2.1f),98},up);to(s.way_l,{.1f,.45f*w(2.1f),1},up);s.roll=-4*up;s.head=8*up;break;
    case bow:s.pitch=58*up;s.nod=14*up;s.hip={-8*up,0,-3*up};to(s.hand_l,{24,-6,24},up);to(s.way_l,{.2f,-1,0},up);to(s.hand_r,{-26,-46,40},up);to(s.way_r,{-.7f,-.6f,.2f},up);break;
    case cheer:{const float j=std::fabs(w(1.3f))*up;s.hip.z=11*j-5*up;s.nod=-10*up;to(s.hand_l,{8,34,104+5*w(2.6f)},up);to(s.way_l,{0,.2f,1},up);to(s.hand_r,{8,-34,104+5*w(2.6f)},up);to(s.way_r,{0,-.2f,1},up);s.foot_r.z+=7*j;s.foot_l.z+=7*j;break;}
    case dance:{const float b=w(1.1f),c=std::sin(t*2.2f*2*pi);s.hip={0,9*b,-9+4*c};s.roll=-9*b;s.yaw=14*b;s.head=-10*b;s.nod=5*c;s.hand_l={26+6*c,26,42+22*b};s.way_l={.5f,.1f,.8f};s.hand_r={26-6*c,-26,42-22*b};s.way_r={.5f,-.1f,.8f};s.foot_l.y=20;s.foot_r.y=-20;s.foot_l.z+=std::max(0.f,-9*b);s.foot_r.z+=std::max(0.f,9*b);break;}
    case laugh:{const float h=w(4.2f)*up;s.pitch=(-9+3*h)*up;s.nod=(-16+4*h)*up;s.hip={0,0,-4*up+1.5f*h};to(s.hand_l,{27,8,26},up);to(s.way_l,{.1f,-1,-.1f},up);to(s.hand_r,{25,-14,20},up);to(s.way_r,{.1f,1,-.1f},up);break;}
    case point:to(s.hand_l,{54,18,58},up);to(s.way_l,{1,-.1f,.05f},up);s.yaw=-10*up;s.hip={4*up,0,-4*up};to(s.foot_l,{18,15,-70},up);break;
    case sit:{const float u=ease(t/.5f);s.hip={-10*u,0,-50*u};s.pitch=-14*u;s.nod=6*u;to(s.hand_l,{-30,32,-2},u);to(s.way_l,{-.6f,.4f,-.7f},u);to(s.hand_r,{-30,-32,-2},u);to(s.way_r,{-.6f,-.4f,-.7f},u);to(s.foot_l,{44,18,-66},u);to(s.foot_r,{40,-16,-66},u);break;}
    case clap:{const float g=5+9*(.5f+.5f*w(2.8f));to(s.hand_l,{36,g,50},up);to(s.way_l,{.5f,-.2f,.85f},up);to(s.hand_r,{36,-g,50},up);to(s.way_r,{.5f,.2f,.85f},up);s.hip.z=-2*up;break;}
    case shrug:to(s.hand_l,{18,46,34},up);to(s.way_l,{.4f,.9f,.3f},up);to(s.hand_r,{18,-46,34},up);to(s.way_r,{.4f,-.9f,.3f},up);s.hip.z=2*up;s.head=9*up;s.roll=4*up;break;
    case hold:s.hand_l={4,27,100};s.way_l={-.1f,-.55f,.8f};s.hand_r={4,-27,100};s.way_r={-.1f,.55f,.8f};break;
    default:break;}
    return s;}
// What the player is doing; the keys and the room menu start it, moving ends it.
inline int now=none,chosen=wave;inline float since=0;inline bool list=false;inline float list_until=0;
inline bool carrying=false;   // Murray has a friend on his hands: the legs walk on
inline void play(int k){if(k<wave||k>last)return;now=chosen=k;since=0;list=false;}
inline void stop(){now=none;}
inline void step(float dt,bool moved){if(!now)return;since+=dt;if((moved&&since>.15f)||(length(now)>0&&since>=length(now)))stop();}
}
