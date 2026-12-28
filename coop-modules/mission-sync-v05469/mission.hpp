// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original, rate- and scope-bounded mission protocol for a single opt-in stock job.
// Host owns the objective count. Wire bytes never contain scripts, file paths, task
// addresses, task OIDs or save values. Socket-source identity is provided by net_transport.
#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <string_view>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace slycoop::mission05469 {
using U32=std::uint32_t; using U64=std::uint64_t;
// Exactly one numeric interface. No DNS, wildcard, public, broadcast, link-local,
// ambiguous shorthand or implicit LAN. A trusted private room is NOT encrypted/authenticated.
inline bool private_endpoint(std::string_view address,bool opt_in_lan){
    if(address=="127.0.0.1")return true;
    if(!opt_in_lan||address.empty()||address.size()>15)return false;
    std::array<unsigned,4> v{};
    for(std::size_t k=0;k<4;k++){
        auto dot=address.find('.');if((k<3&&dot==std::string_view::npos)||(k==3&&dot!=std::string_view::npos))return false;
        auto token=address.substr(0,dot);if(token.empty()||token.size()>3||(token.size()>1&&token.front()=='0'))return false;
        auto [p,e]=std::from_chars(token.data(),token.data()+token.size(),v[k]);if(e!=std::errc{}||p!=token.data()+token.size()||v[k]>255)return false;
        if(k!=3)address.remove_prefix(dot+1);
    }
    return v[3]!=0 && v[3]!=255 && (v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168));
}
inline unsigned port_number(std::string_view text){
    if(text.empty()||text.size()>5||(text.size()>1&&text.front()=='0'))return 0;
    unsigned n=0;auto [p,e]=std::from_chars(text.data(),text.data()+text.size(),n);
    return e==std::errc{}&&p==text.data()+text.size()&&n<=65535?n:0;
}
struct Point { double x=0,y=0,z=0; };
inline bool point_ok(Point p) { return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<=1000000&&std::abs(p.y)<=1000000&&std::abs(p.z)<=1000000; }
inline bool near(Point a,Point b,double radius=800) { if(!point_ok(a)||!point_ok(b))return false; const double x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z<=radius*radius; }
// Map=2, episode=1, EU v2.01, unmodified game packages and actor world checked by the native adapter.
// baseline: sorted non-job task IDs/states on this map. A mismatch doesn't cause a resync/warp.
// serial is local-only; host and guest world generations MUST NOT be compared to one another.
struct Sample {
    U32 serial{}; U64 baseline{}; std::uint8_t stage{},current{},checkpoint{};
    bool done{}; // actual native last-task state; all three dishes alone is NOT job completion.
    bool operator==(const Sample&) const = default;
};
inline bool valid(Sample s) {return s.serial&&s.baseline&&s.stage<=3&&s.current<=5&&s.checkpoint<=5&&(!s.done||s.stage==3);}
enum class Type:std::uint8_t {hello=1,snapshot=2,claim=3,witness=4};
struct Msg {
    Type type{}; U32 token{},epoch{},rev{}; U64 session{},baseline{};
    std::uint8_t stage{},current{},checkpoint{}; bool done{}; Point point{};
};
inline bool valid_msg(Msg m) {
    if(!m.token||!m.baseline||m.stage>3||m.current>5||m.checkpoint>5|| (m.done&&m.stage!=3))return false;
    switch(m.type) {
    case Type::hello: return !m.session&&!m.epoch&&!m.rev&&!m.current&&!m.checkpoint&&!m.done;
    case Type::snapshot: return m.session&&m.epoch&&m.rev;
    case Type::witness: return m.session&&m.epoch&&m.rev&&!m.current&&!m.checkpoint&&!m.done&&point_ok(m.point);
    case Type::claim: return m.session&&m.epoch&&m.rev&&m.stage>=1&&!m.current&&!m.checkpoint&&!m.done;
    } return false;
}
using Bytes=std::vector<std::uint8_t>;
inline void put(Bytes& b,U64 n,int k){for(int i=k-1;i>=0;--i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
inline Bytes encode(Msg m) {
    if(!valid_msg(m))return {};
    Bytes b{'S','C','M','1',static_cast<std::uint8_t>(m.type)};
    put(b,m.token,4);put(b,m.session,8);put(b,m.epoch,4);put(b,m.rev,4);put(b,m.baseline,8);
    b.push_back(m.stage);b.push_back(m.current);b.push_back(m.checkpoint);b.push_back(m.done?1:0);
    if(m.type==Type::witness)for(double n:{m.point.x,m.point.y,m.point.z})put(b,static_cast<U32>(std::lround(n)+1000000L),4);
    return b;
}
inline std::optional<Msg> decode(std::span<const std::uint8_t> b) {
    if(b.size()<37||b[0]!='S'||b[1]!='C'||b[2]!='M'||b[3]!='1')return {};
    Msg m; m.type=static_cast<Type>(b[4]);
    if(b.size()!=(m.type==Type::witness?49U:37U)||b[36]>1)return {};
    std::size_t p=5;auto take=[&](int k){U64 v=0;while(k--)v=(v<<8)|b[p++];return v;};
    m.token=static_cast<U32>(take(4));m.session=take(8);m.epoch=static_cast<U32>(take(4));m.rev=static_cast<U32>(take(4));m.baseline=take(8);
    m.stage=b[p++];m.current=b[p++];m.checkpoint=b[p++];m.done=b[p++]!=0;
    if(m.type==Type::witness){auto coord=[&](){return double(take(4))-1000000.;};m.point={coord(),coord(),coord()};}
    if(!valid_msg(m)) return {};
    return m;
}
struct Slot{U32 token{},observed_rev{}; U64 observed_ms{};Point observed{};bool saw{};};
class Authority {
    U64 id_; U32 epoch_=0,rev_=0; std::optional<Sample> sample_;
    std::array<Slot,8> slots_{}; bool exhausted_{};
public:
    explicit Authority(U64 session):id_(session){}
    bool update(std::optional<Sample> s){
        if(!id_||exhausted_)return false;
        if(!s||!valid(*s)){ const bool changed=bool(sample_); sample_.reset();slots_={};return changed;}
        if(sample_&&*sample_==*s)return false;
        bool fresh=!sample_||sample_->serial!=s->serial||sample_->baseline!=s->baseline||s->stage<sample_->stage||(sample_->done&&!s->done);
        if(rev_==UINT32_MAX||(fresh&&epoch_==UINT32_MAX)){sample_.reset();slots_={};exhausted_=true;return false;}
        if(fresh){++epoch_;slots_={};} ++rev_; sample_=s;return true;
    }
    void leave(unsigned slot){if(slot>0&&slot<slots_.size())slots_[slot]={};}
    std::optional<Msg> hello(unsigned slot,Msg m){
        if(slot==0||slot>=slots_.size()||m.type!=Type::hello||!valid_msg(m)||!sample_||m.baseline!=sample_->baseline)return {};
        Slot& p=slots_[slot];if(p.token&&m.token<p.token)return {};
        if(p.token!=m.token){p={};p.token=m.token;}
        return now(slot);
    }
    std::optional<Msg> now(unsigned slot)const{
        if(!sample_||slot==0||slot>=slots_.size()||!slots_[slot].token)return {};
        return Msg{Type::snapshot,slots_[slot].token,epoch_,rev_,id_,sample_->baseline,sample_->stage,sample_->current,sample_->checkpoint,sample_->done};
    }
    bool matches(unsigned slot,Msg m)const{
        auto s=now(slot);return valid_msg(m)&&s&&m.token==s->token&&m.session==id_&&m.epoch==epoch_&&m.rev==rev_&&m.baseline==s->baseline;
    }
    bool witness(unsigned slot,Msg m,U64 ms){
        if(m.type!=Type::witness||!matches(slot,m)||m.stage!=sample_->stage)return false;
        auto& p=slots_[slot];p.observed=m.point;p.observed_rev=rev_;p.observed_ms=ms;p.saw=true;return true;
    }
    // A guest can suggest only the NEXT dish; assigned, recently observed partner
    // must have been at that dish's locally resolved machine. Never apply on receipt.
    std::optional<std::uint8_t> claim(unsigned slot,Msg m,U64 ms,const std::optional<Point>& local_anchor){
        if(m.type!=Type::claim||!matches(slot,m)||!local_anchor||sample_->done||m.stage!=sample_->stage+1)return {};
        auto& p=slots_[slot];if(!p.saw||p.observed_rev!=rev_||ms<p.observed_ms||ms-p.observed_ms>1500||!near(p.observed,*local_anchor))return {};
        p.saw=false;return m.stage;
    }
};
class Guest {
    U32 token_=0;bool exhausted_{};std::optional<Sample> local_;std::optional<Msg> head_;
    bool aligned_=false,claim_sent_=false;
public:
    void disconnected(){local_.reset();head_.reset();aligned_=claim_sent_=false;}
    void update(std::optional<Sample> s){
        if(!s||!valid(*s)){disconnected();return;}
        if(!local_||s->serial!=local_->serial||s->baseline!=local_->baseline||s->stage<local_->stage){
            if(token_==UINT32_MAX){exhausted_=true;disconnected();return;} ++token_;head_.reset();aligned_=claim_sent_=false;
        }
        local_=s;if(head_&&s->stage==head_->stage)aligned_=true;
    }
    std::optional<Msg> hello()const{
        if(!local_||exhausted_)return {};
        return Msg{Type::hello,token_,0,0,0,local_->baseline,local_->stage};
    }
    bool receive(unsigned source,Msg m){
        if(source||m.type!=Type::snapshot||!valid_msg(m)||!local_||exhausted_||m.token!=token_||m.baseline!=local_->baseline)return false;
        if(head_&&(m.session!=head_->session||m.rev<=head_->rev||m.epoch<head_->epoch||(m.epoch==head_->epoch&&(m.stage<head_->stage||(head_->done&&!m.done)))))return false;
        // A retry/backward checkpoint is never replayed onto an advanced native map.
        // Wait for that player's isolated game to reload naturally or explicitly restart it.
        bool same=head_&&m.epoch==head_->epoch&&head_->stage==m.stage;
        if(!same){aligned_=false;claim_sent_=false;}
        head_=m;if(local_->stage==m.stage)aligned_=true;return true;
    }
    std::optional<Msg> witness(Point p)const{
        if(!head_||!local_||!aligned_||local_->stage!=head_->stage||!point_ok(p)||head_->done)return {};
        Msg m=*head_;m.type=Type::witness;m.current=m.checkpoint=0;m.done=false;m.point=p;return m;
    }
    std::optional<Msg> claim(){
        if(!head_||!local_||!aligned_||claim_sent_||head_->done||local_->stage!=head_->stage+1)return {};
        Msg m=*head_;m.type=Type::claim;m.stage=local_->stage;m.current=m.checkpoint=0;m.done=false;claim_sent_=true;return m;
    }
    // Bounded replay. Caller re-samples the engine between native transitions.
    std::optional<std::uint8_t> catchup()const{
        if(!head_||!local_||local_->stage>=head_->stage)return {};
        return static_cast<std::uint8_t>(local_->stage+1);
    }
    const std::optional<Msg>& latest()const{return head_;}
};
} // namespace slycoop::mission05469
