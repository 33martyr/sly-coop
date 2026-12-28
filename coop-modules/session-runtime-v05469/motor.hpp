// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original, host-owned remote kinematic motor. Native axes: X/Y horizontal; Z up.
#include "coop_state.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <cstdio>

namespace slycoop::motor05469 {
namespace st = slycoop::state;
struct V {
    double x{},y{},z{};
    V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b) const {return {x-b.x,y-b.y,z-b.z};}
    V operator*(double k) const {return {x*k,y*k,z*k};}
};
inline double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline double norm(V a){return std::sqrt(dot(a,a));}
inline bool finite(V a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
inline bool bounded(V a){return finite(a)&&std::max({std::abs(a.x),std::abs(a.y),std::abs(a.z)}) < 9999900.;}
struct Shape {double radius=30., height=140.;}; // provisional Sly capsule, feet origin
struct Hit {double t=1.;V normal{}; bool hit=false, embedded=false, valid=true;int owner=-1,tag=-1;unsigned reason{};};
struct Anchor {V foot{}; double originHeight=75., yaw=0.;}; // trusted host placement ONLY
enum class Problem : unsigned { ok, bad_sweep, embedded_sweep, bad_support, embedded_support, bounds_or_drop, lost_authority, cannot_publish };
struct Fault {Problem why{};Hit hit{};V from{},delta{};};
struct Body {V foot{}; Shape shape{}; double originHeight=75., yaw=0., vertical=0.; bool grounded{}; unsigned motion=1;};
constexpr double tau = 6.2831853071795864769, dt = 1./st::ticks_per_second, skin=.15;
constexpr unsigned jump=1, sprint=2, inputLease=8; // these are OUR control bits
// Three consecutive ordinary simulation frames prevent a transient one-frame unlock between scripted scenes
// from being mistaken for restored control. The caller must check the engine's actual pad and pause state.
class PlayReadiness {
    unsigned playable_{};
public:
    bool observe(bool raw){if(!raw){playable_=0;return false;}if(playable_<3)++playable_;return playable_==3;}
    void reset(){playable_=0;}
};
// Sample every native simulation step (typically about 60 Hz), consume on 30 Hz output ticks.
class FrameControls {
    st::Controls latest_{}; std::array<bool,8> edges_{}; unsigned count_{};
    bool initialized_{},blockUntilRelease_{},last_{};
public:
    void observe(st::Controls c){
        const bool raw=(c.buttons&jump)!=0;
        if(!initialized_){initialized_=true;blockUntilRelease_=raw;}
        if(!raw)blockUntilRelease_=false;
        const bool held=raw&&!blockUntilRelease_;
        if(held!=last_){if(count_<edges_.size())edges_[count_++]=held;else edges_.back()=held;last_=held;}
        c.buttons=static_cast<std::uint8_t>((c.buttons&~jump)|(held?jump:0u));latest_=c;
    }
    st::Controls take(){
        auto r=latest_;
        if(count_){r.buttons=static_cast<std::uint8_t>((r.buttons&~jump)|(edges_[0]?jump:0u));
            for(unsigned k=1;k<count_;++k){edges_[k-1]=edges_[k];}--count_;}
        return r;
    }
};
inline bool valid_hit(Hit h){
    if (!h.valid || !std::isfinite(h.t) || h.t<0 || h.t>1) return false;
    return !h.hit || h.embedded || (finite(h.normal)&&std::abs(dot(h.normal,h.normal)-1.)<.003);
}
inline std::optional<st::Pose> pose(const Body& b){
    const V orig=b.foot+V{0,0,b.originHeight};
    if(!bounded(orig)||!std::isfinite(b.yaw)||b.motion<1||b.motion>5) return {};
    double a=std::fmod(b.yaw,tau); if(a<0) a+=tau;
    return st::Pose{static_cast<std::int32_t>(std::llround(orig.x*10.)),static_cast<std::int32_t>(std::llround(orig.z*10.)),
        static_cast<std::int32_t>(std::llround(-orig.y*10.)),static_cast<std::uint16_t>(static_cast<unsigned>(std::llround(a*(65536./tau))) & 65535u),
        static_cast<std::uint16_t>(0xA010u | b.motion)}; // same Sly/action schema as avatar-v05469
}

// Only reuse a previous trusted position after an ordinary pause in the same place.
// A scripted relocation, map reload, changed generation, or an airborne/unverified peer gets a new verified spawn.
class ParkedSlots {
    struct Saved {std::uint32_t gen{};std::optional<Anchor> at;};
    std::array<Saved,st::max_players> slots_{};std::uint32_t serial_{};V host_{};bool reusable_{};
public:
    void clear(){*this={};}
    void park(std::uint32_t serial,V origin){clear();if(serial&&bounded(origin)){serial_=serial;host_=origin;}}
    void keep(st::PlayerId peer,std::uint32_t gen,const Body& b){
        if(!serial_||peer==0||peer>=st::max_players||!gen||!b.grounded||!bounded(b.foot))return;
        slots_[peer]={gen,Anchor{b.foot,b.originHeight,b.yaw}};
    }
    bool resume(std::uint32_t serial,V origin){
        reusable_=serial&&serial==serial_&&bounded(origin)&&norm(origin-host_)<=512.;
        if(!reusable_){clear();}return reusable_;
    }
    std::optional<Anchor> take(st::PlayerId id,std::uint32_t gen){
        if(!reusable_||id==0||id>=st::max_players)return {};
        auto entry=slots_[id];slots_[id]={};
        return entry.gen==gen?entry.at:std::nullopt;
    }
};

class HostPlayerMotors {
    struct Slot {
        Body b{}; std::uint32_t generation{}, context{}; std::uint64_t received{}, lastStep{};
        double lastFloor{}; Fault fault{}; st::Controls input{}; bool seeded{},fresh{},pendingJump{},lastJump{},stepped{},contactValid{};
    };
    std::array<Slot,st::max_players> slots_{};bool trace_{};
    static bool remote(st::PlayerId id){return id>0 && id<st::max_players;}
    static bool matches(const Slot& s,const st::Snapshot& w, st::PlayerId id){
        const auto& p=w.players[id];return s.seeded&&w.world&&s.context==w.context&&p.connected&&s.generation==p.generation;
    }
    template<class Geometry> static bool advance(Slot& s,Geometry& geom,st::Controls c,bool jumpEdge,bool traceJump=false) {
        s.fault={};auto b=s.b; double x=c.x/127., y=-c.z/127.; const double mag=std::hypot(x,y);
        if(mag<.12) x=y=0.; else if(mag>1.) {x/=mag;y/=mag;}
        if(x||y) b.yaw=std::atan2(y,x);
        const V initial=b.foot;
        const double speed=(c.buttons&sprint)?740.:370.;
        if(b.grounded&&jumpEdge) {b.vertical=690.;b.grounded=false;}
        b.vertical=std::max(-1100.,b.vertical-1750.*dt);
        V remaining{x*speed*dt,y*speed*dt,b.vertical*dt}; b.grounded=false;
        for(int iter=0;iter<5&&norm(remaining)>.0001;++iter){
            auto h=geom.cast(b.foot,remaining,b.shape);
            if(traceJump)std::fprintf(stderr,"[Open motor] jump sweep iter=%d delta=(%.2f,%.2f,%.2f) valid=%d hit=%d embedded=%d t=%.5f normal=(%.2f,%.2f,%.2f) reason=%u owner=%d tag=%d\n",
                iter,remaining.x,remaining.y,remaining.z,int(h.valid),int(h.hit),int(h.embedded),h.t,h.normal.x,h.normal.y,h.normal.z,h.reason,h.owner,h.tag);
            if(!valid_hit(h)||h.embedded){s.fault={h.embedded?Problem::embedded_sweep:Problem::bad_sweep,h,b.foot,remaining};return false;}
            if(!h.hit){b.foot=b.foot+remaining;break;}
            const double distance=norm(remaining);
            const double stop=std::clamp(h.t-skin/distance,0.,1.);
            b.foot=b.foot+remaining*stop;
            remaining=remaining*(1.-h.t);
            V n=h.normal;
            if(n.z>=.7 && b.vertical<=0.) {b.vertical=0;b.grounded=true;}
            else if(n.z<-.4 && b.vertical>0.) b.vertical=0.;
            else if(n.z>0. && n.z<.7) {n.z=0;const double k=norm(n);if(k>0)n=n*(1./k);}
            const double inward=dot(remaining,n);
            if(inward>=-1e-8)break; // no progress through a grazing/ambiguous constraint
            remaining=remaining-n*inward;
        }
        // Ground snap only while descending. Probe from the already-cleared position.
        if(b.vertical<=0.) {
            const V down{0,0,-2.5};const auto h=geom.cast(b.foot,down,b.shape);
            if(!valid_hit(h)||h.embedded){s.fault={h.embedded?Problem::embedded_support:Problem::bad_support,h,b.foot,down};return false;}
            if(h.hit&&h.normal.z>=.7){
                b.foot=b.foot+down*std::clamp(h.t-skin/2.5,0.,1.);
                b.vertical=0.;b.grounded=true;
            }
        }
        if(!bounded(b.foot)||norm(b.foot-initial)>60.||b.foot.z < s.lastFloor-1400.){s.fault={Problem::bounds_or_drop,{},initial,b.foot-initial};return false;}
        const double actualSpeed=std::hypot(b.foot.x-initial.x,b.foot.y-initial.y)/dt;
        b.motion=b.grounded?(actualSpeed<35.?1:(actualSpeed<300.?2:3)):(b.vertical>0.?4:5);
        if(b.grounded)s.lastFloor=b.foot.z;
        s.b=b;
        return true;
    }
public:
    void trace(bool v){trace_=v;}
    // Called after HostState::join/load_world. Never seed this from a packet or presence marker.
    template<class Geometry> bool spawn(st::HostState& host,st::PlayerId id,Geometry& geom,Anchor at) {
        if(!remote(id)||!bounded(at.foot)||!std::isfinite(at.originHeight)||at.originHeight<0.||at.originHeight>180.||!std::isfinite(at.yaw))return false;
        const auto& w=host.snapshot(); const auto& p=w.players[id];
        if(!w.world||!p.connected||p.life!=st::Life::alive||matches(slots_[id],w,id))return false;
        for(double lift:{2.,12.,32.}){
            Slot s; s.b.foot=at.foot+V{0,0,lift};s.b.originHeight=at.originHeight;s.b.yaw=at.yaw;
            const V drop{0,0,-lift-48.};const auto h=geom.cast(s.b.foot,drop,s.b.shape);
            if(!valid_hit(h)||h.embedded||!h.hit||h.normal.z<.7)continue;
            s.b.foot=s.b.foot+drop*std::max(0.,h.t-skin/norm(drop));s.b.grounded=true;s.lastFloor=s.b.foot.z;
            s.context=w.context;s.generation=p.generation;s.seeded=s.contactValid=true;
            auto wire=pose(s.b);if(!wire||!host.set_pose(id,*wire)) return false;
            slots_[id]=s;return true;
        }
        return false;
    }
    void clear(st::PlayerId id){if(remote(id))slots_[id]={};}
    void reset(){slots_={};}
    // Clear only the owned prototype motor's pending control/edge, not any
    // native actor, world transform, sequence or another player's controller.
    void neutral_input(const st::HostState& host,st::PlayerId id){
        if(!remote(id))return;
        auto& s=slots_[id];
        if(!matches(s,host.snapshot(),id))return;
        s.input={};s.fresh=false;s.pendingJump=false;s.lastJump=false;
    }
    // Called with Event.peer supplied by the accepted connection, never an id from a payload.
    // Other command kinds must be independently authorized by their own modules.
    st::Result input(st::HostState& host,st::PlayerId from,const st::Command& cmd){
        if(!remote(from)||cmd.action!=st::Action::input||(cmd.controls.buttons&~(jump|sprint)))return st::Result::invalid;
        auto& s=slots_[from]; const auto& w=host.snapshot();
        if(!matches(s,w,from))return st::Result::not_allowed;
        const auto res=host.apply(from,cmd);
        if(res!=st::Result::applied)return res;
        s.input=cmd.controls;const bool down=(s.input.buttons&jump)!=0;
        s.pendingJump |= down&&!s.lastJump; s.lastJump=down;s.received=w.tick;s.fresh=true;
        return res;
    }
    // Call once per host tick (after native physics), not per packet. Identical tick -> no further motion.
    template<class Geometry> void step(st::HostState& host,Geometry& terrain){
        const auto& w=host.snapshot();
        for(st::PlayerId id=1;id<st::max_players;++id){auto& s=slots_[id];
            if(!matches(s,w,id)){s={};continue;}
            if(w.players[id].life!=st::Life::alive){s={};continue;}
            if(!w.players[id].pose_ready||pose(s.b)!=std::optional<st::Pose>{w.players[id].pose}){s={};continue;}
            if(s.stepped&&s.lastStep==w.tick)continue;
            s.stepped=true;s.lastStep=w.tick;
            const bool leased=s.fresh&&w.tick>=s.received&&w.tick-s.received<inputLease;
            const bool edge=s.pendingJump&&leased;s.pendingJump=false;
            Slot trial=s; s.contactValid=false;
            if(trace_&&edge)std::fprintf(stderr,"[Open motor] host jump consume slot=%u tick=%llu seq=%u grounded=%d footZ=%.2f\n",
                unsigned(id),static_cast<unsigned long long>(w.tick),w.players[id].last_sequence,int(trial.b.grounded),trial.b.foot.z);
            const bool advanced=advance(trial,terrain,leased?s.input:st::Controls{},edge,trace_&&edge);
            if(trace_&&edge)std::fprintf(stderr,"[Open motor] host jump result slot=%u advanced=%d grounded=%d motion=%u dz=%.2f vertical=%.2f fault=%u\n",
                unsigned(id),int(advanced),int(trial.b.grounded),trial.b.motion,trial.b.foot.z-s.b.foot.z,trial.b.vertical,unsigned(trial.fault.why));
            if(!advanced){s.fault=trial.fault;continue;}
            if(const auto wpose=pose(trial.b);wpose&&host.set_pose(id,*wpose)){s=trial;s.contactValid=true;}
        }
    }
    // An observed native-root mismatch is a proposed *bounded correction*, never a position assignment.
    // The host's own static terrain must allow the horizontal segment and the grounded endpoint.
    // Refuse large errors, unleased movement, air, or a distant neutral claim. No snap.
    template<class Geometry> bool reconcile_ground(st::HostState& host,st::PlayerId id,Geometry& geom,V observedFoot,double* errorOut=nullptr){
        if(!remote(id)||!bounded(observedFoot))return false;
        auto& s=slots_[id];const auto& w=host.snapshot();
        if(!matches(s,w,id)||!s.contactValid||!s.b.grounded||w.players[id].life!=st::Life::alive||
           !s.fresh||w.tick<s.received||w.tick-s.received>=inputLease||
           pose(s.b)!=std::optional<st::Pose>{w.players[id].pose})return false;
        V offset=observedFoot-s.b.foot;const double z=offset.z;offset.z=0;
        const double err=norm(offset);if(errorOut)*errorOut=err;
        if(!std::isfinite(err)||err<=15.||err>500.||std::abs(z)>16.)return false;
        const double mag=std::hypot(double(s.input.x),double(s.input.z))/127.;
        if(mag<.12&&err>80.)return false;
        // Correct at no more than 12 units per host step under accepted movement, or 3 at rest.
        // This is well under the canonical sweep's existing bounded movement envelope.
        const double cap=mag<.12?3.:12.;
        const V correction=offset*(std::min(cap,err*.16)/err);
        const V initial=s.b.foot, lifted=initial+V{0,0,2.};
        const auto up=geom.cast(initial,{0,0,2.},s.b.shape);
        if(!valid_hit(up)||up.hit||up.embedded)return false;
        const auto travel=geom.cast(lifted,correction,s.b.shape);
        if(!valid_hit(travel)||travel.hit||travel.embedded)return false;
        const V end=lifted+correction, down{0,0,-12.};
        const auto floor=geom.cast(end,down,s.b.shape);
        if(!valid_hit(floor)||floor.embedded||!floor.hit||floor.normal.z<.7)return false;
        const V result=end+down*std::clamp(floor.t-skin/12.,0.,1.);
        if(!bounded(result)||std::abs(result.z-initial.z)>5.||norm(result-initial)>15.)return false;
        Body b=s.b;b.foot=result;const auto packet=pose(b);
        if(!packet||!host.set_pose(id,*packet))return false;
        s.b=b;s.lastFloor=b.foot.z;return true;
    }
    Fault fault(st::PlayerId id) const{return remote(id)?slots_[id].fault:Fault{};}
    // The last authoritative capsule, for rendering/host-local validation. Never gives a LO*.
    std::optional<Body> body(const st::HostState& host,st::PlayerId id) const {
        if(!remote(id))return {};
        const auto& s=slots_[id];const auto& w=host.snapshot();
        if(!matches(s,w,id)||!s.contactValid||w.players[id].life!=st::Life::alive||!w.players[id].pose_ready||pose(s.b)!=std::optional<st::Pose>{w.players[id].pose})return {};
        return s.b;
    }
};
}