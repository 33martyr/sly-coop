#pragma once
// Original small snapshot protocol; normal single-player save files are never sent.
// One TCP connection = one publisher lifetime. A map generation changes at each native load.
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace opensly::clues {
using U32=std::uint32_t;
using Bytes=std::vector<std::uint8_t>;
inline constexpr unsigned max_bottles=32, max_keys=12;
constexpr U32 bit(unsigned i) {return i<32 ? (U32{1}<<i):0;}
constexpr U32 valid_bits(unsigned n){return n>=32 ? ~U32{} : bit(n)-1U;}
struct Layout {
    std::uint16_t world{};
    std::vector<std::uint16_t> path;
    std::vector<U32> ids; // authored proxy OIDs in native clue-index order (never addresses or pool IDs)
    bool operator==(const Layout&) const=default;
    bool valid() const {
        return !path.empty() && path.size()<=max_keys && !ids.empty() && ids.size()<=max_bottles &&
               std::none_of(ids.begin(),ids.end(),[](U32 id){return id>static_cast<U32>(0x7fffffff);});
    }
};
struct Snapshot {
    U32 epoch{}, revision{};
    Layout layout;
    U32 taken{};
    bool valid() const { return epoch && revision && layout.valid() && !(taken & ~valid_bits(static_cast<unsigned>(layout.ids.size()))); }
    bool operator==(const Snapshot&) const=default;
};
inline void u16(Bytes& b, std::uint16_t v){b.push_back(static_cast<std::uint8_t>(v>>8)); b.push_back(static_cast<std::uint8_t>(v));}
inline void u32(Bytes& b,U32 v){u16(b,static_cast<std::uint16_t>(v>>16));u16(b,static_cast<std::uint16_t>(v));}
inline std::uint16_t r16(std::span<const std::uint8_t> b,unsigned i){return static_cast<std::uint16_t>((b[i]<<8)|b[i+1]);}
inline U32 r32(std::span<const std::uint8_t> b,unsigned i){return (static_cast<U32>(r16(b,i))<<16)|r16(b,i+2);}
inline Bytes encode(const Snapshot& s){
    if(!s.valid()) return {};
    Bytes b{'S','C','B',1};u32(b,s.epoch);u32(b,s.revision);u16(b,s.layout.world);
    b.push_back(static_cast<std::uint8_t>(s.layout.path.size()));b.push_back(static_cast<std::uint8_t>(s.layout.ids.size()));u32(b,s.taken);
    for(auto k:s.layout.path) u16(b,k);
    for(auto id:s.layout.ids) u32(b,id);
    return b;
}
inline std::optional<Snapshot> decode(std::span<const std::uint8_t> b){
    if(b.size()<20 || b[0]!='S'||b[1]!='C'||b[2]!='B'||b[3]!=1) return {};
    const unsigned p=b[14],n=b[15];
    if(!p||!n||p>max_keys||n>max_bottles||b.size()!=20+2*p+4*n) return {};
    Snapshot s{r32(b,4),r32(b,8),{r16(b,12),{},{}},r32(b,16)};
    for(unsigned i=0;i<p;i++) s.layout.path.push_back(r16(b,20+2*i));
    for(unsigned i=0;i<n;i++) s.layout.ids.push_back(r32(b,20+2*p+4*i));
    if(!s.valid())return {};
    return s;
}
class Publisher {
    U32 generation_{},epoch_{}; std::optional<Snapshot> s_;
public:
    const std::optional<Snapshot>& snapshot() const {return s_;}
    void suspend(){s_.reset();}
    bool observe(U32 native_generation,const Layout& l,U32 bits){
        if(!native_generation || !l.valid() || (bits & ~valid_bits(static_cast<unsigned>(l.ids.size())))){suspend();return false;}
        if(!s_ || generation_!=native_generation || l!=s_->layout || (s_->taken & ~bits)){
            if(epoch_==std::numeric_limits<U32>::max()){suspend();return false;}
            generation_=native_generation;s_=Snapshot{++epoch_,1,l,bits};return true;
        }
        if(s_->taken!=bits){++s_->revision;s_->taken=bits;return true;} // <=32 additions per epoch
        return false;
    }
};
class Replica {
    std::optional<Snapshot> s_;
public:
    void reset(){s_.reset();}
    bool ingest(std::span<const std::uint8_t> wire){
        auto n=decode(wire);if(!n)return false;
        if(s_ && (n->epoch<s_->epoch || (n->epoch==s_->epoch &&
          (n->revision<s_->revision || n->layout!=s_->layout || (s_->taken & ~n->taken) ||
           (n->revision==s_->revision && n->taken!=s_->taken)))))return false;
        s_=std::move(n);return true;
    }
    const std::optional<Snapshot>& snapshot() const {return s_;}
    // Never erase progress to reconcile a different starting profile; use matching fresh isolated profiles.
    std::optional<U32> missing(const Layout& l,U32 local) const {
        if(!s_ || s_->layout!=l || (local & ~s_->taken))return {};
        return s_->taken & ~local;
    }
};
} // namespace opensly::clues
