// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "coop_state.hpp"
#include <algorithm>
#include <bit>
#include <limits>
#include <utility>

namespace slycoop::state {
namespace {
constexpr auto u32_max = std::numeric_limits<std::uint32_t>::max();
constexpr auto u64_max = std::numeric_limits<std::uint64_t>::max();
constexpr bool in_bounds(std::int32_t v) noexcept { return v >= -100000000 && v <= 100000000; }
constexpr bool valid_pose(Pose p) noexcept { return in_bounds(p.x_mm)&&in_bounds(p.y_mm)&&in_bounds(p.z_mm); }
constexpr bool valid_controls(Controls c) noexcept { return c.x!=-128 && c.z!=-128 && (c.buttons&0xf0u)==0; }
constexpr bool valid_kind(ObjectKind k) noexcept {
    return k==ObjectKind::pickup || k==ObjectKind::guard || k==ObjectKind::prop;
}
constexpr bool near(Pose a,Pose b,std::int32_t radius) noexcept {
    const auto dx=std::int64_t(a.x_mm)-b.x_mm, dy=std::int64_t(a.y_mm)-b.y_mm, dz=std::int64_t(a.z_mm)-b.z_mm;
    // The box check also prevents overflow even if a future adapter changes coordinate bounds.
    if(dx < -radius || dx > radius || dy < -radius || dy > radius || dz < -radius || dz > radius) return false;
    return dx*dx+dy*dy+dz*dz <= std::int64_t(radius)*radius;
}
void release(Player& p) noexcept { p.revive_target=no_player; p.revive_ticks=0; }
void reset_life(Player& p) noexcept {
    p.held={}; p.down_ticks=0; release(p);
    if(p.connected && p.life != Life::alive) { p.life=Life::alive; p.health=100; }
}
void touch(Snapshot& s) noexcept { if(s.revision!=u64_max) ++s.revision; }
template<class V> auto lower_object(V& objects,std::uint32_t id) {
    return std::lower_bound(objects.begin(),objects.end(),id,
        [](const WorldObject& o,std::uint32_t n){return o.id<n;});
}
bool valid_command(const Command& c) noexcept {
    if(!c.generation || !c.sequence || !c.context) return false;
    switch(c.action){
    case Action::input: return !c.target && valid_controls(c.controls);
    case Action::collect: return c.target!=0 && c.controls==Controls{};
    case Action::revive: return c.target<max_players && c.controls==Controls{};
    case Action::stop_revive: return !c.target && c.controls==Controls{};
    }
    return false;
}
bool eligible(const Snapshot& s,PlayerId a,PlayerId b) noexcept {
    if(a>=max_players || b>=max_players || a==b || s.phase!=Phase::active) return false;
    const auto& p=s.players[a]; const auto& q=s.players[b];
    return p.connected && q.connected && p.pose_ready && q.pose_ready &&
        p.life==Life::alive && q.life==Life::downed && near(p.pose,q.pose,revive_radius_mm);
}
}
Command Command::input(std::uint32_t g,std::uint32_t n,std::uint32_t c,Controls v) noexcept {
    return {Action::input,g,n,c,v,0};
}
Command Command::collect(std::uint32_t g,std::uint32_t n,std::uint32_t c,std::uint32_t obj) noexcept {
    return {Action::collect,g,n,c,{},obj};
}
Command Command::revive(std::uint32_t g,std::uint32_t n,std::uint32_t c,PlayerId ally) noexcept {
    return {Action::revive,g,n,c,{},ally};
}
Command Command::stop_revive(std::uint32_t g,std::uint32_t n,std::uint32_t c) noexcept {
    return {Action::stop_revive,g,n,c,{},0};
}
HostState::HostState(){
    auto& p=s_.players[host_id]; p.connected=true; p.generation=1; p.health=100; p.life=Life::alive;
}
bool HostState::join(PlayerId id){
    if(id==host_id || id>=max_players) return false;
    auto& p=s_.players[id];
    if(p.connected || p.generation==u32_max) return false;
    const auto gen=p.generation+1; p={}; p.generation=gen; p.connected=true; p.life=Life::alive; p.health=100;
    touch(s_); return true;
}
bool HostState::leave(PlayerId id){
    if(id==host_id || id>=max_players || !s_.players[id].connected) return false;
    auto& p=s_.players[id]; const auto gen=p.generation;
    p={}; p.generation=gen; clear_target(id); check_wipe(); touch(s_); return true;
}
bool HostState::load_world(std::uint32_t world){
    if(!world || s_.context==u32_max) return false;
    ++s_.context; s_.world=world; s_.mission=0; s_.phase=Phase::free_roam; s_.objects.clear();
    for(auto& p:s_.players) { reset_life(p); p.pose={}; p.pose_ready=false; }
    touch(s_); return true;
}
bool HostState::set_pose(PlayerId id,const Pose& pose){
    if(!s_.world || id>=max_players || !s_.players[id].connected || !valid_pose(pose)) return false;
    auto& p=s_.players[id];
    if(p.pose_ready && p.pose==pose) return true;
    p.pose=pose; p.pose_ready=true; validate_holds(); touch(s_); return true;
}
bool HostState::place_object(std::uint32_t id,ObjectKind kind,const Pose& pose){
    if(!s_.world || !id || !valid_kind(kind) || !valid_pose(pose)) return false;
    auto it=lower_object(s_.objects,id);
    if(it!=s_.objects.end() && it->id==id){
        if(it->kind!=kind) return false; // no role substitution or resurrecting a consumed pickup
        if(it->pose==pose) return true;
        it->pose=pose;
    }else{
        if(s_.objects.size()>=max_objects) return false;
        s_.objects.insert(it,{id,kind,pose,false,static_cast<std::uint8_t>(kind==ObjectKind::guard?100:0)});
    }
    touch(s_); return true;
}
bool HostState::set_guard_health(std::uint32_t id,std::uint8_t hp){
    if(hp>100) return false;
    auto it=lower_object(s_.objects,id);
    if(it==s_.objects.end() || it->id!=id || it->kind!=ObjectKind::guard) return false;
    if(it->health!=hp) { it->health=hp; touch(s_); }
    return true;
}
bool HostState::begin_mission(std::uint32_t id){
    if(!s_.world || !id || s_.phase==Phase::active || s_.context==u32_max) return false;
    ++s_.context; s_.mission=id; s_.phase=Phase::active;
    for(auto& p:s_.players) reset_life(p);
    touch(s_); return true;
}
bool HostState::end_mission(bool success){
    if(s_.phase!=Phase::active || s_.context==u32_max) return false;
    ++s_.context; s_.phase=success?Phase::succeeded:Phase::failed;
    for(auto& p:s_.players) reset_life(p);
    touch(s_); return true;
}
void HostState::check_wipe(){
    if(s_.phase==Phase::active && std::none_of(s_.players.begin(),s_.players.end(),[](const Player& p){
        return p.connected && p.life==Life::alive;
    })) (void)end_mission(false);
}
void HostState::clear_target(PlayerId id){
    for(auto& p:s_.players) if(p.revive_target==id) release(p);
}
bool HostState::can_revive(PlayerId a,PlayerId b) const noexcept { return eligible(s_,a,b); }
void HostState::validate_holds(){
    for(PlayerId i=0;i<max_players;++i){
        auto& p=s_.players[i];
        if(p.revive_target!=no_player && !can_revive(i,p.revive_target)) release(p);
    }
}
bool HostState::damage(PlayerId id,std::uint8_t amount){
    if(!s_.world || !amount || id>=max_players) return false;
    auto& p=s_.players[id];
    if(!p.connected || p.life!=Life::alive) return false;
    if(amount<p.health) { p.health=static_cast<std::uint8_t>(p.health-amount); }
    else {
        p.health=0; p.held={}; release(p);
        if(s_.phase==Phase::active){ p.life=Life::downed; p.down_ticks=down_duration; }
        else { p.life=Life::out; p.down_ticks=0; }
        check_wipe();
    }
    touch(s_); return true;
}
bool HostState::respawn(PlayerId id,const Pose& pose){
    if(!s_.world || s_.phase==Phase::active || id>=max_players || !valid_pose(pose)) return false;
    auto& p=s_.players[id]; if(!p.connected || p.life!=Life::out) return false;
    reset_life(p); p.pose=pose; p.pose_ready=true; touch(s_); return true;
}
Result HostState::apply(PlayerId id,const Command& c){
    if(id>=max_players || !s_.players[id].connected) return Result::not_connected;
    auto& p=s_.players[id];
    if(!valid_command(c)) return Result::invalid;
    if(c.generation!=p.generation) return Result::wrong_generation;
    if(c.context!=s_.context) return Result::wrong_context;
    if(c.sequence==p.last_sequence) return Result::duplicate;
    if(p.last_sequence==u32_max || c.sequence!=p.last_sequence+1) return Result::wrong_sequence;
    if(s_.world==0 || p.life!=Life::alive) return Result::not_allowed;
    switch(c.action){
    case Action::input: p.held=c.controls; break;
    case Action::collect:{
        auto it=lower_object(s_.objects,c.target);
        if(it==s_.objects.end() || it->id!=c.target || it->kind!=ObjectKind::pickup || it->collected) return Result::unavailable;
        if(!p.pose_ready || !near(p.pose,it->pose,pickup_radius_mm)) return Result::out_of_range;
        if(p.pickups==u32_max) return Result::unavailable;
        it->collected=true; ++p.pickups; break;
    }
    case Action::revive:{
        auto ally=static_cast<PlayerId>(c.target);
        if(s_.phase!=Phase::active || id==ally || !s_.players[ally].connected || s_.players[ally].life!=Life::downed)
            return Result::not_allowed;
        if(!can_revive(id,ally)) return Result::out_of_range;
        if(p.revive_target!=ally){ p.revive_target=ally; p.revive_ticks=0; }
        break;
    }
    case Action::stop_revive: release(p); break;
    }
    p.last_sequence=c.sequence; touch(s_); return Result::applied;
}
void HostState::tick(){
    if(s_.tick!=u64_max) ++s_.tick;
    validate_holds();
    // Stable slot order. Finishing the required hold wins over expiry on the same tick.
    for(PlayerId id=0;id<max_players;++id){
        auto& p=s_.players[id]; if(p.revive_target==no_player) continue;
        if(++p.revive_ticks==revive_duration){
            auto ally=p.revive_target; auto& q=s_.players[ally];
            q.life=Life::alive; q.health=50; q.down_ticks=0; clear_target(ally);
        }
    }
    for(PlayerId id=0;id<max_players;++id){
        auto& p=s_.players[id]; if(p.life!=Life::downed) continue;
        if(--p.down_ticks==0){ p.life=Life::out; clear_target(id); }
    }
    check_wipe(); touch(s_);
}

bool valid_snapshot(const Snapshot& s) noexcept {
    if(!s.revision || !s.context || !s.players[host_id].connected || s.objects.size()>max_objects) return false;
    switch(s.phase){
    case Phase::free_roam: if(s.mission!=0) return false; break;
    case Phase::active: case Phase::succeeded: case Phase::failed: if(!s.world || !s.mission) return false; break;
    default: return false;
    }
    if(!s.world && !s.objects.empty()) return false;
    for(PlayerId id=0;id<max_players;++id){
        const auto& p=s.players[id];
        if(!valid_pose(p.pose) || !valid_controls(p.held) || p.health>100) return false;
        if(!p.connected){
            Player empty; empty.generation=p.generation;
            if(p!=empty) return false;
            continue;
        }
        if(!p.generation || (p.pose_ready && !s.world) || (!p.pose_ready && p.pose!=Pose{})) return false;
        switch(p.life){
        case Life::alive: if(!p.health || p.down_ticks) return false; break;
        case Life::downed:
            if(p.health || !p.down_ticks || p.down_ticks>down_duration || s.phase!=Phase::active) return false;
            break;
        case Life::out: if(p.health || p.down_ticks) return false; break;
        default: return false;
        }
        if(p.life!=Life::alive && p.held!=Controls{}) return false;
        if(p.revive_target==no_player){ if(p.revive_ticks) return false; }
        else if(p.revive_ticks>=revive_duration || !eligible(s,id,p.revive_target)) return false;
    }
    std::uint32_t prev=0;
    for(const auto& o:s.objects){
        if(o.id<=prev || !valid_kind(o.kind) || !valid_pose(o.pose) || o.health>100 ||
           (o.collected && o.kind!=ObjectKind::pickup) || (o.health && o.kind!=ObjectKind::guard)) return false;
        prev=o.id;
    }
    return true;
}
bool Replica::accept(Snapshot next){
    if(!valid_snapshot(next)) return false;
    if(latest_ && (next.revision<=latest_->revision || next.tick<latest_->tick || next.context<latest_->context)) return false;
    latest_=std::move(next); return true;
}

namespace {
struct Writer {
    std::vector<std::uint8_t> v;
    void byte(std::uint8_t x) { v.push_back(x); }
    void word(std::uint16_t x) { byte(static_cast<std::uint8_t>(x>>8)); byte(static_cast<std::uint8_t>(x)); }
    void dword(std::uint32_t x) { word(static_cast<std::uint16_t>(x>>16)); word(static_cast<std::uint16_t>(x)); }
    void qword(std::uint64_t x) { dword(static_cast<std::uint32_t>(x>>32)); dword(static_cast<std::uint32_t>(x)); }
    void boolean(bool b) { byte(static_cast<std::uint8_t>(b)); }
    void pose(const Pose& p) {
        dword(std::bit_cast<std::uint32_t>(p.x_mm)); dword(std::bit_cast<std::uint32_t>(p.y_mm));
        dword(std::bit_cast<std::uint32_t>(p.z_mm)); word(p.yaw); word(p.animation);
    }
    void controls(Controls c) {
        byte(std::bit_cast<std::uint8_t>(c.x)); byte(std::bit_cast<std::uint8_t>(c.z)); byte(c.buttons);
    }
    void header(std::uint8_t type) {
        byte('S'); byte('C'); byte('O'); byte('P'); word(wire_version); byte(type); byte(0);
    }
};
struct Reader {
    std::span<const std::uint8_t> v;
    std::size_t n{};
    bool good{true};
    std::uint8_t byte() {
        if(n>=v.size()){good=false; return 0;} return v[n++];
    }
    std::uint16_t word() {
        const auto h=byte(); const auto l=byte();
        return static_cast<std::uint16_t>((std::uint16_t(h)<<8) | l);
    }
    std::uint32_t dword() {
        const auto h=word(); const auto l=word();
        return (std::uint32_t(h)<<16) | l;
    }
    std::uint64_t qword() {
        const auto h=dword(); const auto l=dword();
        return (std::uint64_t(h)<<32) | l;
    }
    bool boolean() {
        const auto b=byte(); if(b>1) good=false; return b==1;
    }
    Pose pose() {
        Pose p; p.x_mm=std::bit_cast<std::int32_t>(dword()); p.y_mm=std::bit_cast<std::int32_t>(dword());
        p.z_mm=std::bit_cast<std::int32_t>(dword()); p.yaw=word(); p.animation=word(); return p;
    }
    Controls controls() {
        Controls c; c.x=std::bit_cast<std::int8_t>(byte()); c.z=std::bit_cast<std::int8_t>(byte());
        c.buttons=byte(); return c;
    }
    bool header(std::uint8_t type) {
        return v.size()<=max_wire_bytes && byte()=='S' && byte()=='C' && byte()=='O' && byte()=='P' &&
               word()==wire_version && byte()==type && byte()==0 && good;
    }
    bool done() const { return good && n==v.size(); }
};
constexpr std::size_t object_bytes=4+1+16+1+1;
} // namespace

std::vector<std::uint8_t> encode_command(const Command& c){
    if(!valid_command(c)) return {};
    Writer w; w.v.reserve(25); w.header(1); w.byte(static_cast<std::uint8_t>(c.action));
    w.dword(c.generation); w.dword(c.sequence); w.dword(c.context);
    switch(c.action){
    case Action::input: w.controls(c.controls); break;
    case Action::collect: w.dword(c.target); break;
    case Action::revive: w.byte(static_cast<PlayerId>(c.target)); break;
    case Action::stop_revive: break;
    }
    return std::move(w.v);
}
std::optional<Command> decode_command(std::span<const std::uint8_t> bytes){
    Reader r{bytes}; if(!r.header(1)) return std::nullopt;
    Command c; c.action=static_cast<Action>(r.byte()); c.generation=r.dword(); c.sequence=r.dword(); c.context=r.dword();
    switch(c.action){
    case Action::input: c.controls=r.controls(); break;
    case Action::collect: c.target=r.dword(); break;
    case Action::revive: c.target=r.byte(); break;
    case Action::stop_revive: break;
    default: return std::nullopt;
    }
    if(!r.done() || !valid_command(c)) return std::nullopt;
    return c;
}
std::vector<std::uint8_t> encode_snapshot(const Snapshot& s){
    if(!valid_snapshot(s)) return {};
    Writer w; w.v.reserve(400+s.objects.size()*object_bytes); w.header(2);
    w.qword(s.revision); w.qword(s.tick); w.dword(s.context); w.dword(s.world); w.dword(s.mission);
    w.byte(static_cast<std::uint8_t>(s.phase));
    for(const auto& p:s.players){
        w.boolean(p.connected); w.boolean(p.pose_ready); w.dword(p.generation); w.dword(p.last_sequence); w.dword(p.pickups);
        w.pose(p.pose); w.controls(p.held); w.byte(p.health); w.byte(static_cast<std::uint8_t>(p.life)); w.word(p.down_ticks);
        w.byte(p.revive_target); w.word(p.revive_ticks);
    }
    w.word(static_cast<std::uint16_t>(s.objects.size()));
    for(const auto& o:s.objects){
        w.dword(o.id); w.byte(static_cast<std::uint8_t>(o.kind)); w.pose(o.pose); w.boolean(o.collected); w.byte(o.health);
    }
    return std::move(w.v);
}
std::optional<Snapshot> decode_snapshot(std::span<const std::uint8_t> bytes){
    Reader r{bytes}; if(!r.header(2)) return std::nullopt;
    Snapshot s; s.revision=r.qword(); s.tick=r.qword(); s.context=r.dword(); s.world=r.dword(); s.mission=r.dword();
    s.phase=static_cast<Phase>(r.byte());
    for(auto& p:s.players){
        p.connected=r.boolean(); p.pose_ready=r.boolean(); p.generation=r.dword(); p.last_sequence=r.dword(); p.pickups=r.dword();
        p.pose=r.pose(); p.held=r.controls(); p.health=r.byte(); p.life=static_cast<Life>(r.byte()); p.down_ticks=r.word();
        p.revive_target=r.byte(); p.revive_ticks=r.word();
    }
    const auto count=r.word();
    if(!r.good || count>max_objects || r.v.size()-r.n!=std::size_t(count)*object_bytes) return std::nullopt;
    s.objects.reserve(count);
    for(std::size_t i=0;i<count;++i){
        WorldObject o; o.id=r.dword(); o.kind=static_cast<ObjectKind>(r.byte()); o.pose=r.pose();
        o.collected=r.boolean(); o.health=r.byte(); s.objects.push_back(o);
    }
    if(!r.done() || !valid_snapshot(s)) return std::nullopt;
    return s;
}
} // namespace slycoop::state
