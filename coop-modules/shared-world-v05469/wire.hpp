// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "registry.hpp"
#include <bit>
#include <span>

namespace opensly::sharedworld::wire {
using Bytes=std::vector<U8>;
inline constexpr U8 channel=7,request_type=1,snapshot_type=2,event_type=3,refresh_type=4;
inline constexpr std::size_t key_bytes=9,record_bytes=30,context_bytes=16;
inline Bytes head(U8 t){return {'S','W','O',1,t};}
inline void b(Bytes& out,U8 v){out.push_back(v);}
inline void w(Bytes& out,U16 v){b(out,U8(v>>8));b(out,U8(v));}
inline void d(Bytes& out,U32 v){w(out,U16(v>>16));w(out,U16(v));}
inline void q(Bytes& out,U64 v){d(out,U32(v>>32));d(out,U32(v));}
struct Reader {
    std::span<const U8> bytes;std::size_t at{};
    U8 b(){return bytes[at++];}
    U16 w(){U16 a=b();return U16(a*256+b());}
    U32 d(){U32 a=w();return (a<<16)|w();}
    U64 q(){U64 a=d();return (a<<32)|d();}
};
inline U8 type(std::span<const U8> bytes){
    return bytes.size()>=5&&bytes[0]=='S'&&bytes[1]=='W'&&bytes[2]=='O'&&bytes[3]==1?bytes[4]:0;
}
inline void context(Bytes& bytes,const Context& c){q(bytes,c.session);d(bytes,c.world_epoch);d(bytes,c.world);}
inline Context context(Reader& r){return {r.q(),r.d(),r.d()};}
inline void key(Bytes& bytes,const Key& k){d(bytes,k.oid);d(bytes,k.spawn);b(bytes,U8(k.kind));}
inline Key key(Reader& r){return {r.d(),r.d(),static_cast<Kind>(r.b())};}
inline void record(Bytes& bytes,const Record& r){
    key(bytes,r.key);b(bytes,U8(r.life));d(bytes,r.host_generation);
    w(bytes,r.stock);w(bytes,r.hp);w(bytes,r.max_hp);w(bytes,std::bit_cast<U16>(r.mode));q(bytes,r.state_mask);
}
inline Record record(Reader& r){
    Record v;v.key=key(r);v.life=static_cast<Life>(r.b());v.host_generation=r.d();v.stock=r.w();v.hp=r.w();
    v.max_hp=r.w();v.mode=std::bit_cast<std::int16_t>(r.w());v.state_mask=r.q();return v;
}
inline Bytes encode(const Request& r){
    if(!r.valid())return {};
    auto bytes=head(request_type);context(bytes,r.context);key(bytes,r.target);b(bytes,U8(r.action));return bytes;
}
inline std::optional<Request> request(std::span<const U8> bytes){
    if(type(bytes)!=request_type||bytes.size()!=5+context_bytes+key_bytes+1)return {};
    Reader r{bytes,5};Request v{context(r),key(r),static_cast<Intent>(r.b())};return v.valid()?std::optional<Request>{v}:std::nullopt;
}
inline Bytes encode(const Snapshot& s){
    if(!s.valid())return {};
    auto bytes=head(snapshot_type);context(bytes,s.context);q(bytes,s.revision);d(bytes,s.host_generation);w(bytes,U16(s.records.size()));
    for(const auto& r:s.records)record(bytes,r);
    return bytes;
}
inline std::optional<Snapshot> snapshot(std::span<const U8> bytes){
    constexpr std::size_t header=5+16+8+4+2;
    if(type(bytes)!=snapshot_type||bytes.size()<header)return {};
    Reader r{bytes,5};Snapshot s;s.context=context(r);s.revision=r.q();s.host_generation=r.d();const auto n=r.w();
    if(n>max_records||bytes.size()!=header+record_bytes*n)return {};
    s.records.reserve(n);for(unsigned i=0;i<n;++i)s.records.push_back(record(r));
    return s.valid()?std::optional<Snapshot>{std::move(s)}:std::nullopt;
}
inline Bytes encode(const Event& e){
    if(!e.valid())return {};
    auto bytes=head(event_type);context(bytes,e.context);q(bytes,e.revision);d(bytes,e.host_generation);b(bytes,U8(e.change));
    b(bytes,e.actor.slot);d(bytes,e.actor.generation);q(bytes,e.proof_stamp);record(bytes,e.actual);return bytes;
}
inline std::optional<Event> event(std::span<const U8> bytes){
    constexpr std::size_t expected=5+16+8+4+1+1+4+8+record_bytes;
    if(type(bytes)!=event_type||bytes.size()!=expected)return {};
    Reader r{bytes,5};Event e;e.context=context(r);e.revision=r.q();e.host_generation=r.d();e.change=static_cast<Change>(r.b());
    e.actor.slot=r.b();e.actor.generation=r.d();e.proof_stamp=r.q();e.actual=record(r);return e.valid()?std::optional<Event>{e}:std::nullopt;
}
// A refresh asks for the current host snapshot; no state or mutation in its payload.
inline Bytes refresh(const Context& c){if(!c.valid())return {};auto bytes=head(refresh_type);context(bytes,c);return bytes;}
inline std::optional<Context> refresh(std::span<const U8> bytes){
    if(type(bytes)!=refresh_type||bytes.size()!=5+context_bytes)return {};
    Reader r{bytes,5};auto c=context(r);return c.valid()?std::optional<Context>{c}:std::nullopt;
}
}

namespace opensly::sharedworld {
enum class Receipt{accepted,duplicate,wrong_context,invalid,need_snapshot};
class Replica {
    Context context_{};U32 host_generation_{};Peer self_{};
    std::optional<Snapshot> current_;bool need_snapshot_{true};
public:
    bool bind(Context c,U32 hostGeneration){
        if(!c.valid()||!hostGeneration)return false;
        if(context_.valid()&&context_.session==c.session){
            if(c==context_)return hostGeneration==host_generation_;
            if(c.world_epoch<=context_.world_epoch)return false;
        }
        context_=c;host_generation_=hostGeneration;self_={};current_.reset();need_snapshot_=true;return true;
    }
    bool bind_peer(Context c,U32 hostGeneration,Peer self){
        if(!self.valid()||self.slot==0||!bind(c,hostGeneration))return false;
        if(self_!=self){self_=self;current_.reset();need_snapshot_=true;}
        return true;
    }
    void disconnect(){context_={};host_generation_=0;self_={};current_.reset();need_snapshot_=true;}
    bool ready()const{return current_&&!need_snapshot_;}
    bool needs_snapshot()const{return need_snapshot_;}
    const std::optional<Snapshot>& snapshot()const{return current_;}
    const Context& context()const{return context_;}
    U32 host_generation()const{return host_generation_;}
    Receipt accept(Snapshot s){
        if(!s.valid())return Receipt::invalid;
        if(s.context!=context_||s.host_generation!=host_generation_)return Receipt::wrong_context;
        if(current_){
            if(s.revision<current_->revision)return Receipt::duplicate;
            if(s.revision==current_->revision){
                if(s!=*current_)return Receipt::invalid;
                need_snapshot_=false;return Receipt::duplicate;
            }
            // Even complete snapshots may not forget a lineage or regress an already seen spawn generation.
            for(const auto& old:current_->records){
                auto at=lineage_place(s.records,old.key);
                if(at==s.records.end()||at->key.lineage()!=old.key.lineage()||at->key.spawn<old.key.spawn)return Receipt::invalid;
                if(at->key.spawn==old.key.spawn&&!progress_same_spawn(old,*at))return Receipt::invalid;
            }
        }
        current_=std::move(s);need_snapshot_=false;return Receipt::accepted;
    }
    // Return accepted only ONCE for a delta; this is the only place to trigger a one-shot effect.
    // The full snapshot never replays sounds, contacts, pickup credit, or damage.
    Receipt accept(const Event& e){
        if(!e.valid())return Receipt::invalid;
        if(e.context!=context_||e.host_generation!=host_generation_)return Receipt::wrong_context;
        if(current_&&e.revision<=current_->revision)return Receipt::duplicate;
        if(!current_||need_snapshot_||e.revision!=current_->revision+1){need_snapshot_=true;return Receipt::need_snapshot;}
        auto tmp=*current_;auto at=lineage_place(tmp.records,e.actual.key);
        const bool same=at!=tmp.records.end()&&at->key.lineage()==e.actual.key.lineage();
        if(!same){
            if(e.change!=Change::observation||e.actual.key.spawn!=1||tmp.records.size()>=max_records)return Receipt::invalid;
            tmp.records.insert(at,e.actual);
        } else if(at->key.spawn!=e.actual.key.spawn){
            if(e.change!=Change::observation||at->life==Life::present||at->key.spawn==std::numeric_limits<U32>::max()||
               e.actual.key.spawn!=at->key.spawn+1)return Receipt::invalid;
            *at=e.actual;
        }else{
            if(e.change==Change::observation){if(!progress_same_spawn(*at,e.actual))return Receipt::invalid;}
            else if(!committed(static_cast<Intent>(e.change),*at,e.actual))return Receipt::invalid;
            *at=e.actual;
        }
        tmp.revision=e.revision;if(!tmp.valid())return Receipt::invalid;current_=std::move(tmp);return Receipt::accepted;
    }
    // Model ownership decision only; don't suppress native guest AI until its projection and collision paths are validated.
    bool ai_owner(Key key,Peer p)const{
        if(!ready()||p.slot!=0||p.generation!=host_generation_)return false;
        const auto i=lineage_place(current_->records,key);
        return i!=current_->records.end()&&i->key==key&&key.kind==Kind::guard&&i->life==Life::present&&(!i->max_hp||i->hp>0);
    }
};
}
