#include "tcp_bus.hpp"
#include "native_root_bus.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>
using namespace slycoop::bus05469;
namespace nb=slycoop::bus05469::native_bridge;
namespace st=slycoop::state;
int checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";std::exit(1);}}while(0)
constexpr Config cfg{native_roots|controls,native_roots|controls};
int main(){
 HostBus host;ClientBus a,b;
 nb::HostRoots roots;nb::GuestRoots va,vb;nb::Observer oh,oa,ob;
 nb::ControlsHost inputs;st::HostState legacy;
 CHECK(legacy.load_world(3));CHECK(legacy.load_world(3));
 // Intentionally make legacy generation and map context NOT the Bus values.
 for(unsigned t=0;t<3;++t)for(std::uint8_t i:{1,2}){CHECK(legacy.join(i));CHECK(legacy.leave(i));}
 CHECK(host.listen("ROOT-BUS-QA",cfg,3));
 CHECK(a.connect("ROOT-BUS-QA",host.port(),cfg));CHECK(b.connect("ROOT-BUS-QA",host.port(),cfg));
 std::uint64_t now=10000;
 unsigned accepted_roots=0,applied=0,aacks=0,backs=0;
 std::vector<Message> host_messages,a_messages,b_messages;
 auto apply=[&](std::uint8_t slot,const st::Command&c){++applied;return legacy.apply(slot,c);};
 auto step=[&]{
  auto f=host.poll();
  for(const auto&e:f.events){
   if(e.kind==EventKind::joined){
    CHECK(legacy.join(e.who.slot));
    const auto& w=legacy.snapshot();
    // Existing trusted host-owned input before bridge binding.
    CHECK(legacy.apply(e.who.slot,st::Command::input(w.players[e.who.slot].generation,1,w.context,{}))==st::Result::applied);
    CHECK(inputs.bind(host.context(),legacy.snapshot(),e.who.slot));
   }else if(e.kind==EventKind::left&&legacy.snapshot().players[e.who.slot].connected){
    inputs.clear(e.who.slot);CHECK(legacy.leave(e.who.slot));
   }
  }
  for(const auto&m:f.messages){
   host_messages.push_back(m);
   if(m.channel==Channel::pose){if(roots.accept(host.context(),m,3,now))++accepted_roots;}
   if(m.channel==Channel::input)if(auto ack=inputs.process(host.context(),m,legacy,apply))
      CHECK(host.send_to(m.from.slot,Channel::input,nb::encode(*ack)));
  }
  auto receive=[&](ClientBus&c,nb::GuestRoots&v,unsigned&acks,std::vector<Message>&messages){
   for(const auto&m:c.poll().messages){
    messages.push_back(m);
    if(m.channel==Channel::pose)CHECK(v.accept(c.context(),m,3,now));
    if(m.channel==Channel::input){CHECK(nb::receive_ack(c.context(),m,3));++acks;}
   }
  };
  receive(a,va,aacks,a_messages);receive(b,vb,backs,b_messages);
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
 };
 auto wait=[&](auto condition){
  const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  while(std::chrono::steady_clock::now()<end){step();if(condition())return true;}
  return false;
 };
 CHECK(wait([&]{return a.ready()&&b.ready()&&a.peers()[b.identity().slot]&&b.peers()[a.identity().slot];}));
 auto aid=a.identity(),bid=b.identity();CHECK(aid.slot!=bid.slot&&aid.session==bid.session);
 CHECK(legacy.snapshot().players[aid.slot].generation!=aid.generation);
 CHECK(legacy.snapshot().context!=aid.world_epoch);
 const st::Pose hp{1000,2000,3000,1200,0xA011},ap{4000,5000,6000,2400,0xA012},bp{7000,8000,9000,3600,0xA014};
 auto obs_h=oh.sample(host.context(),3,hp),obs_a=oa.sample(a.context(),3,ap),obs_b=ob.sample(b.context(),3,bp);
 CHECK(obs_h&&obs_a&&obs_b&&obs_a->sample==1);
 CHECK(!oa.sample(a.context(),9,ap));
 CHECK(!oa.sample(a.context(),3,st::Pose{0,0,0,0,0xA016}));
 CHECK(nb::encode(nb::Input{1,{-128,0,0}}).empty());
 CHECK(nb::encode(nb::Input{1,{0,0,4}}).empty());
 CHECK(roots.local(host.context(),3,*obs_h,now));
 CHECK(a.send(Channel::pose,nb::encode(*obs_a)));CHECK(b.send(Channel::pose,nb::encode(*obs_b)));
 CHECK(wait([&]{return accepted_roots==2;}));
 CHECK(roots.remote(host.context(),3,aid.slot,now)->pose==ap);
 CHECK(roots.remote(host.context(),3,bid.slot,now)->pose==bp);
 CHECK(!roots.remote(host.context(),3,0,now));
 auto publish=[&]{auto payload=nb::encode_roster(roots.frame(host.context(),3,now));CHECK(!payload.empty());return host.broadcast(Channel::pose,payload);};
 CHECK(publish()==2);
 CHECK(wait([&]{return va.remote(a.context(),3,bid.slot,now)&&vb.remote(b.context(),3,aid.slot,now);}));
 auto ar=va.remote(a.context(),3,bid.slot,now),br=vb.remote(b.context(),3,aid.slot,now);
 CHECK(ar->source==bid&&ar->sample==obs_b->sample&&ar->pose==bp);
 CHECK(br->source==aid&&br->sample==obs_a->sample&&br->pose==ap);
 CHECK(va.remote(a.context(),3,0,now)->pose==hp&&vb.remote(b.context(),3,0,now)->source==host.identity());
 CHECK(!va.remote(a.context(),3,aid.slot,now)&&!vb.remote(b.context(),3,bid.slot,now));
 CHECK(!va.remote(a.context(),99,bid.slot,now));
 auto previous_pose=host_messages.front();
 auto forged=previous_pose;forged.from.generation++;CHECK(!roots.accept(host.context(),forged,3,now));
 forged=previous_pose;forged.from.session++;CHECK(!roots.accept(host.context(),forged,3,now));
 forged=previous_pose;forged.world=4;CHECK(!roots.accept(host.context(),forged,3,now));
 CHECK(!roots.accept(host.context(),previous_pose,3,now)); // sample replay
 auto old_roster=a_messages.front();auto not_host=old_roster;not_host.from=bid;
 CHECK(!va.accept(a.context(),not_host,3,now));
 // Duplicate app input retries have new Bus packet sequence, but no second native input.
 const nb::Input i1{1,{47,-22,1}};
 CHECK(a.send(Channel::input,nb::encode(i1)));
 CHECK(wait([&]{return aacks==1;}));CHECK(applied==1);
 CHECK(legacy.snapshot().players[aid.slot].last_sequence==2);
 CHECK(legacy.snapshot().players[aid.slot].held==i1.held);
 auto old_input=host_messages.back();
 CHECK(a.send(Channel::input,nb::encode(i1)));
 CHECK(wait([&]{return aacks==2;}));CHECK(applied==1);
 CHECK(a.send(Channel::input,nb::encode(nb::Input{1,{0,0,0}})));
 CHECK(a.send(Channel::input,nb::encode(nb::Input{3,{0,0,0}})));
 auto message_count=host_messages.size();
 CHECK(wait([&]{return host_messages.size()>=message_count+2;}));
 CHECK(applied==1&&aacks==2);
 CHECK(a.send(Channel::input,nb::encode(nb::Input{2,{0,0,0}})));
 CHECK(b.send(Channel::input,nb::encode(nb::Input{1,{-30,20,2}})));
 CHECK(wait([&]{return aacks==3&&backs==1;}));CHECK(applied==3);
 CHECK(legacy.snapshot().players[aid.slot].last_sequence==3);
 CHECK(legacy.snapshot().players[bid.slot].held==st::Controls({-30,20,2}));
 // Visual observation never changed actual authority pose.
 CHECK(!legacy.snapshot().players[aid.slot].pose_ready&&!legacy.snapshot().players[bid.slot].pose_ready);
 // Same samples cannot extend lease via roster refresh; expired roots disappear.
 now+=500;CHECK(publish()==2);CHECK(wait([&]{return a_messages.size()>=4;}));
 now+=250;CHECK(!roots.remote(host.context(),3,bid.slot,now));CHECK(!va.remote(a.context(),3,bid.slot,now));
 // Confirmed same-map native reload, not menu. Legacy seq persists; Bus epoch advances.
 const auto legacy_seq=legacy.snapshot().players[aid.slot].last_sequence;
 CHECK(legacy.load_world(3));CHECK(host.set_world(3));
 CHECK(inputs.bind(host.context(),legacy.snapshot(),aid.slot));CHECK(inputs.bind(host.context(),legacy.snapshot(),bid.slot));
 CHECK(wait([&]{return a.identity().world_epoch==aid.world_epoch+1&&b.identity().world_epoch==bid.world_epoch+1;}));
 CHECK(legacy.snapshot().players[aid.slot].last_sequence==legacy_seq);
 CHECK(!va.remote(a.context(),3,bid.slot,now)&&!roots.remote(host.context(),3,aid.slot,now));
 CHECK(!inputs.process(host.context(),old_input,legacy,apply));CHECK(!roots.accept(host.context(),previous_pose,3,now));
 CHECK(!va.accept(a.context(),old_roster,3,now));
 auto a2=oa.sample(a.context(),3,ap);CHECK(a2&&a2->sample==1);
 CHECK(a.send(Channel::pose,nb::encode(*a2)));CHECK(a.send(Channel::input,nb::encode(nb::Input{1,{12,5,0}})));
 CHECK(wait([&]{return accepted_roots==3&&aacks==4;}));
 CHECK(legacy.snapshot().players[aid.slot].last_sequence==legacy_seq+1);
 // Guest leaves and reoccupies same transport slot with new generation.
 auto departing=b.identity();b.close();
 CHECK(wait([&]{return !host.peers()[departing.slot]&&!a.peers()[departing.slot];}));
 CHECK(!va.remote(a.context(),3,departing.slot,now));
 CHECK(b.connect("ROOT-BUS-QA",host.port(),cfg));
 CHECK(wait([&]{return b.ready()&&a.peers()[b.identity().slot].identity==b.identity();}));
 CHECK(b.identity().slot==departing.slot&&b.identity().generation>departing.generation);
 CHECK(b.identity().generation!=legacy.snapshot().players[b.identity().slot].generation);
 CHECK(!roots.remote(host.context(),3,departing.slot,now));
 auto rejoined=ob.sample(b.context(),3,bp);CHECK(rejoined&&rejoined->sample==1);
 CHECK(b.send(Channel::pose,nb::encode(*rejoined)));
 CHECK(wait([&]{return accepted_roots==4;}));
 CHECK(publish()==2);
 CHECK(wait([&]{return va.remote(a.context(),3,b.identity().slot,now);}));
 CHECK(va.remote(a.context(),3,b.identity().slot,now)->source==b.identity());
 CHECK(va.remote(a.context(),3,b.identity().slot,now)->pose==bp);
 CHECK(!vb.remote(b.context(),3,b.identity().slot,now));
 CHECK(b.send(Channel::input,nb::encode(nb::Input{1,{8,9,0}})));
 CHECK(wait([&]{return backs==2;}));CHECK(legacy.snapshot().players[b.identity().slot].last_sequence==2);
 a.close();b.close();host.stop();
 std::cout<<"PASS "<<checks<<" bridge assertions: 3 real loopback sockets, exact source/sample/pose, no self render, stale withdrawal/reload/rejoin, independent Bus-to-legacy controls+ACK, invalid sender/action/sequence rejected; no game started\n";
}
