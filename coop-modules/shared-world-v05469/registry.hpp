// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original shared-world registry for the unified host-authoritative SessionBus.
// Game-thread only; no pointers, engine layouts or proprietary wire data in these state types.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace opensly::sharedworld {
using U8=std::uint8_t;using U16=std::uint16_t;using U32=std::uint32_t;using U64=std::uint64_t;
inline constexpr std::size_t max_records=256,max_peers=8,max_contacts_per_action=16;
struct Context {
    U64 session{};U32 world_epoch{},world{};
    bool valid()const{return session&&world_epoch&&world&&world<=65535;}
    bool operator==(const Context&)const=default;
};
struct Peer {
    U8 slot{255};U32 generation{};
    bool valid()const{return slot<max_peers&&generation;}
    bool operator==(const Peer&)const=default;
};
enum class Kind:U8 {pickup=1,pocket=2,guard=3,mechanism=4};
enum class Life:U8 {present=1,consumed=2,despawned=3};
enum class Intent:U8 {collect=1,steal=2,hit=3,interact=4};
enum class Change:U8 {observation=0,collect=1,steal=2,hit=3,interact=4};
struct Key {
    U32 oid{},spawn{};Kind kind{};
    bool valid()const{return oid<=0x7fffffffu&&spawn&&kind>=Kind::pickup&&kind<=Kind::mechanism;}
    auto lineage()const{return std::tuple{oid,kind};}
    bool operator==(const Key&)const=default;
};
struct Record {
    Key key{};Life life{};U32 host_generation{}; // single writer and guard AI owner = slot 0
    U16 stock{}; // 0..1 ordinary pickup; 0..32 pocket prizes
    U16 hp{},max_hp{}; // 0,0 = guard's native health unknown
    std::int16_t mode{};U64 state_mask{}; // host-observed state; opaque to wire recipient
    bool valid()const{
        if(!key.valid()||!host_generation||life<Life::present||life>Life::despawned)return false;
        switch(key.kind){
        case Kind::pickup:
            return stock<=1&&!hp&&!max_hp&&!mode&&!state_mask&&
                (life==Life::present?stock==1:stock==0);
        case Kind::pocket:
            return stock<=32&&!hp&&!max_hp&&!mode&&!state_mask&&
                (life==Life::present?stock>0:stock==0);
        case Kind::guard:
            return life!=Life::consumed&&!stock&&max_hp<=10000&&hp<=max_hp;
        case Kind::mechanism:
            return life!=Life::consumed&&!stock&&!hp&&!max_hp;
        }
        return false;
    }
    bool operator==(const Record&)const=default;
};
struct Snapshot {
    Context context;U64 revision{};U32 host_generation{};std::vector<Record> records;
    bool valid()const{
        if(!context.valid()||!revision||!host_generation||records.size()>max_records)return false;
        for(std::size_t i=0;i<records.size();++i)
            if(!records[i].valid()||records[i].host_generation!=host_generation||
                (i&&!(records[i-1].key.lineage()<records[i].key.lineage())))return false;
        return true;
    }
    bool operator==(const Snapshot&)const=default;
};
struct Request {
    Context context;Key target;Intent action{};
    bool valid()const{return context.valid()&&target.valid()&&action>=Intent::collect&&action<=Intent::interact;}
    bool operator==(const Request&)const=default;
};
// Never decode/encode a NativeProof. It is created ONLY by a local host simulation validator.
struct NativeProof {
    Context context;Peer actor;Key target;Intent action{};U64 stamp{};
    bool valid()const{return actor.valid()&&Request{context,target,action}.valid()&&stamp;}
    bool operator==(const NativeProof&)const=default;
};
enum class CommitStatus {applied,no_effect,uncertain};
struct NativeCommit {CommitStatus status{CommitStatus::no_effect};Record actual{};};
class NativeValidator {
public:
    virtual ~NativeValidator()=default;
    // Read-only: prove native contact/eligibility and stamp actual host-side action occurrence.
    // Stamp is monotonic per peer per world epoch. Same stamp can legitimately contact different targets once.
    virtual std::optional<NativeProof> validate(const Request&,Peer,const Record&) noexcept=0;
    // Only after registry has reserved (actor,stamp,target,intent); recheck the native witness before effects.
    // If native mutation may have happened but result can't be verified, return uncertain, never retry blindly.
    virtual NativeCommit commit(const NativeProof&,const Record&) noexcept=0;
};
struct Event {
    Context context;U64 revision{};U32 host_generation{};Change change{};
    Peer actor{};U64 proof_stamp{};Record actual{};
    bool valid()const {
        if(!context.valid()||!revision||!host_generation||!actual.valid()||actual.host_generation!=host_generation||
            static_cast<U8>(change)>4u)return false;
        if(!actor.valid()|| (actor.slot==0&&actor.generation!=host_generation))return false;
        if(change==Change::observation)return actor.slot==0&&!proof_stamp;
        if(!proof_stamp)return false;
        return (change==Change::collect&&actual.key.kind==Kind::pickup)||
               (change==Change::steal&&actual.key.kind==Kind::pocket)||
               (change==Change::hit&&actual.key.kind==Kind::guard)||
               (change==Change::interact&&actual.key.kind==Kind::mechanism);
    }
    bool operator==(const Event&)const=default;
};
enum class Result {applied,unchanged,duplicate,wrong_context,wrong_peer,stale_sequence,unavailable,
    invalid,denied,native_uncertain,capacity,blocked};

inline bool action_allowed(Intent a,const Record& r){
    if(r.life!=Life::present)return false;
    return (a==Intent::collect&&r.key.kind==Kind::pickup&&r.stock==1)||
           (a==Intent::steal&&r.key.kind==Kind::pocket&&r.stock>0)||
           (a==Intent::hit&&r.key.kind==Kind::guard&&r.max_hp&&r.hp>0)||
           (a==Intent::interact&&r.key.kind==Kind::mechanism);
}
inline bool progress_same_spawn(const Record& before,const Record& after){
    if(before.key!=after.key||before.host_generation!=after.host_generation||!after.valid())return false;
    // Tombstones cannot resurrect. A distinct native spawn must have a new generation issued by the host.
    if(before.life!=Life::present&&after.life==Life::present)return false;
    if((before.key.kind==Kind::pickup||before.key.kind==Kind::pocket)&&after.stock>before.stock)return false;
    if(before.life==Life::despawned&&after.life!=Life::despawned)return false;
    return true;
}
inline bool committed(Intent action,const Record& before,const Record& after){
    if(!action_allowed(action,before)||!progress_same_spawn(before,after)||before==after)return false;
    switch(action){
    case Intent::collect: return after.stock==0&&after.life==Life::consumed;
    case Intent::steal: return after.stock+1==before.stock&&after.life==(after.stock?Life::present:Life::consumed);
    case Intent::hit: return after.max_hp==before.max_hp&&after.hp<before.hp;
    case Intent::interact:return after.key.kind==Kind::mechanism; // host-confirmed state transition only
    }
    return false;
}
inline auto lineage_place(std::vector<Record>& v,Key k){return std::lower_bound(v.begin(),v.end(),k.lineage(),[](const Record& r,const auto& id){return r.key.lineage()<id;});}
inline auto lineage_place(const std::vector<Record>& v,Key k){return std::lower_bound(v.begin(),v.end(),k.lineage(),[](const Record& r,const auto& id){return r.key.lineage()<id;});}

class HostRegistry {
    struct Seen {Key key;Intent intent;bool operator==(const Seen&)const=default;};
    struct Player {
        U32 generation{},floor{};bool connected{};
        U64 last_request{},last_proof{};std::vector<Seen> seen;
    };
    Snapshot state_{};std::array<Player,max_peers> peers_{};
    std::optional<Event> last_event_;
    std::optional<Key> native_uncertain_;
    bool running_callback_{};
    bool can_change()const{return state_.valid()&&state_.revision<std::numeric_limits<U64>::max()&&!running_callback_;}
    bool member(Peer p)const{return p.valid()&&peers_[p.slot].connected&&peers_[p.slot].generation==p.generation;}
    void publish(Record& dest,const Record& next,Change action,Peer actor,U64 stamp=0){
        dest=next;++state_.revision;last_event_=Event{state_.context,state_.revision,state_.host_generation,action,actor,stamp,next};
    }
    bool proof_seen(const NativeProof& p){
        auto& pl=peers_[p.actor.slot];
        if(p.stamp<pl.last_proof)return true;
        if(p.stamp>pl.last_proof){pl.last_proof=p.stamp;pl.seen.clear();}
        Seen hit{p.target,p.action};
        if(pl.seen.size()>=max_contacts_per_action||std::find(pl.seen.begin(),pl.seen.end(),hit)!=pl.seen.end())return true;
        pl.seen.push_back(hit);return false;
    }
    class ScopedCallback {
        bool& b_;
    public:
        explicit ScopedCallback(bool& b):b_(b){b_=true;}
        ~ScopedCallback(){b_=false;}
    };
    Result resolve(Peer p,const Request& q,NativeValidator& native){
        if(!can_change())return Result::blocked;
        if(native_uncertain_)return Result::blocked;
        auto at=lineage_place(state_.records,q.target);
        if(at==state_.records.end()||at->key!=q.target||!action_allowed(q.action,*at))return Result::unavailable;
        auto old=*at;std::optional<NativeProof> proof;
        {ScopedCallback cb(running_callback_);proof=native.validate(q,p,old);}
        if(!proof||!proof->valid()||proof->actor!=p||proof->context!=q.context||proof->target!=q.target||proof->action!=q.action)return Result::denied;
        if(proof_seen(*proof))return Result::duplicate;
        NativeCommit out;
        {ScopedCallback cb(running_callback_);out=native.commit(*proof,old);}
        if(out.status==CommitStatus::no_effect)return Result::denied;
        if(out.status!=CommitStatus::applied||!committed(q.action,old,out.actual)){
            native_uncertain_=q.target;return Result::native_uncertain;
        }
        publish(*at,out.actual,static_cast<Change>(q.action),p,proof->stamp);
        return Result::applied;
    }
public:
    const Snapshot& snapshot()const{return state_;}
    const std::optional<Event>& last_event()const{return last_event_;}
    const std::optional<Key>& needs_native_refresh()const{return native_uncertain_;}
    bool start(Context c,U32 hostGeneration){
        if(running_callback_||!c.valid()||!hostGeneration)return false;
        // Exact context re-start never erases tombstones; stale or mismatched world epoch rejected.
        if(state_.context.session==c.session&&state_.context.valid()){
            if(c==state_.context)return state_.host_generation==hostGeneration;
            if(c.world_epoch<=state_.context.world_epoch)return false;
        }
        state_={c,1,hostGeneration,{}};peers_={};
        auto& host=peers_[0];host.connected=true;host.generation=host.floor=hostGeneration;
        native_uncertain_.reset();last_event_.reset();return true;
    }
    bool set_peer(Peer p,bool connected){
        if(running_callback_||!state_.valid()||!p.valid())return false;
        if(p.slot==0)return connected&&p.generation==state_.host_generation;
        auto& q=peers_[p.slot];
        if(!connected){if(q.connected&&q.generation==p.generation){q.connected=false;return true;}return false;}
        if(q.connected&&q.generation==p.generation)return true;
        if(p.generation<=q.floor)return false;
        q={};q.connected=true;q.generation=q.floor=p.generation;return true;
    }
    bool known(Peer p)const{return member(p);}
    std::optional<Peer> connected_peer(U8 slot)const{return slot<max_peers&&peers_[slot].connected?std::optional<Peer>{Peer{slot,peers_[slot].generation}}:std::nullopt;}
    // Host-native registration. Caller supplies a *new authored instance* or existing absolute load.
    // The host allocates spawn generation, never a request. At capacity refuse; don't evict tombstones.
    std::optional<Key> spawn(U32 oid,Kind kind,Life life,U16 stock=0,U16 hp=0,U16 maxhp=0,
                              std::int16_t mode=0,U64 mask=0){
        if(!can_change()||native_uncertain_)return {};
        Record r{{oid,1,kind},life,state_.host_generation,stock,hp,maxhp,mode,mask};
        auto it=lineage_place(state_.records,r.key);const bool exists=it!=state_.records.end()&&it->key.lineage()==r.key.lineage();
        if(exists){if(it->life==Life::present||it->key.spawn==std::numeric_limits<U32>::max())return {};r.key.spawn=it->key.spawn+1;}
        else if(state_.records.size()>=max_records)return {};
        if(!r.valid())return {};
        if(!exists)it=state_.records.insert(it,r);
        publish(*it,r,Change::observation,{0,state_.host_generation});return r.key;
    }
    const Record* find(Key k)const {
        auto i=lineage_place(state_.records,k);return i!=state_.records.end()&&i->key==k?&*i:nullptr;
    }
    const Record* lineage(U32 oid,Kind kind)const{
        Key k{oid,1,kind};auto i=lineage_place(state_.records,k);
        return i!=state_.records.end()&&i->key.lineage()==k.lineage()?&*i:nullptr;
    }
    // Host observation is absolute, not a second gameplay event (e.g. original local player already got bottle).
    Result observe(const Record& r){
        if(!can_change()||(native_uncertain_&&*native_uncertain_!=r.key))return Result::blocked;
        auto i=lineage_place(state_.records,r.key);if(i==state_.records.end()||!progress_same_spawn(*i,r))return Result::invalid;
        if(native_uncertain_&&*native_uncertain_==r.key)native_uncertain_.reset();
        if(*i==r)return Result::unchanged;
        publish(*i,r,Change::observation,{0,state_.host_generation});return Result::applied;
    }
    Result request(Peer from,U64 authenticated_sequence,const Request& q,NativeValidator& native){
        if(running_callback_||!state_.valid())return Result::blocked;
        if(!q.valid())return Result::invalid;
        if(q.context!=state_.context)return Result::wrong_context;
        if(!member(from)||from.slot==0)return Result::wrong_peer;
        if(!authenticated_sequence)return Result::invalid;
        auto& p=peers_[from.slot];if(authenticated_sequence<=p.last_request)return authenticated_sequence==p.last_request?Result::duplicate:Result::stale_sequence;
        p.last_request=authenticated_sequence;
        return resolve(from,q,native);
    }
    // Native host loop may detect contact directly without a guest request. No separate wire operation.
    Result local_contact(Peer actor,const Request& q,NativeValidator& native){
        if(running_callback_||!state_.valid())return Result::blocked;
        if(!q.valid())return Result::invalid;
        if(q.context!=state_.context)return Result::wrong_context;
        if(!member(actor))return Result::wrong_peer;
        return resolve(actor,q,native);
    }
    bool ai_owner(Key key,Peer candidate)const{
        const auto* r=find(key);return r&&r->key.kind==Kind::guard&&r->life==Life::present&&
            (!r->max_hp||r->hp>0)&&candidate.slot==0&&candidate.generation==r->host_generation&&member(candidate);
    }
};
}
