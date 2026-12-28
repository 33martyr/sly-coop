// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Original independent session layer for the pinned SafeHouse 0.5.469 adapter.
// No game headers, EOS, original mod packets or private service endpoints.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace slycoop::bus05469 {
using Bytes=std::vector<std::uint8_t>;
inline constexpr unsigned slots=8;
inline constexpr std::uint8_t no_slot=255;
inline constexpr unsigned channel_count=11;
inline constexpr std::uint16_t wire_version=20;   // R24: guards and bosses as players
inline constexpr std::uint32_t native_build=50469;
inline constexpr std::size_t max_data=8192, max_messages=128, max_inbox_bytes=256*1024;
inline constexpr std::uint64_t heartbeat_ms=250, deadline_ms=10000;   // a loading screen on a slow PC is not a lost player
enum class Channel:std::uint8_t { pose=1,input,world,mission,appearance,combat,objects,lobby,chat,mode };
enum Capability:std::uint64_t {
 native_roots=1ull<<0,controls=1ull<<1,native_clone=1ull<<2,solid_contact=1ull<<3,
 world=1ull<<4,mission=1ull<<5,appearance=1ull<<6,combat=1ull<<7,
 editor=1ull<<8,minigame=1ull<<9,native_hero=1ull<<10,chat=1ull<<11
};
inline constexpr std::uint64_t known_capabilities=(1ull<<12)-1;
struct Identity {
 std::uint64_t session{};
 std::uint8_t slot=no_slot;
 std::uint32_t generation{},world_epoch{};
 bool operator==(const Identity&) const = default;
 explicit operator bool() const { return session && slot<slots && generation && world_epoch; }
};
struct Message { Identity from; std::uint32_t world{}; Channel channel{}; std::uint64_t sequence{}; Bytes data; };
struct Peer { Identity identity; std::uint64_t capabilities{}; explicit operator bool() const {return bool(identity);} };
struct SessionContext { Identity self; std::uint32_t world{}; std::array<Peer,slots> peers{}; };
struct Config {std::uint64_t supported{},required{};};
enum class RejectReason:std::uint8_t { none=0,version,capability,protocol,timeout,queue,wrong_room,full,transport,kicked,banned };
enum class EventKind:std::uint8_t { ready,joined,left,world_changed,rejected,disconnected,resync_required };
struct Event { EventKind kind{}; Identity who; std::uint32_t world{}; RejectReason reason{}; };
struct PollResult { std::vector<Message> messages; std::vector<Event> events; };
struct Stats { std::uint64_t invalid{},stale{},duplicate{},overflow{},timeouts{},admissions{},disconnects{},rejections{},send_failed{}; };
inline bool valid(Config c) { return !(c.supported&~known_capabilities) && !(c.required&~c.supported); }
inline unsigned ci(Channel c){return static_cast<unsigned>(c);}
inline bool valid(Channel c){return ci(c)>0 && ci(c)<channel_count;}
inline std::uint64_t need(Channel c){
 switch(c){
 case Channel::pose:return native_roots;
 case Channel::input:return controls;
 case Channel::world:case Channel::objects:return world;
 case Channel::mission:return mission;
 case Channel::appearance:return appearance;
 case Channel::combat:return combat;
 case Channel::lobby:return 0;
 case Channel::chat:return chat;
 case Channel::mode:return minigame;
 default:return ~0ull;
 }
}
inline bool supports(std::uint64_t caps,Channel c){return valid(c)&&((caps&need(c))==need(c));}
inline bool world_ready(std::uint32_t w,Channel c){return w!=0||c==Channel::lobby||c==Channel::chat;}

namespace wire {
enum class Kind:std::uint8_t { hello=1,welcome,roster,data,ping,pong,reject };
struct Packet { Kind kind{}; Identity from; std::uint32_t world{}; Channel channel{}; std::uint64_t seq{}; Bytes data; std::uint16_t version=wire_version; std::uint32_t build=native_build; };
template<class T> void put(Bytes&b,T v){
 for(unsigned n=0;n<sizeof(T);++n)b.push_back(static_cast<std::uint8_t>(v>>(8*n)));
}
template<class T> bool get(std::span<const std::uint8_t>&b,T&v){
 if(b.size()<sizeof(T))return false;
 v=0;for(unsigned n=0;n<sizeof(T);++n)v|=static_cast<T>(static_cast<T>(b[n])<<(8*n));
 b=b.subspan(sizeof(T));return true;
}
inline Bytes encode(const Packet&p){
 if(p.data.size()>max_data)return {};
 Bytes b{'O','S','B','1'};
 put(b,p.version);put(b,p.build);put(b,static_cast<std::uint8_t>(p.kind));
 put(b,p.from.session);put(b,p.from.slot);put(b,p.from.generation);put(b,p.from.world_epoch);
 put(b,p.world);put(b,static_cast<std::uint8_t>(p.channel));put(b,p.seq);
 put(b,static_cast<std::uint16_t>(p.data.size()));b.insert(b.end(),p.data.begin(),p.data.end());return b;
}
inline bool decode(std::span<const std::uint8_t>b,Packet&p){
 if(b.size()<4||b[0]!='O'||b[1]!='S'||b[2]!='B'||b[3]!='1')return false;
 b=b.subspan(4);std::uint8_t k{},c{};std::uint16_t n{};
 if(!get(b,p.version)||!get(b,p.build)||!get(b,k)||!get(b,p.from.session)||!get(b,p.from.slot)||
 !get(b,p.from.generation)||!get(b,p.from.world_epoch)||!get(b,p.world)||!get(b,c)||!get(b,p.seq)||
 !get(b,n)||b.size()!=n||n>max_data||k<1||k>7)return false;
 p.kind=static_cast<Kind>(k);p.channel=static_cast<Channel>(c);
 if(p.kind==Kind::data?(!valid(p.channel)||!p.seq):(c!=0))return false;
 p.data.assign(b.begin(),b.end());return true;
}
inline bool version_ok(const Packet&p){return p.version==wire_version&&p.build==native_build;}
inline bool empty_ident(const Identity&i){return i.session==0&&i.slot==no_slot&&i.generation==0&&i.world_epoch==0;}
inline Bytes hello(Config c){Bytes b;put(b,c.supported);put(b,c.required);return b;}
inline bool parse_hello(std::span<const std::uint8_t>b,Config&c){return get(b,c.supported)&&get(b,c.required)&&b.empty()&&valid(c);}
struct Roster { std::uint8_t target{}; std::array<std::uint32_t,slots> gen{}; std::array<bool,slots> active{}; std::array<std::uint64_t,slots> caps{}; };
inline Bytes roster(const Roster&r){
 Bytes b;put(b,r.target);for(unsigned i=0;i<slots;++i){put(b,r.gen[i]);put(b,std::uint8_t(r.active[i]));put(b,r.caps[i]);}return b;
}
inline bool parse_roster(std::span<const std::uint8_t>b,Roster&r){
 if(!get(b,r.target)||r.target==0||r.target>=slots)return false;
 for(unsigned i=0;i<slots;++i){
  std::uint8_t a{};
  if(!get(b,r.gen[i])||!get(b,a)||!get(b,r.caps[i])||a>1||
   (a&&!r.gen[i])||(!a&&r.caps[i])||(r.caps[i]&~known_capabilities))return false;
  r.active[i]=a!=0;
 }
 return b.empty()&&r.active[0]&&r.gen[0]==1&&r.active[r.target];
}
} // wire

// Engine-independent protocol core. The transport assigns the connection slot;
// Tx enqueues one bounded frame, Drop closes that connection (optionally drain
// the final reject). Both must be called on the simulation owning thread.
// This seam permits deterministic one-way loss/dup/reorder tests.
class Core {
public:
 using Tx=std::function<bool(std::uint8_t,std::span<const std::uint8_t>)>;
 using Drop=std::function<void(std::uint8_t,bool)>;
 Core(bool host,Tx tx,Drop drop):host_(host),tx_(std::move(tx)),drop_(std::move(drop)){}
 Core(const Core&)=delete;Core& operator=(const Core&)=delete;
 const SessionContext& context()const{return ctx_;}
 Identity identity()const{return ctx_.self;}
 const std::array<Peer,slots>& peers()const{return ctx_.peers;}
 const Stats& stats()const{return stats_;}
 bool ready()const{return bool(ctx_.self);}
 bool terminal()const{return terminal_;}
 bool active_transport()const{return links_[0].open;}
 bool configure(Config cfg){
  if(!valid(cfg)||ready()||links_[0].open)return false;
  cfg_=cfg;return true;
 }
 bool start_host(Config cfg,std::uint64_t session,std::uint32_t world_id,std::uint64_t now){
  if(!host_||!session||!valid(cfg))return false;
  reset();cfg_=cfg;now_=now;ctx_.self={session,0,1,1};ctx_.world=world_id;
  generations_[0]=1;ctx_.peers[0]={ctx_.self,cfg.supported};
  event(EventKind::ready,ctx_.self);return true;
 }
 void reset(){
  ctx_={};generations_={};links_={};source_rx_={};relay_seq_={};tx_seq_={};roster_seq_=0;last_roster_=0;
  inbox_={};bytes_=0;stats_={};dirty_=false;terminal_=false;now_=0;client_slot_=0;
 }
 // Only after low-level room admission. Client passes its assigned transport ID.
 void connected(std::uint8_t slot,std::uint64_t now){
  advance(now);
  if(slot==0||slot>=slots)return;
  if(host_){
   if(!ready()||links_[slot].open)return;
   links_[slot]=Link{};links_[slot].open=true;links_[slot].last_rx=links_[slot].last_ack=links_[slot].last_ping=now_;
  }else{
   if(links_[0].open||terminal_)return;
   client_slot_=slot;links_[0]=Link{};links_[0].open=true;
   links_[0].last_rx=links_[0].last_ack=links_[0].last_ping=now_;
   if(!transmit(0,{wire::Kind::hello,{},0,{},0,wire::hello(cfg_)}))fail(0,RejectReason::queue);
  }
 }
 void disconnected(std::uint8_t slot,RejectReason reason=RejectReason::transport){
  if(host_){if(slot&&slot<slots)forget(slot,reason);}
  else if(links_[0].open||ready())forget(0,reason);
 }
 void reject_transport(RejectReason reason){
  if(host_)return;
  terminal_=(reason==RejectReason::banned||reason==RejectReason::wrong_room||reason==RejectReason::version||reason==RejectReason::capability);
  ++stats_.rejections;event(EventKind::rejected,{},reason);forget(0,reason);
 }
 // The host sends a player away; they are told why and do not try again by themselves.
 bool kick(std::uint8_t slot,RejectReason why=RejectReason::kicked){
  if(!host_||!ready()||!slot||slot>=slots||!links_[slot].admitted)return false;
  const bool told=transmit(slot,{wire::Kind::reject,ctx_.self,ctx_.world,{},0,{static_cast<std::uint8_t>(why)}});
  fail(slot,why,told);return true;
 }
 void ingest(std::uint8_t slot,std::span<const std::uint8_t> bytes,std::uint64_t now){
  advance(now);
  if(slot>=slots||(host_?slot==0:slot!=0)||!links_[slot].open)return;
  wire::Packet p;
  if(!wire::decode(bytes,p)){++stats_.invalid;if(!links_[slot].admitted)reject(slot,RejectReason::protocol);return;}
  if(!wire::version_ok(p)){++stats_.invalid;if(!links_[slot].admitted)reject(slot,RejectReason::version);return;}
  if(host_&&!links_[slot].admitted){accept_hello(slot,p);return;}
  if(!host_&&(p.kind==wire::Kind::welcome||p.kind==wire::Kind::roster)){
   accept_roster(p);return;
  }
  if(!host_&&p.kind==wire::Kind::reject){
   if(p.data.size()==1&&p.data[0]>0&&p.data[0]<=static_cast<unsigned>(RejectReason::banned)
       &&p.from.slot==0&&p.from.generation==1&&bool(p.from)
       &&(!ready()||p.from==ctx_.peers[0].identity)){
    auto reason=static_cast<RejectReason>(p.data[0]);
    terminal_=reason==RejectReason::version||reason==RejectReason::capability||reason==RejectReason::protocol||reason==RejectReason::kicked||reason==RejectReason::banned;
    ++stats_.rejections;event(EventKind::rejected,ctx_.self,reason);fail(0,reason,false);
   }else ++stats_.invalid;
   return;
  }
  if(!links_[slot].admitted||!ready()){++stats_.invalid;return;}
  if(p.from.slot>=slots||(!host_&&p.kind!=wire::Kind::data&&p.from.slot!=0)
      ||(host_&&p.from.slot!=slot)||p.from!=ctx_.peers[p.from.slot].identity||p.world!=ctx_.world){
   ++stats_.stale;return;
  }
  auto &l=links_[slot];
  if(p.kind==wire::Kind::ping&&p.seq&&p.data.empty()){
   if(p.seq<=l.rx_ping){++stats_.duplicate;return;}
   l.rx_ping=p.seq;l.last_rx=now_;
   if(!transmit(slot,{wire::Kind::pong,ctx_.self,ctx_.world,{},p.seq,{}}))fail(slot,RejectReason::queue);
   return;
  }
  if(p.kind==wire::Kind::pong&&p.seq&&p.data.empty()){
   if(p.seq<=l.ack_ping||p.seq>l.sent_ping){++stats_.duplicate;return;}
   l.ack_ping=p.seq;l.last_ack=l.last_rx=now_;return;
  }
  if(p.kind!=wire::Kind::data||!world_ready(ctx_.world,p.channel)||(!host_&&p.from.slot==ctx_.self.slot)
      ||!supports(ctx_.peers[p.from.slot].capabilities,p.channel)
      ||!supports(ctx_.peers[ctx_.self.slot].capabilities,p.channel)){
   ++stats_.invalid;return;
  }
  auto& previous=source_rx_[p.from.slot][ci(p.channel)];
  if(p.seq<=previous){++stats_.duplicate;return;}
  previous=p.seq;l.last_rx=now_;
  if(inbox_.messages.size()>=max_messages||bytes_+p.data.size()>max_inbox_bytes){
   ++stats_.overflow;fail(slot,RejectReason::queue);return;
  }
  bytes_+=p.data.size();inbox_.messages.push_back({p.from,p.world,p.channel,p.seq,std::move(p.data)});
 }
 void tick(std::uint64_t now){
  advance(now);
  for(unsigned i=host_?1:0;i<(host_?slots:1);++i){
   auto& l=links_[i];if(!l.open)continue;
   if(now_-l.last_rx>deadline_ms||now_-l.last_ack>deadline_ms){
    ++stats_.timeouts;fail(static_cast<std::uint8_t>(i),RejectReason::timeout);continue;
   }
   if(l.admitted&&now_-l.last_ping>=heartbeat_ms){
    if(l.sent_ping==std::numeric_limits<std::uint64_t>::max()){
     fail(static_cast<std::uint8_t>(i),RejectReason::protocol);continue;
    }
    ++l.sent_ping;l.last_ping=now_;
    if(!transmit(static_cast<std::uint8_t>(i),{wire::Kind::ping,ctx_.self,ctx_.world,{},l.sent_ping,{}}))
     fail(static_cast<std::uint8_t>(i),RejectReason::queue);
   }
  }
  if(host_&&dirty_)publish_roster();
 }
 // Caller invokes only for a confirmed native transition/reload, not Pause/Esc.
 bool set_world(std::uint32_t world_id){
  if(!host_||!ready()||ctx_.self.world_epoch==std::numeric_limits<std::uint32_t>::max())return false;
  ctx_.world=world_id;++ctx_.self.world_epoch;
  for(auto &p:ctx_.peers)if(p)p.identity.world_epoch=ctx_.self.world_epoch;
  source_rx_={};relay_seq_={};tx_seq_={};clear_messages();
  // Roster must be queued before data from the new epoch, including a same-map reload.
  event(EventKind::world_changed,ctx_.self);dirty_=true;publish_roster();return true;
 }
 bool send(Channel c,std::span<const std::uint8_t>b){
  if(host_)return false; // host uses send_to or broadcast explicitly
  auto p=outgoing(c,b);return p.seq&&transmit(0,p);
 }
 bool send_to(std::uint8_t dest,Channel c,std::span<const std::uint8_t>b){
  if(!host_||!eligible(dest,c))return false;
  if(dirty_)publish_roster();
  if(!eligible(dest,c))return false;
  auto p=outgoing(c,b);return p.seq&&transmit(dest,p);
 }
 // Returned count is enqueued recipients, not delivery confirmation.
 unsigned broadcast(Channel c,std::span<const std::uint8_t>b){
  if(!host_)return 0;
  if(dirty_)publish_roster();
  auto p=outgoing(c,b);if(!p.seq)return 0;
  unsigned sent=0;for(std::uint8_t i=1;i<slots;++i)if(eligible(i,c)&&transmit(i,p))++sent;return sent;
 }
 // Explicit trusted-app decision, never automatic. Input/pose observations are
 // not authorization for native contacts, health, inventory or mission state.
 // Only exactly current identity/world and a previously accepted sequence can relay.
 unsigned relay(const Message&m){
  if(!host_||m.from.slot==0||m.from.slot>=slots||!valid(m.channel)||!world_ready(ctx_.world,m.channel)||m.data.size()>max_data||
   m.from!=ctx_.peers[m.from.slot].identity||m.world!=ctx_.world||
   !m.sequence||m.sequence>source_rx_[m.from.slot][ci(m.channel)]||m.sequence<=relay_seq_[m.from.slot][ci(m.channel)]||
   !supports(ctx_.peers[m.from.slot].capabilities,m.channel))return 0;
  if(dirty_)publish_roster();
  if(m.from!=ctx_.peers[m.from.slot].identity)return 0;
  relay_seq_[m.from.slot][ci(m.channel)]=m.sequence;
  wire::Packet p{wire::Kind::data,m.from,m.world,m.channel,m.sequence,m.data};
  unsigned sent=0;for(std::uint8_t i=1;i<slots;++i)if(i!=m.from.slot&&eligible(i,m.channel)&&transmit(i,p))++sent;return sent;
 }
 PollResult take(){bytes_=0;return std::exchange(inbox_,{});}
private:
 struct Link {bool open{},admitted{};std::uint64_t last_rx{},last_ack{},last_ping{},sent_ping{},ack_ping{},rx_ping{};};
 bool host_{},dirty_{},terminal_{};
 std::uint8_t client_slot_{};
 Tx tx_;Drop drop_;Config cfg_;SessionContext ctx_;Stats stats_;
 std::array<Link,slots> links_{};
 std::array<std::uint32_t,slots> generations_{};
 std::array<std::array<std::uint64_t,channel_count>,slots> source_rx_{},relay_seq_{};
 std::array<std::uint64_t,channel_count> tx_seq_{};
 std::uint64_t now_{},roster_seq_{},last_roster_{};
 PollResult inbox_;
 std::size_t bytes_{};
 void advance(std::uint64_t now){now_=std::max(now_,now);}
 void clear_messages(){inbox_.messages.clear();bytes_=0;}
 void clear_source(std::uint8_t slot){
  source_rx_[slot]={};relay_seq_[slot]={};
  auto& v=inbox_.messages;
  v.erase(std::remove_if(v.begin(),v.end(),[&](const Message&m){if(m.from.slot!=slot)return false;bytes_-=m.data.size();return true;}),v.end());
 }
 void event(EventKind k,Identity who,RejectReason reason={}){
  if(inbox_.events.size()>=64){
   inbox_.events.clear();inbox_.events.push_back({EventKind::resync_required,ctx_.self,ctx_.world,RejectReason::queue});++stats_.overflow;
  }
  inbox_.events.push_back({k,who,ctx_.world,reason});
 }
 bool transmit(std::uint8_t slot,const wire::Packet&p){
  auto bytes=wire::encode(p);if(!bytes.empty()&&tx_(slot,bytes))return true;
  ++stats_.send_failed;return false;
 }
 bool eligible(std::uint8_t dest,Channel c)const{
  return ready()&&dest>0&&dest<slots&&links_[dest].admitted&&ctx_.peers[dest]
    &&supports(ctx_.peers[dest].capabilities,c);
 }
 wire::Packet outgoing(Channel c,std::span<const std::uint8_t> b){
  if(!ready()||!valid(c)||!world_ready(ctx_.world,c)||!supports(ctx_.peers[ctx_.self.slot].capabilities,c)||
     b.size()>max_data||tx_seq_[ci(c)]==std::numeric_limits<std::uint64_t>::max())return {};
  return {wire::Kind::data,ctx_.self,ctx_.world,c,++tx_seq_[ci(c)],Bytes(b.begin(),b.end())};
 }
 void forget(std::uint8_t slot,RejectReason reason){
  if(host_){
   if(!links_[slot].open)return;
   auto who=ctx_.peers[slot].identity;links_[slot]={};
   ctx_.peers[slot]={};clear_source(slot);
   if(who){++stats_.disconnects;event(EventKind::left,who,reason);dirty_=true;}
  }else{
   auto was=ctx_.self;const bool open=links_[0].open;
   ctx_={};links_={};generations_={};source_rx_={};relay_seq_={};tx_seq_={};last_roster_=0;client_slot_=0;clear_messages();
   if(open||was){++stats_.disconnects;event(EventKind::disconnected,was,reason);}
  }
 }
 void fail(std::uint8_t slot,RejectReason reason,bool drain=false){
  forget(slot,reason);drop_(slot,drain);
 }
 void reject(std::uint8_t slot,RejectReason reason){
  ++stats_.rejections;
  if(host_){
   Identity pending=ctx_.self;pending.slot=slot;pending.generation=0;
   event(EventKind::rejected,pending,reason);
   bool queued=ready()&&transmit(slot,{wire::Kind::reject,ctx_.self,ctx_.world,{},0,{static_cast<std::uint8_t>(reason)}});
   fail(slot,reason,queued);
  }else{
   terminal_=reason==RejectReason::version||reason==RejectReason::capability||reason==RejectReason::protocol;
   event(EventKind::rejected,ctx_.self,reason);fail(0,reason);
  }
 }
 wire::Roster make_roster(std::uint8_t to)const{
  wire::Roster r;r.target=to;r.gen=generations_;
  for(unsigned i=0;i<slots;++i){r.active[i]=bool(ctx_.peers[i]);r.caps[i]=ctx_.peers[i].capabilities;}return r;
 }
 bool roster_to(std::uint8_t i,wire::Kind k,std::uint64_t seq){
  return transmit(i,{k,ctx_.self,ctx_.world,{},seq,wire::roster(make_roster(i))});
 }
 void publish_roster(){
  dirty_=false;if(!ready())return;
  if(roster_seq_==std::numeric_limits<std::uint64_t>::max()){
   for(std::uint8_t i=1;i<slots;++i){if(links_[i].open)fail(i,RejectReason::protocol);}
   return;
  }
  const auto sequence=++roster_seq_;
  for(std::uint8_t i=1;i<slots;++i)if(links_[i].admitted&&!roster_to(i,wire::Kind::roster,sequence))
    fail(i,RejectReason::queue);
 }
 void accept_hello(std::uint8_t slot,const wire::Packet&p){
  Config c;
  if(p.kind!=wire::Kind::hello||!wire::empty_ident(p.from)||p.world||p.seq||!wire::parse_hello(p.data,c)){
   ++stats_.invalid;reject(slot,RejectReason::protocol);return;
  }
  if((cfg_.required&~c.supported)||(c.required&~cfg_.supported)){
   reject(slot,RejectReason::capability);return;
  }
  if(generations_[slot]==std::numeric_limits<std::uint32_t>::max()||
     roster_seq_==std::numeric_limits<std::uint64_t>::max()){
   reject(slot,RejectReason::protocol);return;
  }
  auto who=ctx_.self;who.slot=slot;who.generation=++generations_[slot];
  ctx_.peers[slot]={who,c.supported&cfg_.supported};
  auto&l=links_[slot];l.admitted=true;l.last_rx=l.last_ack=l.last_ping=now_;
  clear_source(slot);
  if(!roster_to(slot,wire::Kind::welcome,++roster_seq_)){fail(slot,RejectReason::queue);return;}
  ++stats_.admissions;event(EventKind::joined,who);dirty_=true;
 }
 void accept_roster(const wire::Packet&p){
  wire::Roster r;
  const bool first=!ready();
  if(!p.seq||!bool(p.from)||p.from.slot!=0||p.from.generation!=1||
    !wire::parse_roster(p.data,r)||r.target!=client_slot_||
    (first?p.kind!=wire::Kind::welcome:p.kind!=wire::Kind::roster)){
   ++stats_.invalid;if(first)reject(0,RejectReason::protocol);return;
  }
  if(!first&&(p.from.session!=ctx_.self.session||p.seq<=last_roster_||p.from.world_epoch<ctx_.self.world_epoch||
      (p.from.world_epoch==ctx_.self.world_epoch&&p.world!=ctx_.world)||
      r.gen[r.target]!=ctx_.self.generation)){
   ++stats_.stale;return;
  }
  if((cfg_.required&~r.caps[r.target])||(r.caps[r.target]&~cfg_.supported)||
      (r.caps[r.target]&~r.caps[0])){
   reject(0,RejectReason::capability);return;
  }
  for(unsigned i=0;i<slots;++i)if(r.gen[i]<generations_[i]||
      (!r.active[i]&&i==r.target)||(r.caps[i]&~r.caps[0])||
      (!first&&i!=0&&r.active[i]&&!ctx_.peers[i]&&r.gen[i]==generations_[i])){
   ++stats_.stale;return;
  }
  const bool changed=!first&&p.from.world_epoch!=ctx_.self.world_epoch;
  const auto old=ctx_;
  ctx_.world=p.world;
  for(std::uint8_t i=0;i<slots;++i){
   Identity id=p.from;id.slot=i;id.generation=r.gen[i];
   ctx_.peers[i]=r.active[i]?Peer{id,r.caps[i]}:Peer{};
   if(old.peers[i].identity!=ctx_.peers[i].identity)clear_source(i);
  }
  generations_=r.gen;ctx_.self=ctx_.peers[r.target].identity;
  last_roster_=p.seq;
  auto&l=links_[0];l.last_rx=now_;
  if(first){l.admitted=true;l.last_ack=l.last_ping=now_;++stats_.admissions;event(EventKind::ready,ctx_.self);}
  if(changed){source_rx_={};relay_seq_={};tx_seq_={};clear_messages();event(EventKind::world_changed,ctx_.self);}
  for(std::uint8_t i=0;i<slots;++i)if(i!=r.target){
   if(old.peers[i]&&(!ctx_.peers[i]||old.peers[i].identity.generation!=ctx_.peers[i].identity.generation))
    event(EventKind::left,old.peers[i].identity);
   if(ctx_.peers[i]&&(!old.peers[i]||old.peers[i].identity.generation!=ctx_.peers[i].identity.generation))
    event(EventKind::joined,ctx_.peers[i].identity);
  }
 }
};
} // namespace slycoop::bus05469
