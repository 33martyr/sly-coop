// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "lifecycle.hpp"

namespace slycoop::life05469 {
using Bytes=std::vector<std::uint8_t>;
struct PublicMember{U32 generation{};bool connected{},menu{};Life life{Life::waiting};std::uint8_t health{};std::uint16_t left{};std::uint8_t helper=no_slot;U32 helper_generation{};std::uint16_t held{};bool operator==(const PublicMember&)const=default;};
struct Snapshot{
    Scope scope{};U64 revision{},clock_ticks{};U32 mission_epoch{};
    Stage stage{Stage::lobby};std::uint8_t paused{};
    U32 episode{},job{},task{},checkpoint{},point{},key{};
    std::array<PublicMember,slots> players{};
    bool operator==(const Snapshot&)const=default;
};
inline Snapshot snapshot(const View& v){
    Snapshot s{v.scope,v.revision,v.clock_ticks,v.mission_epoch,v.stage,v.paused,v.episode,v.job,v.task,v.checkpoint,v.checkpoint_point,v.checkpoint_key};
    for(unsigned i=0;i<slots;i++){const auto& p=v.members[i];s.players[i]={p.generation,p.connected,p.local_menu,p.life,p.health,p.down_left,p.helper_target,p.target_generation,p.held_ticks};}
    return s;
}
inline bool valid(const Snapshot& s){
    if(!valid(s.scope)||!s.revision||!s.mission_epoch||(s.paused&~std::uint8_t(transition|cutscene|hard_ui)))return false;
    switch(s.stage){case Stage::free_roam:if(s.job)return false;break;case Stage::job:case Stage::completed:case Stage::abandoned:case Stage::restarting:if(!s.job)return false;break;default:return false;}
    if(!s.players[0].connected)return false;
    for(unsigned i=0;i<slots;i++){
        const auto& p=s.players[i];
        if(!p.connected){PublicMember empty;empty.generation=p.generation;if(p!=empty)return false;continue;}
        if(!p.generation||p.health>100)return false;
        switch(p.life){case Life::waiting:case Life::spectating:if(p.health||p.left)return false;break;
        case Life::alive:if(!p.health||p.left)return false;break;
        case Life::down:if(p.health||!p.left||p.left>down_ticks||!(s.stage==Stage::job||s.stage==Stage::restarting))return false;break;
        default:return false;}
        if(p.helper==no_slot){if(p.helper_generation||p.held)return false;}
        else if(p.helper>=slots||p.helper==i||!p.helper_generation||p.held>=hold_ticks||p.life!=Life::alive||p.menu||s.stage!=Stage::job||s.paused||
            !s.players[p.helper].connected||s.players[p.helper].generation!=p.helper_generation||s.players[p.helper].life!=Life::down)return false;
    }
    return true;
}
inline void put(Bytes& b,U64 n,unsigned size){for(unsigned i=size;i>0;--i)b.push_back(static_cast<std::uint8_t>(n>>((i-1)*8)));}
inline constexpr std::size_t snapshot_bytes=67+17*slots,intent_bytes=15;
inline Bytes encode(const Snapshot& s){
    if(!valid(s))return {};
    Bytes b{'S','C','L','1',1};put(b,s.scope.session,8);put(b,s.scope.world,4);put(b,s.scope.world_epoch,4);put(b,s.mission_epoch,4);put(b,s.revision,8);put(b,s.clock_ticks,8);put(b,static_cast<std::uint8_t>(s.stage),1);put(b,s.paused,1);
    for(auto n:{s.episode,s.job,s.task,s.checkpoint,s.point,s.key})put(b,n,4);
    for(const auto& p:s.players){put(b,p.generation,4);put(b,p.connected,1);put(b,static_cast<std::uint8_t>(p.life),1);put(b,p.health,1);put(b,p.left,2);put(b,p.menu,1);put(b,p.helper,1);put(b,p.helper_generation,4);put(b,p.held,2);}
    return b;
}
inline std::optional<Snapshot> decode_snapshot(std::span<const std::uint8_t> b){
    if(b.size()!=snapshot_bytes||b[0]!='S'||b[1]!='C'||b[2]!='L'||b[3]!='1'||b[4]!=1)return {};
    unsigned p=5;auto take=[&](unsigned n){U64 v=0;while(n--)v=(v<<8)|b[p++];return v;};auto w=[&](){return static_cast<U32>(take(4));};auto h=[&](){return static_cast<std::uint16_t>(take(2));};auto c=[&](){return static_cast<std::uint8_t>(take(1));};
    Snapshot s{};s.scope={take(8),w(),w()};s.mission_epoch=w();s.revision=take(8);s.clock_ticks=take(8);s.stage=static_cast<Stage>(c());s.paused=c();s.episode=w();s.job=w();s.task=w();s.checkpoint=w();s.point=w();s.key=w();
    for(auto& x:s.players){x.generation=w();auto connected=c();if(connected>1)return {};x.connected=connected;x.life=static_cast<Life>(c());x.health=c();x.left=h();auto menu=c();if(menu>1)return {};x.menu=menu;x.helper=c();x.helper_generation=w();x.held=h();}
    return valid(s)?std::optional<Snapshot>(s):std::nullopt;
}
inline bool valid(HoldIntent q){return q.mission_epoch&&(q.down?(q.target<slots&&q.target_gen):(q.target==no_slot&&!q.target_gen));}
inline Bytes encode(HoldIntent q){if(!valid(q))return {};Bytes b{'S','C','L','1',2};put(b,q.mission_epoch,4);put(b,q.target,1);put(b,q.target_gen,4);put(b,q.down,1);return b;}
inline std::optional<HoldIntent> decode_intent(std::span<const std::uint8_t> b){
    if(b.size()!=intent_bytes||b[0]!='S'||b[1]!='C'||b[2]!='L'||b[3]!='1'||b[4]!=2||b[14]>1)return {};
    unsigned p=5;auto take=[&](unsigned n){U32 v=0;while(n--)v=(v<<8)|b[p++];return v;};HoldIntent q{take(4),static_cast<std::uint8_t>(take(1)),take(4),bool(take(1))};return valid(q)?std::optional<HoldIntent>(q):std::nullopt;
}
struct MenuIntent{U32 mission_epoch{};bool open{};};
inline Bytes encode(MenuIntent q){if(!q.mission_epoch)return {};Bytes b{'S','C','L','1',3};put(b,q.mission_epoch,4);put(b,q.open,1);return b;}
inline std::optional<MenuIntent> decode_menu(std::span<const std::uint8_t> b){
    if(b.size()!=10||b[0]!='S'||b[1]!='C'||b[2]!='L'||b[3]!='1'||b[4]!=3||b[9]>1)return {};
    U32 epoch=0;for(unsigned i=5;i<9;++i)epoch=(epoch<<8)|b[i];
    return epoch?std::optional<MenuIntent>(MenuIntent{epoch,bool(b[9])}):std::nullopt;
}
inline bool is_lifecycle(std::span<const std::uint8_t> b){return b.size()>=4&&b[0]=='S'&&b[1]=='C'&&b[2]=='L'&&b[3]=='1';}
// A guest has NO write path into native jobs/actors via this replica. A host
// snapshot is accepted only from Bus-assigned slot 0, actual local map matched,
// admitted session and host generation, then exposes data for local UI/mover gates.
class Replica{
    Scope expected_{}; bool local_ready_{};U64 revision_floor_{},ticks_floor_{};U32 mission_floor_{};std::optional<Snapshot> last_;
public:
    bool scope(Scope bus_scope,U32 observed_local_world,bool native_ready){
        if(!valid(bus_scope)||bus_scope.world!=observed_local_world||!native_ready){local_ready_=false;last_.reset();return false;}
        if(valid(expected_)&&bus_scope.session==expected_.session&&(bus_scope.world_epoch<expected_.world_epoch||(bus_scope.world_epoch==expected_.world_epoch&&bus_scope.world!=expected_.world)))return false;
        if(bus_scope!=expected_){last_.reset();revision_floor_=ticks_floor_=mission_floor_=0;expected_=bus_scope;}
        local_ready_=true;return true;
    }
    bool receive(Identity from,U32 world,std::span<const std::uint8_t> b){
        if(!local_ready_||from.slot!=0||!from.generation||from.session!=expected_.session||from.world_epoch!=expected_.world_epoch||world!=expected_.world)return false;
        auto s=decode_snapshot(b);if(!s||s->scope!=expected_||s->players[0].generation!=from.generation)return false;
        if(s->revision<=revision_floor_||s->mission_epoch<mission_floor_||s->clock_ticks<ticks_floor_)return false;
        revision_floor_=s->revision;mission_floor_=s->mission_epoch;ticks_floor_=s->clock_ticks;
        last_=*s;return true;
    }
    const std::optional<Snapshot>& latest()const{return last_;}
    void disconnect(){*this=Replica{};}
};
} // namespace slycoop::life05469
