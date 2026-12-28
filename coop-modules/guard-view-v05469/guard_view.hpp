// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original read-only guard/pocket view carried on the unified SessionBus objects channel.
// It does NOT apply native AI, damage, scripts, pocket contents, or collision.
#include "../shared-world-v05469/bus_adapter.hpp"
#include "../session-bus-v05469/session_bus.hpp"
#include <bit>
#include <cmath>

namespace opensly::sharedworld::guard_view {
namespace sb=slycoop::bus05469;
inline constexpr std::size_t per_page=64,max_guards=max_records,max_pages=(max_guards+per_page-1)/per_page;
inline constexpr U8 observed=1,active=2,visible=4;
struct Pose {
    U8 flags{};float x{},y{},z{},yaw{};
    bool valid()const{
        if(flags&~U8{7})return false;
        if(!flags)return x==0&&y==0&&z==0&&yaw==0;
        return (flags&observed)&&(flags&active)&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&std::isfinite(yaw)&&
          std::abs(x)<1000000.f&&std::abs(y)<1000000.f&&std::abs(z)<1000000.f&&std::abs(yaw)<=3.141593f;
    }
    bool operator==(const Pose&)const=default;
};
struct Row {
    Record guard;std::optional<Record> pocket;Pose pose;
    bool valid(U32 gen)const{
        if(!guard.valid()||guard.key.kind!=Kind::guard||guard.host_generation!=gen||!pose.valid())return false;
        if(guard.life!=Life::present&&pose.flags)return false;
        if(pocket&&(!pocket->valid()||pocket->key.kind!=Kind::pocket||pocket->host_generation!=gen||
                    pocket->key.oid!=guard.key.oid||(guard.life!=Life::present&&pocket->life==Life::present)))return false;
        return true;
    }
    bool operator==(const Row&)const=default;
};
struct Frame {
    Context context;U32 host_generation{};U64 registry_revision{},sequence{},host_tick{};
    std::vector<Row> rows;
    bool valid()const{
        if(!context.valid()||!host_generation||!registry_revision||!sequence||!host_tick||rows.size()>max_guards)return false;
        for(std::size_t i=0;i<rows.size();++i)
            if(!rows[i].valid(host_generation)||(i&&rows[i-1].guard.key.oid>=rows[i].guard.key.oid))return false;
        return true;
    }
    bool operator==(const Frame&)const=default;
};
inline bool matches(const Frame& f,const Snapshot& snap){
    if(!f.valid()||!snap.valid()||f.context!=snap.context||f.host_generation!=snap.host_generation||
       f.registry_revision>snap.revision)return false;
    std::size_t count=0;for(const auto& r:snap.records)if(r.key.kind==Kind::guard)++count;
    if(count!=f.rows.size())return false;
    for(const auto& row:f.rows){
        auto at=lineage_place(snap.records,row.guard.key);
        if(at==snap.records.end()||*at!=row.guard)return false;
        Key kp{row.guard.key.oid,1,Kind::pocket};auto pocket=lineage_place(snap.records,kp);
        const bool present=pocket!=snap.records.end()&&pocket->key.lineage()==kp.lineage();
        if(present!=row.pocket.has_value()||(present&&*pocket!=*row.pocket))return false;
    }
    return true;
}
inline bool live_host(const sb::SessionContext& c,const Frame& f){
    return c.self&&c.self.slot==0&&c.self.session==f.context.session&&c.self.world_epoch==f.context.world_epoch&&
      c.self.generation==f.host_generation&&c.world==f.context.world&&c.peers[0].identity==c.self&&
      (c.peers[0].capabilities&sb::world);
}
struct Page {
    Context context;U32 host_generation{};U64 registry_revision{},sequence{},host_tick{};
    U16 total{};U8 index{};std::vector<Row> rows;
    static std::size_t pages(std::size_t n){return std::max<std::size_t>(1,(n+per_page-1)/per_page);}
    bool valid()const{
        if(!context.valid()||!host_generation||!registry_revision||!sequence||!host_tick||total>max_guards||index>=pages(total))return false;
        const auto expected=std::min<std::size_t>(per_page,total-std::min<std::size_t>(total,std::size_t(index)*per_page));
        if(rows.size()!=expected)return false;
        for(std::size_t i=0;i<rows.size();++i)
            if(!rows[i].valid(host_generation)||(i&&rows[i-1].guard.key.oid>=rows[i].guard.key.oid))return false;
        return true;
    }
    bool same_frame(const Page& p)const{return context==p.context&&host_generation==p.host_generation&&registry_revision==p.registry_revision&&
        sequence==p.sequence&&host_tick==p.host_tick&&total==p.total;}
    bool operator==(const Page&)const=default;
};
inline std::vector<Page> split(const Frame& f){
    if(!f.valid())return {};
    std::vector<Page> v;
    for(std::size_t i=0;i<Page::pages(f.rows.size());++i){
        const auto a=std::min(f.rows.size(),i*per_page),z=std::min(f.rows.size(),a+per_page);
        v.push_back({f.context,f.host_generation,f.registry_revision,f.sequence,f.host_tick,U16(f.rows.size()),U8(i),{f.rows.begin()+a,f.rows.begin()+z}});
    }
    return v;
}
inline constexpr std::array<U8,5> magic{'S','G','V',1,1};
inline bool family(std::span<const U8> bytes){return bytes.size()>=magic.size()&&std::equal(magic.begin(),magic.end(),bytes.begin());}
inline wire::Bytes encode(const Page& p){
    if(!p.valid())return {};
    wire::Bytes b(magic.begin(),magic.end());wire::context(b,p.context);wire::d(b,p.host_generation);
    wire::q(b,p.registry_revision);wire::q(b,p.sequence);wire::q(b,p.host_tick);wire::w(b,p.total);wire::b(b,p.index);
    wire::b(b,U8(p.rows.size()));
    for(const auto& r:p.rows){
        wire::record(b,r.guard);wire::b(b,U8(r.pocket.has_value()));if(r.pocket)wire::record(b,*r.pocket);
        wire::b(b,r.pose.flags);for(float v:{r.pose.x,r.pose.y,r.pose.z,r.pose.yaw})wire::d(b,std::bit_cast<U32>(v));
    }
    return b.size()<=sb::max_data?b:wire::Bytes{};
}
inline std::optional<Page> decode(std::span<const U8> bytes){
    constexpr std::size_t header=53, min_row=30+1+1+16;
    if(!family(bytes)||bytes.size()<header||bytes.size()>sb::max_data)return {};
    wire::Reader r{bytes,5};Page p;p.context=wire::context(r);p.host_generation=r.d();p.registry_revision=r.q();
    p.sequence=r.q();p.host_tick=r.q();p.total=r.w();p.index=r.b();auto n=r.b();
    if(n>per_page||p.total>max_guards||p.index>=Page::pages(p.total)||bytes.size()<header+n*min_row)return {};
    for(unsigned i=0;i<n;++i){
        if(bytes.size()-r.at<min_row)return {};
        Row v;v.guard=wire::record(r);auto has=r.b();
        if(has>1)return {};
        if(has){if(bytes.size()-r.at<30+1+16)return {};v.pocket=wire::record(r);}
        v.pose.flags=r.b();v.pose.x=std::bit_cast<float>(r.d());v.pose.y=std::bit_cast<float>(r.d());
        v.pose.z=std::bit_cast<float>(r.d());v.pose.yaw=std::bit_cast<float>(r.d());p.rows.push_back(v);
    }
    return r.at==bytes.size()&&p.valid()?std::optional<Page>{std::move(p)}:std::nullopt;
}
enum class Receipt{accepted_page,complete,duplicate,wrong_context,invalid};
class ViewReplica {
    Context context_{};U32 host_generation_{};Peer self_{};
    std::array<std::optional<Page>,max_pages> parts_{};
    std::optional<Page> pending_;std::optional<Frame> current_;U64 received_at_{},last_time_{};
    void clear_pending(){pending_.reset();parts_={};}
public:
    void reset(){context_={};host_generation_=0;self_={};current_.reset();clear_pending();received_at_=last_time_=0;}
    bool bind(const sb::SessionContext& live){
        const auto& me=live.self;const auto& h=live.peers[0];Context c{me.session,me.world_epoch,live.world};
        if(!me||me.slot==0||!h||h.identity.slot!=0||h.identity.session!=me.session||
           h.identity.world_epoch!=me.world_epoch||!c.valid()||
           live.peers[me.slot].identity!=me||(h.capabilities&sb::world)==0||(live.peers[me.slot].capabilities&sb::world)==0){
            reset();return false;
        }
        Peer p{me.slot,me.generation};if(c!=context_||h.identity.generation!=host_generation_||p!=self_){
            reset();context_=c;host_generation_=h.identity.generation;self_=p;
        }
        return true;
    }
    Receipt accept(const sb::SessionContext& live,const sb::Message& m,U64 now){
        if(!bind(live))return Receipt::wrong_context;
        if(!m.sequence||m.channel!=sb::Channel::objects||m.from!=live.peers[0].identity||m.world!=context_.world)return Receipt::wrong_context;
        if(now<last_time_)return Receipt::invalid;
        last_time_=now;auto page=decode(m.data);if(!page)return Receipt::invalid;
        if(page->context!=context_||page->host_generation!=host_generation_)return Receipt::wrong_context;
        if(current_&&(page->sequence<=current_->sequence||page->host_tick<current_->host_tick))return Receipt::duplicate;
        if(pending_&&(page->sequence<pending_->sequence||page->host_tick<pending_->host_tick))return Receipt::duplicate;
        if(!pending_||page->sequence>pending_->sequence){clear_pending();pending_=*page;}
        if(!pending_->same_frame(*page)){clear_pending();return Receipt::invalid;}
        auto& dst=parts_[page->index];
        if(dst){if(*dst==*page)return Receipt::duplicate;clear_pending();return Receipt::invalid;}
        dst=std::move(*page);
        for(std::size_t i=0;i<Page::pages(pending_->total);i++)if(!parts_[i])return Receipt::accepted_page;
        Frame f{context_,host_generation_,pending_->registry_revision,pending_->sequence,pending_->host_tick,{}};
        for(std::size_t i=0;i<Page::pages(pending_->total);i++)
            f.rows.insert(f.rows.end(),parts_[i]->rows.begin(),parts_[i]->rows.end());
        bool ok=f.rows.size()==pending_->total&&f.valid();clear_pending();if(!ok)return Receipt::invalid;
        current_=std::move(f);received_at_=now;return Receipt::complete;
    }
    // Logical authoritative state is exact. A stale/missing page or registry mismatch never projects a partial ghost.
    const Frame* view(const Replica& registry,U64 now,U64 lease=750)const{
        if(!current_||!registry.ready()||!registry.snapshot()||now<received_at_||now-received_at_>lease||
           !matches(*current_,*registry.snapshot()))return nullptr;
        return &*current_;
    }
};
}
