#include "object_channel.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
using namespace opensly::objects;
unsigned checks=0;
void check(bool v,const char* s){++checks;if(!v)throw std::runtime_error(s);}
#define YES(x) check(bool(x),#x)
int main(){try{
    World w{2,{9,33,1,7}};
    Snapshot a{1,1,w,
      {{55,0,0,0,in_world|active,99,0.125f},{55,0,1,2,in_world|active,100,0.75f}},
      {{71,0x38,in_world|active,0,7,{1,2,3}},{72,0x39,removed,-1,8,{-10,0,6}}}};
    YES(a.valid());
    auto wire=encode(a);YES(wire.size()==124);YES(decode(wire)==a);
    for(std::size_t n=0;n<wire.size();++n)YES(!decode(std::span<const U8>(wire).first(n)));
    auto malformed=wire;malformed.push_back(1);YES(!decode(malformed));
    malformed=wire;malformed[3]=2;YES(!decode(malformed));malformed=wire;malformed[4]=0;YES(!decode(malformed));
    malformed=wire;malformed[15]=13;YES(!decode(malformed));malformed=wire;malformed[16]=0xff;YES(!decode(malformed));
    auto o=a;o.tracks[0].elapsed=std::numeric_limits<float>::quiet_NaN();YES(!o.valid()&&encode(o).empty());
    o=a;o.tracks[0].elapsed=-1.f;YES(!o.valid());o=a;o.tracks[0].pair=64;YES(!o.valid());
    o=a;o.tracks[1].end=0;YES(!o.valid());o=a;std::swap(o.tracks[0],o.tracks[1]);YES(!o.valid());
    o=a;o.guards[1].flags=removed|in_world;YES(!o.valid());o=a;o.guards[1].flags=active;YES(!o.valid());
    o=a;o.guards[1].cid=0x44;YES(!o.valid());o=a;o.guards[1].xyz[0]=100000001;YES(!o.valid());
    o=a;o.guards.push_back(o.guards.back());YES(!o.valid());o=a;o.tracks[1].signature=0;YES(!o.valid());
    o=a;o.sequence=0;YES(!decode(encode(o)));
    Snapshot max{1,1,{2,std::vector<U16>(max_path,1)},{},{}};
    for(unsigned i=0;i<max_tracks;i++)max.tracks.push_back({i,0,0,0,in_world|active,1,0.f});
    for(unsigned i=0;i<max_guards;i++)max.guards.push_back({i,0x38,in_world|active,0,0,{0,0,0}});
    auto big=encode(max);YES(max.valid()&&big.size()<=slycoop::net::max_payload&&decode(big)==max);
    max.guards.push_back({999,0x38,in_world|active,0,0,{0,0,0}});YES(!max.valid());
    Replica r;YES(r.ingest(wire));YES(r.state()==a);YES(!r.ingest(wire));
    auto b=a;b.sequence=2;b.tracks[0].elapsed=.5f;YES(r.ingest(encode(b)));YES(!r.ingest(wire)&&r.state()==b);
    r.suspend();YES(!r.state()&&!r.ingest(wire));b.epoch=2;b.sequence=1;YES(r.ingest(encode(b)));
    r.disconnect();YES(r.ingest(wire));YES(r.state()==a);
    auto remote=b.tracks[0];YES(eligible(w,b,a.tracks[0],remote));remote.signature++;YES(!eligible(w,b,a.tracks[0],remote));
    remote=b.tracks[0];remote.flags=in_world;YES(!eligible(w,b,a.tracks[0],remote));remote=b.tracks[0];remote.oid++;
    YES(!eligible(w,b,a.tracks[0],remote));remote=b.tracks[0];auto wrong=w;wrong.path[0]++;
    YES(!eligible(wrong,b,a.tracks[0],remote));
    YES(evaluated(2,3,4,2,1)==7.f);YES(evaluated(2,0,0,0,0)==2.f);YES(evaluated(2,3,0,1,1.00001f)==5.f);
    YES(!evaluated(0,0,0,1,1.002f)&&!evaluated(0,0,0,1,-1.f)&&!evaluated(0,0,0,-1.f,0.f));
    YES(!evaluated(0,std::numeric_limits<float>::infinity(),0,1,.1f));
    YES(endpoint("127.0.0.1",false)&&endpoint("192.168.10.2",true)&&!endpoint("192.168.10.2",false));
    YES(!endpoint("0.0.0.0",true)&&!endpoint("8.8.8.8",true)&&!endpoint("10.0.0.255",true));
    YES(port("65535")==65535&&port("0")==0&&port("65536")==0&&port("42642x")==0);
    // Exact independent sidecar over real localhost sockets. No mod/game execution.
    slycoop::net::Host reservation;YES(reservation.listen("OBJECTS-TEST","127.0.0.1",0));
    const auto testPort=reservation.port();reservation.stop();
    Channel server;Config c{"host","OBJECTS-TEST","127.0.0.1",testPort,true,false,false};
    // Ephemeral local port this process owns: should not collide with another configured role.
    YES(server.open(c));c.role="guest";
    auto spin=[&](Channel& g,const Snapshot& snap,bool activeMap=true)->std::optional<Snapshot>{
      auto deadline=Clock::now()+std::chrono::seconds(3);
      while(Clock::now()<deadline){server.poll(snap,true,true);g.poll({},false,activeMap);
        if(auto s=g.take(activeMap))return s;std::this_thread::sleep_for(std::chrono::milliseconds(2));}
      return {};
    };
    {Channel g;YES(g.open(c));YES(spin(g,a)==a);YES(!g.take(true));YES(spin(g,b)==b);
      slycoop::net::Client rogue;YES(rogue.connect(c.room,c.address,U16(c.port)));bool sent=false;
      for(unsigned i=0;i<70;i++){server.poll(b,false,true);g.poll({},false,true);rogue.poll();
        if(!sent&&rogue.connected()){auto fake=b;fake.sequence++;fake.guards[0].state=~U64{};sent=rogue.send(encode(fake));}
        std::this_thread::sleep_for(std::chrono::milliseconds(2));}
      YES(sent&&g.replica().state()==b);
      server.poll({},true,false);for(unsigned i=0;i<60;i++){server.poll({},false,false);g.poll({},false,true);std::this_thread::sleep_for(std::chrono::milliseconds(2));}
      YES(!g.replica().state()&&!g.take(true));
    }
    {Channel late;YES(late.open(c));auto latest=b;latest.sequence++;YES(spin(late,latest)==latest);YES(!late.take(true));}
    std::cout<<checks<<" object checks passed: bounded codec, phase validation, identity, replay, actual loopback, late join and authority.\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}