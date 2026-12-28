#pragma once
// Original bounded state DTOs for an experimental read-only-profile world sidecar.
// Does not send engine pointers, scripts, saves, native object binary blobs or gameplay commands.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <vector>

namespace opensly::objects {
using U32=std::uint32_t;using U16=std::uint16_t;using U8=std::uint8_t;using U64=std::uint64_t;
using Bytes=std::vector<U8>;
inline constexpr std::size_t max_tracks=256,max_guards=128,max_path=12;
constexpr U8 in_world=1,removed=2,active=4;
constexpr bool flags_ok(U8 f){return !(f&~U8{7})&&(!(f&removed)||!(f&in_world))&&(!(f&active)||bool(f&in_world));}
struct World {U16 index{};std::vector<U16> path;bool operator==(const World&) const=default;
    bool valid()const{return !path.empty()&&path.size()<=max_path;}
};
struct Track {
    U32 oid{}; U8 pair{},end{},phase{},flags{}; U64 signature{};float elapsed{};
    auto key() const{return std::tuple{oid,pair,end};}
    bool valid() const{return oid<=0x7fffffffu&&pair<64&&end<2&&phase<6&&flags_ok(flags)&&signature&&
        std::isfinite(elapsed)&&elapsed>=0&&elapsed<=3600.f;}
    bool operator==(const Track&) const=default;
};
struct Guard {
    U32 oid{};U16 cid{};U8 flags{};std::int8_t mode{};U64 state{};
    std::array<std::int32_t,3> xyz{}; // centimetre game units, rounded; observation only
    auto key() const{return std::tuple{oid,cid};}
    bool valid()const{
        return oid<=0x7fffffffu&&cid>=0x38&&cid<=0x43&&flags_ok(flags)&&
         std::all_of(xyz.begin(),xyz.end(),[](auto n){return n>=-100000000&&n<=100000000;});
    }
    bool operator==(const Guard&)const=default;
};
template<class T> bool sorted_unique(const std::vector<T>& rows,std::size_t bound){
    if(rows.size()>bound)return false;
    for(std::size_t i=0;i<rows.size();++i)
        if(!rows[i].valid()||(i&&!(rows[i-1].key()<rows[i].key())))return false;
    return true;
}
struct Snapshot {
    U32 epoch{},sequence{};World world;
    std::vector<Track> tracks;std::vector<Guard> guards;
    bool valid() const{return epoch&&sequence&&world.valid()&&sorted_unique(tracks,max_tracks)&&sorted_unique(guards,max_guards);}
    bool operator==(const Snapshot&)const=default;
};
inline void u8(Bytes& b,U8 n){b.push_back(n);}
inline void u16(Bytes& b,U16 n){u8(b,U8(n>>8));u8(b,U8(n));}
inline void u32(Bytes& b,U32 n){u16(b,U16(n>>16));u16(b,U16(n));}
inline void u64(Bytes& b,U64 n){u32(b,U32(n>>32));u32(b,U32(n));}
struct Cursor {
    std::span<const U8> bytes;std::size_t at{};
    U8 b(){return bytes[at++];}
    U16 w(){U16 a=b();return U16(a*256+b());}
    U32 d(){U32 a=w();return (a<<16)|w();}
    U64 q(){U64 a=d();return (a<<32)|d();}
};
inline Bytes encode(const Snapshot& s){
    if(!s.valid())return {};
    Bytes b{'S','G','O',1,1};
    u32(b,s.epoch);u32(b,s.sequence);u16(b,s.world.index);u8(b,U8(s.world.path.size()));
    u16(b,U16(s.tracks.size()));u16(b,U16(s.guards.size()));
    for(auto p:s.world.path)u16(b,p);
    for(const auto& t:s.tracks){u32(b,t.oid);u8(b,t.pair);u8(b,t.end);u8(b,t.phase);u8(b,t.flags);u64(b,t.signature);u32(b,std::bit_cast<U32>(t.elapsed));}
    for(const auto& g:s.guards){u32(b,g.oid);u16(b,g.cid);u8(b,g.flags);u8(b,std::bit_cast<U8>(g.mode));u64(b,g.state);for(auto n:g.xyz)u32(b,std::bit_cast<U32>(n));}
    return b;
}
inline Bytes suspended(){return {'S','G','O',1,0};}
inline std::optional<Snapshot> decode(std::span<const U8> b){
    constexpr std::size_t header=20, trackSize=20, guardSize=28;
    if(b.size()<header||b[0]!='S'||b[1]!='G'||b[2]!='O'||b[3]!=1||b[4]!=1)return {};
    Cursor c{b,5};Snapshot s;s.epoch=c.d();s.sequence=c.d();s.world.index=c.w();
    const auto paths=c.b();const auto nt=c.w();const auto ng=c.w();
    if(paths<1||paths>max_path||nt>max_tracks||ng>max_guards||
        b.size()!=header+2u*paths+trackSize*nt+guardSize*ng)return {};
    for(unsigned i=0;i<paths;++i)s.world.path.push_back(c.w());
    for(unsigned i=0;i<nt;++i){Track t;t.oid=c.d();t.pair=c.b();t.end=c.b();t.phase=c.b();t.flags=c.b();t.signature=c.q();t.elapsed=std::bit_cast<float>(c.d());s.tracks.push_back(t);}
    for(unsigned i=0;i<ng;++i){Guard g;g.oid=c.d();g.cid=c.w();g.flags=c.b();g.mode=std::bit_cast<std::int8_t>(c.b());g.state=c.q();for(auto& n:g.xyz)n=std::bit_cast<std::int32_t>(c.d());s.guards.push_back(g);}
    return c.at==b.size()&&s.valid()?std::optional<Snapshot>{std::move(s)}:std::nullopt;
}
class Replica {
    std::optional<Snapshot> state_;
    U32 epochFloor_{},sequenceFloor_{};
public:
    const auto& state()const{return state_;}
    void disconnect(){state_.reset();epochFloor_=sequenceFloor_=0;}
    void suspend(){state_.reset();} // keep watermark in same authenticated stream
    bool ingest(std::span<const U8> bytes){
        auto s=decode(bytes);if(!s||s->epoch<epochFloor_||(s->epoch==epochFloor_&&s->sequence<=sequenceFloor_))return false;
        epochFloor_=s->epoch;sequenceFloor_=s->sequence;state_=std::move(s);return true;
    }
};
inline std::optional<float> evaluated(float start,float speed,float accel,float duration,float time){
    if(!std::isfinite(start)||!std::isfinite(speed)||!std::isfinite(accel)||!std::isfinite(duration)||!std::isfinite(time)||
       duration<0.f||duration>3600.f||time<0.f||time>duration+0.001f)return {};
    const auto at=std::min(time,duration);float v=start+speed*at+0.5f*accel*at*at;
    return std::isfinite(v)?std::optional<float>{v}:std::nullopt;
}
inline bool eligible(const World& world,const Snapshot& snap,const Track& local,const Track& remote){
    return world==snap.world&&local.key()==remote.key()&&local.signature==remote.signature&&local.flags==remote.flags&&
       (remote.flags&in_world)&&!(remote.flags&removed)&&(remote.flags&active)&&remote.valid();
}
}
