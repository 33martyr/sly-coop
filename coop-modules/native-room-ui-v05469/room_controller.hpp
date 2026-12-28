// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "option_channel.hpp"
#include <algorithm>
namespace slycoop::roomui05469 {
// Runtime-owned room lifecycle glue. Backend is the SAME existing authority
// owner. No socket/listener owned by the UI/controller. All calls on game
// thread, independent of render/menu visibility and native world-clock pause.
class RoomController {
    U64 ticket_{},waited_ms_{},seen_ms_{},last_options_ms_{};
    HostOptions options_{};
    // Whoever starts first may wait for the other, and a slow PC may spend long on loading screens: only time this
    // game is running counts, half a second a step at most.
    static constexpr U64 connect_timeout_ms=600000,reconnect_timeout_ms=120000,step_ms=500;
    void clear()noexcept{ticket_=waited_ms_=seen_ms_=last_options_ms_=0;options_={};}
    template<class Backend> void fail_pending(Panel& panel,Backend& backend,sb::RejectReason why){
        (void)panel.admission_rejected(ticket_,why);backend.close_room();clear();
    }
    template<class Backend> void sync(Panel& panel,Backend& backend,U64 now){
        if(!ticket_||!backend.has_room())return;
        if(seen_ms_&&now>seen_ms_)waited_ms_+=std::min(now-seen_ms_,step_ms);
        seen_ms_=now;
        auto state=panel.model().state();
        if(state==lb::State::leaving)return;
        if(!pending(state)&&!active_room(state)){backend.close_room();clear();return;}
        const bool host=backend.room_host();
        // Preserve the selected address/code and existing ClientBus retry.
        // Never keep previous room/roster data active while disconnected.
        if(!host&&state==lb::State::joined){
            const auto* old=panel.model().room();
            const auto* next=backend.room_ready()?backend.room_context():nullptr;
            const bool newConnection=old&&next&&bool(next->self)&&
                (old->self.session!=next->self.session||old->self.slot!=next->self.slot||
                 old->self.generation!=next->self.generation);
            if(!backend.room_ready()||newConnection){
                if(backend.room_terminal()||!panel.begin_reconnect(ticket_)){
                    if(const auto why=backend.room_rejection();why&&(*why==sb::RejectReason::kicked||*why==sb::RejectReason::banned))(void)panel.sent_away(ticket_,*why);
                    else (void)panel.observe_bus(ticket_,false,{});
                    backend.close_room();clear();return;
                }
                waited_ms_=0;state=panel.model().state();
            }
        }
        const bool waiting=pending(state),in_room=active_room(state),rejoining=state==lb::State::reconnecting;
        if(!host){
            if(auto rejection=backend.room_rejection()){
                const auto why=*rejection;
                const bool fatal=backend.room_terminal()||why==sb::RejectReason::wrong_room||
                  why==sb::RejectReason::version||why==sb::RejectReason::capability||why==sb::RejectReason::protocol||
                  why==sb::RejectReason::kicked||why==sb::RejectReason::banned;
                if(waiting&&(fatal||(!rejoining&&why==sb::RejectReason::full))){fail_pending(panel,backend,why);return;}
            }
        }
        if(!backend.room_ready()){
            if(in_room){(void)panel.observe_bus(ticket_,false,{});backend.close_room();clear();return;}
            if(waiting&&(backend.room_terminal()||
                        (waited_ms_>=(rejoining?reconnect_timeout_ms:connect_timeout_ms)))){
                fail_pending(panel,backend,sb::RejectReason::timeout);return;
            }
            return;
        }
        const auto* context=backend.room_context();
        if(!context||!bool(context->self))return;
        // A new host nonce is a different room even when address and code
        // were reused. Ask for explicit fresh Join rather than silently mixing.
        if(rejoining&&context->self.session!=panel.model().reconnect_scope().session){
            (void)panel.abandon_reconnect(ticket_);backend.close_room();clear();return;
        }
        const auto before=panel.model().roster_revision();
        if(!panel.observe_bus(ticket_,true,*context,backend.room_port())){
            if(in_room){(void)panel.observe_bus(ticket_,false,{});backend.close_room();clear();}
            else if(waited_ms_>=(rejoining?reconnect_timeout_ms:connect_timeout_ms))fail_pending(panel,backend,sb::RejectReason::protocol);
            return;
        }
        if(host){
            // Periodic complete options repair a failed enqueue/late admission.
            if(panel.model().roster_revision()!=before||!last_options_ms_||now-last_options_ms_>=1000){
                if(auto frame=options_.snapshot(panel))backend.publish_room_options(*frame);
                last_options_ms_=now;
            }
        }else for(auto& message:backend.room_messages())(void)receive_options(panel,message);
    }
public:
    U64 ticket()const noexcept{return ticket_;}
    // Env/CLI configured startup and dynamic host/join use identical path and
    // pending UI. Existing room must be explicitly stopped first.
    template<class Backend> bool start(Panel& panel,Backend& backend,const lb::Intent& i,U64 now){
        if(ticket_||backend.has_room()||i.ticket!=panel.model().ticket()||
            (i.task!=lb::Task::start_host&&i.task!=lb::Task::start_join))return false;
        ticket_=i.ticket;waited_ms_=0;seen_ms_=now;last_options_ms_=0;options_={};
        if(!backend.open_room(i)){
            fail_pending(panel,backend,sb::RejectReason::transport);return false;
        }
        sync(panel,backend,now);return ticket_!=0;
    }
    template<class Backend> void tick(Panel& panel,Backend& backend,U64 now){
        sync(panel,backend,now);
        if constexpr (requires { panel.native_surface_mask(backend.local_surface_mask()); }) {
            panel.native_surface_mask(backend.local_surface_mask());
        }
        if constexpr (requires { backend.cnr_snapshot(); }) {
            panel.observe_cnr(backend.cnr_snapshot());
        }
        auto command=panel.take_command();if(!command)return;
        if(command->kind==Command::Kind::transport&&command->transport){
            const auto& i=*command->transport;
            if(i.task==lb::Task::start_host||i.task==lb::Task::start_join){
                (void)start(panel,backend,i,now);return;
            }
            if(i.ticket!=panel.model().ticket())return;
            if(ticket_&&i.prior_ticket==ticket_){
                const auto* c=backend.room_context();
                if(i.session&&(!c||!bool(c->self)||c->self.session!=i.session)){
                    // A stale stop must never shut down a different room.
                    return;
                }
                backend.close_room();clear();(void)panel.closed(i.ticket);
            }else if(!ticket_&&!backend.has_room())(void)panel.closed(i.ticket);
        }else if(command->kind==Command::Kind::option&&command->option&&ticket_&&backend.room_host()&&backend.room_ready()){
            if(auto frame=options_.commit(panel,*command->option))backend.publish_room_options(*frame);
        }else if(command->kind==Command::Kind::remove&&ticket_&&backend.room_host()&&backend.room_ready()){
            (void)backend.remove_player(command->slot,command->ban);
        }else if(command->kind==Command::Kind::appearance&&command->appearance){
            if constexpr (requires { backend.set_local_appearance(*command->appearance); }) {
                backend.set_local_appearance(*command->appearance);
            }
        }else if(command->kind==Command::Kind::cnr_action&&command->cnr_action){
            if constexpr (requires { backend.cnr_set_team(command->cnr_action->team); backend.cnr_start_match(); backend.cnr_stop_match(); }) {
                const auto& a=*command->cnr_action;
                if(a.kind==CnrAction::Kind::set_team&&panel.limited_proximity_allowed())(void)backend.cnr_set_team(a.team);
                else if(a.kind==CnrAction::Kind::start&&panel.limited_proximity_allowed())(void)backend.cnr_start_match();
                else if(a.kind==CnrAction::Kind::stop)backend.cnr_stop_match();
            }
        }
    }
};
}
