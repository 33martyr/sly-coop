// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Independently scoped opt-in native neutral avatar staging for the admitted SessionBus.
#include "native_puppet.hpp"
#include "../avatar-v05469/native_clip.hpp"
#include "../session-bus-v05469/session_bus.hpp"
#include "../session-runtime-v05469/skeleton_pose.hpp"
#include "../native-model-v05469/model_catalog.hpp"
#include "../native-model-v05469/model_visibility.hpp"
#include "../native-model-v05469/rig_policy.hpp"
#include <unordered_set>
#include <chrono>
#include <bit>
#include <cstdlib>
#include <string_view>
#include <vector>
#include <cstdio>
#include <set>
#include <tuple>

namespace slycoop::puppet05469 {
namespace bus=slycoop::bus05469;
using avatar05469::NativeClipFrame;
using avatar05469::Motion;
struct VisualSample {
    bus::Identity source{};
    std::uint64_t sample{},host_tick{}; // actual visual source sequence and current accepted host tick
    std::uint64_t shown{};   // smooth.hpp: every picture between two samples is a place of its own
    Root root{};
    Motion motion=Motion::idle;
    std::optional<RootSample> canonical; // host-owned simulation ONLY, never a peer claim
    std::optional<slycoop::skel05469::SkeletonFrame> skeleton; // direct remote root-relative XF::matWorld transforms
    std::optional<slycoop::custom05469::Record> appearance;
    std::optional<slycoop::model05469::RigStamp> skeleton_rig; // BSP2 validated by actual Bus adapter
    std::optional<slycoop::heroobs05469::VisibilityFrame> visibility;
    bool require_exact_skeleton{}; // pilot uses exact same-sample BSP2; never borrow local fallback
    bool self_sweep_excluded{}; // local test implementation confirms this body's own collider is excluded
};
inline bool source_part_under(const ALO* a,const LO* root) {
    if(!a||!FBasicLive(a)||a->fRemoved)return false;
    for(unsigned n=0;a&&n<128;++n) {
        if(a==root)return true;
        if(a->Cid()!=S3CID(0x30)&&a->Cid()!=S3CID(0x31)&&a->Cid()!=S3CID(0x32))return false;
        a=a->paloParent;
    }
    return false;
}
inline std::optional<slycoop::skel05469::SkeletonFrame> capture_local_skeleton(
    ALO* local,Root local_root,std::span<const SourcePart> source) {
    if(!local||source.empty())return std::nullopt;
    const auto basis=avatar05469::detail::basis(local_root);
    if(!basis)return std::nullopt;
    const glm::mat4 inv=glm::inverse(*basis);
    if(!avatar05469::detail::finite4x4(inv))return std::nullopt;
    slycoop::skel05469::SkeletonFrame frame;
    std::unordered_set<const XF*> seen;
    auto push_xf=[&](const XF* xf,unsigned depth,auto&& self)->void {
        if(!xf||depth>=128||!xf->palo||!source_part_under(xf->palo,local)||!seen.insert(xf).second)return;
        if(frame.joints.size()>=slycoop::skel05469::max_joints)return;
        const auto& axf=xf->palo->axf;
        const auto it=std::find_if(axf.begin(),axf.end(),[&](const auto& u){return u.get()==xf;});
        if(it!=axf.end()) {
            const std::size_t idx=static_cast<std::size_t>(it-axf.begin());
            if(idx<=0xFFFFu) {
                const glm::mat4 rel=inv*xf->matWorld;
                if(avatar05469::detail::finite4x4(rel)) {
                    slycoop::skel05469::JointPose jp;
                    jp.owner_oid=static_cast<std::int32_t>(xf->palo->oid);
                    jp.xf_index=static_cast<std::uint16_t>(idx);
                    jp.lin={rel[0][0],rel[0][1],rel[0][2],
                            rel[1][0],rel[1][1],rel[1][2],
                            rel[2][0],rel[2][1],rel[2][2]};
                    jp.pos={rel[3][0],rel[3][1],rel[3][2]};
                    if(slycoop::skel05469::finite_joint(jp))frame.joints.push_back(jp);   // one parked far away must not cost the whole pose
                    else{static unsigned said=0;if(said++<3)std::fprintf(stderr,"[Native puppet] leaves out joint %d/%u at %.0f %.0f %.0f\n",jp.owner_oid,unsigned(jp.xf_index),jp.pos[0],jp.pos[1],jp.pos[2]);}
                }
            }
        }
        if(xf->pxfRef)self(xf->pxfRef,depth+1,self);
        if(xf->pxfOrigin)self(xf->pxfOrigin,depth+1,self);
    };
    for(const auto& sp:source) {
        if(!sp.local||!sp.scene||!sp.scene->pglobset)continue;
        for(const auto& u:sp.local->axf)push_xf(u.get(),0,push_xf);
        for(const auto* owner:sp.scene->apxfOwner)push_xf(owner,0,push_xf);
        if(const auto* binds=PaabindOfAlo(sp.local)) {
            for(const auto& grp:*binds) for(const auto& b:grp) push_xf(b.pxfBone,0,push_xf);
        }
    }
    if(frame.joints.empty())return std::nullopt;
    return frame;
}
class Stage {
    using Clock=std::chrono::steady_clock;
    struct CachedJoint {
        glm::mat4 rel{1.0f};
        Clock::time_point at{};
    };
    struct PeerState {
        Identity id{};
        Motion motion=Motion::idle;
        Clock::time_point phase{},last_log{},last_seen{};
        bool rendered{},armed{},canonical_mode{};
        OID root_oid=-1;
        std::unordered_map<std::uint64_t,CachedJoint> joint_cache{};
        std::optional<slycoop::model05469::RigStamp> rig;
    };
    Roster roster_;
    slycoop::model05469::RigBook rig_book_;
    std::array<PeerState,8> peers_{};
    std::vector<SCENEGLOBSET> entries_;
    SW* world_{};
    std::uint32_t serial_{};
    const bool enabled_=flag("S2COOP_NATIVE_PUPPET");
    const bool candidate_=flag("S2COOP_PUPPET_CONTACT_QA");
    static bool flag(const char* k){auto* v=std::getenv(k);return v&&std::string_view(v)=="1";}
    static bool source_part(const ALO* a,const LO* root) {
        if(!a||!FBasicLive(a)||a->fRemoved)return false;
        for(unsigned n=0;a&&n<128;++n) {
            if(a==root)return true;
            if(a->Cid()!=S3CID(0x30)&&a->Cid()!=S3CID(0x31)&&a->Cid()!=S3CID(0x32))return false;
            a=a->paloParent;
        }
        return false;
    }
    void withdraw(SW* sw,std::size_t slot,bool depart,const char* why) {
        auto& p=peers_[slot];if(!p.id.valid())return;
        if(slot<body::roots.size())body::roots[slot]=nullptr;
        if(depart){roster_.retire(sw,p.id);rig_book_.withdraw(unsigned(slot));}else roster_.suspend(sw,p.id);
        if(p.rendered||p.armed||depart)std::fprintf(stderr,
            "[Native puppet] %s slot=%u generation=%u world=%u serial=%u oid=%d collider=%d reason=%s\n",
            depart?"retire":"suspend",unsigned(slot),p.id.generation,p.id.world_epoch,serial_,p.root_oid,
            int(p.armed),why);
        if(depart)p={};else {p.rendered=false;p.armed=false;p.canonical_mode=false;p.phase={};p.joint_cache.clear();}
    }
    void suspend_all(SW* sw,const char* why) {
        entries_.clear();for(std::size_t i=0;i<peers_.size();++i) withdraw(sw,i,false,why);
    }
public:
    bool enabled() const noexcept {return enabled_;}
    const Roster& roster()const noexcept{return roster_;}
    const std::vector<SCENEGLOBSET>& entries() const noexcept {return entries_;}
    // Must run in game thread BEFORE native SW handoff/destruction. Idempotent.
    void retire_world(SW* old) {
        entries_.clear();body::roots={};
        if(old&&old==world_&&old->serial==serial_) {
            for(std::size_t i=0;i<peers_.size();++i) withdraw(old,i,true,"world teardown");
            roster_.retire_world(old);
            std::fprintf(stderr,"[Native puppet] teardown serial=%u entries=0\n",serial_);
        }else roster_.retire_world(nullptr);
        world_=nullptr;serial_=0;peers_={};rig_book_={};
    }
    // Poll/game-step hook may suspend or retire before the renderer runs, including paused/hidden sessions.
    void prune(SW* sw,const bus::SessionContext* c) {
        if(!enabled_)return;
        if(!sw||world_!=sw||serial_!=sw->serial){if(world_)retire_world(nullptr);return;}
        if(!c||!c->self||!c->world||g_transition.fPending||g_transition.fWipeReq||g_transition.wipes!=WIPES_Idle||
           g_transition.iwrecCur<0||std::uint32_t(g_transition.iwrecCur)+1!=c->world) {
            suspend_all(sw,"session scope/transition");return;
        }
        for(std::size_t i=0;i<peers_.size();++i) if(peers_[i].id.valid()) {
            const auto admitted=Identity::from_bus(c->peers[i].identity);
            if(admitted!=peers_[i].id||i==c->self.slot)withdraw(sw,i,true,"roster change");
            else if(peers_[i].rendered&&Clock::now()-peers_[i].last_seen>=std::chrono::milliseconds(750))
                withdraw(sw,i,false,"no recent visual capture");
        }
    }
    // Render capture occurs before camera culling on native game thread. Use one output set, never overlay
    // renderer-only avatar for the same peer. Every sample is obtained from the admitted Runtime.
    void update(SW* sw,const SCENE& scene,const std::vector<ALO*>& alos,
                const bus::SessionContext* c,std::span<const VisualSample> samples) {
        entries_.clear();if(!enabled_)return;
        if(!sw||!sw->serial){retire_world(nullptr);return;}
        if(world_!=sw||serial_!=sw->serial) {
            retire_world(nullptr);world_=sw;serial_=sw->serial;
        }
        prune(sw,c);
        if(!c||!c->self||!c->world||g_transition.fPending||g_transition.fWipeReq||g_transition.wipes!=WIPES_Idle||
           g_transition.iwrecCur<0||std::uint32_t(g_transition.iwrecCur)+1!=c->world||
           c->peers[c->self.slot].identity!=c->self||samples.size()>peers_.size())return;
        rig_book_.align(*c);
        const Scope scope{Identity::from_bus(c->self),c->world,serial_};
        auto* local=dynamic_cast<ALO*>(PloPoCurrent(sw));
        const auto obs=avatar05469::observe_local(local);
        const auto act=obs?avatar05469::read_action(obs->animation):std::nullopt;
        if(!local||!act) {suspend_all(sw,"unsupported local rig");return;}
        const Root local_root{PosLoWorld(local),obs->yaw};
        std::vector<SourcePart> source;
        for(std::size_t k=0;k<scene.aglobset.size()&&k<alos.size();++k) {
            const auto& e=scene.aglobset[k];auto* a=alos[k];
            if(!source_part(a,local)||!e.pglobset||!e.fTransform||e.fForeground||e.irtgt!=-1||
               e.amatGlob.empty()||e.amatGlob.size()!=e.pglobset->aglob.size())continue;
            // Some scene entries are duplicates (special pass). Match only one normal scene per native object.
            if(std::none_of(source.begin(),source.end(),[&](const auto& p){return p.local==a;}))source.push_back({a,&e});
        }
        const auto now=Clock::now();std::array<bool,8> visible{};
        std::array<const char*,8> fail_reason{};
        for(const auto& v:samples) {
            const unsigned i=v.source.slot;if(i>=visible.size()||visible[i]||v.source!=c->peers[i].identity||
               !(c->peers[i].capabilities&bus::native_roots)||!v.sample||!v.host_tick||
               !scope.admits(Identity::from_bus(v.source),c->world,serial_)){if(i<8)fail_reason[i]="sample_scope";continue;}
            auto id=Identity::from_bus(v.source);auto& p=peers_[i];
            // Canonical QA route uses exclusively independent host body; observation can only veto.
            RootSample root{v.shown?v.shown:v.sample,v.host_tick,v.root.origin.x,v.root.origin.y,v.root.origin.z,v.root.yaw,
                            75.,v.motion==Motion::idle||v.motion==Motion::walk||v.motion==Motion::run,false};
            const bool qa=!v.appearance&&candidate_&&scope.self.slot==0&&v.self_sweep_excluded&&v.canonical&&
                v.canonical->valid()&&v.canonical->host_validated&&v.canonical->grounded&&
                v.canonical->host_tick==v.host_tick&&std::hypot(std::hypot(root.x-v.canonical->x,root.y-v.canonical->y),root.z-v.canonical->z)<=35.;
            if(qa)root=*v.canonical;
            if(!root.valid()){fail_reason[i]="root_invalid";continue;}
            const Root target{{float(root.x),float(root.y),float(root.z)},float(root.yaw)};
            if(glm::length(target.origin-local_root.origin)>100000.f){fail_reason[i]="distance_limit";continue;}
            if(p.id.valid()&&p.id!=id)withdraw(sw,i,true,"new identity");
            if(p.id==id&&p.canonical_mode!=qa)withdraw(sw,i,false,"authority mode changed");
            if(p.id!=id||p.phase==Clock::time_point{}||p.motion!=v.motion){p.id=id;p.motion=v.motion;p.phase=now;}
            p.canonical_mode=qa;
            namespace models=slycoop::model05469;
            namespace ca=slycoop::custom05469;
            std::optional<models::ModelView> model;
            std::optional<models::RigStamp> actual_rig;
            const auto* skeleton=v.skeleton?&*v.skeleton:nullptr;
            if(skeleton&&(skeleton->slot!=i||skeleton->generation!=id.generation||skeleton->world!=c->world))skeleton=nullptr;
            auto* sourceRoot=local;Root sourceBasis=local_root;
            std::span<const SourcePart> sourceParts=source;
            if(v.appearance) {
                // Only an actual host-roster generation record can select a peer's model.
                if(v.appearance->peer_generation!=id.generation||!v.appearance->canonical()){fail_reason[i]="appearance_scope";continue;}
                model=models::capture(sw,v.appearance->appearance.character,&scene,&alos);
                if(!model){fail_reason[i]="native_model_not_loaded_or_gpu_ready";continue;}
                actual_rig=models::RigStamp{v.source,c->world,v.appearance->revision,v.appearance->appearance.character,model->layout};
                if(!rig_book_.bind(*c,*actual_rig,*v.appearance)){fail_reason[i]="rig_revision";continue;}
                if(p.rig!=actual_rig){p.joint_cache.clear();roster_.suspend(sw,id);p.rig=actual_rig;}
                // Nonstock rig must NEVER apply an unversioned BSP1. Source-only test may present rest model;
                // real sender animation is only accepted using exact validated BSP2 (native hero capability still OFF).
                if(!v.skeleton_rig||!rig_book_.accept(*c,*v.skeleton_rig))skeleton=nullptr;
                if(v.require_exact_skeleton&&(!skeleton||skeleton->sample!=v.sample)){fail_reason[i]="strict_BSP2_missing";continue;}
                {   // always: the parts a player does not show are dormant effects and props
                    const auto& rig=*actual_rig;const auto& vm=v.visibility;
                    if(!vm||!slycoop::heroobs05469::visibility_valid(*vm)||vm->epoch!=id.world_epoch||vm->world!=c->world||
                       vm->slot!=id.slot||vm->generation!=id.generation||vm->sample!=v.sample||vm->rig.model!=rig.character||
                       vm->rig.layout!=rig.layout||vm->rig.revision!=rig.appearance_revision||!models::apply_visibility(*model,vm->parts)){
                        fail_reason[i]="strict_BVG1_missing_or_invalid";continue;
                    }
                }
                sourceRoot=model->ref.root;sourceBasis=model->basis;sourceParts=model->parts;
            }else if(act->hero!=Hero::sly){
                fail_reason[i]="needs the full model";continue;   // Sly's own path copies the local Sly
            }else if(p.rig){p.joint_cache.clear();roster_.suspend(sw,id);p.rig.reset();}
            auto* puppet=roster_.ensure(sw,scope,id,id,sourceRoot,sourceParts,model?std::optional<models::Reference>{model->ref}:std::nullopt,model?model->layout:0);
            if(!puppet){fail_reason[i]="ensure_failed";continue;}
            // Apply sender's actual root-relative XF::matWorld skeleton transforms directly.
            // Eliminates mixed-frame contortion from guessing a local ASEG clip.
            // If no BSP1 frame has arrived yet, pass empty RelativePose so apply() uses one
            // uniform coordinate frame (inv * j.source->matWorld) across all joints.
            struct RemoteSkelCtx {
                const slycoop::skel05469::SkeletonFrame* frame{};
                std::unordered_map<std::uint64_t,CachedJoint>* cache{};
                Clock::time_point now{};
                std::size_t matched{};
                std::size_t cached{};
                std::size_t total{};
                std::int32_t miss_oid{-1};
                std::uint16_t miss_idx{};
                bool strict{};
            } skelCtx{skeleton,&p.joint_cache,now,0,0,0,-1,0,v.require_exact_skeleton};
            RelativePose pose{};
            if(skelCtx.frame&&!skelCtx.frame->joints.empty()) {
                pose=RelativePose{&skelCtx,[](void* ptr,const XF& xf,glm::mat4& out){
                    auto& ctx=*static_cast<RemoteSkelCtx*>(ptr);
                    ++ctx.total;
                    if(!xf.palo)return false;
                    const auto& axf=xf.palo->axf;
                    const auto it=std::find_if(axf.begin(),axf.end(),[&](const auto& u){return u.get()==&xf;});
                    if(it==axf.end())return false;
                    const std::size_t idx=static_cast<std::size_t>(it-axf.begin());
                    if(idx>0xFFFFu)return false;
                    const auto oid=static_cast<std::int32_t>(xf.palo->oid);
                    const std::uint64_t jkey=(static_cast<std::uint64_t>(static_cast<std::uint32_t>(oid))<<16)|static_cast<std::uint16_t>(idx);
                    const auto* jp=slycoop::skel05469::find_joint(*ctx.frame,oid,static_cast<std::uint16_t>(idx));
                    if(!jp){
                        // Reuse this peer's own last valid remote transform (e.g., oid=316 stowed during pipe climb)
                        // instead of falling back to the local player's live pose.
                        if(auto ci=ctx.cache->find(jkey);!ctx.strict&&ci!=ctx.cache->end()&&ctx.now-ci->second.at<=std::chrono::milliseconds(1500)){
                            out=ci->second.rel;
                            ++ctx.cached;
                            return true;
                        }
                        if(ctx.miss_oid<0){ctx.miss_oid=oid;ctx.miss_idx=static_cast<std::uint16_t>(idx);}
                        return false;
                    }
                    out=glm::mat4(
                        glm::vec4(jp->lin[0],jp->lin[1],jp->lin[2],0.0f),
                        glm::vec4(jp->lin[3],jp->lin[4],jp->lin[5],0.0f),
                        glm::vec4(jp->lin[6],jp->lin[7],jp->lin[8],0.0f),
                        glm::vec4(jp->pos[0],jp->pos[1],jp->pos[2],1.0f));
                    if(!avatar05469::detail::finite4x4(out))return false;
                    (*ctx.cache)[jkey]={out,ctx.now};
                    ++ctx.matched;
                    return true;
                }};
            }
            const char* err=nullptr;
            pose.strict=v.require_exact_skeleton;
            if(!puppet->apply(sw,id,sourceParts,root,sourceBasis,pose,&err)){fail_reason[i]=err?err:"apply_failed";continue;}
            if(qa&&!p.armed)p.armed=puppet->arm_contact_candidate(sw,true);
            if(!qa&&!candidate_){   // Murray is broad, Bentley sits low and wide
                const auto as=v.appearance?v.appearance->appearance.character:slycoop::custom05469::Character::sly;
                body::roots[i]=puppet->solid(sw,body::solid,as==slycoop::custom05469::Character::murray?48.f:as==slycoop::custom05469::Character::bentley?36.f:28.f,PosLoWorld(local),
                    std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()));
            }
            const auto before=entries_.size();
            if(!puppet->stage(sw,sourceParts,sourceBasis,entries_,&err)){fail_reason[i]=err?err:"stage_failed";continue;}
            if(v.appearance&&std::getenv("S2COOP_HERO_DUMP")){static std::set<std::tuple<int,int,int>> once;
                for(auto k=before;k<entries_.size();++k)for(std::size_t q=0;q<entries_[k].afVisible.size();++q)if(entries_[k].afVisible[q]){
                    const auto src=puppet->source_part_oid(entries_[k].oid);const auto& g=entries_[k].pglobset->aglob[q];
                    if(once.emplace(int(v.appearance->appearance.character),src?int(*src):-1,int(q)).second)std::fprintf(stderr,"[Hero draw] as=%d part=%d group=%zu rp=%d r=%.0f\n",int(v.appearance->appearance.character),src?int(*src):-1,q,int(g.rp),g.sRadius);}}
            const auto handle=puppet->handle(sw,id);if(!handle||!handle->visual_ready||!puppet->own_graph_isolated()){
                entries_.resize(before);fail_reason[i]="handle_invalid";continue;
            }
            p.armed=handle->native_contact_candidate;p.root_oid=handle->root_oid;
            visible[i]=true;
            if(!p.rendered||now-p.last_log>=std::chrono::milliseconds(500)) {
                std::size_t bones=0;for(auto k=before;k<entries_.size();++k)for(const auto& b:entries_[k].aamatBone)bones+=b.size();
                std::fprintf(stderr,"[Native puppet] stage role=%s self=%u slot=%u generation=%u epoch=%u world=%u serial=%u oid=%d native=%p local=%p sample=%llu tick=%llu root=(%.2f,%.2f,%.2f) localRoot=(%.2f,%.2f,%.2f) parts=%zu bones=%zu missing=%u remoteSkelJoints=%zu matched=%zu cached=%zu total=%zu miss=(%d,%u) action=%u candidate=%d solid=0\n",
                    scope.self.slot==0?"host":"guest",unsigned(scope.self.slot),i,id.generation,id.world_epoch,scope.world,serial_,
                    handle->root_oid,(const void*)handle->local_native_root,(const void*)local,
                    static_cast<unsigned long long>(root.sequence),static_cast<unsigned long long>(root.host_tick),target.origin.x,target.origin.y,target.origin.z,
                    local_root.origin.x,local_root.origin.y,local_root.origin.z,entries_.size()-before,bones,puppet->missing_groups(),
                    skelCtx.frame?skelCtx.frame->joints.size():0,skelCtx.matched,skelCtx.cached,skelCtx.total,int(skelCtx.miss_oid),unsigned(skelCtx.miss_idx),unsigned(v.motion),int(p.armed));
                p.last_log=now;
            }
            p.rendered=true;p.last_seen=now;
        }
        for(std::size_t i=0;i<visible.size();++i)if(!visible[i]&&peers_[i].id.valid())withdraw(sw,i,false,fail_reason[i]?fail_reason[i]:"no sample");
    }
};
}
