#include "sync_adapter.hpp"
#include "net_transport.hpp"
#include <iostream>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <memory>
using namespace slycoop::select05469;
int checks;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<"FAILED "<<__LINE__<<": "<<#b<<'\n';std::exit(1);}}while(0)
using D=ca::Decision;
int main(){
    const auto cap=r8_catalog();st::HostState world;CHECK(world.load_world(3));CHECK(world.join(1));
    HostAppearance host;GuestAppearance a,b;
    CHECK(host.align(world.snapshot()));CHECK(a.align(1,world.snapshot(),3));
    ca::Appearance sly{};auto carm=sly;carm.character=ca::Character::carmelita_prologue;
    auto colour=sly;colour.tint[0]={255,50,12,255};
    CHECK(cap.resolve(sly));CHECK(!cap.resolve(carm));CHECK(!cap.resolve(colour));
    CHECK(!a.propose(carm,cap));CHECK(!a.propose(colour,cap));
    const auto p=*a.propose(sly,cap);CHECK(p.size()==70&&is_frame_family(p));auto e=*decode(p);
    for(std::size_t n=0;n<p.size();++n)CHECK(!decode(std::span(p).first(n)));
    auto malformed=p;malformed[4]=255;CHECK(!decode(malformed));malformed=p;malformed[5]=0;CHECK(!decode(malformed));
    CHECK(host.receive(0,p,cap)==D::malformed);CHECK(host.receive(8,p,cap)==D::malformed);CHECK(host.receive(2,p,cap)==D::inactive);
    auto wrong=e;wrong.world++;CHECK(host.receive(1,*encode(wrong),cap)==D::inactive);
    wrong=e;wrong.epoch++;CHECK(host.receive(1,*encode(wrong),cap)==D::inactive);
    wrong=e;wrong.record.peer_generation++;CHECK(host.receive(1,*encode(wrong),cap)==D::wrong_generation);
    wrong=e;wrong.record.appearance=carm;CHECK(host.receive(1,*encode(wrong),cap)==D::unavailable);
    wrong=e;wrong.record.appearance=colour;CHECK(host.receive(1,*encode(wrong),cap)==D::unavailable);
    wrong=e;wrong.kind=FrameKind::authoritative;wrong.peer=0;CHECK(host.receive(1,*encode(wrong),cap)==D::malformed);
    CHECK(host.receive(1,p,cap)==D::accepted);CHECK(host.receive(1,p,cap)==D::stale);CHECK(host.remote(1));
    CHECK(host.local({1,1,sly},cap)==D::accepted);CHECK(!host.remote(0));
    CHECK(world.join(2));CHECK(host.align(world.snapshot()));CHECK(a.align(1,world.snapshot(),3));CHECK(b.align(2,world.snapshot(),3));
    const auto f=host.frames();CHECK(f.size()==2);
    CHECK(b.receive(1,f[1],cap)==D::malformed);CHECK(b.receive(0,p,cap)==D::malformed);
    for(auto& x:f){CHECK(a.receive(0,x,cap)==D::accepted);CHECK(b.receive(0,x,cap)==D::accepted);}
    CHECK(a.acknowledged()&&!a.remote(1));CHECK(a.remote(0)&&b.remote(0)&&b.remote(1));CHECK(!b.remote(2));
    CHECK(b.receive(0,f[1],cap)==D::stale);CHECK(world.leave(1));CHECK(host.align(world.snapshot()));
    CHECK(b.align(2,world.snapshot(),3));CHECK(!host.remote(1)&&!b.remote(1));CHECK(host.frames().size()==1);
    CHECK(world.join(1));CHECK(host.align(world.snapshot()));CHECK(b.align(2,world.snapshot(),3));CHECK(host.receive(1,p,cap)==D::wrong_generation);
    const auto old=world.snapshot();CHECK(world.load_world(4));CHECK(host.align(world.snapshot()));CHECK(!host.remote(1)&&host.frames().empty());
    CHECK(!host.align(old));CHECK(!b.align(2,world.snapshot(),3));CHECK(!b.remote(0));CHECK(b.align(2,world.snapshot(),4));
    CHECK(b.receive(0,f[0],cap)==D::inactive);CHECK(host.receive(1,p,cap)==D::inactive);
    // Real same-socket TCP regression with two guests and actual HostState snapshots.
    st::HostState sim;CHECK(sim.load_world(3));HostAppearance h;
    slycoop::net::Host net;CHECK(net.listen("CHAR-TEST","127.0.0.1",0));
    struct G {slycoop::net::Client socket;GuestAppearance app;st::Replica trusted;bool joined{};};
    G g1,g2;CHECK(g1.socket.connect("CHAR-TEST","127.0.0.1",net.port()));
    auto sleep=[](){std::this_thread::sleep_for(std::chrono::milliseconds(2));};
    unsigned accepted=0;
    auto pollHost=[&](){
        for(auto& ev:net.poll()){
            if(ev.kind==slycoop::net::Kind::joined)CHECK(sim.join(ev.peer));
            if(ev.kind==slycoop::net::Kind::left)CHECK(sim.leave(ev.peer));
            CHECK(h.align(sim.snapshot()));
            if(ev.kind==slycoop::net::Kind::message){CHECK(is_frame_family(ev.data));if(h.receive(ev.peer,ev.data,cap)==D::accepted)++accepted;}
        }
        CHECK(h.align(sim.snapshot()));
    };
    auto pollGuest=[&](G& g){
        for(auto& ev:g.socket.poll()){
            if(ev.kind==slycoop::net::Kind::joined)g.joined=true;
            else if(ev.kind==slycoop::net::Kind::message&&g.joined&&ev.peer==0){
                if(is_frame_family(ev.data))g.app.receive(ev.peer,ev.data,cap);
                else if(auto w=st::decode_snapshot(ev.data);w&&g.trusted.accept(*w))CHECK(g.app.align(g.socket.peer_id(),*w,w->world));
            }
        }
    };
    auto broadcast=[&](){
        sim.tick();CHECK(h.align(sim.snapshot()));auto b=st::encode_snapshot(sim.snapshot());CHECK(!b.empty());CHECK(net.broadcast(b));
        for(auto& r:h.frames())CHECK(net.broadcast(r));
    };
    auto pump=[&](auto condition){for(int i=0;i<500;i++){pollHost();broadcast();pollGuest(g1);pollGuest(g2);if(condition())return true;sleep();}return false;};
    CHECK(pump([&](){return g1.joined&&g1.trusted.latest().has_value();}));
    CHECK(h.local({sim.snapshot().players[0].generation,1,sly},cap)==D::accepted);
    auto q=g1.app.propose(sly,cap);CHECK(q);CHECK(g1.socket.send(*q));
    CHECK(pump([&](){return g1.app.acknowledged()&&g1.app.remote(0);}));
    CHECK(accepted==1);CHECK(g2.socket.connect("CHAR-TEST","127.0.0.1",net.port()));
    CHECK(pump([&](){return g2.joined&&g2.app.remote(g1.socket.peer_id())&&g2.app.remote(0);}));
    const auto id=g1.socket.peer_id();g1.socket.close();
    CHECK(pump([&](){return !sim.snapshot().players[id].connected&&!g2.app.remote(id);}));
    g2.socket.close();net.stop();
    std::cout<<"PASS "<<checks<<" assertions; strict context/framing, R8 Sly-only capability, two actual TCP guest connections, accepted host/self state, late-join replay, disconnect invalidation\n";
}
