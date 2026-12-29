// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The dual canes' own animations: key poses of a whole figure, both hands in use. Lengths in the game's units, measured on
// Sly standing with his arms out: x ahead, y to his left, z up; feet at -70, shoulders at 57. No engine types: testable alone.
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
namespace slycoop::dual {
enum Move:int{none,torpedo_=2,idle,run,guard,slash_right,slash_left,cross,slam,rise,whirl,leap,fall,tuck,tumble};
struct Vec{float x=0,y=0,z=0;};
// Hands and canes are told in the chest's own frame, so they turn with it. A cane is the way its hook points.
struct Shape{
    Vec hip;float yaw=0,pitch=0,roll=0,head=0;Vec hand_r,cane_r,hand_l,cane_l,foot_r,foot_l;float spin=0;
    float* begin(){return &hip.x;}const float* begin()const{return &hip.x;}static constexpr int count=26;
};
static_assert(sizeof(Shape)==sizeof(float)*Shape::count);
inline Shape between(const Shape& a,const Shape& b,float u){Shape o;for(int i=0;i<Shape::count;++i)o.begin()[i]=a.begin()[i]+(b.begin()[i]-a.begin()[i])*u;return o;}
inline float ease(float u){u=std::clamp(u,0.f,1.f);return u*u*(3-2*u);}
inline Shape mirrored(const Shape& s){const auto f=[](Vec v){v.y=-v.y;return v;};Shape o=s;o.hip=f(s.hip);o.yaw=-s.yaw;o.roll=-s.roll;o.head=-s.head;
    o.hand_r=f(s.hand_l);o.hand_l=f(s.hand_r);o.cane_r=f(s.cane_l);o.cane_l=f(s.cane_r);o.foot_r=f(s.foot_l);o.foot_l=f(s.foot_r);o.spin=-s.spin;return o;}
struct Key{float t;Shape s;};
//                               hip            yaw pitch roll head  right hand     right cane      left hand      left cane       right foot      left foot      spin
inline constexpr Shape ready {{0,0,-10},      8, 14, 0, -6, {26,-32,38},{.45f,-.35f,.82f}, {32,24,34},{-.55f,.55f,-.62f}, {-22,-20,-70},{22,18,-70},0};
inline constexpr Shape easy  {{0,0,0},        0,  0, 0,  0, {30,-34,40},{.35f,-.3f,.88f},{10,40,26},{-.7f,.3f,.62f},  {0,-14,-70},{6,14,-70},0};
inline constexpr Shape swept {{0,0,-6},       0, 24, 0,  0, {-26,-34,26},{-.92f,-.25f,.28f},{-26,34,26},{-.92f,.25f,.28f}, {0,-14,-70},{6,14,-70},0};
inline constexpr Shape leaping{{0,0,0},      0,  0, 0,  0, {-4,-52,40},{-.55f,-.72f,-.42f}, {-4,52,40},{-.55f,.72f,-.42f}, {0,-14,-70},{6,14,-70},0};
inline constexpr Shape falling{{0,0,0},      0,  0, 0,  0, {4,-54,78},{-.35f,-.55f,.76f},  {4,54,78},{-.35f,.55f,.76f},   {0,-14,-70},{6,14,-70},0};
inline constexpr Shape tucked {{0,0,0},      0,  0, 0,  0, {30,-12,30},{.1f,.9f,.42f},     {34,12,40},{.1f,-.9f,.42f},    {0,-14,-70},{6,14,-70},0};
inline constexpr Shape curled {{0,0,-42},    0, 78, 0, 30, {34,-14,20},{.1f,.9f,.42f},     {36,14,26},{.1f,-.9f,.42f},    {8,-14,-58},{14,14,-56},0};
inline constexpr Key slash_keys[]={
    {0.00f,{{-6,0,-10}, -50, 4, -6, 34, {-10,-50,62},{-.55f,-.55f,.62f}, {34,16,38},{-.5f,.7f,-.4f},   {-24,-22,-70},{20,18,-70},0}},
    {0.07f,{{2,0,-13},  -18,12, -4, 14, {32,-46,52},{.55f,-.8f,.2f},     {30,22,36},{-.6f,.6f,-.45f},  {-24,-22,-70},{28,18,-70},0}},
    {0.12f,{{10,0,-16},  32,18,  4,-22, {54,-2,42},{.62f,.78f,0},        {4,38,40},{-.8f,.5f,.1f},     {-26,-20,-70},{34,18,-70},0}},
    {0.20f,{{12,0,-16},  64,20,  8,-44, {20,36,34},{-.35f,.9f,-.25f},    {-20,42,48},{-.75f,.5f,.4f},  {-26,-20,-70},{34,18,-70},0}},
    {0.38f,ready}};
inline constexpr Key cross_keys[]={
    {0.00f,{{-6,0,-4},  0,-16,0,0, {4,-38,88},{-.45f,-.45f,.77f}, {4,38,88},{-.45f,.45f,.77f},  {-22,-20,-70},{14,18,-70},0}},
    {0.07f,{{-4,0,2},   0,-20,0,0, {8,-34,94},{-.2f,-.4f,.9f},    {8,34,94},{-.2f,.4f,.9f},     {-22,-20,-70},{24,18,-70},0}},
    {0.14f,{{14,0,-20}, 0, 30,0,0, {50,10,34},{.8f,.55f,-.25f},   {50,-10,40},{.8f,-.55f,-.25f},{-30,-20,-70},{38,18,-70},0}},
    {0.22f,{{16,0,-22}, 0, 38,0,0, {10,42,8},{-.1f,.92f,-.4f},    {10,-42,14},{-.1f,-.92f,-.4f},{-30,-20,-70},{38,18,-70},0}},
    {0.42f,ready}};
inline constexpr Key slam_keys[]={
    {0.00f,{{0,0,-24},  0, 22,0,0, {-22,-38,20},{-.8f,-.25f,-.55f},{-22,38,20},{-.8f,.25f,-.55f}, {-12,-20,-70},{12,20,-70},0}},
    {0.09f,{{2,0,20},   0,-26,0,0, {-8,-18,96},{-.75f,-.1f,.65f},  {-8,18,96},{-.75f,.1f,.65f},   {-16,-16,-46},{4,16,-50},0}},
    {0.17f,{{16,0,-20}, 0, 46,0,0, {54,-12,40},{.98f,-.05f,.15f},  {54,12,40},{.98f,.05f,.15f},   {-20,-24,-70},{26,24,-70},0}},
    {0.28f,{{16,0,-26}, 0, 58,0,0, {46,-14,10},{.88f,-.05f,-.45f}, {46,14,10},{.88f,.05f,-.45f},  {-20,-24,-70},{26,24,-70},0}},
    {0.48f,ready}};
inline constexpr Key rise_keys[]={
    {0.00f,{{2,0,-28},  0, 40,0,0, {20,26,4},{.15f,.85f,-.5f},     {20,-26,10},{.15f,-.85f,-.5f}, {-20,-22,-70},{22,20,-70},0}},
    {0.09f,{{6,0,-14},  0, 16,0,0, {54,-4,40},{.92f,-.1f,.35f},    {54,4,46},{.92f,.1f,.35f},     {-20,-22,-70},{24,20,-70},0}},
    {0.17f,{{8,0,16},   0,-14,0,0, {30,-42,84},{.25f,-.55f,.8f},   {30,42,84},{.25f,.55f,.8f},    {-14,-16,-48},{12,14,-54},0}},
    {0.28f,{{4,0,6},    0,-18,0,0, {2,-56,74},{-.45f,-.7f,.55f},   {2,56,74},{-.45f,.7f,.55f},    {-16,-18,-62},{12,16,-62},0}},
    {0.48f,ready}};
inline constexpr Key whirl_keys[]={
    {0.00f,{{0,0,-14},  0, 6,0,0, {10,-52,46},{.35f,-.93f,0},      {10,52,46},{.35f,.93f,0},      {-4,-18,-70},{8,18,-70},0}},
    {0.08f,{{0,0,-20},  0, 8,0,0, {-6,-60,48},{-.62f,-.78f,.05f},  {-6,60,48},{-.62f,.78f,.05f},  {-6,-20,-70},{10,20,-70},90}},
    {0.42f,{{0,0,-14},  0, 6,0,0, {-6,-60,54},{-.62f,-.78f,.05f},  {-6,60,42},{-.62f,.78f,.05f},  {-6,-18,-70},{8,18,-70},680}},
    {0.52f,{{0,0,-10},  8,14,0,-6,{26,-32,38},{.45f,-.35f,.82f},   {32,24,34},{-.55f,.55f,-.62f}, {-22,-20,-70},{22,18,-70},720}}};
inline Shape at(std::span<const Key> k,float t){
    if(t<=k.front().t)return k.front().s;for(std::size_t i=1;i<k.size();++i)if(t<=k[i].t)return between(k[i-1].s,k[i].s,ease((t-k[i-1].t)/(k[i].t-k[i-1].t)));return k.back().s;}
inline Shape shape(int move,float t,float clock){
    const auto wave=[&](float rate){return std::sin(clock*rate);};
    switch(move){
    case slash_right:return at(slash_keys,t);case slash_left:return mirrored(at(slash_keys,t));case cross:return at(cross_keys,t);case slam:return at(slam_keys,t);case rise:return at(rise_keys,t);
    case whirl:{Shape s=at(whirl_keys,t);s.spin=720.f*ease(t/.52f);return s;}
    case idle:{Shape s=easy;s.hand_r.z+=1.2f*wave(2.f);s.hand_l.z+=1.f*wave(2.f);return s;}
    case run:{Shape s=swept;s.hand_r.x+=7*wave(11.f);s.hand_l.x-=7*wave(11.f);return s;}
    case leap:return leaping;case tuck:return tucked;
    case fall:{Shape s=falling;s.hand_r.z+=4*wave(13.f);s.hand_l.z-=4*wave(13.f);return s;}
    default:{Shape s=ready;s.hand_r.z+=2*wave(5.f);s.hand_l.z+=2*wave(5.f+.7f);return s;}
    }
}
inline bool whole(int move){return move>=slash_right&&move<=whirl;}   // the whole body, else only the arms
}
