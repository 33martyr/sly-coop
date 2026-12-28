// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Existing-room stock visual book. BHV1/BSP2/BVG1 are three separately bounded
// frames; only a complete exact same-sample triplet is eligible for rendering.
#include "visibility_wire.hpp"
namespace slycoop::heroobs05469 {
struct CompleteVisual {
    bus::Identity source;Visual visual;rig::RigFrame skeleton;VisibilityFrame visibility;
    std::uint64_t at{};
};
struct PendingVisual {
    bus::Identity source;Visual visual;rig::RigFrame skeleton;std::uint64_t at{};
};
inline bool pair_matches(const Visual& v,const rig::RigFrame& r){
    return valid(v)&&r.rig.model==v.model&&r.rig.layout==v.layout&&r.rig.revision==v.revision&&r.frame.sample==v.sample;
}
inline bool same_rig(const Visual& a,const Visual& b){
    return a.model==b.model&&a.layout==b.layout&&a.revision==b.revision;
}
inline bool is_visual(std::span<const std::uint8_t> b){return b.size()>=4&&b[0]=='B'&&b[1]=='H'&&b[2]=='V'&&b[3]=='1';}
inline bool is_roster(std::span<const std::uint8_t> b){return b.size()>=4&&b[0]=='B'&&b[1]=='H'&&b[2]=='S'&&b[3]=='1';}
inline bool is_rig(std::span<const std::uint8_t> b){return b.size()>=4&&b[0]=='B'&&b[1]=='S'&&b[2]=='P'&&b[3]=='2';}
inline bool scope_visibility(const bus::SessionContext& c,const VisibilityFrame& a){
    return scoped(c,a.slot)&&a.epoch==c.self.world_epoch&&a.world==c.world&&
        a.generation==c.peers[a.slot].identity.generation;
}
inline bool commit_visibility(const bus::SessionContext& c,const VisibilityFrame& a,const Visual& latest,
                              const PendingVisual& p,std::uint64_t now){
    return scope_visibility(c,a)&&p.source==c.peers[a.slot].identity&&
        p.visual==latest&&now>=p.at&&now-p.at<lease_ms&&visibility_matches(p.visual,p.skeleton,a);
}
class MixedHost {
    HostVisuals roots_;HeroSkeletonBook skeletons_;
    std::array<std::optional<CompleteVisual>,bus::slots> pairs_{};
    std::array<std::optional<PendingVisual>,bus::slots> pending_{};
public:
    bool local(const bus::SessionContext& c,Visual v,rig::RigFrame f,VisibilityFrame a,std::uint64_t now){
        if(!pair_matches(v,f)||!visibility_matches(v,f,a)||!scope_visibility(c,a)||a.slot!=0||
           !roots_.local(c,v,now)||!skeletons_.local(c,f,v,now))return false;
        pairs_[0]=CompleteVisual{c.self,std::move(v),std::move(f),std::move(a),now};return true;
    }
    bool receive_root(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){return roots_.receive(c,m,now);}
    bool receive_rig(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){
        auto f=rig::decode_rig(m.data);if(!f||m.from.slot!=f->frame.slot)return false;
        auto root=roots_.remote(c,m.from.slot,now);
        if(!root||!pair_matches(root->visual,*f)||!skeletons_.receive(c,m,root->visual,now))return false;
        pending_[m.from.slot]=PendingVisual{m.from,root->visual,std::move(*f),now};return true;
    }
    bool receive_visibility(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){
        if(!source(c,m)||!m.from.slot||m.from.slot>=bus::slots)return false;
        auto a=decode_visibility(m.data);if(!a||a->slot!=m.from.slot)return false;
        auto root=roots_.remote(c,m.from.slot,now);auto& p=pending_[m.from.slot];
        if(!root||!p||!commit_visibility(c,*a,root->visual,*p,now))return false;
        pairs_[m.from.slot]=CompleteVisual{p->source,p->visual,std::move(p->skeleton),std::move(*a),p->at};p.reset();return true;
    }
    std::optional<CompleteVisual> current(const bus::SessionContext& c,unsigned i,std::uint64_t now)const{
        if(!scoped(c,i)||!pairs_[i])return {};
        const auto& p=*pairs_[i];const auto newer=roots_.entry(c,i,now);
        if(p.source!=c.peers[i].identity||!newer||!same_rig(newer->visual,p.visual)||now<p.at||now-p.at>=lease_ms)return {};
        return p;
    }
    std::optional<CompleteVisual> remote(const bus::SessionContext& c,unsigned i,std::uint64_t now)const{
        if(c.self.slot!=0||i==0)return {};return current(c,i,now);
    }
    Frame roster(const bus::SessionContext& c,std::uint64_t now)const{
        Frame f{};if(c.self.slot!=0)return f;
        for(unsigned i=0;i<bus::slots;i++)if(auto p=current(c,i,now))f[i]=Entry{p->source,p->visual,static_cast<std::uint16_t>(now-p->at)};
        return f;
    }
    void reset(){*this={};}
};
class MixedGuest {
    GuestVisuals roots_;HeroSkeletonBook skeletons_;
    std::array<std::optional<CompleteVisual>,bus::slots> pairs_{};
    std::array<std::optional<PendingVisual>,bus::slots> pending_{};
public:
    bool receive_roster(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){return roots_.receive(c,m,now);}
    bool receive_rig(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){
        auto f=rig::decode_rig(m.data);if(!f||f->frame.slot>=bus::slots||f->frame.slot==c.self.slot)return false;
        const auto i=f->frame.slot;const auto root=roots_.remote(c,i,now);
        if(!root||!pair_matches(*root,*f)||!skeletons_.receive(c,m,*root,now))return false;
        pending_[i]=PendingVisual{c.peers[i].identity,*root,std::move(*f),now};return true;
    }
    bool receive_visibility(const bus::SessionContext& c,const bus::Message& m,std::uint64_t now){
        if(!source(c,m)||m.from.slot!=0)return false;
        auto a=decode_visibility(m.data);if(!a||a->slot==c.self.slot)return false;
        const auto i=a->slot;auto& p=pending_[i];const auto root=roots_.remote(c,i,now);
        if(!root||!p||!commit_visibility(c,*a,*root,*p,now))return false;
        pairs_[i]=CompleteVisual{p->source,p->visual,std::move(p->skeleton),std::move(*a),p->at};p.reset();return true;
    }
    std::optional<CompleteVisual> remote(const bus::SessionContext& c,unsigned i,std::uint64_t now)const{
        if(!scoped(c,i)||i==c.self.slot||!pairs_[i])return {};
        const auto& p=*pairs_[i];const auto newer=roots_.remote(c,i,now);
        if(p.source!=c.peers[i].identity||!newer||!same_rig(*newer,p.visual)||now<p.at||now-p.at>=lease_ms)return {};
        return p;
    }
    void reset(){*this={};}
};
}

