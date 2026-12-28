#pragma once
#include "editor.hpp"
#include "../session-bus-v05469/session_bus.hpp"
#include <algorithm>
#include <bit>
#include <vector>
namespace slycoop::editor05469::wire {
namespace sb=slycoop::bus05469;
using Bytes=std::vector<U8>;
inline constexpr U8 version=1,request_kind=1,snapshot_kind=2;
inline constexpr unsigned per_page=128,page_header=18,spec_bytes=25,prop_bytes=33;
inline constexpr unsigned request_bytes=5+1+4+4+spec_bytes,max_page_bytes=page_header+per_page*prop_bytes;
static_assert(max_page_bytes<=sb::max_data&&max_props==2*per_page);
inline bool family(std::span<const U8> bytes)noexcept{
    return bytes.size()>=3&&bytes[0]=='S'&&bytes[1]=='E'&&bytes[2]=='D';
}
inline bool header(std::span<const U8>& b,U8 kind)noexcept{
    if(b.size()<5||!family(b)||b[3]!=version||b[4]!=kind)return false;
    b=b.subspan(5);return true;
}
inline void put16(Bytes& b,U16 n){b.push_back(static_cast<U8>(n>>8));b.push_back(static_cast<U8>(n));}
inline void put32(Bytes& b,U32 n){put16(b,static_cast<U16>(n>>16));put16(b,static_cast<U16>(n));}
inline void put64(Bytes& b,U64 n){put32(b,static_cast<U32>(n>>32));put32(b,static_cast<U32>(n));}
inline bool get8(std::span<const U8>& b,U8& n){if(b.empty())return false;n=b[0];b=b.subspan(1);return true;}
inline bool get16(std::span<const U8>& b,U16& n){U8 a{},z{};if(!get8(b,a)||!get8(b,z))return false;
    n=static_cast<U16>((U16(a)<<8)|z);return true;}
inline bool get32(std::span<const U8>& b,U32& n){U16 a{},z{};if(!get16(b,a)||!get16(b,z))return false;
    n=(U32(a)<<16)|z;return true;}
inline bool get64(std::span<const U8>& b,U64& n){U32 a{},z{};if(!get32(b,a)||!get32(b,z))return false;
    n=(U64(a)<<32)|z;return true;}
inline bool structural(const PropSpec& p)noexcept{
    return p.asset&&p.scale>=min_scale&&p.scale<=max_scale&&p.bounce>=min_bounce&&p.bounce<=max_bounce&&
           p.light.valid()&&p.portal_slot<=max_portal_slots;
}
inline void put_spec(Bytes& b,const PropSpec& p){
    put16(b,p.asset);put32(b,std::bit_cast<U32>(p.position.x));put32(b,std::bit_cast<U32>(p.position.y));put32(b,std::bit_cast<U32>(p.position.z));
    put16(b,p.yaw);put16(b,p.scale);put16(b,p.bounce);b.insert(b.end(),{p.light.r,p.light.g,p.light.b,p.light.strength,p.portal_slot});
}
inline bool get_spec(std::span<const U8>& b,PropSpec& p){
    U32 x{},y{},z{};
    if(!get16(b,p.asset)||!get32(b,x)||!get32(b,y)||!get32(b,z)||!get16(b,p.yaw)||!get16(b,p.scale)||!get16(b,p.bounce)||
       !get8(b,p.light.r)||!get8(b,p.light.g)||!get8(b,p.light.b)||!get8(b,p.light.strength)||!get8(b,p.portal_slot))return false;
    p.position={std::bit_cast<std::int32_t>(x),std::bit_cast<std::int32_t>(y),std::bit_cast<std::int32_t>(z)};return true;
}
inline bool valid_request(const Request& r)noexcept{
    if(!r.scope.valid()||!r.sequence)return false;
    switch(r.action){
    case Action::create:return !r.id&&!r.expected_version&&structural(r.spec);
    case Action::modify:return r.id&&r.expected_version&&structural(r.spec);
    case Action::erase:return r.id&&r.expected_version&&r.spec==PropSpec{};
    }
    return false;
}
inline std::optional<Bytes> encode_request(const Request& r){
    if(!valid_request(r))return {};
    Bytes b{'S','E','D',version,request_kind,static_cast<U8>(r.action)};
    put32(b,r.id);put32(b,r.expected_version);put_spec(b,r.spec);return b;
}
struct AdmittedRequest{PeerRef source{};Request request{};};
// Scope and sequence originate in trusted message envelope, NOT the payload.
inline std::optional<AdmittedRequest> read_request(const sb::Message& m){
    if(m.channel!=sb::Channel::objects||!bool(m.from)||!m.world||!m.sequence||m.from.slot==0||
       m.data.size()!=request_bytes)return {};
    std::span<const U8> b(m.data);U8 action{};
    Request r{{m.from.session,m.world,m.from.world_epoch},m.sequence};
    if(!header(b,request_kind)||!get8(b,action)||!get32(b,r.id)||!get32(b,r.expected_version)||!get_spec(b,r.spec)||!b.empty())return {};
    r.action=static_cast<Action>(action);
    if(!valid_request(r))return {};
    return AdmittedRequest{{m.from.slot,m.from.generation},r};
}
// Host-local edits are applied directly with trusted host identity; only
// admitted guest proposals travel this request frame. No automatic relay.
struct Page {
    Scope scope{};U64 revision{};U16 total{};U8 page{};U16 count{};
    std::array<Prop,per_page> props{};
    bool operator==(const Page&)const noexcept=default;
};
constexpr unsigned page_count(unsigned total)noexcept{return total>per_page?2:1;}
constexpr unsigned expected_count(unsigned total,unsigned page)noexcept{
    return page==0?std::min(total,per_page):total>per_page?total-per_page:0;
}
inline bool valid_page(const Page& p,const Catalog& catalog,const Bounds& bounds)noexcept{
    if(!bounds.valid()||!p.scope.valid()||!p.revision||p.total>max_props||p.page>=page_count(p.total)||p.count!=expected_count(p.total,p.page))return false;
    U32 prior=0;std::array<bool,max_portal_slots+1> used{};
    for(unsigned i=0;i<p.count;i++){
        auto& x=p.props[i];
        if(!x.id||!x.version||x.id<=prior||!catalog.valid(x.spec,bounds))return false;
        prior=x.id;
        if(x.spec.portal_slot){if(used[x.spec.portal_slot])return false;used[x.spec.portal_slot]=true;}
    }
    for(unsigned i=p.count;i<per_page;i++)if(p.props[i]!=Prop{})return false;
    return true;
}
inline std::optional<Bytes> encode_page(const Snapshot& s,unsigned page,const Catalog& catalog,const Bounds& bounds){
    if(!valid_snapshot(s,catalog,bounds)||page>=page_count(s.count))return {};
    Bytes b{'S','E','D',version,snapshot_kind};put64(b,s.revision);put16(b,static_cast<U16>(s.count));b.push_back(static_cast<U8>(page));
    const auto n=expected_count(s.count,page);put16(b,static_cast<U16>(n));
    for(unsigned i=0;i<n;i++){
        auto& p=s.objects[page*per_page+i];put32(b,p.id);put32(b,p.version);put_spec(b,p.spec);
    }
    return b;
}
struct AuthorityPage{PeerRef from{};Page page{};};
inline std::optional<AuthorityPage> read_page(const sb::Message& m,const Catalog& catalog,const Bounds& bounds){
    if(m.channel!=sb::Channel::objects||!bool(m.from)||m.from.slot!=0||!m.world||!m.sequence||
       m.data.size()<page_header||m.data.size()>max_page_bytes)return {};
    std::span<const U8> b(m.data);Page p{{m.from.session,m.world,m.from.world_epoch}};
    if(!header(b,snapshot_kind)||!get64(b,p.revision)||!get16(b,p.total)||!get8(b,p.page)||!get16(b,p.count)||
       p.count>per_page||b.size()!=prop_bytes*p.count)return {};
    for(unsigned i=0;i<p.count;i++){
        auto& x=p.props[i];if(!get32(b,x.id)||!get32(b,x.version)||!get_spec(b,x.spec))return {};
    }
    if(!b.empty()||!valid_page(p,catalog,bounds))return {};
    return AuthorityPage{{m.from.slot,m.from.generation},p};
}
enum class Assembly {partial,complete,duplicate,stale,conflict,invalid};
class Assembler{
    Scope scope_{};U32 authority_generation_{};
    U64 revision_{},last_complete_{};U16 total_{};
    std::array<std::optional<Page>,2> parts_{};
    std::optional<Snapshot> latest_{};
public:
    bool bind(Scope s,U32 host_generation)noexcept{
        if(!s.valid()||!host_generation)return false;
        if(scope_==s&&authority_generation_==host_generation)return true;
        if(scope_.valid()&&s.session==scope_.session&&
           (s.epoch<=scope_.epoch||authority_generation_!=host_generation))return false;
        scope_=s;authority_generation_=host_generation;revision_=last_complete_=0;total_=0;parts_={};latest_.reset();return true;
    }
    Assembly accept(const AuthorityPage& in,const Catalog& catalog,const Bounds& bounds)noexcept{
        const auto& p=in.page;
        if(!scope_.valid()||in.from!=PeerRef{0,authority_generation_}||p.scope!=scope_||!valid_page(p,catalog,bounds))return Assembly::invalid;
        if(p.revision<=last_complete_||p.revision<revision_)return Assembly::stale;
        if(p.revision>revision_){revision_=p.revision;total_=p.total;parts_={};}
        else if(p.total!=total_)return Assembly::conflict;
        auto& slot=parts_[p.page];
        if(slot)return *slot==p?Assembly::duplicate:Assembly::conflict;
        slot=p;
        for(unsigned i=0;i<page_count(total_);i++)if(!parts_[i])return Assembly::partial;
        Snapshot s{};s.scope=scope_;s.revision=revision_;s.count=total_;
        for(unsigned i=0;i<page_count(total_);i++)
            for(unsigned j=0;j<parts_[i]->count;j++)s.objects[i*per_page+j]=parts_[i]->props[j];
        // Cross-page ordering and unique portal constraints checked here.
        // On conflict, require a strictly newer revision. Never expose a
        // partial or malformed replacement.
        if(!valid_snapshot(s,catalog,bounds)){last_complete_=revision_;parts_={};return Assembly::invalid;}
        latest_=s;last_complete_=revision_;parts_={};return Assembly::complete;
    }
    const Snapshot* latest()const noexcept{return latest_?&*latest_:nullptr;}
    void disconnect()noexcept{scope_={};authority_generation_=0;revision_=last_complete_=0;total_=0;parts_={};latest_.reset();}
};
}
