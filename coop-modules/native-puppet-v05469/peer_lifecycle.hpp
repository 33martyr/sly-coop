// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original session/ownership foundation; no game code, assets, packet or pointer on the wire.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <cmath>
#include <limits>
#include <algorithm>
namespace slycoop::puppet05469 {
struct Identity {
    std::uint64_t session{};
    std::uint8_t slot=255;
    std::uint32_t generation{}, world_epoch{};
    constexpr bool valid() const noexcept {return session && slot<8 && generation && world_epoch;}
    constexpr bool operator==(const Identity&) const noexcept=default;
    template<class BusId> static constexpr Identity from_bus(const BusId& b) {
        return {b.session,b.slot,b.generation,b.world_epoch};
    }
};
struct Scope {
    Identity self{};
    std::uint32_t world{},native_serial{};
    constexpr bool valid() const noexcept {return self.valid()&&world&&native_serial;}
    constexpr bool admits(Identity p,std::uint32_t w,std::uint32_t serial) const noexcept {
        return valid() && p.valid() && p!=self && p.slot!=self.slot &&
               self.session==p.session && self.world_epoch==p.world_epoch && w==world && serial==native_serial;
    }
};
// Tracks the roster's admitted identity and tombstones. An old generation cannot re-activate a retired slot.
class AdmissionLedger {
    Scope scope_{};
    std::array<Identity,8> admitted_{};
    std::array<bool,8> retired_{};
public:
    bool matches(Scope s) const noexcept {
        return scope_.valid()&&s.self==scope_.self&&s.world==scope_.world&&s.native_serial==scope_.native_serial;
    }
    void reset(Scope s={}) {scope_=s;admitted_={};retired_={};}
    bool accept(Scope s,Identity roster_identity,Identity received) {
        if(!matches(s)||roster_identity!=received||!scope_.admits(received,s.world,s.native_serial))return false;
        auto& current=admitted_[received.slot];
        if(current.valid()&&(received.generation<current.generation||(current==received&&retired_[received.slot])))return false;
        if(current!=received){current=received;retired_[received.slot]=false;}
        return true;
    }
    bool contains(Identity id) const noexcept {
        return id.valid() && id.slot<admitted_.size() && admitted_[id.slot]==id && !retired_[id.slot] &&
               scope_.admits(id,scope_.world,scope_.native_serial);
    }
    bool retire(Identity id) {
        if(id.slot>=admitted_.size()||admitted_[id.slot]!=id||retired_[id.slot])return false;
        retired_[id.slot]=true;return true;
    }
};

struct RootSample {
    std::uint64_t sequence{},host_tick{};
    double x{},y{},z{},yaw{},origin_height=75.;
    bool grounded{},host_validated{};
    constexpr static double limit=1.0e6;
    bool valid() const {
        return sequence&&host_tick&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&std::isfinite(yaw)&&
               std::abs(x)<limit&&std::abs(y)<limit&&std::abs(z)<limit&&
               std::isfinite(origin_height)&&origin_height>=0&&origin_height<=180;
    }
};
// Actual engine-object IDs are allocated locally, never derived from packet IDs.
// 20-bit high range, compatible with the native name type; caller checks all live/local named aliases.
class LocalIds {
    std::int32_t next_=0xF0000;
public:
    template<class IsOccupied> std::optional<std::int32_t> allocate(IsOccupied used) {
        while(next_<=0xFFFFF) {
            const auto v=next_++;
            if(!used(v)) return v;
        }
        return {};
    }
};
enum Buttons : std::uint16_t {jump=1,sprint=2,attack=4,valid_buttons=7};
struct ControlFrame {
    std::uint64_t sequence{};
    std::int8_t x{},y{};
    std::uint16_t held{};
};
struct Edges {std::uint64_t sequence{};std::uint16_t pressed{},released{};};
class ControlState {
    Identity key_{};
    ControlFrame current_{};
    std::array<Edges,32> queue_{};
    std::size_t first_=0,size_=0;
public:
    void reset(Identity key={}) {
        key_=key;current_={};first_=size_=0;
    }
    // Reliable admitted input, independent from local JOY/PADCTL. Backpressure rather than losing edges.
    bool observe(Identity key,ControlFrame c) {
        if(!key_.valid() || key!=key_ || !c.sequence || c.sequence<=current_.sequence ||
           c.x==-128 || c.y==-128 || (c.held&~valid_buttons)) return false;
        const auto press=std::uint16_t(c.held&~current_.held);
        const auto release=std::uint16_t(current_.held&~c.held);
        if(press||release) {
            if(size_>=queue_.size()) return false;
            queue_[(first_+size_)%queue_.size()]={c.sequence,press,release};++size_;
        }
        current_=c;return true;
    }
    std::optional<Edges> take() {
        if(!size_)return {};
        const auto e=queue_[first_];first_=(first_+1)%queue_.size();--size_;return e;
    }
    const ControlFrame& current() const noexcept {return current_;}
    Identity key() const noexcept {return key_;}
    std::size_t queued() const noexcept{return size_;}
};
// An epoch guard is not native collision proof. No capability is asserted here.
struct ContactStamp {
    Identity id{};
    std::uint32_t world{},native_serial{};
    std::uint64_t host_tick{},pose_sequence{};
    RootSample root{};
    bool native_candidate_registered{},solid_contact_verified{};
};
}
