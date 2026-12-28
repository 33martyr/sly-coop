#pragma once
#include "option_channel.hpp"
namespace slycoop::roomui05469 {
// Runtime-owned room lifecycle glue. Backend is the SAME existing authority
// owner. No socket/listener owned by the UI/controller. All calls on game
// thread, independent of render/menu visibility and native world-clock pause.
class RoomController {
    U64 ticket_{},started_ms_{};
    HostOptions options_{};
    static constexpr U64 connect_timeout_ms=12000; // independent local UI timeout
    void clear()noexcept{ticket_=started_ms_=0;options_={};}
    template<class Backend> void fail_pending(Panel& panel,Backend& backend,sb::RejectReason why){
        (void)panel.admission_rejected(ticket_,why);backend.close_room();clear();
    }
    template<class Backend> void sync(Panel& panel,Backend& backend,U64 now){
        if(!ticket_||!backend.has_room())return;
        const auto state=panel.model().state();
        if(state==lb::State::leaving)return; // matching stop intent handled next
        const bool waiting=pending(state);
        const bool in_room=active_room(state);
        if(!waiting&&!in_room){backend.close_room();clear();return;}
        if(!backend.room_host()){
            if(auto rejection=backend.room_rejection()){
                if(waiting){fail_pending(panel,backend,*rejection);return;}
                // Admitted connection lost; do not silently rejoin behind a
                // failed UI or mix a previous identity with a new room.
                if(in_room){
                    (void)panel.observe_bus(ticket_,false,{});
                    backend.close_room();clear();return;
                }
            }
        }
        if(!backend.room_ready()){
            if(in_room){
                (void)panel.observe_bus(ticket_,false,{});backend.close_room();clear();return;
            }
            if(waiting&&(backend.room_terminal()||
                        (now>=started_ms_&&now-started_ms_>=connect_timeout_ms))){
                fail_pending(panel,backend,sb::RejectReason::timeout);return;
            }
            return;
        }
        const auto* context=backend.room_context();
        if(!context||!bool(context->self))return; // do not invent admission
        const auto before=panel.model().roster_revision();
        if(!panel.observe_bus(ticket_,true,*context,backend.room_port())){
            // Invalid, re-used, or inconsistent authority is not a new room.
            if(in_room){(void)panel.observe_bus(ticket_,false,{});backend.close_room();clear();}
            else if(now>=started_ms_&&now-started_ms_>=connect_timeout_ms)fail_pending(panel,backend,sb::RejectReason::protocol);
            return;
        }
        if(backend.room_host()){
            if(panel.model().roster_revision()!=before){
                if(auto frame=options_.snapshot(panel))backend.publish_room_options(*frame);
            }
        }else{
            for(auto& message:backend.room_messages())(void)receive_options(panel,message);
        }
    }
public:
    U64 ticket()const noexcept{return ticket_;}
    // Env/CLI configured startup and dynamic host/join use identical path and
    // pending UI. Existing room must be explicitly stopped first.
    template<class Backend> bool start(Panel& panel,Backend& backend,const lb::Intent& i,U64 now){
        if(ticket_||backend.has_room()||i.ticket!=panel.model().ticket()||
            (i.task!=lb::Task::start_host&&i.task!=lb::Task::start_join))return false;
        ticket_=i.ticket;started_ms_=now;options_={};
        if(!backend.open_room(i)){
            fail_pending(panel,backend,sb::RejectReason::transport);return false;
        }
        sync(panel,backend,now);return ticket_!=0;
    }
    template<class Backend> void tick(Panel& panel,Backend& backend,U64 now){
        sync(panel,backend,now);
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
        }else if(command->kind==Command::Kind::appearance&&command->appearance){
            if constexpr (requires { backend.set_local_appearance(*command->appearance); }) {
                backend.set_local_appearance(*command->appearance);
            }
        }else if(command->kind==Command::Kind::cnr_action&&command->cnr_action){
            if constexpr (requires { backend.cnr_set_team(command->cnr_action->team); backend.cnr_start_match(); backend.cnr_stop_match(); }) {
                const auto& a=*command->cnr_action;
                if(a.kind==CnrAction::Kind::set_team)(void)backend.cnr_set_team(a.team);
                else if(a.kind==CnrAction::Kind::start)(void)backend.cnr_start_match();
                else if(a.kind==CnrAction::Kind::stop)backend.cnr_stop_match();
            }
        }
    }
};
}
