// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// A guest who is ahead in a mission: they began a step, or go through its way to another map. The host comes along.
#include "share-v05469/wire.hpp"
namespace slycoop::lead {
using namespace slycoop::share;
inline constexpr U8 type=20;static_assert(type<=last_type);
struct Ahead{U8 kind{};I32 job{},step{};U8 world{};I32 point{-1},key{-1};bool operator==(const Ahead&)const=default;};   // kind 0: began a step; 1: goes to that map; 2: the host leaves by that door (step: the one the map starts with)
inline Bytes encode(Header h,const Ahead& v){h.type=Type(type);auto o=share::detail::head(h);o.u(v.kind);o.u(U32(v.job));o.u(U32(v.step));o.u(v.world);o.u(U32(v.point));o.u(U32(v.key));return o.b;}
inline std::optional<Ahead> ahead(std::span<const U8> b){
    share::detail::In i{share::body(b)};Ahead v;v.kind=i.u<U8>();v.job=I32(i.u<U32>());v.step=I32(i.u<U32>());v.world=i.u<U8>();v.point=I32(i.u<U32>());v.key=I32(i.u<U32>());
    if(!i.ok||!i.b.empty()||v.kind>2||v.job<=0||v.step<0||(!v.kind&&v.step<=0)||(v.kind&&(v.world<2||v.world>60)))return {};
    return v;
}
}
