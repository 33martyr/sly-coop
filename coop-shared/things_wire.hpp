// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Things in the world: what a friend threw (seen only), explosions (seen only), and what somebody broke (broken for all).
#include "share-v05469/wire.hpp"
#include <algorithm>
namespace slycoop::things {
using namespace slycoop::share;
inline constexpr U8 thrown_type=12,broke_type=13,burst_type=14;inline constexpr unsigned max_thrown=12,max_broke=40;
struct Thrown{U16 serial{};I32 oid{};float p[3]{};float q[4]{0,0,0,1},s=1;bool operator==(const Thrown&)const=default;};
struct Broke{I32 oid{};U8 now{};bool again{};float p[3]{};bool operator==(const Broke&)const=default;};   // now: the stage it is in; again: a hit that changes no stage (a bell)
struct Burst{I32 oid{};float p[3]{},density{},radius{};bool operator==(const Burst&)const=default;};
namespace detail{using namespace slycoop::share::detail;
inline void at(Out& o,const float* p){for(int i=0;i<3;++i)o.f(p[i]);}
inline bool at(In& i,float* p){bool ok=true;for(int k=0;k<3;++k){p[k]=i.f();ok&=pos_ok(p[k]);}return ok&&i.ok;}}
inline Bytes encode(Header h,std::span<const Thrown> v){
    if(v.size()>max_thrown)return {};h.type=Type(thrown_type);auto o=detail::head(h);o.u(U8(v.size()));
    for(const auto& x:v){o.u(x.serial);o.u(U32(x.oid));detail::at(o,x.p);for(float f:x.q)o.u(U16(std::int16_t(std::lround(std::clamp(f,-1.f,1.f)*32767.f))));o.f(x.s);}return o.b;
}
inline std::optional<std::vector<Thrown>> thrown(std::span<const U8> b){
    detail::In i{share::body(b)};const unsigned n=i.u<U8>();if(!i.ok||n>max_thrown)return {};std::vector<Thrown> v;
    for(unsigned k=0;k<n;++k){Thrown x;x.serial=i.u<U16>();x.oid=I32(i.u<U32>());if(!detail::at(i,x.p))return {};float l=0;for(float& f:x.q){f=float(std::int16_t(i.u<U16>()))/32767.f;l+=f*f;}x.s=i.f();
        if(!i.ok||!x.serial||x.oid<=0||!(l>.8f&&l<1.2f)||!(x.s>.01f&&x.s<100.f))return {};v.push_back(x);}
    return i.b.empty()?std::optional(std::move(v)):std::nullopt;
}
inline Bytes encode(Header h,std::span<const Broke> v){
    if(v.empty()||v.size()>max_broke)return {};h.type=Type(broke_type);auto o=detail::head(h);o.u(U8(v.size()));
    for(const auto& x:v){o.u(U32(x.oid));o.u(x.now);o.u(U8(x.again));detail::at(o,x.p);}return o.b;
}
inline std::optional<std::vector<Broke>> broke(std::span<const U8> b){
    detail::In i{share::body(b)};const unsigned n=i.u<U8>();if(!i.ok||!n||n>max_broke)return {};std::vector<Broke> v;
    for(unsigned k=0;k<n;++k){Broke x;x.oid=I32(i.u<U32>());x.now=i.u<U8>();const U8 a=i.u<U8>();x.again=a;if(!detail::at(i,x.p)||a>1||x.oid<=0||x.now>64)return {};v.push_back(x);}
    return i.b.empty()?std::optional(std::move(v)):std::nullopt;
}
inline Bytes encode(Header h,const Burst& x){h.type=Type(burst_type);auto o=detail::head(h);o.u(U32(x.oid));detail::at(o,x.p);o.f(x.density);o.f(x.radius);return o.b;}
inline std::optional<Burst> burst(std::span<const U8> b){
    detail::In i{share::body(b)};Burst x;x.oid=I32(i.u<U32>());const bool ok=detail::at(i,x.p);x.density=i.f();x.radius=i.f();
    return ok&&i.ok&&i.b.empty()&&x.oid>0&&std::isfinite(x.density)&&std::fabs(x.density)<1e4f&&x.radius>=0&&x.radius<5000.f?std::optional(x):std::nullopt;
}
}
