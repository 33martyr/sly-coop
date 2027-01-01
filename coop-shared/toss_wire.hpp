// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Murray lifts a friend who plays Bentley and throws them. Murray's game says so; Bentley's own game does the moving.
#include "share-v05469/wire.hpp"
namespace slycoop::toss {
using namespace slycoop::share;
inline constexpr U8 type=22;static_assert(type<=last_type);
enum class What:U8{lift=1,thrown=2,down=3};   // lift: said again and again while it lasts
struct Toss{U8 target{};What what{What::lift};U16 serial{};float yaw{};bool operator==(const Toss&)const=default;};
inline Bytes encode(Header h,const Toss& t){h.type=Type(type);auto o=share::detail::head(h);o.u(t.target);o.u(U8(t.what));o.u(t.serial);o.f(t.yaw);return o.b;}
inline std::optional<Toss> decode(std::span<const U8> b){share::detail::In i{share::body(b)};Toss t;t.target=i.u<U8>();t.what=What(i.u<U8>());t.serial=i.u<U16>();t.yaw=i.f();
    return i.ok&&i.b.empty()&&t.target<max_slots&&U8(t.what)>=1&&U8(t.what)<=3&&t.serial&&std::isfinite(t.yaw)&&std::fabs(t.yaw)<7.f?std::optional(t):std::nullopt;}
}
