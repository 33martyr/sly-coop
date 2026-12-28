// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Standalone UI/room state for the pinned SafeHouse 0.5.469 co-op project.
// No socket, game/menu hook, game save, or native actor writes.
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include "../customization-v05469/appearance.hpp"
#include "coop-shared/net_guard.hpp"

namespace slycoop::lobby05469 {
using U8=std::uint8_t; using U32=std::uint32_t;using U64=std::uint64_t;
inline constexpr unsigned slots=8;
inline constexpr U8 unassigned=255;
namespace cap {
// Frozen SessionBus capability bit order (coordinator contract).
inline constexpr U64 native_roots=U64(1)<<0, controls=U64(1)<<1, native_clone=U64(1)<<2,
    solid_contact=U64(1)<<3, world=U64(1)<<4, mission=U64(1)<<5, appearance=U64(1)<<6,
    combat=U64(1)<<7, editor=U64(1)<<8, minigame=U64(1)<<9, native_hero=U64(1)<<10, chat=U64(1)<<11;
inline constexpr U64 known=(U64(1)<<12)-1;
}
struct Identity{
    U64 session{};U8 slot{unassigned};U32 generation{},world_epoch{};
    constexpr bool operator==(const Identity&)const noexcept=default;
    constexpr bool valid()const noexcept{return session&&slot<slots&&generation&&world_epoch;}
};
struct Peer{
    Identity identity{};U64 capabilities{};
    constexpr bool operator==(const Peer&)const noexcept=default;
};
struct Context{
    Identity self{};U32 world{};std::array<Peer,slots> peers{};
    constexpr bool operator==(const Context&)const noexcept=default;
};
template<class BusIdentity> Identity identity_from(const BusIdentity& b){
    return {b.session,b.slot,b.generation,b.world_epoch};
}
template<class SessionContext> Context context_from(const SessionContext& b){
    Context c{identity_from(b.self),b.world,{}};
    for(unsigned i=0;i<slots;i++)
        c.peers[i]={identity_from(b.peers[i].identity),b.peers[i].capabilities};
    return c;
}
inline bool valid_context(const Context& c)noexcept{
    if(!c.self.valid())return false; // bus lobby may be admitted before native world readiness (world==0)
    bool saw_self=false;
    for(unsigned i=0;i<slots;i++){
        const auto& p=c.peers[i];
        if(p.identity.slot==unassigned){
            if(p.identity.session||p.identity.generation||p.identity.world_epoch||p.capabilities)return false;
            continue;
        }
        if(!p.identity.valid()||p.identity.slot!=i||p.identity.session!=c.self.session||
           p.identity.world_epoch!=c.self.world_epoch||(p.capabilities&~cap::known))return false;
        if(p.identity==c.self)saw_self=true;
    }
    return saw_self&&c.peers[0].identity.valid();
}
inline bool room_code_valid(std::string_view code) noexcept{
    if(code.size()<4||code.size()>28)return false;
    for(char c:code)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return false;
    return true;
}
inline bool endpoint_valid(std::string_view ip,bool lan_opt_in)noexcept{
    return guard::usable(ip,lan_opt_in);   // the transport checks it again
}
enum class Role:U8 {host,guest};
enum class State:U8 {offline,creating,joining,hosting,joined,leaving,failed,reconnecting};
enum class Failure:U8 {none,bad_code,bad_endpoint,bad_port,wrong_room,full,version_mismatch,capability_mismatch,protocol_error,timeout,connect_failed,host_lost,cancelled,kicked,banned};
enum class Task:U8 {start_host,start_join,stop,cancel_pending};
struct Intent{
    Task task{};
    U64 ticket{};
    // Room code is a selector, not authentication/encryption. Never log the body.
    std::string code{},address{};
    std::uint16_t port{};bool lan_opt_in{};
    U64 prior_ticket{},session{}; // stop/cancel applies only to these prior operations
};
enum class Feature:U8 {name_tags,pvp,hero,appearance,editor,role_mode,chat};
enum class Option:U8 {name_tags,pvp,editor,role_mode};
inline constexpr U8 option_bit(Option o)noexcept{
    return static_cast<unsigned>(o)<4?U8(1u<<static_cast<unsigned>(o)):U8(0);
}
inline constexpr U8 option_mask=0x0f;
constexpr Feature option_feature(Option o)noexcept {
    switch(o){case Option::name_tags:return Feature::name_tags;case Option::pvp:return Feature::pvp;
        case Option::editor:return Feature::editor;case Option::role_mode:return Feature::role_mode;}
    return static_cast<Feature>(255);
}
constexpr U64 requirement(Feature f)noexcept{
    const U64 real_players=cap::native_roots|cap::controls|cap::native_clone;
    switch(f){
    case Feature::name_tags:return cap::native_roots|cap::native_clone;
    case Feature::pvp:return real_players|cap::solid_contact|cap::combat;
    case Feature::hero:return real_players|cap::solid_contact|cap::native_hero;
    case Feature::appearance:return real_players|cap::appearance;
    case Feature::editor:return real_players|cap::solid_contact|cap::world|cap::editor;
    case Feature::role_mode:return real_players|cap::solid_contact|cap::combat|cap::world|cap::minigame;
    case Feature::chat:return cap::chat;
    }
    return 0;
}
struct OptionRequest{Identity requester{};U32 world{};Option option{};bool enabled{};};
struct Options{Identity authority{};U32 world{};U64 revision{};U8 enabled_mask{};};
struct RosterRow{
    U8 slot{unassigned};U32 generation{};bool present{},host{},local{};U64 capability_mask{};
};
enum class Gate:U8 {allowed,not_in_room,world_not_ready,need_two_players,missing_capability,no_common_selection,host_only};
class Menu {
    State state_{State::offline};
    Failure failure_{Failure::none};
    U64 ticket_{},roster_revision_{},option_revision_{};
    Context c_{};
    Identity rejoin_{}; // departed admitted identity; never a live roster
    bool visible_{};
    U8 active_options_{};
    std::array<U32,slots> highest_generation_{};
    std::array<bool,slots> currently_present_{};
    // A compatible capability/catalog manifest is not a character load. The
    // host session coordinator must calculate this common local allowlist.
    std::array<custom05469::Character,custom05469::character_count> common_{};
    unsigned common_count_{};
    Role requested_role_{Role::host};
    bool in_room()const noexcept{return state_==State::hosting||state_==State::joined;}
    bool pending()const noexcept{return state_==State::creating||state_==State::joining||state_==State::reconnecting;}
    void clear_catalog()noexcept{common_count_=0;}
    void clear_session()noexcept{
        c_={};rejoin_={};roster_revision_=option_revision_=0;active_options_=0;
        highest_generation_={};currently_present_={};clear_catalog();
    }
    U64 next_ticket()noexcept{
        if(ticket_==std::numeric_limits<U64>::max())return 0;
        return ++ticket_;
    }
    bool role_ok(const Context& c)const noexcept{
        return requested_role_==Role::host?c.self.slot==0:c.self.slot>0&&c.self.slot<slots;
    }
    U8 allowed_options()const noexcept{
        U8 a=0;
        for(unsigned i=0;i<4;i++){
            const auto o=static_cast<Option>(i);if(feature(option_feature(o))==Gate::allowed)a|=option_bit(o);
        }
        return a;
    }
    bool compatible_choice(custom05469::Character id,const custom05469::Catalog& local)const noexcept{
        if(!local.available(id))return false;
        for(unsigned i=0;i<common_count_;i++)if(common_[i]==id)return true;
        return false;
    }
public:
    State state()const noexcept{return state_;}
    Failure failure()const noexcept{return failure_;}
    U64 ticket()const noexcept{return ticket_;}
    bool visible()const noexcept{return visible_;}
    // Open/close UI exclusively. Never alter game/world epoch or connection.
    void show(bool open)noexcept{visible_=open;}
    const Context* room()const noexcept{return in_room()?&c_:nullptr;}
    U64 roster_revision()const noexcept{return roster_revision_;}
    std::optional<Intent> request_start(Role role,std::string_view code,std::string_view address,
                                        unsigned port,bool lan_opt_in){
        if(state_!=State::offline&&state_!=State::failed)return {};
        if(role!=Role::host&&role!=Role::guest)return {};
        if(!room_code_valid(code)){failure_=Failure::bad_code;return {};}
        if(!endpoint_valid(address,lan_opt_in)){failure_=Failure::bad_endpoint;return {};}
        if(port>65535||(role==Role::guest&&port==0)){failure_=Failure::bad_port;return {};}
        auto t=next_ticket();if(!t)return {};
        clear_session();requested_role_=role;
        failure_=Failure::none;state_=role==Role::host?State::creating:State::joining;
        return Intent{role==Role::host?Task::start_host:Task::start_join,t,std::string(code),
                      std::string(address),static_cast<std::uint16_t>(port),lan_opt_in};
    }
    // Only the coordinator handling an admitted/compatible SessionBus may
    // call this. Before acknowledgment, the pending screen shows NO room.
    bool admitted(U64 request_ticket,const Context& ctx,U64 revision,bool compatible_version)noexcept{
        if(!pending()||request_ticket!=ticket_||!revision)return false;
        if(!compatible_version){clear_session();state_=State::failed;failure_=Failure::version_mismatch;return false;}
        if(!valid_context(ctx)||!role_ok(ctx))return false;
        if(state_==State::reconnecting){
            if(!rejoin_.valid()||ctx.self.session!=rejoin_.session||
               ctx.self.world_epoch<rejoin_.world_epoch||
               (ctx.self.slot==rejoin_.slot&&ctx.self.generation<=rejoin_.generation))return false;
        }
        rejoin_={};c_=ctx;state_=requested_role_==Role::host?State::hosting:State::joined;
        failure_=Failure::none;roster_revision_=revision;
        for(unsigned i=0;i<slots;i++)if(ctx.peers[i].identity.valid()){
            currently_present_[i]=true;highest_generation_[i]=ctx.peers[i].identity.generation;
        }
        return true;
    }
    bool rejected(U64 request_ticket,Failure why)noexcept{
        if(!pending()||request_ticket!=ticket_)return false;
        if(why!=Failure::wrong_room&&why!=Failure::full&&why!=Failure::version_mismatch&&why!=Failure::capability_mismatch&&why!=Failure::protocol_error&&
           why!=Failure::timeout&&why!=Failure::connect_failed&&why!=Failure::kicked&&why!=Failure::banned)return false;
        clear_session();state_=State::failed;failure_=why;return true;
    }
    bool observe(const Context& ctx,U64 revision)noexcept{
        if(!in_room()||!valid_context(ctx)||!role_ok(ctx)||revision<=roster_revision_)return false;
        if(ctx.peers[0].identity.generation!=c_.peers[0].identity.generation)return false; // no host migration
        if(ctx.self.session!=c_.self.session||ctx.self.slot!=c_.self.slot||
           ctx.self.generation!=c_.self.generation||ctx.self.world_epoch<c_.self.world_epoch)return false;
        const bool epoch_changed=ctx.self.world_epoch!=c_.self.world_epoch;
        if(!epoch_changed&&ctx.world!=c_.world)return false;
        auto generations=highest_generation_;
        auto next_present=currently_present_;
        bool roster_changed=epoch_changed;
        for(unsigned i=0;i<slots;i++){
            const auto& np=ctx.peers[i];const bool occupied=np.identity.valid();
            if(occupied){
                const auto gen=np.identity.generation;
                if(gen<generations[i]||(!currently_present_[i]&&gen==generations[i]))return false;
                generations[i]=gen;
            }
            next_present[i]=occupied;
            if(np!=c_.peers[i])roster_changed=true;
        }
        highest_generation_=generations;currently_present_=next_present;
        c_=ctx;roster_revision_=revision;
        if(roster_changed){clear_catalog();active_options_&=allowed_options();}
        // On transition, the old options authority and catalog epoch are not valid.
        if(epoch_changed){active_options_=0;option_revision_=0;}
        return true;
    }
    std::optional<Intent> request_stop()noexcept{
        if(!pending()&&!in_room())return {};
        const bool was_pending=pending();const auto prior=ticket_;const auto sess=c_.self.session;
        auto t=next_ticket();if(!t)return {};
        clear_session();state_=State::leaving;
        return Intent{was_pending?Task::cancel_pending:Task::stop,t,{}, {},0,false,prior,sess};
    }
    bool stopped(U64 request_ticket)noexcept{
        if(state_!=State::leaving||request_ticket!=ticket_)return false;
        clear_session();state_=State::offline;failure_=Failure::none;return true;
    }
    // A transient loss keeps the same UI operation, but clears all live
    // room/option/catalog state. Only authenticated new admission can restore it.
    bool reconnect(U64 ticket,U64 session) noexcept{
        if(state_!=State::joined||ticket!=ticket_||!session||c_.self.session!=session)return false;
        const auto departed=c_.self;
        clear_session();rejoin_=departed;state_=State::reconnecting;failure_=Failure::none;return true;
    }
    Identity reconnect_scope()const noexcept{return state_==State::reconnecting?rejoin_:Identity{};}
    bool abandon_reconnect(U64 ticket)noexcept{
        if(state_!=State::reconnecting||ticket!=ticket_)return false;
        clear_session();state_=State::failed;failure_=Failure::host_lost;return true;
    }
    // Matching currently admitted session only (no invented host migration).
    bool lost(U64 sess,Failure why=Failure::host_lost)noexcept{
        if(!in_room()||!sess||sess!=c_.self.session)return false;
        clear_session();state_=State::failed;failure_=why;return true;
    }
    unsigned count()const noexcept{
        if(!in_room())return 0;
        unsigned n=0;for(auto& p:c_.peers)if(p.identity.valid())++n;return n;
    }
    std::array<RosterRow,slots> roster()const noexcept{
        std::array<RosterRow,slots> rows{};
        if(!in_room())return rows;
        for(unsigned i=0;i<slots;i++){
            const auto& p=c_.peers[i];
            rows[i]={static_cast<U8>(i),p.identity.generation,p.identity.valid(),
                p.identity.valid()&&i==0,p.identity==c_.self,p.capabilities};
        }
        return rows;
    }
    U64 common_capabilities()const noexcept{
        if(!in_room())return 0;
        U64 c=cap::known;
        for(auto& p:c_.peers)if(p.identity.valid())c&=p.capabilities;
        return c;
    }
    Gate feature(Feature f)const noexcept{
        if(!in_room())return Gate::not_in_room;
        if(!c_.world&&f!=Feature::chat)return Gate::world_not_ready;
        if((f==Feature::pvp||f==Feature::role_mode)&&count()<2)return Gate::need_two_players;
        const auto req=requirement(f);
        if(!req||(common_capabilities()&req)!=req)return Gate::missing_capability;
        return Gate::allowed;
    }
    Gate option_gate(Option o)const noexcept{
        if(!in_room())return Gate::not_in_room;
        if(c_.self.slot!=0)return Gate::host_only;
        if(!option_bit(o))return Gate::missing_capability;
        return feature(option_feature(o));
    }
    bool enabled(Option o)const noexcept{
        return in_room()&&(option_bit(o)&active_options_)&&feature(option_feature(o))==Gate::allowed;
    }
    std::optional<OptionRequest> propose(Option o,bool value)const noexcept{
        if(option_gate(o)!=Gate::allowed)return {};
        // Intent only: neither the UI nor the guest can locally enable PvP,
        // damage, editor, or mode. Await host authoritative confirmation.
        return OptionRequest{c_.self,c_.world,o,value};
    }
    bool apply_options(const Options& o)noexcept{
        if(!in_room()||o.authority!=c_.peers[0].identity||o.world!=c_.world||
           !o.revision||o.revision<=option_revision_||(o.enabled_mask&~option_mask)||
           (o.enabled_mask&~allowed_options()))return false;
        option_revision_=o.revision;active_options_=o.enabled_mask;return true;
    }
    // Receive only the common catalog intersection negotiated for THIS
    // accepted roster revision/world. Omitting entries is safer than guessing.
    bool confirm_catalog(Identity authority,U64 for_roster,std::span<const custom05469::Character> ids,
                         const custom05469::Catalog& local)noexcept{
        if(!in_room()||authority!=c_.peers[0].identity||for_roster!=roster_revision_||ids.size()>common_.size())return false;
        if((feature(Feature::hero)!=Gate::allowed)&&(feature(Feature::appearance)!=Gate::allowed))return false;
        std::array<custom05469::Character,custom05469::character_count> next{};
        unsigned n=0;
        for(auto id:ids){
            if(!custom05469::known(id)||!local.available(id))return false;
            for(unsigned k=0;k<n;k++)if(next[k]==id)return false;
            next[n++]=id;
        }
        common_=next;common_count_=n;return true;
    }
    Gate hero_choice(custom05469::Character id,const custom05469::Catalog& local)const noexcept{
        auto g=feature(Feature::hero);if(g!=Gate::allowed)return g;
        return compatible_choice(id,local)?Gate::allowed:Gate::no_common_selection;
    }
    Gate appearance_choice(custom05469::Appearance a,const custom05469::Catalog& local,
                           custom05469::Character loaded_local,bool native_ready)const noexcept{
        auto g=feature(Feature::appearance);if(g!=Gate::allowed)return g;
        if(!native_ready||loaded_local!=a.character||!compatible_choice(a.character,local)||!local.resolve(a))
            return Gate::no_common_selection;
        return Gate::allowed;
    }
    std::string_view status_label()const noexcept{
        switch(state_){case State::offline:return "Offline";case State::creating:return "Creating private room...";
        case State::joining:return "Joining room...";case State::reconnecting:return "Reconnecting to same room...";case State::hosting:return "Hosting private room";
        case State::joined:return "Connected to room";case State::leaving:return "Leaving room...";
        case State::failed:return "Connection failed";}
        return "Unavailable";
    }
    std::string_view failure_label()const noexcept{
        switch(failure_){case Failure::none:return "";case Failure::bad_code:return "Room code: 4-28 ASCII letters, digits or hyphens";
        case Failure::bad_endpoint:return "Use 127.0.0.1, or switch on other PCs to use this address";
        case Failure::bad_port:return "Invalid port";case Failure::wrong_room:return "Wrong room code";
        case Failure::full:return "Room is full";case Failure::version_mismatch:return "Incompatible game/mod version";
        case Failure::capability_mismatch:return "Required game capability missing";
        case Failure::protocol_error:return "Incompatible or invalid room message";
        case Failure::timeout:return "Connection timed out";
        case Failure::connect_failed:return "Could not connect";case Failure::host_lost:return "Host connection lost";
        case Failure::kicked:return "The host removed you from the room";case Failure::banned:return "The host does not let you into this room";
        case Failure::cancelled:return "Cancelled";}
        return "Unavailable";
    }
};
}
