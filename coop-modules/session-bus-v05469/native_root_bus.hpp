// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// R9 Sync migration fixture: one SessionBus identity for native observational
// roots and separately authorized legacy control commands. Not an engine hook.
#pragma once
#include "session_bus.hpp"
#include "coop_state.hpp"
#include <bit>
#include <cmath>
#include <optional>

namespace slycoop::bus05469::native_bridge {
namespace st=slycoop::state;
inline constexpr std::uint64_t root_lease_ms=750;
inline constexpr unsigned control_bits=1|2; // delivered R9 Sync jump and sprint; no unverified action extension
struct Root { Identity source; std::uint64_t sample{}; st::Pose pose; };
struct Observation { std::uint64_t sample{}; st::Pose pose; };
struct Input { std::uint32_t command{}; st::Controls held; };
struct Receipt { std::uint32_t command{}; };
inline bool valid_pose(const st::Pose&p){
 constexpr std::int64_t M=100000000;
 return std::abs(std::int64_t(p.x_mm))<=M&&std::abs(std::int64_t(p.y_mm))<=M&&
        std::abs(std::int64_t(p.z_mm))<=M&&p.animation>=0xA011&&p.animation<=0xA015;
}
inline bool valid_controls(st::Controls c){return c.x!=-128&&c.z!=-128&&(c.buttons&~control_bits)==0;}
inline bool play(const SessionContext&c,std::uint32_t local_world){
 return bool(c.self)&&local_world!=0&&c.world==local_world&&c.self.slot<slots&&
    c.peers[c.self.slot].identity==c.self;
}
inline bool source(const SessionContext&c,const Message&m,Channel channel,std::uint32_t local_world){
 return play(c,local_world)&&m.channel==channel&&m.world==local_world&&m.sequence&&
    bool(m.from)&&m.from.slot<slots&&m.from==c.peers[m.from.slot].identity&&
    m.from.session==c.self.session&&m.from.world_epoch==c.self.world_epoch&&
    supports(c.peers[m.from.slot].capabilities,channel)&&supports(c.peers[c.self.slot].capabilities,channel);
}
inline bool prefix(std::span<const std::uint8_t>&b,const std::array<std::uint8_t,4>&p){
 if(b.size()<p.size()||!std::equal(p.begin(),p.end(),b.begin()))return false;
 b=b.subspan(p.size());return true;
}
inline void put_pose(Bytes&b,const st::Pose&p){
 wire::put(b,std::bit_cast<std::uint32_t>(p.x_mm));wire::put(b,std::bit_cast<std::uint32_t>(p.y_mm));
 wire::put(b,std::bit_cast<std::uint32_t>(p.z_mm));wire::put(b,p.yaw);wire::put(b,p.animation);
}
inline bool get_pose(std::span<const std::uint8_t>&b,st::Pose&p){
 std::uint32_t x{},y{},z{};
 if(!wire::get(b,x)||!wire::get(b,y)||!wire::get(b,z)||!wire::get(b,p.yaw)||!wire::get(b,p.animation))return false;
 p.x_mm=std::bit_cast<std::int32_t>(x);p.y_mm=std::bit_cast<std::int32_t>(y);p.z_mm=std::bit_cast<std::int32_t>(z);
 return valid_pose(p);
}
inline Bytes encode(Observation a){
 if(!a.sample||!valid_pose(a.pose))return {};
 Bytes b{'B','R','O','1'};wire::put(b,a.sample);put_pose(b,a.pose);return b;
}
inline std::optional<Observation> decode_observation(std::span<const std::uint8_t>b){
 Observation a;
 if(!prefix(b,{'B','R','O','1'})||!wire::get(b,a.sample)||!a.sample||!get_pose(b,a.pose)||!b.empty())return {};
 return a;
}
inline Bytes encode(Input a){
 if(!a.command||!valid_controls(a.held))return {};
 Bytes b{'B','I','N','1'};wire::put(b,a.command);wire::put(b,std::bit_cast<std::uint8_t>(a.held.x));
 wire::put(b,std::bit_cast<std::uint8_t>(a.held.z));wire::put(b,a.held.buttons);return b;
}
inline std::optional<Input> decode_input(std::span<const std::uint8_t>b){
 Input a;std::uint8_t x{},z{};
 if(!prefix(b,{'B','I','N','1'})||!wire::get(b,a.command)||!a.command||!wire::get(b,x)||
    !wire::get(b,z)||!wire::get(b,a.held.buttons)||!b.empty())return {};
 a.held.x=std::bit_cast<std::int8_t>(x);a.held.z=std::bit_cast<std::int8_t>(z);
 if(!valid_controls(a.held))return {};
 return a;
}
inline Bytes encode(Receipt a){if(!a.command)return {};Bytes b{'B','I','A','1'};wire::put(b,a.command);return b;}
inline std::optional<Receipt> decode_receipt(std::span<const std::uint8_t>b){
 Receipt a;if(!prefix(b,{'B','I','A','1'})||!wire::get(b,a.command)||!a.command||!b.empty())return {};return a;
}
inline std::optional<Receipt> receive_ack(const SessionContext&c,const Message&m,std::uint32_t local_world){
 return c.self.slot!=0&&source(c,m,Channel::input,local_world)&&m.from.slot==0?decode_receipt(m.data):std::nullopt;
}
class Observer {
 Identity last_{};std::uint64_t sequence_{};
public:
 std::optional<Observation> sample(const SessionContext&ctx,std::uint32_t local_world,const st::Pose&p){
  if(!play(ctx,local_world)||!valid_pose(p)||!supports(ctx.peers[ctx.self.slot].capabilities,Channel::pose))return {};
  if(last_!=ctx.self){last_=ctx.self;sequence_=0;}
  if(sequence_==UINT64_MAX)return {};
  return Observation{++sequence_,p};
 }
};
struct RootEntry {Root root;std::uint16_t age_ms{};};
using RootFrame=std::array<std::optional<RootEntry>,slots>;
inline Bytes encode_roster(const RootFrame&f){
 Bytes b{'B','R','S','1'};std::uint8_t n=0;for(auto&r:f)if(r)++n;wire::put(b,n);
 for(std::uint8_t i=0;i<slots;++i)if(f[i]){
  const auto&r=*f[i];
  if(!r.root.source||r.root.source.slot!=i||!r.root.sample||!valid_pose(r.root.pose)||r.age_ms>=root_lease_ms)return {};
  wire::put(b,i);wire::put(b,r.root.source.generation);wire::put(b,r.root.sample);put_pose(b,r.root.pose);wire::put(b,r.age_ms);
 }
 return b;
}
inline std::optional<RootFrame> decode_roster(std::span<const std::uint8_t>b,const SessionContext&c){
 RootFrame f{};std::uint8_t n{};
 if(!prefix(b,{'B','R','S','1'})||!wire::get(b,n)||n>slots)return {};
 for(unsigned j=0;j<n;++j){
  std::uint8_t i{};std::uint32_t gen{};RootEntry e;
  if(!wire::get(b,i)||i>=slots||f[i]||!wire::get(b,gen)||!gen||!wire::get(b,e.root.sample)||!e.root.sample||
     !get_pose(b,e.root.pose)||!wire::get(b,e.age_ms)||e.age_ms>=root_lease_ms)return {};
  if(!c.peers[i]||c.peers[i].identity.generation!=gen||!supports(c.peers[i].capabilities,Channel::pose))return {};
  e.root.source=c.peers[i].identity;f[i]=e;
 }
 if(!b.empty())return {};
 return f;
}
inline double distance(const st::Pose&a,const st::Pose&b){
 const double x=(double(a.x_mm)-b.x_mm)*.1,y=(double(a.y_mm)-b.y_mm)*.1,z=(double(a.z_mm)-b.z_mm)*.1;
 return std::sqrt(x*x+y*y+z*z);
}
class HostRoots {
 struct Cached {Root value;std::uint64_t at{};bool present{};};
 std::array<Cached,slots> roots_{};
 bool store(Identity id,Observation a,std::uint64_t now){
  if(!id||!a.sample||!valid_pose(a.pose))return false;
  auto &old=roots_[id.slot];
  if(old.value.source==id){
   if(a.sample<=old.value.sample||now<old.at)return false;
   // Prior R9 generous visual-only speed envelope. Long stream discontinuity
   // may reappear at its actual root; it never grants simulation authority.
   if(old.present&&now-old.at<root_lease_ms&&distance(a.pose,old.value.pose)>95.+1.95*double(now-old.at))return false;
  }
  old={{id,a.sample,a.pose},now,true};return true;
 }
public:
 bool local(const SessionContext&c,std::uint32_t local_world,Observation a,std::uint64_t now){
  return play(c,local_world)&&c.self.slot==0&&supports(c.peers[0].capabilities,Channel::pose)&&store(c.self,a,now);
 }
 bool accept(const SessionContext&c,const Message&m,std::uint32_t local_world,std::uint64_t now){
  if(c.self.slot!=0||m.from.slot==0||!source(c,m,Channel::pose,local_world))return false;
  const auto a=decode_observation(m.data);return a&&store(m.from,*a,now);
 }
 void withdraw(const SessionContext&c,std::uint8_t slot){
  if(slot<slots&&roots_[slot].value.source==c.peers[slot].identity)roots_[slot].present=false;
 }
 std::optional<RootEntry> entry(const SessionContext&c,std::uint32_t local_world,std::uint8_t i,std::uint64_t now)const{
  if(!play(c,local_world)||i>=slots||!c.peers[i])return {};
  const auto&r=roots_[i];
  if(!r.present||r.value.source!=c.peers[i].identity||now<r.at||now-r.at>=root_lease_ms)return {};
  return RootEntry{r.value,static_cast<std::uint16_t>(now-r.at)};
 }
 RootFrame frame(const SessionContext&c,std::uint32_t local_world,std::uint64_t now)const{
  RootFrame f{};if(c.self.slot!=0)return f;
  for(std::uint8_t i=0;i<slots;++i)f[i]=entry(c,local_world,i,now);
  return f;
 }
 std::optional<Root> remote(const SessionContext&c,std::uint32_t local_world,std::uint8_t i,std::uint64_t now)const{
  if(i==c.self.slot||c.self.slot!=0)return {};
  auto e=entry(c,local_world,i,now);return e?std::optional<Root>(e->root):std::nullopt;
 }
};
class GuestRoots {
 struct Cached {Root value;std::uint64_t expires{};bool present{};};
 std::array<Cached,slots> roots_{};
 Identity receiver_{};
 std::uint64_t latest_seq_{};
public:
 bool accept(const SessionContext&c,const Message&m,std::uint32_t local_world,std::uint64_t now){
  if(c.self.slot==0||m.from.slot!=0||!source(c,m,Channel::pose,local_world))return false;
  if(receiver_!=c.self){receiver_=c.self;roots_={};latest_seq_=0;}
  if(m.sequence<=latest_seq_)return false;
  const auto f=decode_roster(m.data,c);if(!f)return false;
  auto next=roots_;
  for(std::uint8_t i=0;i<slots;++i){
   const auto& e=(*f)[i];
   auto& old=next[i];
   if(old.value.source!=c.peers[i].identity)old={};
   if(!e){old.present=false;continue;}
   const auto expires=now+(root_lease_ms-e->age_ms);
   if(old.value.source==e->root.source){
    if(e->root.sample<old.value.sample)return false;
    if(e->root.sample==old.value.sample){
     if(e->root.pose!=old.value.pose)return false;
     // Repeated snapshots cannot renew a sample's lease or resurrect a withdrawn sample.
     old.expires=std::min(old.expires,expires);
     continue;
    }
   }
   old={e->root,expires,true};
  }
  roots_=next;latest_seq_=m.sequence;return true;
 }
 std::optional<Root> remote(const SessionContext&c,std::uint32_t local_world,std::uint8_t i,std::uint64_t now)const{
  if(!play(c,local_world)||receiver_!=c.self||i>=slots||i==c.self.slot||!c.peers[i])return {};
  const auto&r=roots_[i];if(!r.present||now>=r.expires||r.value.source!=c.peers[i].identity)return {};
  return r.value;
 }
};

// Trusted integration binds Bus identity to the ACTUAL legacy engine state
// after its join/load transition. Never infer legacy generation from slot or
// Bus generation, and never reset legacy.last_sequence on same-map reload.
class ControlsHost {
 struct Binding {Identity bus;std::uint32_t legacy_generation{},legacy_context{},acked{};st::Controls last{};};
 std::array<Binding,slots> map_{};
public:
 bool bind(const SessionContext&c,const st::Snapshot&w,std::uint8_t i){
  if(c.self.slot!=0||!play(c,w.world)||i==0||i>=slots||!c.peers[i]||!w.players[i].connected||
     !w.players[i].generation||!w.context||!supports(c.peers[i].capabilities,Channel::input))return false;
  const Binding fresh{c.peers[i].identity,w.players[i].generation,w.context,0,{}};
  auto &old=map_[i];
  if(old.bus==fresh.bus){
   // A changing legacy context/generation without a real Bus transition is not safe.
   return old.legacy_generation==fresh.legacy_generation&&old.legacy_context==fresh.legacy_context;
  }
  old=fresh;return true;
 }
 void clear(std::uint8_t i){if(i>0&&i<slots)map_[i]={};}
 template<class Apply> std::optional<Receipt> process(const SessionContext&c,const Message&m,st::HostState&legacy,Apply&&apply){
  const auto& w=legacy.snapshot();
  if(c.self.slot!=0||m.from.slot==0||!source(c,m,Channel::input,w.world))return {};
  const auto input=decode_input(m.data);if(!input)return {};
  const auto i=m.from.slot;auto &b=map_[i];const auto&p=w.players[i];
  if(b.bus!=m.from||!p.connected||p.generation!=b.legacy_generation||w.context!=b.legacy_context||
     p.life!=st::Life::alive)return {};
  if(b.acked&&input->command==b.acked)return input->held==b.last?std::optional<Receipt>{{b.acked}}:std::nullopt;
  if(b.acked==UINT32_MAX||input->command!=b.acked+1||p.last_sequence==UINT32_MAX)return {};
  const auto translated=st::Command::input(b.legacy_generation,p.last_sequence+1,b.legacy_context,input->held);
  // Caller applies through the canonical host motor (fixture uses HostState::apply).
  if(apply(i,translated)!=st::Result::applied)return {};
  const auto&after=legacy.snapshot();
  if(after.world!=c.world||after.context!=b.legacy_context||!after.players[i].connected||
     after.players[i].generation!=b.legacy_generation||after.players[i].last_sequence!=translated.sequence)return {};
  b.acked=input->command;b.last=input->held;return Receipt{b.acked};
 }
};
} // namespace slycoop::bus05469::native_bridge
