// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original mixed-stock visual-only, same-sample native part visibility adjunct.
// No renderer pointer, local GL handle, native object mutation, or contact authority.
#include "rig_transport.hpp"
#include <vector>
#include <limits>
namespace slycoop::heroobs05469 {
struct PartVisibility {
    std::int32_t oid{};std::uint16_t groups{};std::vector<std::uint8_t> bits;
    bool operator==(const PartVisibility&)const=default;
    bool shown(unsigned i)const{return i<groups&&i/8<bits.size()&&(bits[i/8]&(1u<<(i%8)));}
};
struct VisibilityFrame {
    std::uint32_t epoch{},world{};std::uint8_t slot{255};std::uint32_t generation{};
    std::uint64_t sample{};rig::Rig rig;std::vector<PartVisibility> parts;
    bool operator==(const VisibilityFrame&)const=default;
};
inline constexpr unsigned visibility_max_parts=48,visibility_max_groups=256;
inline bool visibility_valid(const VisibilityFrame& v){
    if(!v.epoch||!v.world||v.slot>=bus::slots||!v.generation||!v.sample||
       !v.rig.valid()||!v.parts.size()||v.parts.size()>visibility_max_parts)return false;
    bool stock_model=false;for(auto h:stock)stock_model|=may_look(h.character,v.rig.model);
    if(!stock_model)return false;
    std::int32_t prev=0;
    for(const auto& p:v.parts){
        if(p.oid<=prev||p.oid>0xFFFFFF||!p.groups||p.groups>visibility_max_groups||
           p.bits.size()!=(p.groups+7u)/8u)return false;
        if(p.groups%8u&&(p.bits.back()&~((1u<<(p.groups%8u))-1u)))return false;
        prev=p.oid;
    }return true;
}
inline bool is_visibility(std::span<const std::uint8_t> b){
    return b.size()>=4&&b[0]=='B'&&b[1]=='V'&&b[2]=='G'&&b[3]=='1';
}
inline bus::Bytes encode_visibility(const VisibilityFrame& v){
    if(!visibility_valid(v))return {};
    bus::Bytes b{'B','V','G','1'};bus::wire::put(b,v.epoch);bus::wire::put(b,v.world);bus::wire::put(b,v.slot);
    bus::wire::put(b,v.generation);bus::wire::put(b,v.sample);
    bus::wire::put(b,static_cast<std::uint16_t>(v.rig.model));
    bus::wire::put(b,v.rig.layout);bus::wire::put(b,v.rig.revision);
    bus::wire::put(b,static_cast<std::uint8_t>(v.parts.size()));
    for(const auto& p:v.parts){
        bus::wire::put(b,static_cast<std::uint32_t>(p.oid));bus::wire::put(b,p.groups);
        b.insert(b.end(),p.bits.begin(),p.bits.end());
    }
    return b.size()<=bus::max_data?b:bus::Bytes{};
}
inline std::optional<VisibilityFrame> decode_visibility(std::span<const std::uint8_t> b){
    if(!is_visibility(b)||b.size()>bus::max_data)return {};
    b=b.subspan(4);VisibilityFrame v;std::uint16_t model{};std::uint8_t n{};
    if(!bus::wire::get(b,v.epoch)||!bus::wire::get(b,v.world)||!bus::wire::get(b,v.slot)||
       !bus::wire::get(b,v.generation)||!bus::wire::get(b,v.sample)||!bus::wire::get(b,model)||
       !bus::wire::get(b,v.rig.layout)||!bus::wire::get(b,v.rig.revision)||!bus::wire::get(b,n)||
       !n||n>visibility_max_parts)return {};
    v.rig.model=static_cast<custom::Character>(model);v.parts.reserve(n);
    for(unsigned i=0;i<n;++i){
        std::uint32_t oid{};std::uint16_t groups{};
        if(!bus::wire::get(b,oid)||!bus::wire::get(b,groups)||oid>0xFFFFFF||
           !groups||groups>visibility_max_groups||b.size()<(groups+7u)/8u)return {};
        const auto size=(groups+7u)/8u;PartVisibility p{static_cast<std::int32_t>(oid),groups,{}};
        p.bits.assign(b.begin(),b.begin()+size);b=b.subspan(size);v.parts.push_back(std::move(p));
    }
    return b.empty()&&visibility_valid(v)?std::optional<VisibilityFrame>{std::move(v)}:std::nullopt;
}
inline bool visibility_matches(const Visual& v,const rig::RigFrame& f,const VisibilityFrame& a){
    return valid(v)&&visibility_valid(a)&&a.epoch==f.epoch&&a.world==f.frame.world&&
        a.slot==f.frame.slot&&a.generation==f.frame.generation&&a.sample==f.frame.sample&&
        a.rig==f.rig&&a.sample==v.sample&&a.rig.model==v.model&&a.rig.layout==v.layout&&a.rig.revision==v.revision;
}
}

