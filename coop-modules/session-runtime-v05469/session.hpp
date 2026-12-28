// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original R10 integration candidate: one admitted SessionBus roster, native
// observational roots, and separately collision-validated R9 canonical motor.
// No independent presence, world, mission or appearance sockets in this stage.
#include "native_roots.hpp"
#include "world_mailbox.hpp"
#include "../share-v05469/wire.hpp"
#include "../hero-observation-v05469/mixed_pose_book.hpp"
#include "../mission-r12-v05469/qa_flags.hpp"
#include "skeleton_pose.hpp"
#include "appearance_identity.hpp"
#include "../customization-v05469/appearance.hpp"
#include "../cops-robbers-v05469/bus_adapter.hpp"
#include "../session-bus-v05469/tcp_bus.hpp"
#include "../session-bus-v05469/native_root_bus.hpp"
#include <utility>
#include <span>
#include <string>

namespace slycoop::motor05469 {
namespace bus=slycoop::bus05469;
namespace nb=bus::native_bridge;
namespace wr=opensly::sharedworld::mailbox;
inline constexpr auto base_bus_config=bus::Config{
    // Stock Sly surface tint/name-label and proximity-mode protocols only.
    // Friends have solid bodies and can be struck (coop-shared/fight.hpp).
    bus::native_roots|bus::controls|bus::appearance|bus::minigame|bus::native_clone|bus::solid_contact|bus::combat,
    bus::native_roots|bus::controls};
inline bus::Config bus_config(){auto c=base_bus_config;if(jobs12::observe_enabled())c.supported|=bus::mission;if(wr::observe_enabled()||share::enabled())c.supported|=bus::world;return c;}
inline constexpr custom05469::CharacterSpec default_custom_chars[] = {
    {custom05469::Character::sly, 1u, custom05469::all_parts, custom05469::bit(custom05469::SlotKind::outfit)}
};
inline constexpr custom05469::SlotSpec default_custom_slots[] = {
    {custom05469::Character::sly, custom05469::SlotKind::outfit, 1u, 1u} // Dual Canes (visual, Sly-only)
};
inline custom05469::Catalog default_custom_catalog() noexcept {
    return custom05469::Catalog(default_custom_chars, default_custom_slots);
}
inline constexpr std::size_t tagged_app_bytes = 5 + custom05469::record_bytes; // 'A','P','R',1,slot + SCA1(56)
inline std::optional<bus::Bytes> encode_tagged_appearance(std::uint8_t slot, const custom05469::Record& rec) {
    if (slot >= st::max_players) return std::nullopt;
    auto wire = custom05469::encode(rec);
    if (!wire) return std::nullopt;
    bus::Bytes out;
    out.reserve(tagged_app_bytes);
    out.push_back('A'); out.push_back('P'); out.push_back('R'); out.push_back(1);
    out.push_back(slot);
    out.insert(out.end(), wire->begin(), wire->end());
    return out;
}
inline bool decode_tagged_appearance(std::span<const std::uint8_t> in, std::uint8_t& slot, custom05469::Record& rec) noexcept {
    if (in.size() != tagged_app_bytes || in[0] != 'A' || in[1] != 'P' || in[2] != 'R' || in[3] != 1) return false;
    slot = in[4];
    if (slot >= st::max_players) return false;
    auto dec = custom05469::decode(in.subspan(5));
    if (!dec) return false;
    rec = *dec;
    return true;
}
inline cnr05469::Rules default_cnr_rules() noexcept {
    cnr05469::Rules r{};
    r.cops_capacity = 4;
    r.robbers_capacity = 4;
    r.points_to_win = 3;
    r.hits_to_jail = 2;
    r.round_ticks = 3600;           // 120 s at 30 Hz
    r.release_delay_ticks = 150;    // 5 s countdown
    r.hit_protection_ticks = 45;    // 1.5 s
    r.rescue_protection_ticks = 60; // 2.0 s
    r.timeout_winner = cnr05469::Team::robbers;
    return r;
}
inline bool cnr_scope(const bus::SessionContext& c,const cnr05469::Snapshot& w){
    if(!c.self||!c.world||!parity05469::all(c,parity05469::proximity_caps,2))return false;
    if(w.phase==cnr05469::Phase::lobby?w.context!=0:w.context!=c.self.world_epoch)return false;
    for(st::PlayerId i=0;i<st::max_players;++i){
        if(w.members[i].connected!=bool(c.peers[i]))return false;
        if(w.members[i].connected&&w.members[i].generation!=c.peers[i].identity.generation)return false;
    }
    return true;
}
inline bool same_connection(bus::Identity a,bus::Identity b){
    return a&&b&&a.session==b.session&&a.slot==b.slot&&a.generation==b.generation;
}
inline rootsync::Root visual(const nb::Root& r){return {r.source.generation,r.sample,r.pose};}
// Match the *full* bus roster, not just legacy connected booleans. A queued
// snapshot preceding a leave/rejoin may otherwise look valid for a reused slot.
inline bus::Bytes canonical_bytes(const bus::SessionContext& c,const st::Snapshot& w){
    if(c.self.slot!=0||!nb::play(c,w.world)||!w.objects.empty()||w.mission)return {};
    bus::Bytes b{'B','C','S','1'};bus::wire::put(b,c.self.session);bus::wire::put(b,c.self.world_epoch);bus::wire::put(b,w.world);
    for(st::PlayerId i=0;i<st::max_players;i++){
        if(w.players[i].connected!=bool(c.peers[i]))return {};
        bus::wire::put(b,c.peers[i]?c.peers[i].identity.generation:0u);
    }
    const auto bytes=st::encode_snapshot(w);if(bytes.empty()||b.size()+bytes.size()>bus::max_data)return {};
    b.insert(b.end(),bytes.begin(),bytes.end());return b;
}
inline std::optional<st::Snapshot> canonical_snapshot(const bus::SessionContext& c,const bus::Message& m,std::uint32_t localWorld){
    if(m.from.slot!=0||!nb::source(c,m,bus::Channel::input,localWorld))return {};
    std::span<const std::uint8_t> b=m.data;std::uint64_t session{};std::uint32_t epoch{},world{};
    if(!nb::prefix(b,{'B','C','S','1'})||!bus::wire::get(b,session)||!bus::wire::get(b,epoch)||!bus::wire::get(b,world)||
       session!=c.self.session||epoch!=c.self.world_epoch||world!=localWorld)return {};
    for(st::PlayerId i=0;i<st::max_players;i++){
        std::uint32_t gen{};if(!bus::wire::get(b,gen)||gen!=(c.peers[i]?c.peers[i].identity.generation:0u))return {};
    }
    auto w=st::decode_snapshot(b);if(!w||w->world!=world||!w->objects.empty()||w->mission)return {};
    for(st::PlayerId i=0;i<st::max_players;i++)if(w->players[i].connected!=bool(c.peers[i]))return {};
    return w;
}
inline bus::Bytes menu_frame(bool open){return {'B','C','F','1',std::uint8_t(open)};}
inline std::optional<bool> decode_menu(std::span<const std::uint8_t> b){
    if(!nb::prefix(b,{'B','C','F','1'})||b.size()!=1||b[0]>1)return {};
    return bool(b[0]);
}
inline bool neutral(st::Controls c){return !c.x&&!c.z&&!c.buttons;}
struct TimedSkeleton { skel05469::SkeletonFrame frame; std::uint64_t at_ms{}; };
inline constexpr std::uint64_t skeleton_lease_ms = 750;

class AuthorityHost {
    bus::HostBus network_;st::HostState world_;HostPlayerMotors motors_;
    std::vector<bus::Message> missionInbox_;
    wr::Inbox worldInbox_;std::vector<bus::Message> shareInbox_;
    std::array<bus::Identity,st::max_players> bound_{};std::array<bool,st::max_players> menuOpen_{},untilNeutral_{};
    nb::HostRoots roots_;nb::Observer observer_;nb::ControlsHost controls_;
    slycoop::heroobs05469::MixedHost heroes_{};
    // One player's newest complete frame to everyone else: where, which model, its bones, which parts show.
    void send_hero(st::PlayerId src){
        const auto now=bus::steady_ms();const auto& c=context();const auto pair=heroes_.current(c,src,now);if(!pair)return;
        const auto roster=slycoop::heroobs05469::encode_frame(heroes_.roster(c,now));
        const auto rig=slycoop::parity05469::encode_rig(pair->skeleton);const auto vis=slycoop::heroobs05469::encode_visibility(pair->visibility);
        if(roster.empty()||rig.empty()||vis.empty())return;
        for(st::PlayerId dst=1;dst<st::max_players;++dst)if(dst!=src&&c.peers[dst])
            for(const auto* b:{&roster,&rig,&vis})(void)network_.send_to(dst,bus::Channel::pose,*b);
    }
    std::array<std::optional<TimedSkeleton>,st::max_players> skeletons_{};
    std::uint64_t ownSkelSample_{};
    custom05469::ReplicaBook appearances_{};
    custom05469::Appearance ownApp_{};
    std::uint32_t ownAppRev_{};
    std::uint64_t lastAppReplay_{};
    cnr05469::Game cnr_{};
    std::uint64_t lastCnrRev_{}, lastCnrTick_{};
    std::uint32_t cnrSerial_{};V cnrJail_{},cnrKey_{};bool cnrLaid_{};
    std::uint32_t localSerial_{};bool active_{},trace_{},nativeRoots_{},rootTrace_{};
    void broadcast_cnr() {
        if(!parity05469::all(context(),parity05469::proximity_caps,2))return;
        auto bytes = cnr05469::bus::encode_snapshot(cnr_.snapshot());
        if (!bytes.empty()) {
            (void)network_.broadcast(bus::Channel::mode, bytes);
            lastCnrRev_ = cnr_.snapshot().revision;
            lastCnrTick_ = world_.snapshot().tick;
        }
    }
    void send_cnr_to(st::PlayerId i) {
        if(!parity05469::all(context(),parity05469::proximity_caps,2))return;
        auto bytes = cnr05469::bus::encode_snapshot(cnr_.snapshot());
        if (!bytes.empty()) (void)network_.send_to(i, bus::Channel::mode, bytes);
    }
    void send_all_appearances_to(st::PlayerId i) {
        if(!parity05469::all(context(),parity05469::surface_caps)||!parity05469::current(context(),i))return;
        const auto snap = appearances_.snapshot();
        for (std::uint8_t s = 0; s < st::max_players; ++s) {
            if (!snap[s]||!parity05469::current(context(),s)||snap[s]->peer_generation!=context().peers[s].identity.generation) continue;
            if (auto bytes = encode_tagged_appearance(s, *snap[s])) {
                (void)network_.send_to(i, bus::Channel::appearance, *bytes);
            }
        }
    }
    bool bind_peers(){
        const auto& c=network_.context();
        if (c.self.generation && !cnr_.snapshot().members[0].connected) {
            (void)cnr_.join({0, c.self.generation});
            (void)cnr_.configure(default_cnr_rules());
            (void)appearances_.join(0, c.self.generation);
            if (ownAppRev_ == 0) ownAppRev_ = 1;
            (void)appearances_.accept(0, {c.self.generation, ownAppRev_, ownApp_}, default_custom_catalog());
        }
        for(st::PlayerId i=1;i<st::max_players;i++){
            const auto admitted=c.peers[i].identity;
            if(!same_connection(bound_[i],admitted)){
                if(bound_[i]){
                    motors_.clear(i);controls_.clear(i);skeletons_[i].reset();
                    (void)appearances_.leave(i, bound_[i].generation);
                    (void)cnr_.leave({i, bound_[i].generation});
                    if(!world_.leave(i))return false;
                }
                bound_[i]={};menuOpen_[i]=untilNeutral_[i]=false;
                if(admitted){
                    if(!world_.join(i))return false;
                    bound_[i]=admitted;
                    (void)appearances_.join(i, admitted.generation);
                    (void)cnr_.join({i, admitted.generation});
                    send_all_appearances_to(i);
                    send_cnr_to(i);
                }
            }else bound_[i]=admitted;
            if(admitted&&c.world&&c.world==world_.snapshot().world&&!controls_.bind(c,world_.snapshot(),i))return false;
        }
        return true;
    }
public:
    void trace(bool v){trace_=v;motors_.trace(v);}
    void native_roots(bool enabled,bool log){nativeRoots_=enabled;rootTrace_=log;}
    bool hero_frame(slycoop::heroobs05469::Visual v,slycoop::parity05469::RigFrame f,slycoop::heroobs05469::VisibilityFrame a){
        if(!active_||!heroes_.local(context(),std::move(v),std::move(f),std::move(a),bus::steady_ms()))return false;
        send_hero(st::host_id);return true;
    }
    std::optional<slycoop::heroobs05469::CompleteVisual> hero_peer(st::PlayerId i)const{return active_?heroes_.remote(context(),i,bus::steady_ms()):std::nullopt;}
    const bus::SessionContext& context()const{return network_.context();}
    std::vector<bus::Message> take_mission(){return std::exchange(missionInbox_,{});}
    wr::Batch world_messages(){return worldInbox_.take(context(),active_&&wr::observe_enabled());}
    std::vector<bus::Message> take_share(){return std::exchange(shareInbox_,{});}
    bool share_ready(std::uint32_t w,std::uint32_t serial)const{return network_.ready()&&serial&&localSerial_==serial&&w&&context().world==w;}   // also while a briefing or menu holds the players
    bool share_send(std::span<const std::uint8_t> b,unsigned except=0){
        if(!share::enabled()||!localSerial_||!network_.ready()||b.empty())return false;
        for(st::PlayerId i=1;i<st::max_players;++i)if(i!=except&&bound_[i]&&(context().peers[i].capabilities&bus::world))(void)network_.send_to(i,bus::Channel::objects,b);
        return true;
    }
    bool send_world_to(st::PlayerId peer,std::span<const std::uint8_t> bytes){
        return wr::observe_enabled()&&active_&&network_.ready()&&wr::host_send(context(),peer,bytes)&&network_.send_to(peer,bus::Channel::objects,bytes);
    }
    bool mission_broadcast(std::span<const std::uint8_t> b){return jobs12::observe_enabled()&&b.size()<=4096&&parity05469::all(context(),bus::mission,2)&&network_.broadcast(bus::Channel::mission,b)>0;}
    bool admitted()const{
        if(!network_.ready())return false;
        for(st::PlayerId i=1;i<st::max_players;i++)if(context().peers[i])return true;
        return false;
    }
    std::optional<rootsync::Root> visual_root(st::PlayerId i)const{
        if(!active_||i==0||i>=st::max_players||!world_.snapshot().players[i].connected)return {};
        const auto r=roots_.remote(context(),world_.snapshot().world,i,bus::steady_ms());
        return r?std::optional<rootsync::Root>{visual(*r)}:std::nullopt;
    }
    bool ready() const { return network_.ready(); }
    void stop() { missionInbox_.clear();shareInbox_.clear(); worldInbox_.reset(); suspend(); network_.stop(); localSerial_ = 0; bound_ = {}; menuOpen_ = {}; untilNeutral_ = {}; skeletons_ = {}; appearances_ = {}; cnr_ = {}; lastCnrRev_ = lastCnrTick_ = 0; }
    bool set_local_appearance(const custom05469::Appearance& a) {
        if (!parity05469::all(context(),parity05469::surface_caps) || !default_custom_catalog().resolve(a)) return false;
        if (!network_.ready() || !context().self.generation || ownAppRev_ == UINT32_MAX) return false;
        const custom05469::Record rec{context().self.generation, ownAppRev_+1, a};
        if (appearances_.accept(0, rec, default_custom_catalog()) != custom05469::Decision::accepted) return false;
        ownApp_=a;ownAppRev_=rec.revision;
        if (auto bytes = encode_tagged_appearance(0, rec)) (void)network_.broadcast(bus::Channel::appearance, *bytes);
        return true;
    }
    std::optional<custom05469::Record> peer_appearance_record(st::PlayerId i) const {
        if(!parity05469::all(context(),parity05469::surface_caps)||!parity05469::current(context(),i))return {};
        const auto* r=appearances_.latest(i);
        return r&&r->peer_generation==context().peers[i].identity.generation?std::optional<custom05469::Record>{*r}:std::nullopt;
    }
    std::optional<custom05469::Appearance> peer_appearance(st::PlayerId i) const {
        if(auto r=peer_appearance_record(i))return r->appearance;
        return {};
    }
    const cnr05469::Snapshot& cnr_snapshot() const { return cnr_.snapshot(); }
    bool cnr_set_team(st::PlayerId i, cnr05469::Team t) {
        if (!network_.ready() || i >= st::max_players || !parity05469::all(context(),parity05469::proximity_caps,2)) return false;
        const auto gen = (i == 0) ? context().self.generation : bound_[i].generation;
        if (!gen) return false;
        if (!cnr_.snapshot().rules.valid()) (void)cnr_.configure(default_cnr_rules());
        const bool ok = cnr_.choose_team({i, gen}, t, true);
        if (ok) broadcast_cnr();
        return ok;
    }
    bool cnr_start_match() {
        if (!network_.ready() || !active_ || !parity05469::all(context(),parity05469::proximity_caps,2)) return false;
        if (cnr_.snapshot().phase == cnr05469::Phase::finished || cnr_.snapshot().phase == cnr05469::Phase::aborted) {
            (void)cnr_.return_to_lobby();
        }
        if (cnr_.snapshot().phase == cnr05469::Phase::intermission) {
            const bool ok = cnr_.next_round(context().self.world_epoch);
            if (ok) broadcast_cnr();
            return ok;
        }
        if (!cnr_.snapshot().rules.valid()) (void)cnr_.configure(default_cnr_rules());
        // Auto-assign unassigned connected players alternately so a 2-player room can start immediately.
        unsigned cops = 0, robbers = 0;
        for (st::PlayerId i = 0; i < st::max_players; ++i) {
            const auto& m = cnr_.snapshot().members[i];
            if (m.connected && m.team == cnr05469::Team::cops) ++cops;
            else if (m.connected && m.team == cnr05469::Team::robbers) ++robbers;
        }
        for (st::PlayerId i = 0; i < st::max_players; ++i) {
            const auto& m = cnr_.snapshot().members[i];
            if (!m.connected || m.team != cnr05469::Team::none) continue;
            const auto t = (cops <= robbers) ? cnr05469::Team::cops : cnr05469::Team::robbers;
            if (cnr_.choose_team({i, m.generation}, t, true)) { if (t == cnr05469::Team::cops) ++cops; else ++robbers; }
        }
        const bool ok = cnr_.start_match(context().self.world_epoch ? context().self.world_epoch : 1u);
        if (ok) broadcast_cnr();
        return ok;
    }
    void cnr_arena(V jail,V key){cnrJail_=jail;cnrKey_=key;cnrLaid_=true;}
    // One player's hit reached another: a catch when police hit a robber. The rules decide the rest.
    void cnr_caught(st::PlayerId by,st::PlayerId who){
        const auto& s=cnr_.snapshot();if(s.phase!=cnr05469::Phase::active||by>=st::max_players||who>=st::max_players)return;
        const auto r=cnr_.observed_hit({{by,s.members[by].generation},s.context,s.round_id,++cnrSerial_},{who,s.members[who].generation},true,false);
        std::fprintf(stderr,"[Cops] slot=%u hits slot=%u: %s\n",unsigned(by),unsigned(who),r==cnr05469::Result::accepted?"one more":r==cnr05469::Result::captured?"jail":r==cnr05469::Result::scored?"all caught":"does not count");
        if(cnr_.snapshot().revision!=lastCnrRev_)broadcast_cnr();
    }
    void cnr_stop_match() {
        if (cnr_.snapshot().phase == cnr05469::Phase::countdown ||
            cnr_.snapshot().phase == cnr05469::Phase::active ||
            cnr_.snapshot().phase == cnr05469::Phase::intermission) {
            (void)cnr_.cancel(cnr05469::Reason::host_cancelled);
        }
        if (cnr_.snapshot().phase != cnr05469::Phase::lobby) (void)cnr_.return_to_lobby();
        if (network_.ready()) broadcast_cnr();
    }
    void publish_lobby(std::span<const std::uint8_t> bytes) { if (network_.ready() && !bytes.empty()) (void)network_.broadcast(bus::Channel::lobby, bytes); }
    bool publish_local_skeleton(std::uint32_t netWorld, skel05469::SkeletonFrame frame) {
        if (!active_ || !network_.ready() || !netWorld || netWorld != world_.snapshot().world) return false;
        frame.slot = 0;
        frame.generation = context().self.generation;
        frame.world = netWorld;
        frame.sample = ++ownSkelSample_;
        const auto bytes = skel05469::encode(frame);
        if (bytes.empty()) return false;
        (void)network_.broadcast(bus::Channel::pose, bytes);
        return true;
    }
    std::optional<skel05469::SkeletonFrame> peer_skeleton(st::PlayerId i) const {
        if (!active_ || i == 0 || i >= st::max_players || !world_.snapshot().players[i].connected) return std::nullopt;
        const auto& s = skeletons_[i];
        const auto w = world_.snapshot().world;
        const auto now = bus::steady_ms();
        if (!s || s->frame.generation != context().peers[i].identity.generation ||
            s->frame.world != w || now < s->at_ms || now - s->at_ms >= skeleton_lease_ms) return std::nullopt;
        return s->frame;
    }
    bool listen(std::string room,std::string ip,std::uint16_t port,bool privateOptIn=false){
        if(network_.ready()||localSerial_||!nativeRoots_||!bus::valid_endpoint_ip(ip,privateOptIn))return false;
        appearances_={};cnr_={};lastCnrRev_=lastCnrTick_=0;ownAppRev_=0;
        return network_.listen(room+"-BUS",bus_config(),0,port,ip,privateOptIn);
    }
    bool kick(unsigned slot,bool ban){return network_.kick(std::uint8_t(slot),ban);}
    bool listen_loopback(std::string room,std::uint16_t port=0){return listen(std::move(room),"127.0.0.1",port);}
    std::uint16_t port() const {return network_.port();}
    const st::HostState& world() const {return world_;}
    Fault fault(st::PlayerId peer) const{return motors_.fault(peer);}
    std::optional<Body> body(st::PlayerId peer) const{return active_?motors_.body(world_,peer):std::nullopt;}
    // Confirmed native map/serial only. Ordinary suspend/resume does NOT emit
    // new world epoch or reset logical connection identity/legacy sequence.
    bool begin(std::uint32_t netWorld,std::uint32_t serial) {
        if(!network_.ready()||!netWorld||!serial)return false;
        const bool changed=localSerial_!=serial||world_.snapshot().world!=netWorld;
        if(changed){
            missionInbox_.clear();shareInbox_.clear();worldInbox_.reset();
            active_=false;motors_.reset();roots_={};skeletons_={};heroes_.reset();menuOpen_={};untilNeutral_={};
            if(cnr05469::active_round(cnr_.snapshot().phase)&&!cnr_.cancel(cnr05469::Reason::arena_lost))return false;
            if(cnr_.snapshot().phase!=cnr05469::Phase::lobby&&!cnr_.return_to_lobby())return false;
            cnrSerial_=0;lastCnrRev_=lastCnrTick_=0;
            if(!world_.load_world(netWorld)||!network_.set_world(netWorld))return false;
            localSerial_=serial;
        }
        active_=true;
        if(!bind_peers()){active_=false;return false;}
        if(changed){for(st::PlayerId i=1;i<st::max_players;i++)if(context().peers[i])send_all_appearances_to(i);broadcast_cnr();}
        return true;
    }
    void suspend(){
        worldInbox_.reset();
        if(!active_)return;
        active_=false;motors_.reset();skeletons_={};heroes_.reset();
        for(st::PlayerId i=0;i<st::max_players;i++){
            roots_.withdraw(context(),i);
            if(i&&context().peers[i])untilNeutral_[i]=true;
        }
    }
    void poll() {
        auto incoming=network_.poll();
        if(!bind_peers()){suspend();return;}
        const auto nowApp=bus::steady_ms();
        if(parity05469::all(context(),parity05469::surface_caps)&&
           (nowApp<lastAppReplay_||nowApp-lastAppReplay_>=1000)){
            for(st::PlayerId i=1;i<st::max_players;i++)if(context().peers[i])send_all_appearances_to(i);
            lastAppReplay_=nowApp;
        }
        std::array<unsigned,st::max_players> inputQuota{},rootQuota{},heroQuota{},skelQuota{},appQuota{},modeQuota{};
        const auto& c=context();const auto w=world_.snapshot().world;
        for(const auto& m:incoming.messages){
            const auto i=m.from.slot;
            if(!i||i>=st::max_players||bound_[i]!=m.from)continue;
            if(m.channel==bus::Channel::objects&&share::family(m.data)){if(localSerial_&&share::enabled()&&shareInbox_.size()<256&&nb::source(c,m,bus::Channel::objects,w))shareInbox_.push_back(m);continue;}
            if(m.channel==bus::Channel::objects){(void)worldInbox_.push(c,active_&&wr::observe_enabled(),m);continue;}
            if(m.channel==bus::Channel::mission){
                if(jobs12::mutation_enabled()&&missionInbox_.size()<48&&m.data.size()<=4096&&parity05469::all(c,bus::mission,2)&&parity05469::source(c,m,bus::Channel::mission))missionInbox_.push_back(m);
                continue;
            }
            if(m.channel==bus::Channel::appearance){
                if(++appQuota[i]>8||!parity05469::all(c,parity05469::surface_caps)||!parity05469::source(c,m,bus::Channel::appearance))continue;
                const auto rec=custom05469::decode(m.data);
                if(!rec)continue;
                if(appearances_.accept(i,*rec,default_custom_catalog())==custom05469::Decision::accepted){
                    if(auto tagged=encode_tagged_appearance(i,*rec)){
                        (void)network_.broadcast(bus::Channel::appearance,*tagged);
                    }
                }else if(const auto* latest=appearances_.latest(i);latest&&*latest==*rec){
                    // Exact duplicate is an idempotent retry; altered stale revisions never ACK.
                    if(auto tagged=encode_tagged_appearance(i,*latest))(void)network_.send_to(i,bus::Channel::appearance,*tagged);
                }
                continue;
            }
            if(m.channel==bus::Channel::mode){
                if(++modeQuota[i]>8||!parity05469::all(c,parity05469::proximity_caps,2)||!parity05469::source(c,m,bus::Channel::mode))continue;
                if(auto desired=cnr05469::bus::decode_team_request(m.data)){
                    (void)cnr_set_team(i,*desired);
                }
                continue;
            }
            if(m.channel==bus::Channel::pose){
                if(!active_)continue;
                namespace ho=slycoop::heroobs05469;
                if(ho::is_visual(m.data)||ho::is_rig(m.data)||ho::is_visibility(m.data)){
                    if(++heroQuota[i]>36)continue;const auto now=bus::steady_ms();
                    if(ho::is_visual(m.data))(void)heroes_.receive_root(c,m,now);
                    else if(ho::is_rig(m.data))(void)heroes_.receive_rig(c,m,now);
                    else if(heroes_.receive_visibility(c,m,now))send_hero(i);
                    continue;
                }
                if(skel05469::is_magic(m.data)){
                    if(++skelQuota[i]>12)continue;
                    if(!nb::source(c,m,bus::Channel::pose,w))continue;
                    auto pkt=skel05469::decode(m.data);
                    if(!pkt||pkt->world!=w||pkt->slot!=i||pkt->generation!=m.from.generation)continue;
                    if(skeletons_[i]&&skeletons_[i]->frame.generation==pkt->generation&&
                       skeletons_[i]->frame.sample>=pkt->sample)continue;
                    const auto bytes=skel05469::encode(*pkt);
                    if(bytes.empty())continue;
                    skeletons_[i]=TimedSkeleton{std::move(*pkt),bus::steady_ms()};
                    for(st::PlayerId dst=1;dst<st::max_players;++dst){
                        if(dst!=i&&bound_[dst])(void)network_.send_to(dst,bus::Channel::pose,bytes);
                    }
                    continue;
                }
                if(++rootQuota[i]>12)continue;
                const bool accepted=roots_.accept(c,m,w,bus::steady_ms());
                if(rootTrace_)if(auto a=nb::decode_observation(m.data)){
                    std::fprintf(stderr,"[Native roots] accept peer=%u world=%u context=%u gen=%u sample=%llu hostTick=%llu pose=(%d,%d,%d) accepted=%d\n",
                        unsigned(i),w,world_.snapshot().context,m.from.generation,static_cast<unsigned long long>(a->sample),
                        static_cast<unsigned long long>(world_.snapshot().tick),a->pose.x_mm,a->pose.y_mm,a->pose.z_mm,int(accepted));
                }
            }else if(m.channel==bus::Channel::input){
                if(++inputQuota[i]>12)continue;
                if(nb::source(c,m,bus::Channel::input,w)){
                    if(auto open=decode_menu(m.data)){
                        menuOpen_[i]=*open;untilNeutral_[i]=true;
                        motors_.neutral_input(world_,i);
                        continue;
                    }
                }
                auto receipt=controls_.process(c,m,world_,[&](st::PlayerId id,const st::Command& cmd){
                    const bool had=(world_.snapshot().players[id].held.buttons&jump)!=0;
                    // Ack/discard controls while suspended or while an own
                    // menu is open. After resume require physically neutral
                    // controls before normal edges are accepted again.
                    const bool discard=!active_||menuOpen_[id]||untilNeutral_[id];
                    st::Result result{};
                    if(discard){
                        const auto safe=st::Command::input(cmd.generation,cmd.sequence,cmd.context,{});
                        motors_.neutral_input(world_,id);
                        result=world_.apply(id,safe);
                        if(result==st::Result::applied&&active_&&!menuOpen_[id]&&neutral(cmd.controls))untilNeutral_[id]=false;
                    }else result=motors_.input(world_,id,cmd);
                    if(trace_&&had!=bool(cmd.controls.buttons&jump))std::fprintf(stderr,
                        "[Open motor] host jump command slot=%u seq=%u tick=%llu down=%d result=%u\n",
                        unsigned(id),cmd.sequence,static_cast<unsigned long long>(world_.snapshot().tick),int(bool(cmd.controls.buttons&jump)),unsigned(result));
                    return result;
                });
                if(receipt){const auto bytes=nb::encode(*receipt);(void)network_.send_to(i,bus::Channel::input,bytes);}
            }
        }
    }
    template<class Geometry,class SeedFor> bool fixed_step(Geometry& geometry,SeedFor&& seed,std::optional<st::Pose> localPose){
        if(!active_||!localPose||!world_.set_pose(0,*localPose)||!bind_peers())return false;
        const auto now=bus::steady_ms();const auto& c=context();const auto wi=world_.snapshot().world;
        for(st::PlayerId i=1;i<st::max_players;i++){
            const auto& p=world_.snapshot().players[i];
            if(p.connected&&!motors_.body(world_,i))if(auto a=seed(i))motors_.spawn(world_,i,geometry,*a);
        }
        world_.tick();motors_.step(world_,geometry);
        // Observed native roots are visual-only in this first Bus candidate.
        // No canonical correction from client claims until native ownership/contact
        // is independently proven. Actual world/contact capabilities remain off.
        if(auto a=observer_.sample(c,wi,*localPose))if(roots_.local(c,wi,*a,now)&&rootTrace_){
            std::fprintf(stderr,"[Native roots] source role=host slot=0 world=%u context=%u gen=%u sample=%llu pose=(%d,%d,%d)\n",
                wi,world_.snapshot().context,c.self.generation,static_cast<unsigned long long>(a->sample),
                a->pose.x_mm,a->pose.y_mm,a->pose.z_mm);
        }
        auto w=world_.snapshot();
        for(st::PlayerId i=1;i<st::max_players;i++)if(w.players[i].life==st::Life::alive&&!motors_.body(world_,i)){
            w.players[i].pose={};w.players[i].pose_ready=false;
        }
        // Canonical motor snapshots/receipts are logically INPUT channel only.
        // Mission observation is opt-in and separate from synthetic motor WorldState.
        const auto canonical=canonical_bytes(c,w);
        const auto frame=nb::encode_roster(roots_.frame(c,wi,now));
        if(canonical.empty()||frame.empty())return false;
        (void)network_.broadcast(bus::Channel::input,canonical);
        (void)network_.broadcast(bus::Channel::pose,frame);
        // Step authoritative Cops & Robbers match at host 30 Hz sim rate.
        const auto phase=cnr_.snapshot().phase;
        if(cnr05469::active_round(phase)&&!parity05469::all(c,parity05469::proximity_caps,2)){
            cnr_stop_match(); // capability loss cannot advance an experimental match
        }else if(cnr05469::active_round(phase)){
            (void)cnr_.tick();
            if(cnr_.snapshot().phase==cnr05469::Phase::active){
                auto pos_of=[&](st::PlayerId id)->std::optional<V>{
                    if(id>=st::max_players||!parity05469::current(c,id))return {};
                    if(id==0)return rootsync::origin(*localPose); // actual host native root
                    const auto observed=roots_.remote(c,wi,id,now);
                    if(!observed||!w.players[id].connected||!w.players[id].pose_ready||
                        w.players[id].life!=st::Life::alive)return {};
                    const V seen=rootsync::origin(observed->pose);if(!finite(seen))return {};return seen;   // where they say they are: friends are trusted
                };
                const auto& cs=cnr_.snapshot();
                // The key: a free robber picks it up where it lies, and frees everyone by touching the jail.
                if(cnrLaid_)for(st::PlayerId ri=0;ri<st::max_players;++ri){
                    const auto m=cnr_.snapshot().members[ri];if(!m.connected||m.team!=cnr05469::Team::robbers||m.jailed)continue;
                    const auto rp=pos_of(ri);if(static const bool t=std::getenv("S2COOP_TESTCNR")!=nullptr;t&&w.tick%60==0){const auto o=roots_.remote(c,wi,ri,now);std::fprintf(stderr,"[Cops] robber=%u known=%d fresh=%d ready=%d life=%d key=%.0f jail=%.0f\n",unsigned(ri),int(bool(rp)),int(bool(o)),int(w.players[ri].pose_ready),int(w.players[ri].life),rp?norm(*rp-cnrKey_):-1.,rp?norm(*rp-cnrJail_):-1.);}
                    if(!rp)continue;const cnr05469::Peer who{ri,m.generation};
                    if(!cnr_.snapshot().key_owner){if(norm(*rp-cnrKey_)<=230.0)(void)cnr_.observed_key_pickup({who,cs.context,cs.round_id,++cnrSerial_},true);}
                    else if(*cnr_.snapshot().key_owner==who&&norm(*rp-cnrJail_)<=230.0)(void)cnr_.observed_rescue({who,cs.context,cs.round_id,++cnrSerial_},true);
                }
            }
            if(cnr_.snapshot().revision!=lastCnrRev_||w.tick-lastCnrTick_>=15)broadcast_cnr();
        }else if(cnr_.snapshot().revision!=lastCnrRev_){
            broadcast_cnr();
        }
        return true;
    }
};
class AuthorityGuest {
    bus::ClientBus network_;st::Replica host_;nb::GuestRoots roots_;nb::Observer observer_;
    slycoop::heroobs05469::MixedGuest heroes_{};
    bool roaming_{};
    bool trace_{},nativeRoots_{},rootTrace_{},requireNewSerial_{},awaitHostEpoch_{},menuOpen_{};
    std::uint32_t localWorld_{},localSerial_{},boundWorld_{},boundSerial_{};std::uint64_t selfReload_{};
    bus::Identity lastIdentity_{};std::uint64_t lastRetry_{},rootTick_{};
    std::uint32_t acknowledged_{};
    std::optional<nb::Input> pending_;std::optional<bool> pendingMenu_;
    std::optional<bus::RejectReason> lastRejection_;
    std::vector<bus::Message> lobbyMessages_;
    std::vector<bus::Message> missionInbox_;
    wr::Inbox worldInbox_;std::vector<bus::Message> shareInbox_;
    std::array<std::optional<TimedSkeleton>,st::max_players> skeletons_{};
    std::uint64_t ownSkelSample_{};
    parity05469::AppearanceRoster appearances_{};
    custom05469::Appearance ownApp_{};
    std::uint32_t ownAppRev_{};
    std::optional<custom05469::Record> pendingApp_{};
    std::uint64_t lastAppRetry_{};
    bool appDirty_{};
    cnr05469::Snapshot cnr_{};
    FrameControls captured_{};bool observed_{},sendingJump_{},lastPhysical_{};
    void clearInput(){lastRetry_=0;acknowledged_=0;pending_.reset();captured_={};observed_=sendingJump_=lastPhysical_=false;}
    void clearReplica(){missionInbox_.clear();shareInbox_.clear();worldInbox_.reset();host_.reset();roots_={};skeletons_={};heroes_.reset();appearances_={};cnr_={};cnr_.revision=0;pendingApp_.reset();lastAppRetry_=0;appDirty_=true;rootTick_=0;clearInput();pendingMenu_=menuOpen_?std::optional<bool>{true}:std::nullopt;}
    bool mapped(std::uint32_t localWorld)const{
        return network_.ready()&&localSerial_&&localWorld_==localWorld&&localWorld&&
            !requireNewSerial_&&!awaitHostEpoch_&&boundSerial_==localSerial_&&boundWorld_==localWorld&&
            nb::play(context(),localWorld)&&lastIdentity_==context().self;
    }
    bool ready(std::uint32_t localWorld) const{
        const auto id=peer();const auto& w=host_.latest();
        if(!mapped(localWorld)||id==0||id>=st::max_players||!w||w->world!=localWorld)return false;
        const auto& p=w->players[id];
        return p.connected&&(p.pose_ready||acknowledged_>0)&&p.life==st::Life::alive&&p.last_sequence!=UINT32_MAX;
    }
    void update_mapping(){
        const auto id=context().self;
        if(!network_.ready()||!id){if(lastIdentity_)clearReplica();lastIdentity_={};return;}
        if(id!=lastIdentity_){
            // A host epoch alone is not proof of our local native reload.
            // Rejoining a new generation may bind an existing scene; a
            // continuing connection must prove a different local serial.
            const bool same= same_connection(id,lastIdentity_);
            if(!same)ownAppRev_=0;
            const bool reloaded=selfReload_&&bus::steady_ms()-selfReload_<20000;selfReload_=0;
            requireNewSerial_=same&&boundSerial_&&!reloaded;   // it reloaded just before the host said so
            if(!requireNewSerial_)boundSerial_=boundWorld_=0;
            awaitHostEpoch_=false;lastIdentity_=id;clearReplica();
        }
        if(!localWorld_||!localSerial_||context().world!=localWorld_)return;
        if(requireNewSerial_){
            if(localSerial_==boundSerial_&&!(roaming_&&localWorld_==boundWorld_))return;   // the host fell while roaming: only their map started again, ours goes on
            requireNewSerial_=false;
        }else if(boundSerial_&&boundSerial_!=localSerial_){
            // This player died, or left the map and came back: the room goes on in the reloaded map.
            clearReplica();selfReload_=bus::steady_ms();
        }
        if(awaitHostEpoch_)return;
        boundSerial_=localSerial_;boundWorld_=localWorld_;
    }
public:
    void trace(bool v){trace_=v;}
    void native_roots(bool enabled,bool log){nativeRoots_=enabled;rootTrace_=log;}
    const bus::SessionContext& context()const{return network_.context();}
    std::vector<bus::Message> take_mission(){return std::exchange(missionInbox_,{});}
    bool admitted()const{return network_.ready()&&bool(context().self);}
    bool hero_frame(const slycoop::heroobs05469::Visual& v,const slycoop::parity05469::RigFrame& f,const slycoop::heroobs05469::VisibilityFrame& a){
        namespace ho=slycoop::heroobs05469;
        if(!mapped(localWorld_)||!ho::pair_matches(v,f)||!ho::visibility_matches(v,f,a)||!ho::scope_visibility(context(),a)||f.frame.slot!=context().self.slot)return false;
        const auto pose=ho::encode_visual(v),skel=slycoop::parity05469::encode_rig(f),vis=ho::encode_visibility(a);
        return !pose.empty()&&!skel.empty()&&!vis.empty()&&network_.send(bus::Channel::pose,pose)&&network_.send(bus::Channel::pose,skel)&&network_.send(bus::Channel::pose,vis);
    }
    std::optional<slycoop::heroobs05469::CompleteVisual> hero_peer(st::PlayerId i)const{return mapped(localWorld_)?heroes_.remote(context(),i,bus::steady_ms()):std::nullopt;}
    wr::Batch world_messages(){return worldInbox_.take(context(),mapped(localWorld_)&&wr::observe_enabled());}
    std::vector<bus::Message> take_share(){return std::exchange(shareInbox_,{});}
    bool share_send(std::span<const std::uint8_t> b){return share::enabled()&&!b.empty()&&mapped(localWorld_)&&(context().peers[0].capabilities&bus::world)&&network_.send(bus::Channel::objects,b);}
    bool share_ready(std::uint32_t w,std::uint32_t serial)const{return serial&&localSerial_==serial&&mapped(w);}
    bool outside()const{return network_.ready()&&bool(context().self)&&localWorld_&&localSerial_&&!mapped(localWorld_);}
    bool request_world(std::span<const std::uint8_t> bytes){
        return wr::observe_enabled()&&mapped(localWorld_)&&wr::guest_send(context(),bytes)&&network_.send(bus::Channel::objects,bytes);
    }
    bool mission_send(std::span<const std::uint8_t> b){return jobs12::mutation_enabled()&&b.size()<=4096&&admitted()&&parity05469::all(context(),bus::mission,2)&&network_.send(bus::Channel::mission,b);}
    void roaming(bool yes){roaming_=yes;}   // no mission runs, here or at the host
    void local_world(std::uint32_t world,std::uint32_t serial){
        localWorld_=world;localSerial_=serial;update_mapping();
    }
    std::optional<rootsync::Root> visual_root(st::PlayerId i)const{
        if(!mapped(localWorld_)||!host_.latest())return {};
        const auto r=roots_.remote(context(),localWorld_,i,bus::steady_ms());
        return r?std::optional<rootsync::Root>{visual(*r)}:std::nullopt;
    }
    void reset_roots(){roots_={};rootTick_=0;}
    bool connect(std::string room,std::string ip,std::uint16_t port,bool privateOptIn=false){
        network_.close();lastIdentity_={};boundSerial_=boundWorld_=0;requireNewSerial_=awaitHostEpoch_=false;clearReplica();
        menuOpen_=false;pendingMenu_.reset();lastRejection_.reset();lobbyMessages_.clear();
        return nativeRoots_&&bus::valid_endpoint_ip(ip,privateOptIn)&&network_.connect(room+"-BUS",port,bus_config(),ip,privateOptIn);
    }
    void close(){
        network_.close();lastIdentity_={};boundSerial_=boundWorld_=0;requireNewSerial_=awaitHostEpoch_=false;clearReplica();
        menuOpen_=false;pendingMenu_.reset();lastRejection_.reset();lobbyMessages_.clear();skeletons_={};appearances_={};cnr_={};
    }
    bool set_local_appearance(const custom05469::Appearance& a) {
        if (!parity05469::all(context(),parity05469::surface_caps) || !default_custom_catalog().resolve(a)) return false;
        ownApp_ = a;
        appDirty_ = true;
        // Preserve the immutable pending proposal until authoritative self echo.
        return true;
    }
    std::optional<custom05469::Record> peer_appearance_record(st::PlayerId i) const {
        return appearances_.latest(context(),i);
    }
    std::optional<custom05469::Appearance> peer_appearance(st::PlayerId i) const {
        if(auto r=peer_appearance_record(i))return r->appearance;
        return {};
    }
    bool cnr_request_team(cnr05469::Team t) {
        if (!admitted()||!parity05469::all(context(),parity05469::proximity_caps,2)) return false;
        auto bytes = cnr05469::bus::encode_team_request(t);
        return !bytes.empty() && network_.send(bus::Channel::mode, bytes);
    }
    const cnr05469::Snapshot& cnr_snapshot() const { return cnr_; }
    bool send_local_skeleton(std::uint32_t localWorld, skel05469::SkeletonFrame frame) {
        if (!mapped(localWorld) || !host_.latest()) return false;
        const auto id = peer();
        if (!id || id >= st::max_players) return false;
        frame.slot = id;
        frame.generation = context().self.generation;
        frame.world = localWorld;
        frame.sample = ++ownSkelSample_;
        const auto bytes = skel05469::encode(frame);
        if (bytes.empty()) return false;
        return network_.send(bus::Channel::pose, bytes);
    }
    std::optional<skel05469::SkeletonFrame> peer_skeleton(st::PlayerId i) const {
        if (!mapped(localWorld_) || !host_.latest() || i >= st::max_players || i == peer()) return std::nullopt;
        const auto& s = skeletons_[i];
        const auto now = bus::steady_ms();
        if (!s || !context().peers[i] || s->frame.generation != context().peers[i].identity.generation ||
            s->frame.world != localWorld_ || now < s->at_ms || now - s->at_ms >= skeleton_lease_ms) return std::nullopt;
        return s->frame;
    }
    bool terminal() const { return network_.terminal(); }
    std::optional<bus::RejectReason> rejection() const { return lastRejection_; }
    // Why this guest is not playing in the room yet, for the log. Empty: it is.
    std::string waiting()const{
        if(mapped(localWorld_))return {};
        if(!admitted())return std::string(network_.terminal()?"refused, reason ":"connecting, last problem ")+std::to_string(lastRejection_?int(*lastRejection_):0);
        if(!localWorld_)return "own map loading";
        if(context().world!=localWorld_)return "other map: host "+std::to_string(context().world)+", here "+std::to_string(localWorld_);
        return std::string("same map, not bound: need_new=")+std::to_string(int(requireNewSerial_))+" bound="+std::to_string(boundSerial_)+" local="+std::to_string(localSerial_)+" epoch="+std::to_string(context().self.world_epoch);
    }
    std::vector<bus::Message> take_lobby_messages(){
        auto out=std::move(lobbyMessages_);lobbyMessages_.clear();return out;
    }
    bool connect_loopback(std::string room,std::uint16_t port){return connect(std::move(room),"127.0.0.1",port);}
    bool local_menu(bool open){
        if(!mapped(localWorld_)){if(!open){menuOpen_=false;pendingMenu_.reset();reset_capture();}return !open;}
        const auto bytes=menu_frame(open);
        if(!network_.send(bus::Channel::input,bytes)){
            if(!open){menuOpen_=false;pendingMenu_=false;reset_capture();return true;}
            return false;
        }
        pendingMenu_.reset();menuOpen_=open;reset_capture();
        if(open)(void)neutralize(localWorld_);
        return true;
    }
    void poll(){
        auto incoming=network_.poll();update_mapping();
        appearances_.align(context());
        if(!cnr_scope(context(),cnr_)){cnr_={};cnr_.revision=0;}
        for(const auto& e:incoming.events){
            if(e.kind==bus::EventKind::ready)lastRejection_.reset();
            else if(e.kind==bus::EventKind::rejected)lastRejection_=e.reason;
            else if(e.kind==bus::EventKind::disconnected&&!lastRejection_)lastRejection_=bus::RejectReason::transport;
        }
        for(const auto& m:incoming.messages){
            if(m.channel==bus::Channel::mission&&m.from.slot==0){if(jobs12::observe_enabled()&&missionInbox_.size()<64&&m.data.size()<=4096&&mapped(localWorld_)&&parity05469::all(context(),bus::mission,2)&&parity05469::source(context(),m,bus::Channel::mission))missionInbox_.push_back(m);}
            else if(m.channel==bus::Channel::lobby&&m.from.slot==0&&lobbyMessages_.size()<16)lobbyMessages_.push_back(m);
            else if(m.channel==bus::Channel::appearance){
                (void)appearances_.accept_host(context(),m,default_custom_catalog());
            }else if(m.channel==bus::Channel::mode&&m.from.slot==0&&
                     parity05469::all(context(),parity05469::proximity_caps,2)&&parity05469::source(context(),m,bus::Channel::mode)){
                if(auto snap=cnr05469::bus::decode_snapshot(m.data);snap&&cnr_scope(context(),*snap)&&snap->revision>cnr_.revision){
                    cnr_=std::move(*snap);
                }
            }
        }
        if(admitted()&&parity05469::all(context(),parity05469::surface_caps)&&context().self.generation){
            if(auto accepted=peer_appearance_record(context().self.slot);accepted&&accepted->revision>=ownAppRev_){
                ownAppRev_=accepted->revision;
                // After a scope change the host may already hold a newer accepted revision.
                // Rebase a superseded pending proposal without sending altered bytes at its revision.
                if(!pendingApp_||accepted->revision>=pendingApp_->revision){
                    pendingApp_.reset();lastAppRetry_=0;appDirty_=accepted->appearance!=ownApp_;
                }
            }
            if(!pendingApp_&&appDirty_&&ownAppRev_<UINT32_MAX){
                pendingApp_=custom05469::Record{context().self.generation,ownAppRev_+1,ownApp_};lastAppRetry_=0;
            }
            const auto now=bus::steady_ms();
            if(pendingApp_&&(!lastAppRetry_||now<lastAppRetry_||now-lastAppRetry_>=250)){
                if(auto w=custom05469::encode(*pendingApp_);w&&network_.send(bus::Channel::appearance,*w))lastAppRetry_=now;
            }
        }
        if(!mapped(localWorld_))return;
        if(pendingMenu_){
            const auto frame=menu_frame(*pendingMenu_);
            if(network_.send(bus::Channel::input,frame))pendingMenu_.reset();
        }
        for(const auto& m:incoming.messages){
            if(m.from.slot!=0||!nb::source(context(),m,m.channel,localWorld_))continue;
            if(m.channel==bus::Channel::objects&&share::family(m.data)){if(share::enabled()&&shareInbox_.size()<256)shareInbox_.push_back(m);continue;}
            if(m.channel==bus::Channel::objects){(void)worldInbox_.push(context(),mapped(localWorld_)&&wr::observe_enabled(),m);continue;}
            if(m.channel==bus::Channel::pose){
                namespace ho=slycoop::heroobs05469;const auto now=bus::steady_ms();
                if(ho::is_roster(m.data)){(void)heroes_.receive_roster(context(),m,now);continue;}
                if(ho::is_rig(m.data)){(void)heroes_.receive_rig(context(),m,now);continue;}
                if(ho::is_visibility(m.data)){(void)heroes_.receive_visibility(context(),m,now);continue;}
                if(skel05469::is_magic(m.data)){
                    auto pkt=skel05469::decode(m.data);
                    if(!pkt||pkt->world!=localWorld_||pkt->slot>=st::max_players||pkt->slot==peer()||
                       !context().peers[pkt->slot]||pkt->generation!=context().peers[pkt->slot].identity.generation)continue;
                    if(skeletons_[pkt->slot]&&skeletons_[pkt->slot]->frame.generation==pkt->generation&&
                       skeletons_[pkt->slot]->frame.sample>=pkt->sample)continue;
                    skeletons_[pkt->slot]=TimedSkeleton{std::move(*pkt),bus::steady_ms()};
                    continue;
                }
                (void)roots_.accept(context(),m,localWorld_,bus::steady_ms());
            }else if(m.channel==bus::Channel::input){
                if(auto receipt=nb::receive_ack(context(),m,localWorld_)){
                    if(pending_&&receipt->command==pending_->command){
                        acknowledged_=receipt->command;pending_.reset();
                    }
                }else if(auto snapshot=canonical_snapshot(context(),m,localWorld_)){
                    (void)host_.accept(std::move(*snapshot));
                }
            }
        }
        // TCP replay is bounded by monotonic wall time, not frozen simulation tick.
        // The host ACKs/discards any input while suspended or locally fenced.
        if(pending_&&bus::steady_ms()-lastRetry_>=100){
            const auto bytes=nb::encode(*pending_);
            if(!bytes.empty()&&network_.send(bus::Channel::input,bytes))lastRetry_=bus::steady_ms();
        }
    }
    st::PlayerId peer() const {return admitted()?context().self.slot:st::no_player;}
    const std::optional<st::Snapshot>& snapshot() const {return host_.latest();}
    bool eligible(std::uint32_t localWorld) const{return ready(localWorld);}
    bool send_native(std::uint32_t localWorld,const st::Pose& local){
        if(!mapped(localWorld)||!host_.latest()||!nativeRoots_||!nb::valid_pose(local))return false;
        const auto& w=*host_.latest();const auto id=peer();
        if(!id||id>=st::max_players||!w.players[id].connected||w.players[id].life!=st::Life::alive||w.tick<=rootTick_)return false;
        const auto a=observer_.sample(context(),localWorld,local);if(!a)return false;
        const auto bytes=nb::encode(*a);if(bytes.empty()||!network_.send(bus::Channel::pose,bytes))return false;
        rootTick_=w.tick;
        if(rootTrace_)std::fprintf(stderr,"[Native roots] source role=guest slot=%u world=%u context=%u gen=%u sample=%llu pose=(%d,%d,%d)\n",
            unsigned(id),localWorld,w.context,context().self.generation,static_cast<unsigned long long>(a->sample),
            a->pose.x_mm,a->pose.y_mm,a->pose.z_mm);
        return true;
    }
    bool observe(std::uint32_t localWorld,st::Controls c){
        if(!ready(localWorld)||!nb::valid_controls(c))return false;
        if(menuOpen_)c={};
        captured_.observe(c);observed_=true;
        const bool held=(c.buttons&jump)!=0;
        if(trace_&&held!=lastPhysical_)std::fprintf(stderr,"[Open motor] guest jump observed tick=%llu down=%d pending=%u\n",
            static_cast<unsigned long long>(host_.latest()->tick),int(held),pending_?pending_->command:0u);
        lastPhysical_=held;return true;
    }
    void reset_capture(){captured_={};observed_=lastPhysical_=false;}
    bool neutralize(std::uint32_t localWorld){reset_capture();return observe(localWorld,{})&&flush(localWorld);}
    bool flush(std::uint32_t localWorld){
        if(!ready(localWorld)||!observed_)return false;
        const auto tick=host_.latest()->tick;const auto now=bus::steady_ms();
        if(pending_&&now-lastRetry_<100)return true;
        const bool fresh=!pending_;
        if(fresh){
            if(acknowledged_==UINT32_MAX)return false;
            pending_=nb::Input{acknowledged_+1,captured_.take()};
        }
        const bool held=(pending_->held.buttons&jump)!=0;
        const auto bytes=nb::encode(*pending_);const bool sent=!bytes.empty()&&network_.send(bus::Channel::input,bytes);
        if(trace_&&fresh&&held!=sendingJump_)std::fprintf(stderr,
            "[Open motor] guest jump send seq=%u tick=%llu down=%d queued=%d\n",
            pending_->command,static_cast<unsigned long long>(tick),int(held),int(sent));
        if(sent){lastRetry_=now;sendingJump_=held;}
        return sent;
    }
    bool input(std::uint32_t localWorld,st::Controls c){return observe(localWorld,c)&&flush(localWorld);}
};
}
