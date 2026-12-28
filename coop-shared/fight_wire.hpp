// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Player combat: message and rules without engine types, so they can be tested alone.
#include "share-v05469/wire.hpp"
namespace slycoop::fight {
using namespace slycoop::share;
inline constexpr U8 type=7;   // Type::hit in the shared-world family
// One accepted hit, sent by the game of the player who struck. The struck player's own game decides what it does.
struct Hit{U8 target{};U16 serial{};U8 power{};float x{},y{},z{};bool operator==(const Hit&)const=default;};
inline Bytes encode(Header h,const Hit& v){h.type=Type(type);auto o=share::detail::head(h);o.u(v.target);o.u(v.serial);o.u(v.power);o.f(v.x);o.f(v.y);o.f(v.z);return o.b;}
inline std::optional<Hit> hit(std::span<const U8> b){
    share::detail::In i{share::body(b)};Hit v;v.target=i.u<U8>();v.serial=i.u<U16>();v.power=i.u<U8>();v.x=i.f();v.y=i.f();v.z=i.f();
    const auto ok=[](float f){return std::isfinite(f)&&std::fabs(f)<=1500.f;};
    if(!i.ok||!i.b.empty()||v.target>=max_slots||!v.serial||!v.power||v.power>40||!ok(v.x)||!ok(v.y)||!ok(v.z))return {};
    return v;
}
// Health is 40. A cane hit takes 10 from a guard, so the same from a player; the heaviest attacks take half.
inline U8 power_of(int engine_state){const int n=std::abs(engine_state);return U8(std::clamp(n,5,20));}
// Each hit once, also when it arrives by way of the host.
struct Seen{std::array<U16,max_slots> last{};bool fresh(U8 from,U16 serial){if(from>=max_slots||(last[from]&&std::int16_t(serial-last[from])<=0))return false;last[from]=serial;return true;}};
}
