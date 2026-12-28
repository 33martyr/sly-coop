// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Experimental exact BSP2 transport applied only to accepted visual-pilot
// model observations. Existing normal R12 BSP1 and SCA1 remain untouched.
#include "visual_pilot_bus.hpp"
#include "session-runtime-v05469/appearance_identity.hpp"
namespace slycoop::heroobs05469 {
namespace rig=slycoop::parity05469;
class HeroSkeletonBook {
    struct Cached{bus::Identity source;rig::RigFrame frame;std::uint64_t at{};};
    std::array<std::optional<Cached>,bus::slots> cache_{};
    static bool matches(const bus::SessionContext& c,const rig::RigFrame& f,const Visual& v){
        const auto i=f.frame.slot;
        return scoped(c,i)&&f.epoch==c.self.world_epoch&&f.frame.world==c.world&&
            f.frame.generation==c.peers[i].identity.generation&&f.frame.sample&&
            f.rig.model==v.model&&f.rig.layout==v.layout&&f.rig.revision==v.revision&&valid(v);
    }
    bool store(const bus::SessionContext& c,rig::RigFrame f,const Visual& v,std::uint64_t now){
        if(!matches(c,f,v)||rig::encode_rig(f).empty())return false;
        const auto i=f.frame.slot;const auto id=c.peers[i].identity;
        auto& old=cache_[i];
        if(old&&old->source==id){
            const auto prior=old->frame.rig.revision;
            if(now<old->at||f.rig.revision<prior||
               (f.rig.revision==prior&&(f.rig!=old->frame.rig||f.frame.sample<=old->frame.frame.sample)))return false;
        }
        old=Cached{id,std::move(f),now};return true;
    }
public:
    bool local(const bus::SessionContext& c,rig::RigFrame f,const Visual& v,std::uint64_t now){
        return c.self.slot==0&&f.frame.slot==0&&store(c,std::move(f),v,now);
    }
    bool receive(const bus::SessionContext& c,const bus::Message& m,const Visual& v,std::uint64_t now){
        if(!source(c,m))return false;
        auto f=rig::decode_rig(m.data);if(!f)return false;
        if(c.self.slot==0){
            if(m.from.slot==0||m.from.slot!=f->frame.slot)return false;
        }else if(m.from.slot!=0||f->frame.slot==c.self.slot)return false;
        return store(c,std::move(*f),v,now);
    }
    // Host uses this only to relay the exact already accepted frame, and the
    // normal native renderer never receives raw network OIDs as local pointers.
    std::optional<rig::RigFrame> relay_frame(const bus::SessionContext& c,unsigned i,const Visual& v,std::uint64_t now)const{
        if(!scoped(c,i)||!cache_[i])return {};
        const auto& x=*cache_[i];
        if(x.source!=c.peers[i].identity||!matches(c,x.frame,v)||now<x.at||now-x.at>=lease_ms)return {};
        return x.frame;
    }
    std::optional<rig::RigFrame> render(const bus::SessionContext& c,unsigned i,const Visual& v,
                                      custom::Character localModel,std::uint64_t actualLocalLayout,std::uint64_t now)const{
        if(i==c.self.slot||!exact_local_model(v,localModel,actualLocalLayout,v.revision))return {};
        return relay_frame(c,i,v,now);
    }
};
}
