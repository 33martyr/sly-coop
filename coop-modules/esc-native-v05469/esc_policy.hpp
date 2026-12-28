// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include <cstdint>
#include <optional>
#include "../session-bus-v05469/session_bus.hpp"

namespace slycoop::esc05469 {
namespace bus=slycoop::bus05469;
struct Lease{
    std::uint64_t session{};std::uint32_t world{},epoch{},generation{},serial{};
    std::uint8_t slot=255;
    bool operator==(const Lease&)const=default;
    explicit operator bool()const{return session&&world&&epoch&&generation&&serial&&slot<8;}
};
inline std::optional<Lease> admitted_lease(const bus::SessionContext& c,bool admitted,std::uint32_t local_world,std::uint32_t serial){
    const auto& me=c.self;if(!admitted||!me||!c.world||c.world!=local_world||!serial||me.slot>=8||c.peers[me.slot].identity!=me)return {};
    // The verified live room must actually contain another admitted peer. The
    // callbacks refer to the SAME Bus used by the mover, never a launch flag.
    constexpr auto caps=bus::native_roots|bus::controls;
    if((c.peers[me.slot].capabilities&caps)!=caps)return {};
    bool partner=false;
    for(unsigned i=0;i<8;i++){const auto& p=c.peers[i];if(i!=me.slot&&p.identity&&p.identity.slot==i&&p.identity.session==me.session&&p.identity.world_epoch==me.world_epoch&&(p.capabilities&caps)==caps)partner=true;}
    if(!partner)return {};
    return Lease{me.session,c.world,me.world_epoch,me.generation,serial,me.slot};
}
enum class ClockAction{keep_native,soft_open,restore_hard};
enum class Phase{closed,tagged,soft,hard};
struct Decision{ClockAction clock{ClockAction::keep_native};bool notify_open{},notify_close{};};
class Policy{
    Phase phase_{Phase::closed};std::optional<Lease> tag_;bool notified_{},release_{};
    bool matches(const std::optional<Lease>& now)const{return tag_&&now&&*now==*tag_;}
public:
    Phase phase()const{return phase_;}
    bool soft()const{return phase_==Phase::soft;}
    bool any_tag()const{return phase_!=Phase::closed;}
    // Called ONLY by the game's actual FOpenPauseMenu, before the first root page.
    void tag_root(std::optional<Lease> l,bool safe_before){
        phase_=safe_before&&l&&bool(*l)?Phase::tagged:Phase::closed;tag_=phase_==Phase::tagged?l:std::nullopt;
    }
    Decision shown(std::optional<Lease> now,bool safe_root){
        if(phase_!=Phase::tagged||!matches(now)||!safe_root){phase_=Phase::closed;tag_.reset();return {};}
        phase_=Phase::soft;notified_=true;release_=true;return {ClockAction::soft_open,true,false};
    }
    // A subpage, card/save/quit action, script lock, disconnected room, or
    // mismatched native map/lease permanently revokes soft mode for this opening.
    // It never re-enables time itself on a subsequent frame.
    Decision check(std::optional<Lease> now,bool safe_root){
        if(phase_!=Phase::soft)return {};
        if(matches(now)&&safe_root)return {};
        phase_=Phase::hard;return {ClockAction::restore_hard,false,false};
    }
    Decision hard(){return check({},false);}
    Decision closed(std::optional<Lease> /* now */){
        Decision d{};d.notify_close=notified_;phase_=Phase::closed;tag_.reset();notified_=false;return d;
    }
    void new_world(){phase_=Phase::closed;tag_.reset();notified_=false;release_=false;}
    // Only the actual verified local pad is filtered. Hard UI/cutscene keeps
    // native locks; leave the fence armed for the first available local pad.
    bool block_pad(bool physical_neutral){
        if(phase_==Phase::soft){release_=true;return true;}
        if(!release_)return false;
        if(phase_!=Phase::closed)return false; // native hard menu owns it
        if(physical_neutral)release_=false;
        return true;
    }
    bool release_pending()const{return release_;}
};
enum class PumpPoint:std::uint8_t {before_step,debug_return,after_step,movie};
class PumpGate {
    std::uint64_t last_{};bool seen_{};
public:
    bool due(std::uint64_t now){
        if(seen_&&(now<last_||now-last_<16))return false;
        last_=now;seen_=true;return true;
    }
    void reset(){last_=0;seen_=false;}
};
}

