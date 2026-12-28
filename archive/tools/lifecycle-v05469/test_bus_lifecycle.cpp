#include "bus_lifecycle.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::life05469;
int checks;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<"FAILED "<<__LINE__<<": "<<#b<<'\n';std::exit(1);}}while(0)
struct WireFrame{std::uint8_t slot{};std::vector<std::uint8_t> bytes;};
int main(){
    std::vector<WireFrame> hostq,clientq;
    bus::Core h(true,[&](std::uint8_t slot,std::span<const std::uint8_t> b){clientq.push_back({slot,{b.begin(),b.end()}});return true;},[](std::uint8_t,bool){});
    bus::Core g(false,[&](std::uint8_t slot,std::span<const std::uint8_t> b){if(slot)return false;hostq.push_back({1,{b.begin(),b.end()}});return true;},[](std::uint8_t,bool){});
    bus::Config cfg{bus::mission,bus::mission};
    U64 now=1;auto pump=[&](){++now;for(unsigned r=0;r<32;r++){if(hostq.empty()&&clientq.empty())break;auto x=std::exchange(hostq,{});for(const auto& f:x)h.ingest(f.slot,f.bytes,now);auto y=std::exchange(clientq,{});for(const auto& f:y)if(f.slot==1)g.ingest(0,f.bytes,now);}h.tick(now);g.tick(now);};
    CHECK(h.start_host(cfg,999,0,now));CHECK(g.configure(cfg));h.connected(1,now);g.connected(1,now);pump();pump();CHECK(h.ready()&&g.ready());
    HostBridge host;GuestBridge guest;NativeLoadObserver confirm;NativeFrame n{};n.serial=17;n.world=3;n.episode=1;n.job=1760;n.task=n.checkpoint=1761;
    CHECK(confirm.observe(n)==LoadNotice::waiting);CHECK(!host.align(h.context(),n,confirm));CHECK(confirm.observe(n)==LoadNotice::new_load);CHECK(h.set_world(n.world));pump();pump();
    CHECK(host.align(h.context(),n,confirm));CHECK(guest.align(g.context(),3,true));
    auto owner=from_bus(h.identity()),ally=from_bus(g.identity());
    CHECK(host.authority().spawn(owner,{}));CHECK(host.authority().spawn(ally,{500,0,0}));
    auto publish=[&](){auto data=host.publish(h.context());CHECK(!data.empty());CHECK(h.broadcast(bus::Channel::mission,data)==1);pump();unsigned hits=0;for(auto& m:g.take().messages)if(guest.receive(g.context(),m))++hits;CHECK(hits==1);};
    publish();CHECK(guest.latest()->scope==scope_of(g.context()));CHECK(satellite_scope(host.authority().view(),scope_of(h.context()),guest.latest()->mission_epoch,1760));
    // Guest's Esc is scoped to its Bus identity and same authoritative world.
    auto menu=guest.menu(true);CHECK(!menu.empty());CHECK(g.send(bus::Channel::mission,menu));auto old=hostq.back();pump();
    auto got=h.take();CHECK(got.messages.size()==1);CHECK(host.receive(h.context(),got.messages.front())==Result::ok);
    CHECK(!host.authority().can_drive(ally)&&host.authority().can_simulate_body(ally)&&host.authority().can_drive(owner));
    auto old_scope=host.authority().view().scope;auto old_epoch=host.authority().view().mission_epoch;
    auto ticks=host.authority().view().clock_ticks;host.authority().tick();CHECK(host.authority().view().clock_ticks==ticks+1);
    CHECK(host.authority().view().scope==old_scope&&host.authority().view().mission_epoch==old_epoch);
    h.ingest(1,old.bytes,++now);CHECK(h.take().messages.empty()); // bus replay
    CHECK(g.send(bus::Channel::mission,guest.menu(false)));pump();got=h.take();CHECK(got.messages.size()==1);CHECK(host.receive(h.context(),got.messages.front())==Result::ok);CHECK(host.authority().can_drive(ally));
    // Host fatal/guest revive. Actual approval is still native ack, not a network command.
    CHECK(host.authority().damage(owner,100));publish();CHECK(guest.latest()->players[0].life==Life::down);
    CHECK(guest.hold(0,true).size()==intent_bytes);
    for(unsigned i=0;i<hold_ticks;i++){
        if(i%5==0){auto intent=guest.hold(0,true);CHECK(g.send(bus::Channel::mission,intent));pump();auto msgs=h.take().messages;CHECK(msgs.size()==1);CHECK(host.receive(h.context(),msgs.front())==Result::ok);}
        host.authority().tick();
    }
    auto r=host.authority().revive(0);CHECK(r);CHECK(host.authority().confirm_revive(*r,{}));publish();CHECK(guest.latest()->players[0].life==Life::alive);
    // Local observed world mismatch refuses receiving/applying snapshots.
    CHECK(!guest.align(g.context(),99,true));CHECK(!guest.latest());CHECK(guest.menu(true).empty());
    // Native door: Bus world changes only after new load confirmation.
    auto load=n;load.transition_busy=true;CHECK(confirm.observe(load)==LoadNotice::waiting);CHECK(!host.align(h.context(),load,confirm));CHECK(h.context().world==3);CHECK(!host.authority().can_drive(owner));
    n.serial++;n.world=4;CHECK(confirm.observe(n)==LoadNotice::waiting);CHECK(confirm.observe(n)==LoadNotice::new_load);CHECK(h.set_world(n.world));pump();pump();
    CHECK(host.align(h.context(),n,confirm));CHECK(guest.align(g.context(),4,true));CHECK(!host.authority().can_drive(owner));
    CHECK(host.authority().spawn(from_bus(h.identity()),{}));CHECK(host.authority().spawn(from_bus(g.identity()),{}));publish();
    CHECK(guest.latest()->scope.world==4&&guest.latest()->scope.world_epoch>old_scope.world_epoch);
    h.ingest(1,old.bytes,++now);CHECK(h.take().messages.empty()); // old-world input cannot reappear
    h.disconnected(1);g.disconnected(0);g.reset();guest.disconnect();pump();CHECK(host.align(h.context(),n,confirm));CHECK(!host.authority().view().members[1].connected);
    CHECK(g.configure(cfg));h.connected(1,now);g.connected(1,now);pump();pump();CHECK(host.align(h.context(),n,confirm));CHECK(host.authority().view().members[1].generation==2);CHECK(guest.align(g.context(),4,true));publish();CHECK(guest.latest()->players[1].generation==2);
    CHECK(!host.authority().can_drive(ally));CHECK(host.authority().spawn(from_bus(g.identity()),{}));
    std::cout<<"PASS "<<checks<<" integration assertions: exact shared SessionBus Core handshake, host authority, menu input neutral only, revive intent, normal door roster+epoch, old-frame replay, reconnect generation and complete lifecycle snapshots\n";
}
