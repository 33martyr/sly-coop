// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original deterministic, collision-checked placement planner. No native writes in this file.
#include "motor.hpp"
#include <span>

namespace slycoop::motor05469 {
constexpr double spawn_separation=125.,spawn_distance_limit=350.;
inline double planar_distance(V a,V b){return std::hypot(a.x-b.x,a.y-b.y);}
inline bool separate(V a,V b,double minimum=spawn_separation){
    return bounded(a)&&bounded(b)&&(std::abs(a.z-b.z)>160.||planar_distance(a,b)>=minimum);
}
inline bool separated_from_all(V target,std::span<const V> occupied){
    return bounded(target)&&std::all_of(occupied.begin(),occupied.end(),[&](V other){return separate(target,other);});
}
template<class Geometry> std::optional<V> find_ground(Geometry& geom,V approximate,Shape shape={}){
    if(!bounded(approximate))return {};
    for(double lift:{2.,12.,32.}){
        V from=approximate+V{0,0,lift};V down{0,0,-lift-25.};
        const auto h=geom.cast(from,down,shape);
        if(!valid_hit(h)||h.embedded||!h.hit||h.normal.z<.7)continue;
        V a=from+down*std::max(0.,h.t-skin/norm(down));
        if(std::abs(a.z-approximate.z)<=22.)return a;
    }
    return {};
}
template<class Geometry> bool unobstructed(Geometry& geom,V from,V delta,Shape s){
    auto h=geom.cast(from,delta,s);return valid_hit(h)&&!h.hit&&!h.embedded;
}
// A continuous upright capsule route, with support checked at intervals <=20 units.
// May stop conservatively on a slope/step. Reject walls, unsupported gaps and excessive elevation changes.
// This is a one-time placement corridor, not an ordinary movement or teleport permission.
template<class Geometry> std::optional<Anchor> grounded_route(Geometry& geom,Anchor from,V goal,double limit=spawn_distance_limit){
    if(!bounded(from.foot)||!bounded(goal)||!std::isfinite(from.yaw)||!std::isfinite(from.originHeight)||
       from.originHeight<0.||from.originHeight>180.||planar_distance(from.foot,goal)>limit||
       std::abs(from.foot.z-goal.z)>30.)return {};
    const Shape shape{};
    const auto base=find_ground(geom,from.foot,shape);if(!base||std::abs(base->z-from.foot.z)>6.)return {};
    V p=*base;
    const unsigned steps=std::max(1u,static_cast<unsigned>(std::ceil(planar_distance(p,goal)/20.)));
    for(unsigned i=1;i<=steps;i++){
        const double f=double(i)/steps;
        const V at{base->x+(goal.x-base->x)*f,base->y+(goal.y-base->y)*f,p.z};
        bool landed=false;
        for(double up:{0.,2.,8.}){
            const V lift{0,0,up};
            if(up>0.&&!unobstructed(geom,p,lift,shape))continue;
            const V origin=p+lift,horiz{at.x-p.x,at.y-p.y,0.};
            if(norm(horiz)>.0001&&!unobstructed(geom,origin,horiz,shape))continue;
            const V high=origin+horiz,down{0,0,-up-14.};
            const auto h=geom.cast(high,down,shape);
            if(!valid_hit(h)||h.embedded||!h.hit||h.normal.z<.7)continue;
            const V next=high+down*std::max(0.,h.t-skin/norm(down));
            if(std::abs(next.z-p.z)>10.||std::abs(next.z-base->z)>28.)continue;
            p=next;landed=true;break;
        }
        if(!landed)return {};
    }
    if(!bounded(p)||planar_distance(p,goal)>.1||std::abs(p.z-goal.z)>25.)return {};
    return Anchor{p,from.originHeight,from.yaw};
}
class SpawnPlanner {
    struct Slot {std::uint32_t generation{};unsigned attempt{};};
    std::array<Slot,st::max_players> slots_{};
public:
    void reset(){slots_={};}
    template<class Geometry> std::optional<Anchor> next(st::PlayerId peer,std::uint32_t generation,
        Geometry& geom,Anchor host,std::span<const V> occupied){
        if(!peer||peer>=st::max_players||!generation||!bounded(host.foot)||!std::isfinite(host.yaw))return {};
        auto& slot=slots_[peer];
        if(slot.generation!=generation)slot={generation,0};
        const unsigned n=slot.attempt++%64u;
        const double radius=145.+65.*double(n/16u);
        // Prefer an assigned angular slot relative to host heading; explore alternate directions in deterministic order.
        const double phase=host.yaw+tau*double(peer-1u)/7.+tau*.25+tau*double(n%16u)/16.;
        const V target=host.foot+V{radius*std::cos(phase),radius*std::sin(phase),0.};
        if(!separate(target,host.foot)||!separated_from_all(target,occupied))return {};
        auto a=grounded_route(geom,host,target);
        if(a&&separate(a->foot,host.foot)&&separated_from_all(a->foot,occupied))return a;
        return {};
    }
};
inline std::optional<V> decoded_foot(const st::Player& p,double lift){
    if(!p.connected||!p.pose_ready||p.life!=st::Life::alive||!std::isfinite(lift)||lift<0||lift>180.)return {};
    const V v{p.pose.x_mm*.1,-p.pose.z_mm*.1,p.pose.y_mm*.1-lift};return bounded(v)?std::optional<V>(v):std::nullopt;
}
template<class Geometry> std::optional<Anchor> validate_own_spawn(Geometry& local,Anchor current,
    const st::Snapshot& w,st::PlayerId own,std::uint32_t localWorld){
    if(!own||own>=st::max_players||!localWorld||w.world!=localWorld||!w.context||w.phase!=st::Phase::free_roam)return {};
    const auto& p=w.players[own];if(!p.generation||p.pose.animation!=0xA011||p.held.buttons||p.held.x||p.held.z)return {};
    const auto target=decoded_foot(p,current.originHeight),host=decoded_foot(w.players[0],current.originHeight);
    if(!target||!host||!separate(*target,*host,spawn_separation-1.)||planar_distance(current.foot,*target)>spawn_distance_limit)return {};
    for(st::PlayerId id=1;id<st::max_players;id++)if(id!=own){
        if(auto peer=decoded_foot(w.players[id],current.originHeight);peer&&!separate(*target,*peer,spawn_separation-1.))return {};
    }
    auto checked=grounded_route(local,current,*target);
    // Compare canonical remote floor to the guest's independently checked native floor.
    if(!checked||std::abs(checked->foot.z-target->z)>2.0)return {};
    return checked;
}
// Once per native world / actual connection generation, independent of host context changes caused by ordinary pause.
// A placement can be requested once, then its actual native position must confirm it before gameplay is enabled.
class JoinPlacement {
    std::uint32_t serial_{},generation_{};st::PlayerId peer_{};int oid_=-1;
    bool complete_{},attempted_{};std::uint32_t requestedContext_{};V requested_{};
public:
    bool key(std::uint32_t serial,std::uint32_t generation,st::PlayerId peer,int oid){
        if(!serial||!generation||!peer||peer>=st::max_players||oid<0)return false;
        if(serial_!=serial||generation_!=generation||peer_!=peer||oid_!=oid){
            *this={};serial_=serial;generation_=generation;peer_=peer;oid_=oid;
        }
        return true;
    }
    bool done() const{return complete_;}
    bool attempted() const{return attempted_;}
    bool request(std::uint32_t context,V checked){
        if(!serial_||complete_||attempted_||!context||!bounded(checked))return false;
        attempted_=true;requestedContext_=context;requested_=checked;return true;
    }
    bool confirm(std::uint32_t context,V actual){
        if(complete_)return true;
        if(!attempted_||context!=requestedContext_||!bounded(actual)||
           planar_distance(actual,requested_)>5.||std::abs(actual.z-requested_.z)>7.)return false;
        complete_=true;return true;
    }
};
}
