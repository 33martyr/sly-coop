// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original native-root observation sidecar carried by the SAME authenticated motor transport.
// Never use these client observations to authorize gameplay, contacts, mission changes or damage.
#include "motor.hpp"
#include <bit>
#include <span>
#include <vector>

namespace slycoop::motor05469::rootsync {
struct Observation {std::uint32_t world{},context{},generation{};std::uint64_t sample{};st::Pose pose{};};
struct Root {std::uint32_t generation{};std::uint64_t sample{};st::Pose pose{};};
struct Roster {std::uint32_t world{},context{};std::uint64_t tick{};std::array<std::optional<Root>,st::max_players> roots{};};
inline bool valid_pose(const st::Pose& p){
    constexpr std::int64_t M=100000000;
    return std::abs(std::int64_t(p.x_mm))<=M&&std::abs(std::int64_t(p.y_mm))<=M&&std::abs(std::int64_t(p.z_mm))<=M&&
        p.animation>=0xA011&&p.animation<=0xA015;
}
inline V origin(st::Pose p){return {p.x_mm*.1,-p.z_mm*.1,p.y_mm*.1};}
inline bool sample_header(std::span<const std::uint8_t> v){
    return v.size()>=4&&v[0]=='S'&&v[1]=='2'&&v[2]=='N'&&v[3]=='1';
}
inline bool roster_header(std::span<const std::uint8_t> v){
    return v.size()>=4&&v[0]=='S'&&v[1]=='2'&&v[2]=='R'&&v[3]=='1';
}
struct Writer {
    std::vector<std::uint8_t> bytes;
    void byte(unsigned v){bytes.push_back(static_cast<std::uint8_t>(v));}
    void u16(std::uint16_t v){byte(v>>8);byte(v);}
    void u32(std::uint32_t v){u16(static_cast<std::uint16_t>(v>>16));u16(static_cast<std::uint16_t>(v));}
    void u64(std::uint64_t v){u32(static_cast<std::uint32_t>(v>>32));u32(static_cast<std::uint32_t>(v));}
    void pose(const st::Pose& p){u32(std::bit_cast<std::uint32_t>(p.x_mm));u32(std::bit_cast<std::uint32_t>(p.y_mm));u32(std::bit_cast<std::uint32_t>(p.z_mm));u16(p.yaw);u16(p.animation);}
};
struct Reader {
    std::span<const std::uint8_t> bytes;std::size_t offset=4;bool good=true;
    std::uint8_t byte(){if(offset>=bytes.size()){good=false;return 0;}return bytes[offset++];}
    std::uint16_t u16(){const auto hi=byte();return static_cast<std::uint16_t>((unsigned(hi)<<8)|byte());}
    std::uint32_t u32(){const auto hi=u16();return (std::uint32_t(hi)<<16)|u16();}
    std::uint64_t u64(){const auto hi=u32();return (std::uint64_t(hi)<<32)|u32();}
    st::Pose pose(){st::Pose p;p.x_mm=std::bit_cast<std::int32_t>(u32());p.y_mm=std::bit_cast<std::int32_t>(u32());p.z_mm=std::bit_cast<std::int32_t>(u32());p.yaw=u16();p.animation=u16();return p;}
    bool done() const{return good&&offset==bytes.size();}
};
inline std::vector<std::uint8_t> encode(const Observation& a){
    if(!a.world||!a.context||!a.generation||!a.sample||!valid_pose(a.pose))return {};
    Writer w;w.bytes={'S','2','N','1'};w.u32(a.world);w.u32(a.context);w.u32(a.generation);w.u64(a.sample);w.pose(a.pose);return w.bytes;
}
inline std::optional<Observation> decode_sample(std::span<const std::uint8_t> v){
    if(v.size()!=40||!sample_header(v))return {};
    Reader r{v};Observation a;a.world=r.u32();a.context=r.u32();a.generation=r.u32();a.sample=r.u64();a.pose=r.pose();
    if(!r.done()||!a.world||!a.context||!a.generation||!a.sample||!valid_pose(a.pose))return {};
    return a;
}
inline std::vector<std::uint8_t> encode(const Roster& frame){
    if(!frame.world||!frame.context||!frame.tick)return {};
    Writer w;w.bytes={'S','2','R','1'};w.u32(frame.world);w.u32(frame.context);w.u64(frame.tick);
    unsigned count=0;for(const auto& r:frame.roots){if(r)++count;}w.byte(count);
    for(st::PlayerId id=0;id<st::max_players;id++)if(const auto& a=frame.roots[id]){
        if(!a->generation||!a->sample||!valid_pose(a->pose))return {};
        w.byte(id);w.u32(a->generation);w.u64(a->sample);w.pose(a->pose);
    }return w.bytes;
}
inline std::optional<Roster> decode_roster(std::span<const std::uint8_t> v){
    if(v.size()<21||v.size()>21+29*st::max_players||!roster_header(v))return {};
    Reader r{v};Roster a;a.world=r.u32();a.context=r.u32();a.tick=r.u64();const auto n=r.byte();
    if(n>st::max_players||v.size()!=21+29*std::size_t(n)||!a.world||!a.context||!a.tick)return {};
    for(unsigned i=0;i<n;++i){const auto id=r.byte();if(id>=st::max_players||a.roots[id])return {};
        Root x;x.generation=r.u32();x.sample=r.u64();x.pose=r.pose();
        if(!x.generation||!x.sample||!valid_pose(x.pose))return {};
        a.roots[id]=x;
    }return r.done()?std::optional<Roster>(a):std::nullopt;
}
constexpr std::uint64_t stale_ticks=20;  // 0.67s at 30Hz, before withdrawing an outdated observation
struct Checked {Observation a{};std::uint64_t receivedTick{};bool present{};};
class HostViews {
    std::array<Checked,st::max_players> slots_{};
public:
    void reset(){slots_={};}
    void clear(st::PlayerId id){if(id&&id<st::max_players)slots_[id]={};}
    bool accept(const st::Snapshot& w,st::PlayerId source,const Observation& a){
        // The socket owns "source". There is no guest player id within the packet.
        if(!source||source>=st::max_players||a.world!=w.world||a.context!=w.context||!a.sample||
           !valid_pose(a.pose)||!a.world||!a.context||!a.generation)return false;
        const auto& p=w.players[source];
        if(!p.connected||p.life!=st::Life::alive||p.generation!=a.generation)return false;
        auto& old=slots_[source];
        if(old.present&&old.a.generation==a.generation&&old.a.context==a.context){
            if(a.sample<=old.a.sample||w.tick<old.receivedTick)return false;
            const auto elapsed=w.tick-old.receivedTick;
            // Normal observations are bounded by elapsed host time and a generous native locomotion/jump
            // envelope. A stale stream may reappear at a different genuine native root after streaming/menu.
            // That is rendering only and conveys no gameplay access or spawn authority.
            if(elapsed<=stale_ticks&&norm(origin(a.pose)-origin(old.a.pose))>95.+65.*double(elapsed))return false;
        }
        old={a,w.tick,true};return true;
    }
    std::optional<Root> view(const st::Snapshot& w,st::PlayerId id) const{
        if(id>=st::max_players||!w.world||!w.context||!w.tick)return {};
        const auto& p=w.players[id];if(!p.connected||p.life!=st::Life::alive||!p.generation)return {};
        if(id==0)return p.pose_ready&&valid_pose(p.pose)?std::optional<Root>{{p.generation,w.tick,p.pose}}:std::nullopt;
        const auto& x=slots_[id];
        if(!x.present||x.a.context!=w.context||x.a.generation!=p.generation||x.a.world!=w.world||
           w.tick<x.receivedTick||w.tick-x.receivedTick>stale_ticks)return {};
        return Root{x.a.generation,x.a.sample,x.a.pose};
    }
    Roster roster(const st::Snapshot& w) const{
        Roster f;f.world=w.world;f.context=w.context;f.tick=w.tick;
        for(st::PlayerId id=0;id<st::max_players;id++){f.roots[id]=view(w,id);}return f;
    }
};
class GuestViews {
    std::optional<Roster> latest_;
public:
    void reset(){latest_.reset();}
    bool accept(const st::Snapshot& w,Roster frame){
        // Only the actual host socket may call this, after its corresponding canonical motor snapshot.
        if(frame.world!=w.world||frame.context!=w.context||frame.tick!=w.tick||!frame.world||!frame.context||!frame.tick)return false;
        if(latest_&&latest_->context==frame.context&&latest_->tick>=frame.tick)return false;
        for(st::PlayerId id=0;id<st::max_players;id++)if(frame.roots[id]){
            const auto& a=*frame.roots[id];const auto& p=w.players[id];
            if(!a.generation||!a.sample||!valid_pose(a.pose)||!p.connected||p.life!=st::Life::alive||a.generation!=p.generation)return false;
            if(id==0&&(!p.pose_ready||a.pose!=p.pose||a.sample!=w.tick))return false;
        }
        latest_=std::move(frame);return true;
    }
    std::optional<Root> view(const st::Snapshot& w,st::PlayerId id) const{
        if(id>=st::max_players||!latest_||latest_->world!=w.world||latest_->context!=w.context||
           w.tick<latest_->tick||w.tick-latest_->tick>stale_ticks)return {};
        const auto& a=latest_->roots[id];const auto& p=w.players[id];
        return a&&p.connected&&p.life==st::Life::alive&&p.generation==a->generation?a:std::nullopt;
    }
};
}
