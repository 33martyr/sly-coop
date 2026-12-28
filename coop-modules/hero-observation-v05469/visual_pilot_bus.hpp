// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original private visual-only hero pilot payloads, over the EXISTING Bus
// Channel::pose/native_roots. No gameplay capability or independent sockets.
#include "hero_observation.hpp"
#include <bit>
#include <cmath>
#include <array>
namespace slycoop::heroobs05469 {
inline constexpr std::uint64_t lease_ms=750;
struct Visual {
    custom::Character model{};std::uint64_t layout{};std::uint32_t revision{};std::uint64_t sample{};st::Pose pose{};
    bool operator==(const Visual&) const=default;
};
inline bool valid(const Visual& v){
    const auto h=from_action(v.pose.animation);constexpr std::int64_t M=100000000;
    return h&&may_look(h->character,v.model)&&v.layout&&v.revision&&v.sample&&
        std::abs(std::int64_t(v.pose.x_mm))<=M&&std::abs(std::int64_t(v.pose.y_mm))<=M&&std::abs(std::int64_t(v.pose.z_mm))<=M;
}
inline bool scoped(const bus::SessionContext& c,unsigned i){
    return c.self&&c.world&&c.self.slot<bus::slots&&c.peers[c.self.slot].identity==c.self&&
        i<bus::slots&&c.peers[i]&&c.peers[i].identity.slot==i&&
        c.peers[i].identity.session==c.self.session&&c.peers[i].identity.world_epoch==c.self.world_epoch&&
        (c.peers[i].capabilities&bus::native_roots)&&(c.peers[c.self.slot].capabilities&bus::native_roots);
}
inline bool source(const bus::SessionContext& c,const bus::Message& m){
    return m.channel==bus::Channel::pose&&m.sequence&&m.world==c.world&&scoped(c,m.from.slot)&&m.from==c.peers[m.from.slot].identity;
}
inline void put_visual(bus::Bytes& b,const Visual& v){
    bus::wire::put(b,static_cast<std::uint16_t>(v.model));bus::wire::put(b,v.layout);bus::wire::put(b,v.revision);bus::wire::put(b,v.sample);
    bus::wire::put(b,std::bit_cast<std::uint32_t>(v.pose.x_mm));bus::wire::put(b,std::bit_cast<std::uint32_t>(v.pose.y_mm));
    bus::wire::put(b,std::bit_cast<std::uint32_t>(v.pose.z_mm));bus::wire::put(b,v.pose.yaw);bus::wire::put(b,v.pose.animation);
}
inline bool get_visual(std::span<const std::uint8_t>& b,Visual& v){
    std::uint16_t model{};std::uint32_t x{},y{},z{};
    if(!bus::wire::get(b,model)||!bus::wire::get(b,v.layout)||!bus::wire::get(b,v.revision)||!bus::wire::get(b,v.sample)||
       !bus::wire::get(b,x)||!bus::wire::get(b,y)||!bus::wire::get(b,z)||!bus::wire::get(b,v.pose.yaw)||!bus::wire::get(b,v.pose.animation))return false;
    v.model=static_cast<custom::Character>(model);v.pose.x_mm=std::bit_cast<std::int32_t>(x);v.pose.y_mm=std::bit_cast<std::int32_t>(y);v.pose.z_mm=std::bit_cast<std::int32_t>(z);
    return valid(v);
}
inline bool magic(std::span<const std::uint8_t>& b,std::array<std::uint8_t,4> tag){
    if(b.size()<tag.size()||!std::equal(tag.begin(),tag.end(),b.begin()))return false;
    b=b.subspan(tag.size());return true;
}
inline bus::Bytes encode_visual(const Visual& v){if(!valid(v))return {};bus::Bytes b{'B','H','V','1'};put_visual(b,v);return b;}
inline std::optional<Visual> decode_visual(std::span<const std::uint8_t> b){Visual v;if(!magic(b,{'B','H','V','1'})||!get_visual(b,v)||!b.empty())return {};return v;}
struct Entry {bus::Identity source;Visual visual;std::uint16_t age{};};
using Frame=std::array<std::optional<Entry>,bus::slots>;
inline bus::Bytes encode_frame(const Frame& f){
    bus::Bytes b{'B','H','S','1'};std::uint8_t n=0;for(auto& x:f)if(x)++n;bus::wire::put(b,n);
    for(std::uint8_t i=0;i<bus::slots;i++)if(auto& x=f[i]){
        if(!x->source||x->source.slot!=i||x->age>=lease_ms||!valid(x->visual))return {};
        bus::wire::put(b,i);bus::wire::put(b,x->source.generation);bus::wire::put(b,x->age);put_visual(b,x->visual);
    }
    return b;
}
inline std::optional<Frame> decode_frame(const bus::SessionContext& c,std::span<const std::uint8_t> b){
    Frame f{};std::uint8_t n{};
    if(!magic(b,{'B','H','S','1'})||!bus::wire::get(b,n)||n>bus::slots)return {};
    for(unsigned j=0;j<n;j++){
        std::uint8_t i{};std::uint32_t gen{};Entry x;
        if(!bus::wire::get(b,i)||i>=bus::slots||f[i]||!scoped(c,i)||!bus::wire::get(b,gen)||gen!=c.peers[i].identity.generation||
           !bus::wire::get(b,x.age)||x.age>=lease_ms||!get_visual(b,x.visual))return {};
        x.source=c.peers[i].identity;f[i]=x;
    }
    if(!b.empty())return {};
    return f;
}
inline bool progresses(const Visual& old,const Visual& next){
    return next.sample>old.sample&&next.revision>=old.revision&&
        (next.revision>old.revision||(next.model==old.model&&next.layout==old.layout));
}
inline double distance(const st::Pose& a,const st::Pose& b){
    const auto x=(double(a.x_mm)-b.x_mm)*.1,y=(double(a.y_mm)-b.y_mm)*.1,z=(double(a.z_mm)-b.z_mm)*.1;
    return std::sqrt(x*x+y*y+z*z);
}
class HostVisuals{
    struct Cached {bus::Identity id{};Visual visual{};std::uint64_t at{};};
    std::array<Cached,bus::slots> cache_{};
    bool store(bus::Identity id,const Visual& v,std::uint64_t now){
        if(!id||!valid(v))return false;
        auto& old=cache_[id.slot];
        if(old.id==id){
            if(!progresses(old.visual,v)||now<old.at)return false;
            if(v.revision==old.visual.revision&&now-old.at<lease_ms&&distance(v.pose,old.visual.pose)>95.+1.95*double(now-old.at))return false;
        }
        old={id,v,now};return true;
    }
public:
    bool local(const bus::SessionContext& c,const Visual& v,std::uint64_t now){
        return c.self.slot==0&&scoped(c,0)&&store(c.self,v,now);
    }
    bool receive(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){
        if(c.self.slot!=0||m.from.slot==0||!source(c,m))return false;
        const auto v=decode_visual(m.data);return v&&store(m.from,*v,now);
    }
    std::optional<Entry> entry(const bus::SessionContext& c,unsigned i,std::uint64_t now)const{
        if(!scoped(c,i))return {};
        const auto& x=cache_[i];
        if(x.id!=c.peers[i].identity||now<x.at||now-x.at>=lease_ms)return {};
        return Entry{x.id,x.visual,static_cast<std::uint16_t>(now-x.at)};
    }
    std::optional<Entry> remote(const bus::SessionContext& c,unsigned i,std::uint64_t now)const{
        if(c.self.slot!=0||i==0)return {};
        return entry(c,i,now);
    }
    Frame frame(const bus::SessionContext& c,std::uint64_t now)const{
        Frame f{};if(c.self.slot==0)for(unsigned i=0;i<bus::slots;i++)f[i]=entry(c,i,now);return f;
    }
};
class GuestVisuals{
    struct Cache {bus::Identity id;Visual visual;std::uint64_t until{};bool live{};};
    bus::Identity receiver_{};std::array<Cache,bus::slots> cache_{};std::uint64_t sequence_{};
public:
    bool receive(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){
        if(c.self.slot==0||m.from.slot!=0||!source(c,m))return false;
        if(receiver_!=c.self){receiver_=c.self;cache_={};sequence_=0;}
        if(m.sequence<=sequence_)return false;
        const auto f=decode_frame(c,m.data);if(!f)return false;
        auto next=cache_;
        for(unsigned i=0;i<bus::slots;i++){
            auto& old=next[i];const auto& x=(*f)[i];
            if(old.id!=c.peers[i].identity)old={};
            if(!x){old.live=false;continue;}
            const auto until=now+(lease_ms-x->age);
            if(old.id==x->source){
                if(old.visual.sample==x->visual.sample){if(old.visual!=x->visual)return false;old.until=std::min(old.until,until);continue;}
                if(!progresses(old.visual,x->visual))return false;
            }
            old={x->source,x->visual,until,true};
        }
        cache_=next;sequence_=m.sequence;return true;
    }
    std::optional<Visual> remote(const bus::SessionContext& c,unsigned i,std::uint64_t now)const{
        if(!scoped(c,i)||receiver_!=c.self||i==c.self.slot)return {};
        const auto& x=cache_[i];
        if(!x.live||x.id!=c.peers[i].identity||now>=x.until)return {};
        return x.visual;
    }
};
inline bool exact_local_model(const Visual& v,custom::Character localModel,std::uint64_t resolvedLayout,std::uint32_t revision){
    return valid(v)&&resolvedLayout&&localModel==v.model&&resolvedLayout==v.layout&&revision==v.revision;
}
}
