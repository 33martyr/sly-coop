// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original, engine-independent rules for an optional Cops n Robbers-style
// game mode. This is not a reconstruction of another mod's protocol or code.
// Call only from the host's single simulation thread; no sockets or game hooks.
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace slycoop::cnr05469 {
using U8=std::uint8_t;
using U32=std::uint32_t;
using U64=std::uint64_t;
inline constexpr unsigned max_players=8,host_peer=0;
inline constexpr U32 ticks_per_second=30, max_time=3600*ticks_per_second;
enum class Team:U8 {none,cops,robbers};
enum class Phase:U8 {lobby,countdown,active,intermission,finished,aborted};
enum class Reason:U8 {none,all_jailed,time_elapsed,team_empty,participant_left,host_left,host_cancelled,arena_lost,round_exhausted};
enum class Barrier:U8 {not_applicable,pass,block};
// Published original messages mention both teams winning at a timeout;
// the independently authored rules require the host to choose a policy.
struct Rules {
    U8 cops_capacity{},robbers_capacity{},points_to_win{},hits_to_jail{};
    U32 round_ticks{},release_delay_ticks{},hit_protection_ticks{},rescue_protection_ticks{};
    Team timeout_winner{Team::none};
    constexpr bool valid() const noexcept {
        return cops_capacity>0&&robbers_capacity>0&&
               unsigned(cops_capacity)+robbers_capacity<=max_players&&
               points_to_win>0&&points_to_win<=100&&
               hits_to_jail>0&&hits_to_jail<=8&&round_ticks>0&&round_ticks<=max_time&&
               release_delay_ticks<=round_ticks&&hit_protection_ticks<=round_ticks&&
               rescue_protection_ticks<=round_ticks&&
               (timeout_winner==Team::cops||timeout_winner==Team::robbers);
    }
    constexpr bool operator==(const Rules&) const noexcept=default;
};
struct Peer {
    U8 slot{255};
    U32 generation{};
    constexpr bool operator==(const Peer&)const noexcept=default;
};
struct Member {
    bool connected{};
    U32 generation{},last_event{};
    Team team{Team::none};
    bool jailed{};
    U8 hits{};
    U32 protection_ticks{};
    constexpr bool operator==(const Member&)const noexcept=default;
};
struct Snapshot {
    Rules rules{};
    Phase phase{Phase::lobby};
    Reason reason{Reason::none};
    Team round_winner{Team::none},match_winner{Team::none};
    U32 context{},round_id{},round_left{},countdown_left{};
    U64 revision{1};
    U8 cops_score{},robbers_score{};
    std::array<Member,max_players> members{};
    // Empty: one available local key prop. A key owner exists only as a
    // currently connected free robber in an active round.
    std::optional<Peer> key_owner{};
};
// Input originates from admitted host-side native gameplay observations
// (or test fixtures), never from untrusted network fields alone. The engine
// owns world geometry and actual collision/range checks.
struct Event {
    Peer actor{};
    U32 context{},round_id{},serial{};
};
enum class Result:U8 {
    accepted,scored,captured,released,not_active,not_connected,stale_context,
    stale_event,wrong_role,invalid_target,not_validated,blocked,protected_target,
    already_jailed,no_key,already_held,no_prisoners
};
constexpr bool valid_team(Team team) noexcept {
    return team==Team::none||team==Team::cops||team==Team::robbers;
}
constexpr bool active_round(Phase p)noexcept{return p==Phase::active||p==Phase::countdown;}
class Game {
    Snapshot s_{};
    bool bump() noexcept {
        if(s_.revision==std::numeric_limits<U64>::max())return false;
        ++s_.revision;return true;
    }
    Member* member(Peer p) noexcept {
        if(p.slot>=max_players||p.generation==0)return nullptr;
        auto& m=s_.members[p.slot];return m.connected&&m.generation==p.generation?&m:nullptr;
    }
    const Member* member(Peer p)const noexcept {
        if(p.slot>=max_players||p.generation==0)return nullptr;
        const auto& m=s_.members[p.slot];return m.connected&&m.generation==p.generation?&m:nullptr;
    }
    unsigned count(Team t,bool only_jailed=false)const noexcept {
        unsigned n=0;for(const auto& m:s_.members)
            if(m.connected&&m.team==t&&(!only_jailed||m.jailed))++n;
        return n;
    }
    bool teams_present()const noexcept{return count(Team::cops)&&count(Team::robbers);}
    bool all_jailed()const noexcept{
        const unsigned n=count(Team::robbers);
        return n&&n==count(Team::robbers,true);
    }
    static void clear_round_member(Member& m)noexcept{
        m.last_event=0;m.jailed=false;m.hits=0;m.protection_ticks=0;
    }
    void clear_round_artifacts()noexcept{
        s_.countdown_left=s_.round_left=0;s_.key_owner.reset();
        for(auto& m:s_.members)clear_round_member(m);
    }
    void abort_internal(Reason why)noexcept{
        clear_round_artifacts();s_.phase=Phase::aborted;s_.reason=why;
        s_.round_winner=s_.match_winner=Team::none;
    }
    void choose_score(Team team,Reason reason)noexcept {
        if(team==Team::cops)++s_.cops_score;else ++s_.robbers_score;
        s_.round_winner=team;s_.reason=reason;clear_round_artifacts();
        if(s_.cops_score>=s_.rules.points_to_win||s_.robbers_score>=s_.rules.points_to_win){
            s_.match_winner=team;s_.phase=Phase::finished;
        }else{s_.match_winner=Team::none;s_.phase=Phase::intermission;}
    }
    bool begin_round(U32 context)noexcept{
        if(!context||!s_.members[host_peer].connected||!teams_present())return false;
        if(s_.round_id==std::numeric_limits<U32>::max()){
            if(bump())abort_internal(Reason::round_exhausted);
            return false;
        }
        if(!bump())return false;
        ++s_.round_id;s_.context=context;s_.round_winner=s_.match_winner=Team::none;
        s_.reason=Reason::none;clear_round_artifacts();
        s_.round_left=s_.rules.round_ticks;s_.countdown_left=s_.rules.release_delay_ticks;
        s_.phase=s_.countdown_left?Phase::countdown:Phase::active;
        return true;
    }
    Result gate(const Event& e)noexcept{
        if(s_.phase!=Phase::active)return Result::not_active;
        if(e.context!=s_.context||e.round_id!=s_.round_id)return Result::stale_context;
        auto* m=member(e.actor);if(!m)return Result::not_connected;
        if(!e.serial||e.serial<=m->last_event||!bump())return Result::stale_event;
        // A fresh admitted host-observed event serial is consumed even if
        // spatial/role/action validation rejects it. A saved blocked event
        // must never become effective because a barrier later changed.
        m->last_event=e.serial;return Result::accepted;
    }
public:
    const Snapshot& snapshot()const noexcept{return s_;}
    // Trusted room/session lifecycle. A slot never reuses a generation.
    // Joining after match start creates a spectator; no mid-round promotion.
    bool join(Peer p)noexcept{
        if(p.slot>=max_players||!p.generation)return false;
        auto& m=s_.members[p.slot];
        if(m.connected||p.generation<=m.generation||!bump())return false;
        m=Member{};m.connected=true;m.generation=p.generation;return true;
    }
    bool leave(Peer p)noexcept{
        auto* m=member(p);if(!m||!bump())return false;
        const Team old_team=m->team;const U32 old_generation=m->generation;
        if(s_.key_owner==p)s_.key_owner.reset();
        *m=Member{};m->generation=old_generation;
        if(p.slot==host_peer){
            if(s_.phase!=Phase::lobby&&s_.phase!=Phase::finished&&s_.phase!=Phase::aborted)
                abort_internal(Reason::host_left);
            return true;
        }
        if(s_.phase==Phase::active||s_.phase==Phase::countdown||s_.phase==Phase::intermission){
            if(!teams_present())abort_internal(Reason::team_empty);
            else if(old_team==Team::robbers&&s_.phase==Phase::active&&all_jailed())
                abort_internal(Reason::participant_left); // never award a point just because someone disconnected
        }
        return true;
    }
    // Config is a host-local selection/decision. No remote code, asset, or
    // network packet can call host mutators in a real adapter.
    bool configure(const Rules& r)noexcept{
        if(s_.phase!=Phase::lobby||!r.valid()||
           count(Team::cops)>r.cops_capacity||count(Team::robbers)>r.robbers_capacity||!bump())return false;
        s_.rules=r;return true;
    }
    // Match admission/role change only while in lobby. role_ready must be a
    // trusted adapter check: permitted character/model and controller loaded
    // or an agreed supported fallback. A player's UI request is not proof.
    bool choose_team(Peer p,Team desired,bool role_ready)noexcept{
        auto* m=member(p);
        if(!m||s_.phase!=Phase::lobby||!s_.rules.valid()||!valid_team(desired)||
           (desired!=Team::none&&!role_ready))return false;
        if(m->team==desired)return true;
        if(desired==Team::cops&&count(desired)>=s_.rules.cops_capacity)return false;
        if(desired==Team::robbers&&count(desired)>=s_.rules.robbers_capacity)return false;
        if(!bump())return false;
        m->team=desired;return true;
    }
    // Called after host has confirmed its arena's world context is loaded
    // and both role teams' actual participating actors are ready there.
    bool start_match(U32 context)noexcept{
        if(s_.phase!=Phase::lobby||!s_.rules.valid()||!s_.members[host_peer].connected||
           !teams_present()||!context)return false;
        // Lobby invariant: scores were reset by return_to_lobby.
        return begin_round(context);
    }
    bool next_round(U32 context)noexcept{
        if(s_.phase!=Phase::intermission)return false;
        return begin_round(context);
    }
    bool cancel(Reason why=Reason::host_cancelled)noexcept{
        if(s_.phase!=Phase::countdown&&s_.phase!=Phase::active&&s_.phase!=Phase::intermission)return false;
        if(why!=Reason::host_cancelled&&why!=Reason::arena_lost&&why!=Reason::host_left)return false;
        if(!bump())return false;
        abort_internal(why);return true;
    }
    bool return_to_lobby()noexcept{
        if(s_.phase!=Phase::finished&&s_.phase!=Phase::aborted)return false;
        if(!s_.members[host_peer].connected||!bump())return false;
        // Keep only connected roles and configuration so rematches are easy;
        // context invalidated, round ID retained for stale-packet rejection.
        clear_round_artifacts();s_.context=0;s_.phase=Phase::lobby;s_.reason=Reason::none;
        s_.cops_score=s_.robbers_score=0;s_.round_winner=s_.match_winner=Team::none;
        return true;
    }
    // One deterministic simulation tick, independent of render FPS and menu
    // animation. The adapter must supply at most one call per host sim tick
    // and choose deterministic ordering for same-tick game observations.
    bool tick()noexcept{
        if(!active_round(s_.phase)||!bump())return false;
        if(s_.phase==Phase::countdown){
            if(s_.countdown_left>0)--s_.countdown_left;
            if(!s_.countdown_left)s_.phase=Phase::active;
            return true;
        }
        for(auto& m:s_.members)if(m.protection_ticks)--m.protection_ticks;
        if(s_.round_left)--s_.round_left;
        if(!s_.round_left)choose_score(s_.rules.timeout_winner,Reason::time_elapsed);
        return true;
    }
    // A real host adapter must confirm an in-game cop's valid action against
    // the simulated robber and authored barrier geometry. These booleans
    // originate from that trusted simulation, never client assertions.
    Result observed_hit(const Event& e,Peer target,bool native_contact,bool barrier_blocked)noexcept{
        const auto r=gate(e);if(r!=Result::accepted)return r;
        auto* cop=member(e.actor);auto* rob=member(target);
        if(cop->team!=Team::cops||cop->jailed)return Result::wrong_role;
        if(!rob||rob->team!=Team::robbers||target==e.actor)return Result::invalid_target;
        if(!native_contact)return Result::not_validated;
        if(barrier_blocked)return Result::blocked;
        if(rob->jailed)return Result::already_jailed;
        if(rob->protection_ticks)return Result::protected_target;
        ++rob->hits;
        if(rob->hits<s_.rules.hits_to_jail){
            rob->protection_ticks=s_.rules.hit_protection_ticks;return Result::accepted;
        }
        rob->jailed=true;rob->protection_ticks=0;
        if(s_.key_owner==target)s_.key_owner.reset(); // local key returns to its approved spawn point
        if(all_jailed()){choose_score(Team::cops,Reason::all_jailed);return Result::scored;}
        return Result::captured;
    }
    // Range, map object, interaction edge and object validity are confirmed
    // on the host. This module cannot establish real world geometry.
    Result observed_key_pickup(const Event& e,bool native_contact)noexcept{
        const auto r=gate(e);if(r!=Result::accepted)return r;
        auto* rob=member(e.actor);
        if(rob->team!=Team::robbers||rob->jailed)return Result::wrong_role;
        if(!native_contact)return Result::not_validated;
        if(s_.key_owner)return Result::already_held;
        s_.key_owner=e.actor;return Result::accepted;
    }
    Result observed_rescue(const Event& e,bool native_cell_contact)noexcept{
        const auto r=gate(e);if(r!=Result::accepted)return r;
        auto* rob=member(e.actor);
        if(rob->team!=Team::robbers||rob->jailed)return Result::wrong_role;
        if(s_.key_owner!=e.actor)return Result::no_key;
        if(!native_cell_contact)return Result::not_validated;
        if(!count(Team::robbers,true))return Result::no_prisoners;
        for(auto& m:s_.members)if(m.connected&&m.team==Team::robbers&&m.jailed){
            m.jailed=false;m.hits=0;m.protection_ticks=s_.rules.rescue_protection_ticks;
        }
        s_.key_owner.reset();return Result::released;
    }
    // Role policy only: host adapter supplies active authored barrier state.
    // Preserve native barriers outside the optional mode. A "pass" is only
    // permission in this role rule; it does not disable arbitrary collision.
    Barrier movement_barrier(Peer p,bool authored_active)const noexcept{
        auto* m=member(p);
        if(!active_round(s_.phase)||!m||m->team==Team::none||m->jailed)return Barrier::not_applicable;
        return authored_active&&m->team==Team::robbers?Barrier::block:Barrier::pass;
    }
    // Disable special Mega Jump for actual participants while the mode's
    // round runs; normal native movement remains up to the engine adapter.
    bool mega_jump_allowed(Peer p)const noexcept{
        auto* m=member(p);
        return !m||!active_round(s_.phase)||m->team==Team::none;
    }
};
}
