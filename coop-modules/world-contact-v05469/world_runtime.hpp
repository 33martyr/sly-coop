// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original private source-only integration over R12 Runtime; no extra sockets or automatic hook/capabilities.
// Coordinator must call after native physics (host) / on mapped guest frame (receiver), and reset at room/RunGame exit.
#include "capsule_native.hpp"
#include "../shared-world-puppet-contact-v05469/puppet_contact.hpp"
#include "../guard-view-v05469/native_guard_view.hpp"
namespace opensly::sharedworld::integration {
namespace mo=slycoop::motor05469;
namespace sb=slycoop::bus05469;
namespace pp=slycoop::puppet05469;
namespace gv=guard_view;
enum class ExperimentalMode { disabled,observe_only,capsule_clues,native_actor_clues };
inline ExperimentalMode observe_mode_from_env()noexcept{
    const char* qa=std::getenv("S2COOP_WORLD_QA");
    return qa&&std::string_view(qa)=="1"?ExperimentalMode::observe_only:ExperimentalMode::disabled;
}
class WorldRuntime {
    HostRegistry authority_;Replica replica_;gv::ViewReplica guards_;
    NativeHost native_;capsule_contact::Resolver capsule_;puppet_contact::Resolver puppet_;
    Context host_context_{};U64 last_tick_{},view_sequence_{},guest_refresh_at_{},guest_snapshot_at_{},guest_log_at_{};
    U32 host_serial_{};sb::Identity guest_id_{};bool guest_configured_{};
    struct Sent {sb::Identity peer;U64 registry_revision{},frame{},tick{};};
    std::array<Sent,sb::slots> sent_{};
    ExperimentalMode policy_{ExperimentalMode::disabled};
    void release_guest()noexcept{if(guest_configured_)reset_guest_clues();guest_configured_=false;guest_id_={};guest_refresh_at_=guest_snapshot_at_=guest_log_at_=0;replica_.disconnect();guards_.reset();}
    void disable_resolvers()noexcept{native_=NativeHost{};capsule_.reset();puppet_.reset();}
public:
    // The host and guests must be configured by the coordinator for the SAME explicit QA policy before room creation.
    // The production R12 room config does not advertise world and cannot pass this gate.
    explicit WorldRuntime(ExperimentalMode policy=ExperimentalMode::disabled):policy_(policy){}
    ~WorldRuntime(){reset();}
    WorldRuntime(const WorldRuntime&)=delete;WorldRuntime& operator=(const WorldRuntime&)=delete;
    void reset()noexcept{release_guest();disable_resolvers();authority_=HostRegistry{};host_context_={};host_serial_=0;last_tick_=view_sequence_=0;sent_={};}
    const HostRegistry& authority()const noexcept{return authority_;}
    const Replica& replica()const noexcept{return replica_;}
    bool host_frame(mo::Runtime& motor,SW* sw,const pp::Roster* native_roster,const SCENE& scene,std::span<ALO* const> alos){
        const auto* live=motor.context();
        if(policy_==ExperimentalMode::disabled||!motor.room_host()||!live||live->self.slot!=0||!mailbox::capable(*live,live->self)){reset();return false;}
        if(!sw||!motor.native_ready(live->world,sw->serial)||!gv::native_scope(sw,bus::context(live->self,live->world),sw->serial)){
            disable_resolvers();return false; // temporary pause/transition does not discard world lineage
        }
        const auto c=bus::context(live->self,live->world);const auto tick=motor.host_tick();
        if(!tick)return false;
        if(c==host_context_&&host_serial_!=sw->serial)return false; // host must confirm epoch before a native reload
        if(c!=host_context_){disable_resolvers();host_context_=c;host_serial_=sw->serial;last_tick_=view_sequence_=0;sent_={};}
        if(tick<last_tick_||!bus::configure_host(authority_,*live))return false;
        auto incoming=motor.world_messages();
        // Queue carries refresh only. A requester can never provide a target or a gameplay witness.
        for(const auto& m:incoming.messages)if(bus::snapshot_requested(authority_,m))sent_[m.from.slot]={};
        if(incoming.resync)sent_={};
        const bool changedTick=tick!=last_tick_;last_tick_=tick;
        disable_resolvers();
        void* witness=nullptr;ResolveWitness resolve=nullptr;
        if(policy_==ExperimentalMode::capsule_clues&&capsule_.bind(motor,sw,true)){witness=&capsule_;resolve=&capsule_contact::Resolver::callback;}
        if(policy_==ExperimentalMode::native_actor_clues&&native_roster&&puppet_.bind(sw,*live,*native_roster,tick)){
            witness=&puppet_;resolve=&puppet_contact::Resolver::callback;
        }
        if(!native_.bind(sw,c,sw->serial,tick,witness,resolve)||!native_.capture(authority_)){
            if(changedTick&&tick%30==0)std::fprintf(stderr,"[World QA] capture deferred world=%u epoch=%u tick=%llu; no state sent\n",c.world,c.world_epoch,static_cast<unsigned long long>(tick));
            disable_resolvers();return false;
        }
        // Contact is derived on the host from actual native geometry/owned actor. No client gameplay request.
        // Deterministic target/slot order and one native award per exact target generation.
        if(resolve&&changedTick){
            auto records=authority_.snapshot().records;unsigned awarded=0;
            for(const auto& r:records){
                if(r.key.kind!=Kind::pickup||r.life!=Life::present||r.key.spawn!=1)continue;
                for(U8 slot=1;slot<sb::slots;++slot){
                    const auto id=live->peers[slot].identity;
                    if(!mailbox::capable(*live,id))continue;
                    const Peer p{slot,id.generation};Request q{c,r.key,Intent::collect};
                    const auto result=authority_.local_contact(p,q,native_);
                    if(result==Result::native_uncertain){disable_resolvers();return false;}
                    if(result==Result::applied){++awarded;break;}
                }
                if(awarded>=8)break; // bounded native award effects per fixed tick
            }
        }
        disable_resolvers(); // No engine pointer/validator retained across frames.
        const auto& snap=authority_.snapshot();const auto encoded=wire::encode(snap);
        if(encoded.empty())return false;
        bool needView=false;unsigned sent_snapshots=0;
        for(U8 slot=1;slot<sb::slots;++slot){
            const auto id=live->peers[slot].identity;
            if(!mailbox::capable(*live,id)){sent_[slot]={};continue;}
            if(sent_[slot].peer!=id)sent_[slot]={};
            auto& out=sent_[slot];out.peer=id;
            if(out.registry_revision!=snap.revision||tick-out.tick>=30){
                if(!motor.send_world_to(slot,encoded))continue;
                out.registry_revision=snap.revision;out.tick=tick;++sent_snapshots;
            }
            if(!out.frame|| (changedTick && tick%6==0))needView=true;
        }
        if(sent_snapshots&&changedTick&&tick%30==0){
            unsigned clues=0,guards=0,pockets=0;for(const auto& record:snap.records){
                clues+=record.key.kind==Kind::pickup;guards+=record.key.kind==Kind::guard;pockets+=record.key.kind==Kind::pocket;
            }
            std::fprintf(stderr,"[World QA] host world=%u epoch=%u revision=%llu clues=%u guards=%u pockets=%u recipients=%u obs-only=%d\n",c.world,c.world_epoch,static_cast<unsigned long long>(snap.revision),clues,guards,pockets,sent_snapshots,int(policy_==ExperimentalMode::observe_only));
        }
        if(needView&&view_sequence_!=UINT64_MAX){
            auto frame=gv::capture(sw,sw->serial,*live,snap,tick,view_sequence_+1,scene,alos);
            if(frame){
                ++view_sequence_;const auto pages=gv::split(*frame);
                for(U8 slot=1;slot<sb::slots;++slot){
                    auto& out=sent_[slot];if(!out.peer||out.registry_revision!=snap.revision||
                        (out.frame&&!(changedTick&&tick%6==0)))continue;
                    bool sent=!pages.empty();
                    for(const auto& page:pages){const auto bytes=gv::encode(page);if(bytes.empty()||!motor.send_world_to(slot,bytes)){sent=false;break;}}
                    out.frame=sent?view_sequence_:0;
                }
            }
        }
        return true;
    }
    bool guest_frame(mo::Runtime& motor,SW* sw,U64 now){
        const auto* live=motor.context();
        if(policy_==ExperimentalMode::disabled||motor.room_host()||!live||live->self.slot==0||!mailbox::capable(*live,live->self)||
            !mailbox::capable(*live,live->peers[0].identity)){release_guest();return false;}
        if(guest_id_!=live->self){release_guest();guest_id_=live->self;}
        if(!sw||!motor.native_ready(live->world,sw->serial)||!gv::native_scope(sw,bus::context(live->self,live->world),sw->serial))return false;
        if(!bus::configure_guest(replica_,*live)||!guards_.bind(*live)){release_guest();return false;}
        auto incoming=motor.world_messages();
        if(incoming.resync){replica_.disconnect();guards_.reset();bus::configure_guest(replica_,*live);guards_.bind(*live);guest_snapshot_at_=guest_refresh_at_=0;}
        for(const auto& m:incoming.messages){
            if(gv::family(m.data)){(void)guards_.accept(*live,m,now);continue;}
            auto receipt=bus::guest_message(replica_,m);
            if((receipt==Receipt::accepted||receipt==Receipt::duplicate)&&replica_.ready()&&wire::type(m.data)==wire::snapshot_type){
                // Only an exact current full snapshot renews the lease; an older duplicate cannot keep stale state alive.
                auto full=wire::snapshot(m.data);
                if(full&&replica_.snapshot()&&*full==*replica_.snapshot()){
                    guest_snapshot_at_=now;
                    if(!guest_log_at_||now-guest_log_at_>=1000){guest_log_at_=now;
                        std::fprintf(stderr,"[World QA] guest world=%u epoch=%u revision=%llu records=%zu obs-only=%d\n",full->context.world,full->context.world_epoch,static_cast<unsigned long long>(full->revision),full->records.size(),int(policy_==ExperimentalMode::observe_only));}
                }
            }
        }
        // Regular absolute snapshots repair gaps; request on initial bind or missing/expired world state.
        if((!replica_.ready()||!guest_snapshot_at_||now<guest_snapshot_at_||now-guest_snapshot_at_>1250)&&
            (!guest_refresh_at_||now<guest_refresh_at_||now-guest_refresh_at_>=500)){
            if(motor.request_world(wire::refresh(bus::context(live->self,live->world))))guest_refresh_at_=now;
        }
        if(policy_==ExperimentalMode::capsule_clues||policy_==ExperimentalMode::native_actor_clues){
            if(!configure_guest_clues(sw,bus::context(live->self,live->world),sw->serial))return false;
            guest_configured_=true;
            if(replica_.ready()&&guest_snapshot_at_&&now>=guest_snapshot_at_&&now-guest_snapshot_at_<=1250)
                return project_guest_clues(sw,sw->serial,replica_);
            return false;
        }
        return replica_.ready();
    }
    // Safe forward game-loop hook: read-only host state/guard pose capture even without a render scene.
    // Host camera-visibility telemetry omitted; camera/frustum is never authority for a remote guard.
    bool observe_step(mo::Runtime& motor,SW* sw,U64 now){
        if(policy_!=ExperimentalMode::observe_only)return false;
        if(!motor.has_room()){reset();return false;}
        if(motor.room_host()){SCENE no_camera{};return host_frame(motor,sw,nullptr,no_camera,{});}
        return guest_frame(motor,sw,now);
    }
    std::optional<gv::Projection> guest_view(mo::Runtime& motor,SW* sw,U64 now,const SCENE& scene,std::span<ALO* const> alos){
        const auto* live=motor.context();if(!live||!sw||live->self.slot==0||guest_id_!=live->self||!motor.native_ready(live->world,sw->serial))return {};
        return gv::stage(sw,sw->serial,*live,guards_,replica_,now,scene,alos);
    }
};
}
