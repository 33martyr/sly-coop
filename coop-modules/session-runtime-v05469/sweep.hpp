// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original conservative vertical-capsule sweeps. No borrowed implementation.
// The BSP is read via a tiny view; no writes to engine geometry or its contact caches.
#include "motor.hpp"
#include <utility>
namespace slycoop::motor05469 {
struct Plane {V n{}; double d{};};
struct Node {int back{-1},front{-1}; Plane plane{}; int side=0;}; // side -1/+1: constant back/front sentinel
inline void earliest(Hit& out,Hit h){
    if(!h.valid){out.valid=false;return;}
    if(h.hit && (!out.hit||h.t<out.t||(h.t==out.t&&h.embedded))) {
        const bool ok=out.valid;out=h;out.valid=ok;
    }
}
struct Interval {double lo=0.,hi=1.;V normal{}; bool hasNormal=false;};
// Intersect interval with d0+u*v<=0; normal points out of that halfspace.
inline bool clip(Interval& q,double d0,double v,V n){
    if(std::abs(v)<1e-10)return d0<=0.;
    const double u=-d0/v;
    if(v<0. && u>=q.lo){q.lo=u;q.normal=n;q.hasNormal=true;}
    if(v>0. && u<q.hi)q.hi=u;
    return q.lo<=q.hi && q.hi>=0 && q.lo<=1.;
}
inline bool valid_shape(Shape s){return std::isfinite(s.radius)&&std::isfinite(s.height)&&s.radius>0&&s.height>=2*s.radius&&s.height<=500.;}
inline bool touches_box(V a,V b,Shape shape,V mn,V mx){
    return std::min(a.x,b.x)-shape.radius<=mx.x&&std::max(a.x,b.x)+shape.radius>=mn.x&&
        std::min(a.y,b.y)-shape.radius<=mx.y&&std::max(a.y,b.y)+shape.radius>=mn.y&&
        std::min(a.z,b.z)<=mx.z&&std::max(a.z,b.z)+shape.height>=mn.z;
}
template<class Tree> Hit sweep_tree(const Tree& tree,V feet,V delta,Shape s,unsigned& nodeFuel){
    Hit h; const V center=feet+V{0,0,s.height*.5};
    if(!bounded(feet)||!bounded(feet+delta)||!valid_shape(s)||tree.size()==0){h.valid=false;return h;}
    // For a non-convex tree, expanded child regions can overlap; descend both, keep the earliest solid.
    // Supporting-plane inflation is conservative near edges/corners; it may stop short but won't cut corners.
    auto visit=[&](auto&& self,int node,Interval q,unsigned depth)->void{
        if(!h.valid||q.lo>q.hi||(h.hit&&q.lo>h.t))return;
        if(!nodeFuel||depth>80){h.valid=false;return;}
        --nodeFuel;
        if(node==-2)return; // explicit empty
        if(node==-3){earliest(h,{q.lo,q.normal,true,!q.hasNormal,true});return;}
        if(node<0||static_cast<std::size_t>(node)>=tree.size()){h.valid=false;return;}
        auto maybe=tree.read(node);if(!maybe){h.valid=false;return;} const Node n=*maybe;
        const int back=n.back==-1?-3:n.back, front=n.front==-1?-2:n.front;
        if(n.side!=0){self(self,n.side<0?back:front,q,depth+1);return;}
        const double len=norm(n.plane.n);
        if(!finite(n.plane.n)||!std::isfinite(n.plane.d)||!std::isfinite(len)||len<1e-8){h.valid=false;return;}
        const V axis=n.plane.n*(1./len);
        const double d=dot(axis,center)-n.plane.d/len, v=dot(axis,delta);
        const double extent=s.radius+(s.height*.5-s.radius)*std::abs(axis.z);
        Interval qb=q,qf=q;
        const bool l=clip(qb,d-extent,v,axis);
        const bool r=clip(qf,-d-extent,-v,axis*(-1.));
        if(l&&r&&qf.lo<qb.lo){self(self,front,qf,depth+1);self(self,back,qb,depth+1);}
        else {if(l)self(self,back,qb,depth+1);if(r)self(self,front,qf,depth+1);}
    };
    visit(visit,0,Interval{},0);return h;
}
inline Hit sweep_sphere(V feet,V delta,Shape s,V pos,double radius){
    Hit h;
    if(!bounded(feet)||!bounded(feet+delta)||!valid_shape(s)||!bounded(pos)||!std::isfinite(radius)||radius<0){
        h.valid=false;return h;
    }
    const double r=s.radius+radius;
    const V rel=feet-pos;
    // Distance from the native sphere centre to the capsule spine is piecewise quadratic:
    // interior of the vertical segment, or one of its two tips.
    std::array<double,4> times{0.,1.,1.,1.};
    if(std::abs(delta.z)>1e-10){
        times[2]=std::clamp((-rel.z-s.radius)/delta.z,0.,1.);
        times[3]=std::clamp((-rel.z-s.height+s.radius)/delta.z,0.,1.);
    }
    std::sort(times.begin(),times.end());
    for(unsigned i=0;i<3;++i){
        const double lo=times[i],hi=times[i+1];if(hi-lo<1e-12)continue;
        V a{rel.x,rel.y,0.},b{delta.x,delta.y,0.};const double z=rel.z+delta.z*(lo+hi)*.5;
        if(z+s.radius>0){a.z=rel.z+s.radius;b.z=delta.z;}
        else if(z+s.height-s.radius<0){a.z=rel.z+s.height-s.radius;b.z=delta.z;}
        const V start=a+b*lo;const double q0=dot(start,start)-r*r;double t=lo;
        if(q0>0){
            const double b2=dot(b,b), dot0=dot(start,b), disc=dot0*dot0-b2*q0;
            if(b2<=1e-16||dot0>=0.||disc<0.)continue;
            // Rationalized entry root avoids cancellation when initially near the sphere.
            t=lo+q0/(-dot0+std::sqrt(disc)); if(t>hi+1e-10)continue;
        }
        const V v=a+b*t;const double len=norm(v);const V n=len>1e-9?v*(1./len):V{};
        const bool embedded=t<=0.&&q0 < -1e-6;
        if(!embedded && (len<1e-9||dot(n,delta)>=-1e-9))continue;
        earliest(h,{std::clamp(t,0.,1.),n,true,embedded,true});break;
    }
    return h;
}
}