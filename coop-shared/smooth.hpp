// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Friends move in steps of about 1/30 s, unevenly over a network. They are shown a moment late, between two known places.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
namespace slycoop::smooth {
// Turns uneven arrivals into the even times at which the sender took the samples.
struct Beat{
    double last=0,period=0,uneven=0,gap=33;std::uint64_t seq=0;bool on=false;
    double stamp(std::uint64_t s,double now){
        if(!on||s<=seq||s-seq>240){*this=Beat{};on=true;seq=s;last=now;return now;}
        const double n=double(s-seq);if(period<=0)period=std::clamp((now-last)/n,1.,120.);
        const double due=last+period*n,off=now-due;gap+=(std::clamp(now-last,5.,250.)-gap)*.1;
        if(std::fabs(off)>250){const double p=period,g=gap;*this=Beat{};on=true;period=p;gap=g;seq=s;last=now;return now;}
        uneven=std::max(std::fabs(off),uneven*.97);period=std::clamp(period+off/n*.03,1.,120.);seq=s;last=due+off*.12;return last;
    }
};
template<class V> struct Line{
    struct Item{double t;V v;};std::deque<Item> items;Beat beat;std::uint64_t seen=0;bool any=false;
    void clear(){items.clear();beat=Beat{};any=false;}
    bool add(std::uint64_t s,double now,V v){if(any&&s==seen)return false;seen=s;any=true;const double t=beat.stamp(s,now);if(!items.empty()&&t<=items.back().t){if(t<items.back().t-250)items.clear();else return true;}
        items.push_back({t,std::move(v)});while(items.size()>12)items.pop_front();return true;}
    // The two samples around t, and how far between them; past the last one, the last one.
    bool around(double t,const V*& a,const V*& b,float& u)const{
        if(items.empty())return false;if(t<=items.front().t){a=b=&items.front().v;u=0;return true;}
        for(std::size_t i=1;i<items.size();++i)if(t<=items[i].t){a=&items[i-1].v;b=&items[i].v;u=float((t-items[i-1].t)/std::max(1e-6,items[i].t-items[i-1].t));return true;}
        a=b=&items.back().v;u=0;return true;}
};
struct Place{std::array<float,3> at{};float yaw=0;};
inline Place between(const Place& a,const Place& b,float u){Place o;for(int i=0;i<3;++i)o.at[std::size_t(i)]=a.at[std::size_t(i)]+(b.at[std::size_t(i)]-a.at[std::size_t(i)])*u;
    o.yaw=a.yaw+std::remainder(b.yaw-a.yaw,6.2831853f)*u;return o;}
inline float apart(const Place& a,const Place& b){return std::hypot(a.at[0]-b.at[0],a.at[1]-b.at[1],a.at[2]-b.at[2]);}
template<class Pose> struct Friend{
    std::uint64_t who=0;Line<Place> place;Line<Pose> pose;double delay=0,at=0;
    void clear(){place.clear();pose.clear();delay=0;}
    void take(std::uint64_t key,std::uint64_t s,double now,const Place& p){if(key!=who){clear();who=key;}
        if(!place.items.empty()&&apart(place.items.back().v,p)>400.f)clear();   // moved to another place: no flight across the map
        place.add(s,now,p);}
    double when(double now){
        double want=0;const auto need=[&](const Beat& b){want=std::max(want,b.gap*1.6+b.uneven*1.2);};need(place.beat);if(pose.any)need(pose.beat);
        want=std::clamp(want,45.,220.);const double dt=std::clamp(now-at,0.,100.);at=now;
        delay=delay<=0?want:delay+std::clamp(want-delay,-.04*dt,.08*dt);return now-delay;}
};
inline std::array<std::array<float,3>,8> lag{};   // shown place minus the last known one, for the name above
}
