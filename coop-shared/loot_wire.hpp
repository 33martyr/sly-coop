// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Coins and charms that fall from guards and boxes. No engine types.
#include "share-v05469/wire.hpp"
namespace slycoop::loot {
using namespace slycoop::share;
inline constexpr U8 drop_type=9,picked_type=10;inline constexpr unsigned max_drops=24;
struct Drop{U16 serial{};U8 kind{};float p[3]{},v[3]{},delay{};bool operator==(const Drop&)const=default;};   // kind: 0 coin, 1 charm
struct Picked{U8 owner{};U16 serial{};bool operator==(const Picked&)const=default;};
inline Bytes encode(Header h,std::span<const Drop> d){
    if(d.empty()||d.size()>max_drops)return {};h.type=Type(drop_type);auto o=share::detail::head(h);o.u(U8(d.size()));
    for(const auto& x:d){o.u(x.serial);o.u(x.kind);for(float f:x.p)o.f(f);for(float f:x.v)o.f(f);o.f(x.delay);}return o.b;
}
inline std::optional<std::vector<Drop>> drops(std::span<const U8> b){
    share::detail::In i{share::body(b)};const unsigned n=i.u<U8>();if(!i.ok||!n||n>max_drops)return {};std::vector<Drop> v;
    for(unsigned k=0;k<n;++k){Drop x;x.serial=i.u<U16>();x.kind=i.u<U8>();for(float& f:x.p)f=i.f();for(float& f:x.v)f=i.f();x.delay=i.f();
        bool ok=i.ok&&x.serial&&x.kind<2&&x.delay>=0&&x.delay<5.f;for(float f:x.p)ok&=share::detail::pos_ok(f);for(float f:x.v)ok&=std::isfinite(f)&&std::fabs(f)<6000.f;if(!ok)return {};v.push_back(x);}
    return i.b.empty()?std::optional(std::move(v)):std::nullopt;
}
inline Bytes encode(Header h,const Picked& p){h.type=Type(picked_type);auto o=share::detail::head(h);o.u(p.owner);o.u(p.serial);return o.b;}
inline std::optional<Picked> picked(std::span<const U8> b){share::detail::In i{share::body(b)};Picked p;p.owner=i.u<U8>();p.serial=i.u<U16>();return i.ok&&i.b.empty()&&p.owner<max_slots&&p.serial?std::optional(p):std::nullopt;}
}
