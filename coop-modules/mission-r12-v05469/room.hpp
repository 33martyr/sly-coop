// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "native_jobs.hpp"
#include "../esc-native-v05469/esc_native_hooks.hpp"
#include <chrono>
#include <cstdio>

namespace slycoop::jobs12 {
inline U64 now_ms(){using namespace std::chrono;return static_cast<U64>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());}
class NativeMissionRoom {
    life::NativeLoadObserver load_;
    life::HostBridge life_host_;
    life::GuestBridge life_guest_;
    HostBook host_;GuestBook guest_;
    U64 session_{},last_publish_{},last_claim_{},last_apply_{},last_tick_{},observed_revision_{};
    U32 self_gen_{};bool applied_trace_{};
    void reset(){*this=NativeMissionRoom{};}
    void session(const bus::SessionContext& c,SW* sw){
        if(!c.self)return;
        if(session_!=c.self.session||self_gen_!=c.self.generation){
            reset();session_=c.self.session;self_gen_=c.self.generation;
            if(sw){events.consume(sw);events.acknowledge_load(sw->serial);}
        }
    }
    template<class Host> void publish_host(Host& h){
        const auto& c=h.context();auto l=life_host_.publish(c);if(!l.empty())(void)h.mission_broadcast(l);
        if(auto f=host_.latest();f&&f->scope==life::scope_of(c)){
            auto b=encode(*f);if(!b.empty())(void)h.mission_broadcast(b);
        }
    }
    template<class Host> static std::optional<sat::Point> canonical(Host& h,unsigned i){
        auto b=h.body(static_cast<std::uint8_t>(i));if(!b||!b->grounded)return {};
        sat::Point p{b->foot.x,b->foot.y,b->foot.z+b->originHeight};
        return sat::point_ok(p)?std::optional<sat::Point>(p):std::nullopt;
    }
    template<class Host> static std::optional<sat::Point> observed(Host& h,unsigned i){
        // Native root observation only as a SECOND proximity corroboration.
        // The independently collision-tested host canonical body is required.
        auto r=h.visual_root(static_cast<std::uint8_t>(i));if(!r)return {};
        sat::Point p{r->pose.x_mm*.1,-r->pose.z_mm*.1,r->pose.y_mm*.1};
        return sat::point_ok(p)?std::optional<sat::Point>(p):std::nullopt;
    }
    bool live_mutation(const life::NativeFrame& n,bool mover_ready,bool mode_active)const{
        return mover_ready&&!mode_active&&!n.transition_busy&&!n.cutscene_busy&&!n.hard_pause&&n.hero_ready&&!n.local_menu&&g_clock.dt>0.f;
    }
public:
    // Only the host's actual Source-owned task transitions / map unload
    // notifications reach these seams. Packet payloads never request a warp.
    template<class Host,class Guest> void before_world(Host* h,Guest* g){
        if(!observe_enabled())return;
        life_host_.authority().set_pause(life::transition);host_.suspend();
        if(h&&h->context().self)publish_host(*h);
        if(g){guest_.align(life::scope_of(g->context()),0,false);life_guest_.align(g->context(),0,false);}
        last_apply_=last_claim_=0;
    }
    template<class Host,class Guest> void step(SW* sw,Host* h,Guest* g,bool mover_ready,bool mode_active,U64 simulation_tick){
        if(!observe_enabled()||(!h&&!g)){if(session_)reset();return;}
        const auto& c=h?h->context():g->context();if(!c.self){if(session_)reset();return;}
        for(unsigned i=0;i<bus::slots;++i)if(c.peers[i]&&!life::mission_peer(c,i)){
            if(h)(void)h->take_mission();if(g)(void)g->take_mission();if(session_)reset();return;
        }
        session(c,sw);
        // R12 co-op motor owns the actual world epoch. Observe local serial and
        // reject unconfirmed/mismatched map; never call SessionBus::set_world here.
        const bool soft=slycoop::esc05469::policy.soft();
        auto n=life::sample(sw,true,soft,events.peek(sw));
        n.restart_confirmed=events.observed_restart(n);
        if(events.loss_pending(sw))n.transition_busy=true; // existing native loss path is already executing
        (void)load_.observe(n);
        const auto wall=now_ms();const bool local_scope=n.serial&&n.world==c.world&&n.serial==load_.serial()&&n.world==load_.world()&&!n.transition_busy;
        if(h){
            const bool aligned=life_host_.align(c,n,load_);
            if(mode_active)life_host_.authority().set_pause(life::hard_ui);
            if(aligned){events.consume(sw);events.acknowledge_load(n.serial);}
            auto& a=life_host_.authority();
            // The life state is the OBSERVED mission lifecycle, not R12
            // visual/motor proxy damage. No synthetic health/party revive
            // from client claims. Native fatal/restart remains stock.
            if(aligned&&!mode_active&&simulation_tick>=last_tick_){
                const U64 ticks=std::min<U64>(simulation_tick-last_tick_,3);
                for(U64 t=0;t<ticks;++t)a.tick();
            }
            last_tick_=simulation_tick;
            bool changed=false;auto graph=native_graph(sw);
            if(aligned&&!mode_active){
                if(!graph||graph->job!=a.view().job){Graph descriptor{};descriptor.episode=a.view().episode;descriptor.job=a.view().job;graph=descriptor;}
                changed=host_.update(a.view(),*graph,mutation_enabled());
            }else host_.suspend();
            // Inbox comes from this SAME admitted Bus; no new socket. The
            // life/hold packet family is ignored until actual per-actor health
            // ownership, down and restore are verified in the game engine.
            auto messages=h->take_mission();
            if(mutation_enabled()&&aligned&&graph&&live_mutation(n,mover_ready,mode_active)){
                for(const auto& m:messages){
                    const auto claim=decode_claim(m.data);if(!claim)continue;
                    auto s=sat::inspect(sw);if(!s||claim->next<1||claim->next>3)continue;
                    if(!host_.authorize(c,m,s->state,s->anchors[claim->next-1],canonical(*h,m.from.slot),observed(*h,m.from.slot)))continue;
                    if(sat::apply(sw,s->state,claim->next)){
                        std::fprintf(stderr,"[Mission R13b QA] host checked nearby canonical+native guest slot=%u dish=%u (await observed result)\n",unsigned(m.from.slot),unsigned(claim->next));
                    }else host_.rejected_native();
                    break;
                }
            }
            if(changed||!last_publish_||wall-last_publish_>=250){publish_host(*h);last_publish_=wall;
                if(changed&&host_.latest())std::fprintf(stderr,"[Mission R13b QA] world=%u worldEpoch=%u missionEpoch=%u job=%u task=%u dishes=%u phase=%u\n",c.world,c.self.world_epoch,a.view().mission_epoch,a.view().job,a.view().task,unsigned(host_.latest()->graph.dishes),unsigned(a.view().stage));}
        }else{
            // Native world is observed, not changed automatically to equal a
            // network snapshot; user follows locally while mappings unproven.
            const bool ready=local_scope&&mover_ready;
            guest_.align(life::scope_of(c),n.world,ready);life_guest_.align(c,n.world,ready);
            for(const auto& m:g->take_mission()){
                if(life::is_lifecycle(m.data))(void)life_guest_.receive(c,m);
                else if(family(m.data)&&guest_.receive(c,m)){
                    const auto& f=guest_.latest();if(f&&f->revision!=observed_revision_){observed_revision_=f->revision;
                        std::fprintf(stderr,"[Mission R13b QA observed] world=%u attempt=%u job=%u task=%u dishes=%u hostMutation=%u\n",f->scope.world,f->mission_epoch,f->graph.job,f->graph.task,unsigned(f->graph.dishes),unsigned(f->mutation));}
                }
            }
            if(!mutation_enabled()||!live_mutation(n,ready,mode_active))return;
            const auto& frame=guest_.latest();const auto& lv=life_guest_.latest();
            if(!frame||!lv||lv->paused||lv->stage!=life::Stage::job||frame->scope!=lv->scope||frame->mission_epoch!=lv->mission_epoch)return;
            auto graph=native_graph(sw);auto s=sat::inspect(sw);
            if(!graph||!s)return; // all stock jobs observed; ONLY tested three dishes execute
            if(!last_apply_||wall-last_apply_>=250){
                if(auto target=guest_.catchup(*graph,s->state)){
                    last_apply_=wall;
                    if(sat::apply(sw,s->state,*target))std::fprintf(stderr,"[Mission R13b QA] guest locally checked dish=%u from host snapshot\n",unsigned(*target));
                    return; // resample actual engine next step
                }
            }
            if(!last_claim_||wall-last_claim_>=300){
                auto p=guest_.claim(*graph,s->state);if(!p.empty()){
                    last_claim_=wall;(void)g->mission_send(p);
                }
            }
        }
    }
};
}

