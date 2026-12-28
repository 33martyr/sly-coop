#pragma once
// Original same-room appearance synchronization for the authoritative movement room.
// No second network/listener, no global player writes, no remote ability selection.
#include "../customization-v05469/appearance.hpp"
#include "coop_state.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace slycoop::select05469 {
namespace ca=slycoop::custom05469;
namespace st=slycoop::state;
using U32=std::uint32_t;
enum class FrameKind:std::uint8_t {proposal=1,authoritative=2};
inline constexpr std::size_t frame_bytes=14+ca::record_bytes;
using Frame=std::array<std::uint8_t,frame_bytes>;
struct Envelope{
    FrameKind kind{};
    std::uint8_t peer{}; // proposal must use sentinel; relay slot assigned by trusted host only
    U32 world{},epoch{};
    ca::Record record{};
};
inline constexpr std::uint8_t proposal_peer=255;
inline bool valid_envelope(const Envelope& z){
    if(!z.world||!z.epoch||!z.record.canonical())return false;
    return (z.kind==FrameKind::proposal&&z.peer==proposal_peer)||
           (z.kind==FrameKind::authoritative&&z.peer<st::max_players);
}
inline std::optional<Frame> encode(const Envelope& z){
    if(!valid_envelope(z))return {};
    const auto body=ca::encode(z.record);if(!body)return {};
    Frame b{};b[0]='S';b[1]='C';b[2]='X';b[3]=1;b[4]=static_cast<std::uint8_t>(z.kind);b[5]=z.peer;
    auto put=[&](unsigned i,U32 n){for(unsigned k=0;k<4;k++)b[i+k]=static_cast<std::uint8_t>(n>>(24-k*8));};
    put(6,z.world);put(10,z.epoch);
    for(std::size_t n=0;n<body->size();n++)b[14+n]=(*body)[n];
    return b;
}
inline std::optional<Envelope> decode(std::span<const std::uint8_t> b){
    if(b.size()!=frame_bytes||b[0]!='S'||b[1]!='C'||b[2]!='X'||b[3]!=1)return {};
    auto u32=[&](unsigned i){U32 n=0;for(unsigned k=0;k<4;k++)n=(n<<8)|b[i+k];return n;};
    auto r=ca::decode(b.subspan(14));if(!r)return {};
    Envelope z{static_cast<FrameKind>(b[4]),b[5],u32(6),u32(10),*r};
    return valid_envelope(z)?std::optional<Envelope>(z):std::nullopt;
}
inline bool is_frame_family(std::span<const std::uint8_t> b){return b.size()>=3&&b[0]=='S'&&b[1]=='C'&&b[2]=='X';}

// Offer ONLY explicitly verified modes in the linked mover AND renderer.
// Native metadata is insufficient evidence; a selectable local guard is not
// automatically a safe co-op mover or drawable actor. R8's actual capability is
// the unmodified stock Sly, no clothing tints or extra asset slots.
inline constexpr std::array<ca::CharacterSpec,1> r8_capability{{{ca::Character::sly,1,0,0}}};
inline ca::Catalog r8_catalog(){return ca::Catalog(r8_capability);}
struct Scope {
    U32 world{},epoch{};
    bool operator==(const Scope&) const=default;
};
class AppearanceState {
    Scope scope_{};
    std::uint64_t last_snapshot_rev_{};
    std::array<U32,st::max_players> live_generations_{};
    ca::ReplicaBook records_;
    bool active_{};
public:
    // Snapshot MUST come from local authoritative HostState, or the guest's
    // validated Replica on its current room socket. This never accepts client snapshots.
    bool align(const st::Snapshot& w){
        if(!w.world||!w.context||!w.revision)return false;
        Scope s{w.world,w.context};
        if(active_){
            if(w.context<scope_.epoch||w.revision<last_snapshot_rev_)return false;
            if(w.context==scope_.epoch&&s!=scope_)return false;
        }
        // Validate first, then commit. Leaving and rejoining a peer in same map
        // requires a greater generation; only a new epoch resets book generations.
        const bool new_scope=!active_||s!=scope_;
        auto book=new_scope?ca::ReplicaBook{}:records_;
        auto live=new_scope?std::array<U32,st::max_players>{}:live_generations_;
        for(unsigned i=0;i<st::max_players;i++){
            const auto& p=w.players[i];
            if(p.connected&&!p.generation)return false;
            const auto want=p.connected?p.generation:0;
            if(want==live[i])continue;
            if(live[i]&&!book.leave(i,live[i]))return false;
            if(want&&!book.join(i,want))return false;
            live[i]=want;
        }
        scope_=s;last_snapshot_rev_=w.revision;records_=book;live_generations_=live;active_=true;return true;
    }
    void reset(){*this=AppearanceState{};}
    Scope scope()const{return scope_;}
    U32 generation(unsigned peer)const{return active_&&peer<live_generations_.size()?live_generations_[peer]:0;}
    bool in_scope(const Envelope& z)const{return active_&&z.world==scope_.world&&z.epoch==scope_.epoch;}
    ca::Decision accept(unsigned peer,const Envelope& z,const ca::Catalog& cap){
        if(!in_scope(z))return ca::Decision::inactive;
        return records_.accept(peer,z.record,cap);
    }
    std::optional<ca::Record> latest(unsigned peer)const{
        if(!generation(peer))return {};
        const auto* r=records_.latest(peer);return r?std::optional<ca::Record>(*r):std::nullopt;
    }
};
class HostAppearance{
    AppearanceState state_;
public:
    bool align(const st::Snapshot& w){return state_.align(w);}
    void reset(){state_.reset();}
    ca::Decision receive(unsigned connection_peer,std::span<const std::uint8_t> data,const ca::Catalog& cap){
        // Socket-assigned peer, never a body field; a guest cannot submit a host relay or choose slot 0.
        const auto e=decode(data);
        if(!e||e->kind!=FrameKind::proposal||connection_peer==0||connection_peer>=st::max_players)return ca::Decision::malformed;
        return state_.accept(connection_peer,*e,cap);
    }
    ca::Decision local(const ca::Record& r,const ca::Catalog& cap){
        auto s=state_.scope();return state_.accept(0,{FrameKind::authoritative,0,s.world,s.epoch,r},cap);
    }
    // Send AFTER the corresponding trusted HostState snapshot, on the same socket.
    // Includes complete states for late joins. Empty/unavailable/disconnected slots omitted.
    std::vector<Frame> frames()const{
        std::vector<Frame> out;out.reserve(st::max_players);auto s=state_.scope();
        for(unsigned p=0;p<st::max_players;++p)if(auto r=state_.latest(p)){
            if(auto b=encode({FrameKind::authoritative,static_cast<std::uint8_t>(p),s.world,s.epoch,*r}))out.push_back(*b);
        }
        return out;
    }
    std::optional<ca::Record> remote(unsigned p)const{return p?state_.latest(p):std::nullopt;}
    U32 generation(unsigned p)const{return state_.generation(p);}
};
class GuestAppearance{
    AppearanceState state_;
    std::uint8_t self_{};
    U32 proposed_rev_{};
public:
    // Self = admitted socket assignment. local_world must already be a verified
    // native world, not a received world request. Suspend whenever not in scope.
    bool align(unsigned admitted_slot,const st::Snapshot& trusted,U32 local_world){
        if(admitted_slot==0||admitted_slot>=st::max_players||!local_world||local_world!=trusted.world){reset();return false;}
        if(self_&&self_!=admitted_slot){reset();return false;}
        auto was=state_.scope();auto gen=state_.generation(admitted_slot);
        if(!state_.align(trusted))return false;
        self_=static_cast<std::uint8_t>(admitted_slot);
        if(was!=state_.scope()||gen!=state_.generation(self_))proposed_rev_=0;
        return state_.generation(self_)!=0;
    }
    void reset(){state_.reset();self_=0;proposed_rev_=0;}
    std::optional<Frame> propose(const ca::Appearance& local,const ca::Catalog& cap){
        // This is a local confirmed choice, not a remote actor spawn or player warp.
        U32 g=state_.generation(self_);auto s=state_.scope();
        if(!self_||!g||!cap.resolve(local)||proposed_rev_==UINT32_MAX)return {};
        U32 rev=proposed_rev_+1;auto b=encode({FrameKind::proposal,proposal_peer,s.world,s.epoch,{g,rev,local}});
        if(b)proposed_rev_=rev;
        return b;
    }
    ca::Decision receive(unsigned source,std::span<const std::uint8_t> data,const ca::Catalog& cap){
        auto e=decode(data);
        if(source||!self_||!e||e->kind!=FrameKind::authoritative)return ca::Decision::malformed;
        // A host echo of own state may be stored for ACK/display only. It never
        // changes the local player; remote() below explicitly excludes that slot.
        return state_.accept(e->peer,*e,cap);
    }
    std::optional<ca::Record> remote(unsigned p)const{return self_&&p!=self_?state_.latest(p):std::nullopt;}
    std::optional<ca::Record> acknowledged()const{return self_?state_.latest(self_):std::nullopt;}
};
} // namespace slycoop::select05469
