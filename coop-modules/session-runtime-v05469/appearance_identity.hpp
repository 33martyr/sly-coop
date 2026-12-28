// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original scoped session appearance + rig gate; no game pointers from packets.
#include "../session-bus-v05469/session_bus.hpp"
#include "../customization-v05469/appearance.hpp"
#include "skeleton_pose.hpp"
namespace slycoop::parity05469 {
namespace bus=slycoop::bus05469;
namespace cu=slycoop::custom05469;
namespace sk=slycoop::skel05469;
inline bool current(const bus::SessionContext& c,unsigned i) noexcept {
 return c.self && c.world && i<bus::slots && c.peers[i] &&
 c.peers[i].identity.slot==i && c.peers[i].identity.session==c.self.session &&
 c.peers[i].identity.world_epoch==c.self.world_epoch && c.peers[c.self.slot].identity==c.self;
}
inline bool all(const bus::SessionContext& c,std::uint64_t required,unsigned count=1) noexcept {
 if(!current(c,c.self.slot))return false;
 unsigned n=0;
 for(unsigned i=0;i<bus::slots;++i)if(c.peers[i]){
   if(!current(c,i)||(c.peers[i].capabilities&required)!=required)return false;
   ++n;
 }
 return n>=count;
}
// Stock Sly tint/name-label capability, distinct from full native appearance
// (hero, outfits, role mode, combat, and editor remain unadvertised).
inline constexpr auto surface_caps=bus::native_roots|bus::controls|bus::appearance;
// The recipient still needs a matching locally resolved surface/part to render.
// Mask only local preference publication, never trust a wire-derived native OID.
inline cu::Appearance masked_surface(cu::Appearance a,std::uint16_t mask,bool dual_canes_proven=false) noexcept {
 if(!dual_canes_proven)a.outfit=0;
 mask &= cu::all_parts;
 for(unsigned i=0;i<cu::part_count;++i)if(!(mask & cu::bit(static_cast<cu::Part>(i))))a.tint[i]={};
 return a;
}
inline constexpr auto proximity_caps=bus::native_roots|bus::controls|bus::minigame;
inline constexpr auto app_caps=bus::native_roots|bus::controls|bus::native_clone|bus::appearance;
inline constexpr auto role_caps=bus::native_roots|bus::controls|bus::native_clone|bus::solid_contact|bus::world|bus::combat|bus::minigame;
inline constexpr auto editor_caps=bus::native_roots|bus::controls|bus::native_clone|bus::solid_contact|bus::world|bus::editor;
inline bool source(const bus::SessionContext& c,const bus::Message& m, bus::Channel channel) noexcept {
 return m.channel==channel && m.sequence && current(c,m.from.slot) &&
 m.from==c.peers[m.from.slot].identity && m.world==c.world &&
 bus::supports(c.peers[m.from.slot].capabilities,channel);
}
inline std::optional<bus::Bytes> tagged(unsigned slot,const cu::Record& r){
 if(slot>=bus::slots)return {};
 auto w=cu::encode(r);if(!w)return {};
 bus::Bytes b{'A','P','R',1,static_cast<std::uint8_t>(slot)};
 b.insert(b.end(),w->begin(),w->end());return b;
}
struct Tag {unsigned slot;cu::Record record;};
inline std::optional<Tag> untag(std::span<const std::uint8_t> b) noexcept {
 if(b.size()!=5+cu::record_bytes||b[0]!='A'||b[1]!='P'||b[2]!='R'||b[3]!=1||b[4]>=bus::slots)return {};
 auto r=cu::decode(b.subspan(5));if(!r)return {};
 return Tag{b[4],*r};
}
// Reset on complete world/session scope change. Slot generation never inferred from wire.
// Exact full identity is consulted at accessor time even between poll() calls.
class AppearanceRoster{
 bus::Identity scope_{};std::uint32_t world_{};
 std::array<bus::Identity,bus::slots> identities_{};
 cu::ReplicaBook book_{};
public:
 void align(const bus::SessionContext& c) noexcept{
  if(!current(c,c.self.slot)||!all(c,surface_caps)){*this={};return;}
  if(scope_!=c.self||world_!=c.world){
   *this={};scope_=c.self;world_=c.world;
  }
  for(unsigned i=0;i<bus::slots;++i){
   const auto id=current(c,i)?c.peers[i].identity:bus::Identity{};
   if(id==identities_[i])continue;
   if(identities_[i]){(void)book_.leave(i,identities_[i].generation);identities_[i]={};}
   if(id&&book_.join(i,id.generation))identities_[i]=id;
  }
 }
 bool accept_host(const bus::SessionContext& c,const bus::Message& m,const cu::Catalog& cat) noexcept {
  align(c);
  if(!all(c,surface_caps)||!source(c,m,bus::Channel::appearance)||m.from.slot!=0)return false;
  auto t=untag(m.data);
  if(!t||!current(c,t->slot)||identities_[t->slot]!=c.peers[t->slot].identity)return false;
  return book_.accept(t->slot,t->record,cat)==cu::Decision::accepted;
 }
 std::optional<cu::Record> latest(const bus::SessionContext& c,unsigned i) const noexcept {
  if(scope_!=c.self||world_!=c.world||!all(c,surface_caps)||!current(c,i)||
     identities_[i]!=c.peers[i].identity)return {};
  const auto* r=book_.latest(i);
  return r&&r->peer_generation==identities_[i].generation?std::optional<cu::Record>{*r}:std::nullopt;
 }
};
// BSP2 wrapper carries an application revision, logical model and 64-bit
// fingerprint derived only from locally validated topology. BSP1 body is unchanged.
// Fixed 22-byte additional header: ASCII tag, epoch u32, model u16, layout u64, revision u32.
struct Rig {
 cu::Character model{};std::uint64_t layout{};std::uint32_t revision{};
 bool operator==(const Rig&) const=default;
 bool valid()const noexcept{return cu::known(model)&&layout&&revision;}
};
struct RigFrame {std::uint32_t epoch{};Rig rig;sk::SkeletonFrame frame;};
inline bus::Bytes encode_rig(const RigFrame& f){
 if(!f.epoch||!f.rig.valid())return {};
 auto body=sk::encode(f.frame);if(body.empty()||body.size()+22>bus::max_data)return {};
 bus::Bytes b{'B','S','P','2'};
 bus::wire::put(b,f.epoch);bus::wire::put(b,static_cast<std::uint16_t>(f.rig.model));
 bus::wire::put(b,f.rig.layout);bus::wire::put(b,f.rig.revision);
 b.insert(b.end(),body.begin(),body.end());return b;
}
inline std::optional<RigFrame> decode_rig(std::span<const std::uint8_t>b){
 if(b.size()<=22||b.size()>bus::max_data||b[0]!='B'||b[1]!='S'||b[2]!='P'||b[3]!='2')return {};
 b=b.subspan(4);RigFrame f;std::uint16_t model{};
 if(!bus::wire::get(b,f.epoch)||!bus::wire::get(b,model)||!bus::wire::get(b,f.rig.layout)||
 !bus::wire::get(b,f.rig.revision)||!f.epoch)return {};
 f.rig.model=static_cast<cu::Character>(model);if(!f.rig.valid())return {};
 auto inner=sk::decode(b);if(!inner)return {};
 f.frame=std::move(*inner);return f;
}
// Call with the locally resolved layout (not a remote-supplied value) and
// current accepted appearance record; guest accepts only host-origin relay.
inline bool match(const bus::SessionContext& c,const bus::Message& m,const RigFrame& f,
 const cu::Record& rec,std::uint64_t locally_resolved_layout) noexcept {
 const auto i=f.frame.slot;
 return source(c,m,bus::Channel::pose)&&all(c,app_caps)&&
 (c.self.slot==0?m.from.slot==i:m.from.slot==0)&&current(c,i)&&
 f.epoch==c.self.world_epoch&&f.frame.world==c.world&&
 f.frame.generation==c.peers[i].identity.generation&&
 rec.canonical()&&rec.peer_generation==f.frame.generation&&
 rec.appearance.character==f.rig.model&&rec.revision==f.rig.revision&&
 locally_resolved_layout&&locally_resolved_layout==f.rig.layout;
}
}

