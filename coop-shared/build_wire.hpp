// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The object builder: what was put where. Engine-free: messages, the saved file and the list itself.
#include "share-v05469/wire.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
namespace slycoop::build {
using namespace slycoop::share;
inline constexpr U8 put_type=15,drop_type=16;inline constexpr unsigned max_put=40,max_objects=200;
enum class Kind:U8{object,bounce,teleporter,light,dj,tv,mirror,jail,key,police,robbers};inline constexpr unsigned kinds=11;inline bool mark(Kind k){return k>=Kind::jail&&unsigned(k)<kinds;}   // places for Cops and Robbers: seen only while building
inline bool own_shape(Kind k){return k>=Kind::dj&&k<Kind::jail;}   // drawn by us, the same in every map
inline constexpr const char* kind_names[]={"Object","Bouncy object","Teleporter","Light","DJ table","TV","Mirror","Cops and Robbers: jail","Cops and Robbers: key","Cops and Robbers: police start","Cops and Robbers: robbers start","Guard"};
// A guard is not a thing of the layout: once placed it lives, walks and is shared like every other guard. Never sent from here.
inline constexpr unsigned choices_of_kind=kinds+1;inline constexpr Kind guard_kind=Kind(kinds);
inline constexpr float min_size=.2f,max_size=5.f,min_bounce=.25f,max_bounce=4.f;inline constexpr float pi=3.14159265f;
struct Id{U8 owner{};U16 serial{};auto operator<=>(const Id&)const=default;};
struct Object{Id id;Kind kind{};I32 oid{};float p[3]{},yaw{},size=1,value=1;U8 rgb[3]{255,255,255};bool operator==(const Object&)const=default;};   // value: bounce height, or the teleporter's number
inline bool good(const Object& o){
    for(float f:o.p)if(!share::detail::pos_ok(f))return false;if(!o.id.serial||o.id.owner>=max_slots||U8(o.kind)>=kinds||!(std::fabs(o.yaw)<=pi*1.01f)||!(o.size>=min_size*.99f&&o.size<=max_size*1.01f))return false;
    if(o.kind>=Kind::light?o.oid!=0:o.oid<=0)return false;if(o.kind==Kind::bounce)return o.value>=min_bounce*.99f&&o.value<=max_bounce*1.01f;if(o.kind==Kind::teleporter)return o.value>=1&&o.value<=4&&o.value==std::floor(o.value);return o.value==1;
}
inline Bytes encode(Header h,std::span<const Object> v){
    if(v.empty()||v.size()>max_put)return {};h.type=Type(put_type);auto o=share::detail::head(h);o.u(U8(v.size()));
    for(const auto& x:v){o.u(x.id.owner);o.u(x.id.serial);o.u(U8(x.kind));o.u(U32(x.oid));for(float f:x.p)o.f(f);o.f(x.yaw);o.f(x.size);o.f(x.value);for(U8 c:x.rgb)o.u(c);}return o.b;
}
inline std::optional<std::vector<Object>> put(std::span<const U8> b){
    share::detail::In i{share::body(b)};const unsigned n=i.u<U8>();if(!i.ok||!n||n>max_put)return {};std::vector<Object> v;
    for(unsigned k=0;k<n;++k){Object x;x.id.owner=i.u<U8>();x.id.serial=i.u<U16>();x.kind=Kind(i.u<U8>());x.oid=I32(i.u<U32>());for(float& f:x.p)f=i.f();x.yaw=i.f();x.size=i.f();x.value=i.f();for(U8& c:x.rgb)c=i.u<U8>();if(!i.ok||!good(x))return {};v.push_back(x);}
    return i.b.empty()?std::optional(std::move(v)):std::nullopt;
}
inline Bytes encode(Header h,Id d){h.type=Type(drop_type);auto o=share::detail::head(h);o.u(d.owner);o.u(d.serial);return o.b;}   // serial 0: everything
inline std::optional<Id> dropped(std::span<const U8> b){share::detail::In i{share::body(b)};Id d;d.owner=i.u<U8>();d.serial=i.u<U16>();return i.ok&&i.b.empty()&&d.owner<max_slots?std::optional(d):std::nullopt;}
// One line each: kind oid x y z yaw size value r g b
inline std::string save(const std::map<Id,Object>& all){
    std::string s="sly co-op layout 1\n";char t[200];for(const auto& [id,o]:all){std::snprintf(t,sizeof t,"%u %d %.2f %.2f %.2f %.4f %.3f %.3f %u %u %u\n",unsigned(o.kind),o.oid,o.p[0],o.p[1],o.p[2],o.yaw,o.size,o.value,o.rgb[0],o.rgb[1],o.rgb[2]);s+=t;}return s;
}
inline std::optional<std::vector<Object>> load(const std::string& s){
    std::vector<Object> v;std::size_t at=s.find('\n');if(at==std::string::npos||s.compare(0,18,"sly co-op layout 1"))return {};
    for(++at;at<s.size();){auto e=s.find('\n',at);if(e==std::string::npos)e=s.size();const auto l=s.substr(at,e-at);at=e+1;if(l.empty()||l=="\r")continue;
        Object o;unsigned k=0,r=0,g=0,b=0;if(std::sscanf(l.c_str(),"%u %d %f %f %f %f %f %f %u %u %u",&k,&o.oid,&o.p[0],&o.p[1],&o.p[2],&o.yaw,&o.size,&o.value,&r,&g,&b)!=11||k>=kinds||r>255||g>255||b>255)return {};
        o.kind=Kind(k);o.rgb[0]=U8(r);o.rgb[1]=U8(g);o.rgb[2]=U8(b);o.id={0,1};if(!good(o)||v.size()>=max_objects)return {};v.push_back(o);}
    return v;
}
}
