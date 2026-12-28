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
    double last=0,period=0,uneven=0,gap=33,late=0;std::uint64_t seq=0;bool on=false;
    void anew(std::uint64_t s,double now,double p,double g){*this=Beat{};on=true;period=p;gap=g;seq=s;last=now;}
    double stamp(std::uint64_t s,double now){
        if(!on||s<=seq||s-seq>240){anew(s,now,0,33);return now;}
        const double n=double(s-seq);if(period<=0)period=std::clamp((now-last)/n,1.,120.);
        const double due=last+period*n,off=now-due;gap+=(std::clamp(now-last,5.,250.)-gap)*.1;
        // Long after its time: the line stood still, and what comes now was sent evenly all the while. Only when it stays so did the sender pause.
        if(off>70){if(late<=0)late=now;}else late=0;
        if(off<-250||off>2500||(late>0&&now-late>450)){anew(s,now,period,gap);return now;}
        uneven=std::max(std::min(std::fabs(off),150.),uneven*.97);seq=s;
        if(late>0){last=due;return last;}
        period=std::clamp(period+off/n*.03,1.,120.);last=due+off*.12;return last;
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
// When the line stands still a runner goes on the way they went, slowing down: at most about `most` ms worth.
inline Place onward(const Line<Place>& l,double t,double most=130){
    Place p=l.items.back().v;const double over=t-l.items.back().t;if(over<=0||l.items.size()<3)return p;
    const auto& a=l.items[l.items.size()-3];const double dt=l.items.back().t-a.t;if(dt<15||dt>400||apart(a.v,p)>1.2*dt)return p;
    const double k=most*(1-std::exp(-over/most))/dt;for(std::size_t i=0;i<2;++i)p.at[i]+=float((p.at[i]-a.v.at[i])*k);return p;}   // never up or down: no walking through the floor
template<class Pose> struct Friend{
    std::array<float,3> slip{},flow{};double drawn=0,back=0;bool going=false;Place last{};
    std::uint64_t who=0;Line<Place> place;Line<Pose> pose;double delay=0,at=0;
    void clear(){place.clear();pose.clear();delay=0;slip={};flow={};going=false;}
    // The place at t. A guess made while the line stood still flows into the known places again over a tenth of a second.
    bool shown(double t,double now,Place& o){
        const Place *a,*b;float u;if(!place.around(t,a,b,u))return false;const double end=place.items.back().t,dt=std::clamp(now-drawn,1.,100.);const bool past=t>end;
        o=past?onward(place,t):between(*a,*b,u);
        const bool anew=going&&(!past||end!=back);const float fade=float(std::exp(-dt/90.));
        for(std::size_t i=0;i<3;++i){if(anew)slip[i]=last.at[i]+flow[i]*float(dt)-o.at[i];slip[i]*=fade;if(std::fabs(slip[i])<.01f)slip[i]=0;o.at[i]+=slip[i];
            flow[i]=drawn>0?(o.at[i]-last.at[i])/float(dt):0;}
        if(std::hypot(slip[0],slip[1],slip[2])>150.f)slip={};
        going=past;back=end;drawn=now;last=o;return true;}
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
