// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original private-session appearance record for Sly 2 Open Co-op.
// It is not the original mod's protocol or an entitlement/asset loader.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace slycoop::custom05469 {
using U8=std::uint8_t;
using U16=std::uint16_t;
using U32=std::uint32_t;

// Values agree with the new pinned native-selection adapter's logical catalog.
// They are never native world, object, asset, or array indexes from the network.
enum class Character : U16 {
    sly=1,bentley,murray,carmelita_prologue,carmelita_snow,carmelita_tango,sly_tango,
    first_extra=0x100,last_extra=0x11e,
    guru=0x11f,panda_king,penelope   // Sly 3: thieves of some maps; they move as Sly does here, with a model of their own
};
constexpr bool known(Character c) noexcept {
    const auto n=static_cast<U16>(c);
    return (n>=1 && n<=7) || (n>=0x100 && n<=0x121);
}
inline constexpr unsigned character_count=41;
inline constexpr unsigned peer_count=8;
inline constexpr U16 max_slot=255;
enum class Part : U8 {shirt,pants,boots,jacket,gloves,headwear,skin,belt,name_label,count};
inline constexpr std::size_t part_count=static_cast<U8>(Part::count);
inline constexpr U16 all_parts=(U16(1)<<part_count)-1;
constexpr U16 bit(Part p) noexcept {
    return static_cast<unsigned>(p)<part_count? U16(U16(1)<<static_cast<unsigned>(p)):U16(0);
}
enum class SlotKind : U8 {outfit=0,belt_emblem=1,mask=2};
constexpr U8 bit(SlotKind c) noexcept {
    return static_cast<unsigned>(c)<3 ? U8(U8(1)<<static_cast<unsigned>(c)):U8(0);
}
inline constexpr U8 all_items=0x07;

// The engine adapter decides which validated local mesh/material regions
// actually support a tint. Strength 0 restores the base material; RGB must
// then be zero (one canonical representation). No file paths or text are sent.
struct Tint {
    U8 r{},g{},b{},strength{};
    constexpr bool canonical() const noexcept {return strength || !(r||g||b);}
    constexpr bool operator==(const Tint&) const noexcept=default;
};
struct Appearance {
    Character character{Character::sly};
    // Slot 0: native/default clothing, no custom emblem or mask.
    U16 outfit{},emblem{},mask{};
    std::array<Tint,part_count> tint{};
    constexpr bool operator==(const Appearance&) const noexcept=default;
    constexpr bool canonical() const noexcept {
        if(!known(character)||outfit>max_slot||emblem>max_slot||mask>max_slot)return false;
        for(auto c:tint)if(!c.canonical())return false;
        return true;
    }
};

// Both tables come ONLY from the trusted, compatible local installation.
// A nonzero local_key is an adapter-owned handle into the local asset table,
// not a handle supplied by the network, not an arbitrary engine object ID.
// The adapter populates only actually usable (and permitted) assets/actions.
struct CharacterSpec {
    Character character{};
    U32 local_key{};
    U16 tint_mask{};
    U8 item_mask{};
};
struct SlotSpec {
    Character character{};
    SlotKind kind{};
    U16 slot{};
    U32 local_key{};
};
struct Resolved {
    U32 native_character{},native_outfit{},native_emblem{},native_mask{};
};
class Catalog {
    std::span<const CharacterSpec> characters_;
    std::span<const SlotSpec> slots_;
    const CharacterSpec* character(Character c) const noexcept {
        const CharacterSpec* m=nullptr;
        for(const auto& row:characters_) if(row.character==c) {
            if(m)return nullptr; // ambiguous local mapping; don't guess
            m=&row;
        }
        return m && known(c) && m->local_key && !(m->tint_mask&~all_parts) &&
            !(m->item_mask&~all_items) ? m:nullptr;
    }
    std::optional<U32> item(const CharacterSpec& c,SlotKind k,U16 id) const noexcept {
        if(id==0)return 0; // native/default or absent optional cosmetic
        if(id>max_slot || !(c.item_mask&bit(k)))return {};
        const SlotSpec* m=nullptr;
        for(const auto& slot:slots_)if(slot.character==c.character && slot.kind==k && slot.slot==id) {
            if(m)return {};
            m=&slot;
        }
        if(!m || !m->local_key)return {};
        return m->local_key;
    }
public:
    // The catalog references caller-owned immutable tables for its lifetime.
    Catalog(std::span<const CharacterSpec> chars,std::span<const SlotSpec> items={}) :
        characters_(chars),slots_(items) {}
    bool available(Character c) const noexcept {return character(c)!=nullptr;}
    std::optional<Resolved> resolve(const Appearance& a) const noexcept {
        const auto* c=character(a.character);
        if(!c||!a.canonical())return {};
        for(unsigned j=0;j<a.tint.size();++j)
            if(a.tint[j].strength && !(c->tint_mask & bit(static_cast<Part>(j))))return {};
        auto outfit=item(*c,SlotKind::outfit,a.outfit);
        auto emblem=item(*c,SlotKind::belt_emblem,a.emblem);
        auto mask=item(*c,SlotKind::mask,a.mask);
        if(!outfit||!emblem||!mask)return {};
        return Resolved{c->local_key,*outfit,*emblem,*mask};
    }
    // A logical slot hash/manifest may be negotiated by the session layer.
    // The host and peers must agree on logical IDs; their local handles
    // can differ. This module deliberately doesn't enumerate or load assets.
};
struct Record {
    U32 peer_generation{},revision{};
    Appearance appearance{};
    constexpr bool canonical() const noexcept {
        return peer_generation!=0 && revision!=0 && appearance.canonical();
    }
    constexpr bool operator==(const Record&) const noexcept=default;
};

// Canonical network-byte-order version 1, exactly 56 bytes. No native object
// IDs, peer ID, string, path, floats, unbounded allocations or executable data.
inline constexpr std::size_t record_bytes=20+4*part_count;
static_assert(record_bytes==56);
using Wire=std::array<U8,record_bytes>;
namespace detail {
inline constexpr void put16(Wire& w,std::size_t i,U16 v) noexcept {
    w[i]=static_cast<U8>(v>>8);w[i+1]=static_cast<U8>(v);
}
inline constexpr void put32(Wire& w,std::size_t i,U32 v) noexcept {
    put16(w,i,static_cast<U16>(v>>16));put16(w,i+2,static_cast<U16>(v));
}
inline constexpr U16 get16(std::span<const U8> w,std::size_t i) noexcept {
    return static_cast<U16>((U16(w[i])<<8)|U16(w[i+1]));
}
inline constexpr U32 get32(std::span<const U8> w,std::size_t i) noexcept {
    return (U32(get16(w,i))<<16)|U32(get16(w,i+2));
}
}
inline constexpr std::optional<Wire> encode(const Record& rec) noexcept {
    if(!rec.canonical())return {};
    Wire w{};
    w[0]='S';w[1]='C';w[2]='A';w[3]=1;
    detail::put32(w,4,rec.peer_generation);
    detail::put32(w,8,rec.revision);
    const auto& a=rec.appearance;
    detail::put16(w,12,static_cast<U16>(a.character));
    detail::put16(w,14,a.outfit);
    detail::put16(w,16,a.emblem);
    detail::put16(w,18,a.mask);
    for(std::size_t i=0;i<part_count;++i) {
        const auto c=a.tint[i];const auto j=20+i*4;
        w[j]=c.r;w[j+1]=c.g;w[j+2]=c.b;w[j+3]=c.strength;
    }
    return w;
}
inline constexpr std::optional<Record> decode(std::span<const U8> w) noexcept {
    if(w.size()!=record_bytes||w[0]!='S'||w[1]!='C'||w[2]!='A'||w[3]!=1)return {};
    Record r{detail::get32(w,4),detail::get32(w,8),
        {static_cast<Character>(detail::get16(w,12)),
         detail::get16(w,14),detail::get16(w,16),detail::get16(w,18),{}}};
    for(std::size_t i=0;i<part_count;++i) {
        const auto j=20+i*4; r.appearance.tint[i]={w[j],w[j+1],w[j+2],w[j+3]};
    }
    if(!r.canonical())return {};
    return r;
}
enum class Decision {accepted,inactive,wrong_generation,stale,unavailable,malformed};
class ReplicaBook {
    struct Slot {
        U32 generation{},revision{};
        bool active{};
        std::optional<Record> last{};
    };
    std::array<Slot,peer_count> peers_{};
public:
    // Called only by trusted session lifecycle. A reused player slot must have
    // a strictly newer generation. Revisions never wrap within a generation.
    bool join(unsigned peer,U32 generation) noexcept {
        if(peer>=peers_.size()||!generation)return false;
        auto& p=peers_[peer];
        if(p.active||generation<=p.generation)return false;
        p=Slot{generation,0,true,{}};
        return true;
    }
    bool leave(unsigned peer,U32 generation) noexcept {
        if(peer>=peers_.size())return false;
        auto& p=peers_[peer];
        if(!p.active||generation!=p.generation)return false;
        p.active=false;p.last.reset();return true;
    }
    // 'peer' comes from the authenticated/admitted session's slot mapping,
    // never from the wire body. Never apply remote cosmetic state to own
    // save data or a different player's replica.
    Decision accept(unsigned peer,const Record& rec,const Catalog& catalog) noexcept {
        if(peer>=peers_.size()||!peers_[peer].active)return Decision::inactive;
        auto& p=peers_[peer];
        if(!rec.canonical())return Decision::malformed;
        if(rec.peer_generation!=p.generation)return Decision::wrong_generation;
        if(rec.revision<=p.revision)return Decision::stale;
        if(!catalog.resolve(rec.appearance))return Decision::unavailable;
        p.revision=rec.revision;p.last=rec;return Decision::accepted;
    }
    Decision ingest(unsigned peer,std::span<const U8> bytes,const Catalog& cat) noexcept {
        const auto r=decode(bytes);
        return r?accept(peer,*r,cat):Decision::malformed;
    }
    const Record* latest(unsigned peer) const noexcept {
        if(peer>=peers_.size())return nullptr;
        const auto& p=peers_[peer];
        return p.active&&p.last?&*p.last:nullptr;
    }
    // For late joins: the host publishes each connected slot's last accepted
    // complete record on the reliable, admitted session; never replay an
    // old or disconnected slot. A caller-owned snapshot may copy this value.
    std::array<std::optional<Record>,peer_count> snapshot() const noexcept {
        std::array<std::optional<Record>,peer_count> out{};
        for(unsigned i=0;i<peers_.size();++i) if(const auto* r=latest(i))out[i]=*r;
        return out;
    }
};
}
