#pragma once
#include "rules.hpp"
#include "../session-bus-v05469/session_bus.hpp"
#include <vector>
namespace slycoop::cnr05469::wire {
namespace sb=slycoop::bus05469;
using Bytes=std::vector<U8>;
inline constexpr U8 version=1,role_kind=1,snapshot_kind=2;
inline constexpr unsigned role_bytes=6;
// 5 header + 21 rules + 4 phase/reason/winners + 16 context/timers
// + 8 revision + 2 scores + 8*12 projected players + 5 optional key owner.
inline constexpr unsigned snapshot_bytes=5+21+4+16+8+2+8*12+5;
static_assert(snapshot_bytes==157&&snapshot_bytes<=sb::max_data);
inline bool family(std::span<const U8> bytes)noexcept{
    return bytes.size()>=3&&bytes[0]=='S'&&bytes[1]=='C'&&bytes[2]=='N';
}
inline bool header(std::span<const U8>& b,U8 kind)noexcept{
    if(b.size()<5||!family(b)||b[3]!=version||b[4]!=kind)return false;
    b=b.subspan(5);return true;
}
inline void put32(Bytes& b,U32 n){for(int i=3;i>=0;i--)b.push_back(static_cast<U8>(n>>(i*8)));}
inline void put64(Bytes& b,U64 n){put32(b,static_cast<U32>(n>>32));put32(b,static_cast<U32>(n));}
inline bool get8(std::span<const U8>& b,U8& n){if(b.empty())return false;n=b[0];b=b.subspan(1);return true;}
inline bool get32(std::span<const U8>& b,U32& n){n=0;for(unsigned i=0;i<4;i++){U8 x{};if(!get8(b,x))return false;n=(n<<8)|x;}return true;}
inline bool get64(std::span<const U8>& b,U64& n){U32 hi{},lo{};if(!get32(b,hi)||!get32(b,lo))return false;n=(U64(hi)<<32)|lo;return true;}
constexpr bool known_phase(Phase p)noexcept{return static_cast<U8>(p)<=static_cast<U8>(Phase::aborted);}
constexpr bool known_reason(Reason r)noexcept{return static_cast<U8>(r)<=static_cast<U8>(Reason::round_exhausted);}
constexpr bool team_win(Team t)noexcept{return t==Team::cops||t==Team::robbers;}
inline std::optional<Bytes> encode_role(Team t){
    if(!valid_team(t))return {};
    return Bytes{'S','C','N',version,role_kind,static_cast<U8>(t)};
}
struct RoleRequest{Peer source{};U64 session{},sequence{};U32 world{},epoch{};Team desired{};};
inline std::optional<RoleRequest> read_role(const sb::Message& m){
    // Client role preference only. Host will validate actual actor/catalog
    // readiness, phase, role capacity and admitted session. No client
    // packet for hit/capture/key/laser/proof is defined by this codec.
    if(m.channel!=sb::Channel::mode||!bool(m.from)||m.from.slot==0||!m.world||!m.sequence||m.data.size()!=role_bytes)return {};
    std::span<const U8> b(m.data);U8 team{};
    if(!header(b,role_kind)||!get8(b,team)||!b.empty()||!valid_team(static_cast<Team>(team)))return {};
    return RoleRequest{{m.from.slot,m.from.generation},m.from.session,m.sequence,m.world,m.from.world_epoch,static_cast<Team>(team)};
}
inline bool valid_snapshot(const Snapshot& s,U32 epoch)noexcept{
    if(!epoch||!s.rules.valid()||!s.revision||!known_phase(s.phase)||!known_reason(s.reason)||
       !valid_team(s.round_winner)||!valid_team(s.match_winner)||!s.members[host_peer].connected)return false;
    const auto& r=s.rules;
    if(s.cops_score>r.points_to_win||s.robbers_score>r.points_to_win)return false;
    const bool running=s.phase==Phase::active, count=s.phase==Phase::countdown;
    const bool playing=running||count;
    unsigned cops=0,robbers=0,jailed=0;
    for(const auto& m:s.members){
        if(!valid_team(m.team))return false;
        if(!m.connected){
            if(m.team!=Team::none||m.jailed||m.hits||m.protection_ticks)return false;
            continue;
        }
        if(!m.generation)return false;
        if(m.team==Team::cops)++cops;
        if(m.team==Team::robbers)++robbers;
        if(m.jailed)++jailed;
        if(!running||m.team!=Team::robbers){
            if(m.jailed||m.hits||m.protection_ticks)return false;
        }else if(m.jailed){
            if(m.hits!=r.hits_to_jail||m.protection_ticks)return false;
        }else{
            if(m.hits>=r.hits_to_jail||m.protection_ticks>std::max(r.hit_protection_ticks,r.rescue_protection_ticks))return false;
        }
        // last_event is host-private event sequencing; it is deliberately not
        // encoded and not a client permission.
    }
    if(cops>r.cops_capacity||robbers>r.robbers_capacity)return false;
    if((playing||s.phase==Phase::intermission)&&(!cops||!robbers))return false;
    if(running&&jailed==robbers)return false; // all jailed already produces score/intermission
    if(s.key_owner){
        if(!running||s.key_owner->slot>=max_players||!s.key_owner->generation)return false;
        const auto& m=s.members[s.key_owner->slot];
        if(!m.connected||m.generation!=s.key_owner->generation||m.team!=Team::robbers||m.jailed)return false;
    }
    if(s.phase==Phase::lobby)
        return s.context==0&&!s.round_left&&!s.countdown_left&&s.reason==Reason::none&&
            s.round_winner==Team::none&&s.match_winner==Team::none&&!s.cops_score&&!s.robbers_score;
    if(s.phase==Phase::aborted&&s.reason==Reason::round_exhausted&&s.context==0){
        return s.round_id==std::numeric_limits<U32>::max()&&!s.round_left&&!s.countdown_left&&
               s.round_winner==Team::none&&s.match_winner==Team::none&&
               s.cops_score<r.points_to_win&&s.robbers_score<r.points_to_win;
    }
    if(s.context!=epoch||!s.round_id)return false;
    if(playing){
        if(s.reason!=Reason::none||s.round_winner!=Team::none||s.match_winner!=Team::none||
           s.cops_score>=r.points_to_win||s.robbers_score>=r.points_to_win||
           !s.round_left||s.round_left>r.round_ticks)return false;
        return running?!s.countdown_left:
            s.countdown_left>0&&s.countdown_left<=r.release_delay_ticks&&s.round_left==r.round_ticks;
    }
    if(s.round_left||s.countdown_left)return false;
    if(s.phase==Phase::aborted){
        bool why=s.reason==Reason::team_empty||s.reason==Reason::participant_left||s.reason==Reason::host_left||
            s.reason==Reason::host_cancelled||s.reason==Reason::arena_lost||s.reason==Reason::round_exhausted;
        return why&&s.round_winner==Team::none&&s.match_winner==Team::none&&
            s.cops_score<r.points_to_win&&s.robbers_score<r.points_to_win;
    }
    // A round score comes only from all jailed or the explicit timeout policy.
    if(!team_win(s.round_winner)||
       !((s.reason==Reason::all_jailed&&s.round_winner==Team::cops)||
         (s.reason==Reason::time_elapsed&&s.round_winner==r.timeout_winner)))return false;
    const auto win_score=s.round_winner==Team::cops?s.cops_score:s.robbers_score;
    const auto lose_score=s.round_winner==Team::cops?s.robbers_score:s.cops_score;
    if(!win_score||lose_score>=r.points_to_win)return false;
    if(s.phase==Phase::intermission)return s.match_winner==Team::none&&win_score<r.points_to_win;
    return s.phase==Phase::finished&&s.match_winner==s.round_winner&&win_score==r.points_to_win;
}
inline std::optional<Bytes> encode_snapshot(const Snapshot& s,U32 world_epoch){
    if(!valid_snapshot(s,world_epoch))return {};
    Bytes b{'S','C','N',version,snapshot_kind,s.rules.cops_capacity,s.rules.robbers_capacity,s.rules.points_to_win,s.rules.hits_to_jail};
    put32(b,s.rules.round_ticks);put32(b,s.rules.release_delay_ticks);put32(b,s.rules.hit_protection_ticks);put32(b,s.rules.rescue_protection_ticks);
    b.push_back(static_cast<U8>(s.rules.timeout_winner));
    b.insert(b.end(),{static_cast<U8>(s.phase),static_cast<U8>(s.reason),static_cast<U8>(s.round_winner),static_cast<U8>(s.match_winner)});
    put32(b,s.context);put32(b,s.round_id);put32(b,s.round_left);put32(b,s.countdown_left);put64(b,s.revision);
    b.insert(b.end(),{s.cops_score,s.robbers_score});
    for(auto& m:s.members){
        b.push_back(static_cast<U8>(m.connected));put32(b,m.generation);
        b.insert(b.end(),{static_cast<U8>(m.team),static_cast<U8>(m.jailed),m.hits});
        put32(b,m.protection_ticks);
    }
    b.push_back(s.key_owner?s.key_owner->slot:255);put32(b,s.key_owner?s.key_owner->generation:0);
    if(b.size()!=snapshot_bytes)return {};
    return b;
}
struct Projection {
    U64 session{};U32 world{},epoch{};Peer authority{};
    Snapshot state{}; // view only; last_event is always zero (NOT authority state)
};
inline std::optional<Projection> read_snapshot(const sb::Message& m){
    if(m.channel!=sb::Channel::mode||!bool(m.from)||m.from.slot!=0||!m.world||!m.sequence||m.data.size()!=snapshot_bytes)return {};
    std::span<const U8> b(m.data);Projection p{m.from.session,m.world,m.from.world_epoch,{m.from.slot,m.from.generation},{}};
    auto& s=p.state;auto& r=s.rules;
    U8 timeout{},phase{},reason{},rw{},mw{};
    if(!header(b,snapshot_kind)||!get8(b,r.cops_capacity)||!get8(b,r.robbers_capacity)||!get8(b,r.points_to_win)||!get8(b,r.hits_to_jail)||
       !get32(b,r.round_ticks)||!get32(b,r.release_delay_ticks)||!get32(b,r.hit_protection_ticks)||!get32(b,r.rescue_protection_ticks)||
       !get8(b,timeout)||!get8(b,phase)||!get8(b,reason)||!get8(b,rw)||!get8(b,mw)||
       !get32(b,s.context)||!get32(b,s.round_id)||!get32(b,s.round_left)||!get32(b,s.countdown_left)||!get64(b,s.revision)||
       !get8(b,s.cops_score)||!get8(b,s.robbers_score))return {};
    r.timeout_winner=static_cast<Team>(timeout);s.phase=static_cast<Phase>(phase);s.reason=static_cast<Reason>(reason);
    s.round_winner=static_cast<Team>(rw);s.match_winner=static_cast<Team>(mw);
    for(auto& mem:s.members){
        U8 connected{},team{},jailed{};
        if(!get8(b,connected)||!get32(b,mem.generation)||!get8(b,team)||!get8(b,jailed)||!get8(b,mem.hits)||
           !get32(b,mem.protection_ticks)||connected>1||jailed>1)return {};
        mem.connected=connected!=0;mem.team=static_cast<Team>(team);mem.jailed=jailed!=0;
        mem.last_event=0;
    }
    U8 owner{};U32 generation{};
    if(!get8(b,owner)||!get32(b,generation)||!b.empty())return {};
    if(owner==255){if(generation)return {};}
    else s.key_owner=Peer{owner,generation};
    if(s.members[0].generation!=p.authority.generation||!valid_snapshot(s,p.epoch))return {};
    return p;
}
class Replica{
    sb::Identity authority_{};U32 world_{};
    std::optional<Projection> latest_{};
public:
    // Only the trusted currently admitted SessionBus coordinator calls bind.
    bool bind(sb::Identity auth,U32 world){
        if(!bool(auth)||auth.slot!=0||!world)return false;
        if(auth==authority_&&world==world_)return true;
        if(bool(authority_)&&authority_.session==auth.session&&
           (auth.world_epoch<=authority_.world_epoch||auth.generation!=authority_.generation))return false;
        authority_=auth;world_=world;latest_.reset();return true;
    }
    bool accept(const Projection& p){
        if(!bool(authority_)||p.session!=authority_.session||p.epoch!=authority_.world_epoch||
           p.world!=world_||p.authority!=Peer{0,authority_.generation}||p.state.members[0].generation!=authority_.generation||
           !valid_snapshot(p.state,p.epoch)||(latest_&&p.state.revision<=latest_->state.revision))return false;
        // Never accept host-private event serial in a projection, even via
        // direct typed calls in the adapter.
        for(auto& m:p.state.members)if(m.last_event)return false;
        latest_=p;return true;
    }
    const Projection* latest()const noexcept{return latest_?&*latest_:nullptr;}
    void disconnect(){authority_={};world_=0;latest_.reset();}
};
}
