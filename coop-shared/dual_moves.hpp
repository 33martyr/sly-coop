// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The dual canes' moves: a clip read at a time, and the speed it goes at. Animations credits go to Jedebiah (dual_clips.hpp);
// the way they are laid on Sly and the times follow Jedebiah's Bandwidth of Thieves. No engine types: testable alone.
#include "dual_clips.hpp"
#include <algorithm>
#include <cmath>
namespace slycoop::dual {
enum Move:int{none,torpedo_,blow_,turn_};
inline constexpr float swing_speed=1.6f,swing_gap=.09f,chain=.9f,after_spin=.6f,torpedo_end=.6f,blend_in=.14f,blend_out=.3f,mirror_time=.06f;
#if COOP_SLY3
inline constexpr float cane_size=.46f;   // his own cane, drawn short
#else
inline constexpr float cane_size=.62f;
#endif
struct Turn{float x=0,y=0,z=0,w=1;};
struct Figure{Turn q[28];float hips[4]{};float way=0;};
inline const clips::Clip* clip(int m){return m==torpedo_?&clips::torpedo:m==blow_?&clips::blow:m==turn_?&clips::turn:nullptr;}
inline float length(int m){const auto* c=clip(m);return c?c->length:0.f;}
inline Turn norm(Turn q){const float l=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);return l>0?Turn{q.x/l,q.y/l,q.z/l,q.w/l}:Turn{};}
inline Turn between(Turn a,Turn b,float u){
    float d=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;if(d<0){d=-d;b={-b.x,-b.y,-b.z,-b.w};}float wa=1-u,wb=u;
    if(d<.9999f){const float o=std::acos(d),s=std::sin(o);wa=std::sin((1-u)*o)/s;wb=std::sin(u*o)/s;}
    return norm({a.x*wa+b.x*wb,a.y*wa+b.y*wb,a.z*wa+b.z*wb,a.w*wa+b.w*wb});}
// Turns come out in the game's axes: x ahead, y to the left, z up. hips: ahead, left, height, the lower ankle's height.
inline Figure at(int m,float t){
    Figure f;const auto* c=clip(m);if(!c)return f;const float p=std::clamp(t,0.f,c->length)*30.f;const int i=std::min(int(p),c->count-1),j=std::min(i+1,c->count-1);const float u=std::clamp(p-float(i),0.f,1.f);
    const auto &a=c->frame[i],&b=c->frame[j];const auto q=[](const std::int16_t* v){return norm({float(v[2]),float(v[0]),float(v[1]),float(v[3])});};
    for(int k=0;k<28;++k)f.q[k]=between(q(a.q[k]),q(b.q[k]),u);
    const auto mix=[u](float x,float y){return x+(y-x)*u;};f.hips[0]=mix(a.hips[2],b.hips[2]);f.hips[1]=mix(a.hips[0],b.hips[0]);f.hips[2]=mix(a.hips[1],b.hips[1]);f.hips[3]=mix(a.hips[3],b.hips[3]);f.way=mix(a.way,b.way);return f;}
inline float unit=80.f;   // game units in a metre of the clips, for the Sly in this world (dual_pose.hpp)
inline float speed(int m,float t){const auto* c=clip(m);if(!c||t>=c->length)return 0;constexpr float d=1.f/15;return std::max(0.f,(at(m,std::min(t+d,c->length)).way-at(m,t).way)/d*unit);}
// The joints of the clips: parent, the next one down, the way there when the figure stands with its arms out.
inline constexpr int parent[28]={-1,0,1,2,3,4,3,6,7,8,3,10,11,12,0,14,15,16,0,18,19,20,9,9,9,13,13,13},next[28]={1,2,3,4,5,-1,7,8,9,24,11,12,13,27,15,16,17,-1,19,20,21,-1,-1,-1,-1,-1,-1,-1};
inline constexpr float out[28][3]={{0,0,1},{.07f,0,1},{0,0,1},{-.07f,0,1},{0,0,1},{0,0,1},{0,1,0},{0,1,0},{0,1,0},{.1f,1,0},{0,-1,0},{0,-1,0},{0,-1,0},{.1f,-1,0},{.02f,0,-1},{-.05f,0,-1},{.9f,0,-.45f},{1,0,0},{.02f,0,-1},{-.05f,0,-1},{.9f,0,-.45f},{1,0,0},{.8f,.6f,0},{0,1,0},{0,1,0},{.8f,-.6f,0},{0,-1,0},{0,-1,0}};
// Sly's own joint for each, Sly 2's numbers (-1: he has none)
inline constexpr int joint[28]={312,4249,4251,-1,-1,4260,-1,28,30,13,-1,29,31,12,24,26,19,21,25,27,18,20,-1,-1,-1,-1,-1,-1};
}
