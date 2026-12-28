// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "motor.hpp"
namespace slycoop::motor05469 {
// Small, grounded rest corrections only. No warps, remote actor selection or remote action triggers.
class RestServo {
    std::uint32_t context_{},gen_{};std::uint64_t lastTick_{};
    bool stamp_{};unsigned steady_{};
public:
    void reset(){*this={};}
    template<class Geometry> std::optional<V> desired(Geometry& geom,V foot,double originHeight,V localVelocity,
            const st::Snapshot& w, st::PlayerId self,bool localIdle) {
        if(!self||self>=st::max_players||!w.world||!w.context||w.phase!=st::Phase::free_roam||!localIdle||!bounded(foot)||
           !finite(localVelocity)||std::abs(localVelocity.z)>25||std::hypot(localVelocity.x,localVelocity.y)>120||
           !std::isfinite(originHeight)||originHeight<0||originHeight>180){reset();return {};}
        const auto& p=w.players[self];
        if(!p.connected||!p.pose_ready||p.life!=st::Life::alive||!p.last_sequence||p.pose.animation!=0xA011||p.held.buttons||
           std::abs(int(p.held.x))>8||std::abs(int(p.held.z))>8){reset();return {};}
        if(!stamp_||context_!=w.context||gen_!=p.generation){steady_=0;lastTick_=w.tick;stamp_=true;context_=w.context;gen_=p.generation;return {};}
        if(w.tick<=lastTick_)return {};
        steady_=w.tick-lastTick_>6?1:std::min(16u,steady_+1u);lastTick_=w.tick;
        if(steady_<3)return {}; // at least three fresh host snapshots after stopping
        const V target{p.pose.x_mm*.1,-p.pose.z_mm*.1,p.pose.y_mm*.1-originHeight};
        if(!bounded(target)||std::abs(target.z-foot.z)>14.)return {};
        V correction=target-foot; correction.z=0; const double err=norm(correction);
        if(err<3.||err>145.)return {}; // never teleport or cross between levels of a building
        Shape b;const V base=foot+V{0,0,2.};
        // Check the whole corridor, not just this small velocity update; never steer through scenery.
        auto hit=geom.cast(base,correction,b);
        if(!valid_hit(hit)||hit.hit||hit.embedded)return {};
        // Require near-level, continuously supported ground on the path (max 145 units).
        for(double f:{0.,.25,.5,.75,1.}){
            const auto floor=geom.cast(base+correction*f+V{0,0,3.},{0,0,-13.},b);
            if(!valid_hit(floor)||!floor.hit||floor.embedded||floor.normal.z<.9||floor.t> .75)return {};
        }
        const V targetVel=correction*(std::min(68.,err*2.6)/err);
        const V now{localVelocity.x,localVelocity.y,0};const V diff=targetVel-now;const double speed=norm(diff);
        const V xy=now+diff*(speed>12.?12./speed:1.);
        return V{xy.x,xy.y,localVelocity.z}; // retain gravity and vertical velocity
    }
};
}