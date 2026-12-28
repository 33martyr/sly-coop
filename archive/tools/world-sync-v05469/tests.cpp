#include "channel.hpp"
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace opensly::clues;
unsigned checks=0;
void check(bool v,const char* s){++checks;if(!v)throw std::runtime_error(s);}
#define YES(x) check(bool(x),#x)
int main(){try{
    Layout l{2,{9,33,1,7},{50,51,52}}; Publisher h;
    YES(h.observe(711,l,0)); auto initial=*h.snapshot();YES(initial.epoch==1&&initial.revision==1);
    YES(h.observe(711,l,2));auto award=*h.snapshot();
    YES(!h.observe(711,l,2));YES(*h.snapshot()==award);
    auto wire=encode(award);YES(decode(wire)==award);
    for(std::size_t n=0;n<wire.size();++n)YES(!decode(std::span<const std::uint8_t>(wire).first(n)));
    auto malformed=wire;malformed.push_back(0);YES(!decode(malformed));
    malformed=wire;malformed[14]=255;YES(!decode(malformed));malformed=wire;malformed[15]=33;YES(!decode(malformed));
    malformed=wire;malformed[19]|=16;YES(!decode(malformed));malformed=wire;malformed[3]=9;YES(!decode(malformed));
    malformed=wire;malformed[4]=malformed[5]=malformed[6]=malformed[7]=0;YES(!decode(malformed));
    Replica g;YES(g.ingest(wire));YES(g.missing(l,0)==2u);YES(g.missing(l,2)==0u);YES(g.ingest(wire)&&g.missing(l,2)==0u);
    YES(!g.ingest(encode(initial)));auto shrink=award;shrink.revision++;shrink.taken=0;YES(!g.ingest(encode(shrink)));
    auto extra=award;extra.taken=3;YES(!g.ingest(encode(extra)));extra.layout.world++;extra.revision++;YES(!g.ingest(encode(extra)));
    auto foreign=l;foreign.world++;YES(!g.missing(foreign,0));foreign=l;foreign.path.back()++;YES(!g.missing(foreign,0));
    foreign=l;std::swap(foreign.ids[0],foreign.ids[1]);YES(!g.missing(foreign,0));YES(!g.missing(l,4));
    YES(h.observe(712,l,2)&&h.snapshot()->epoch>award.epoch);YES(g.ingest(encode(*h.snapshot())));
    g.reset();YES(!g.snapshot()&&g.ingest(encode(*h.snapshot()))&&g.missing(l,0)==2u);
    h.suspend();YES(!h.snapshot());YES(h.observe(713,l,0));YES(!h.observe(713,l,8)&&!h.snapshot());
    auto wide=l;wide.ids.resize(32);YES(h.observe(714,wide,bit(31)));YES(decode(encode(*h.snapshot()))==*h.snapshot());
    wide.ids.resize(33);YES(!h.observe(714,wide,0));YES(bit(32)==0&&valid_bits(32)==0xffffffff);
    YES(private_v4("127.0.0.1")&&private_v4("10.2.3.4")&&private_v4("172.31.0.1")&&private_v4("192.168.10.1"));
    YES(!private_v4("0.0.0.0")&&!private_v4("8.8.8.8")&&!private_v4("172.32.0.1")&&!private_v4("127.0.0.257"));
    YES(!private_v4("127.0.1")&&!private_v4("127.1.1.1.1")&&!private_v4("010.2.3.4"));
    YES(side_port("","")==42643&&side_port("65535","")==0&&side_port("42642","59999")==59999&&side_port("9x","")==0);
    YES(side_port("42000","42000")==0 && side_port("99999","42101")==0 && side_port("65535","42000")==42000);
    // Exercise the identical sidecar class as the native bridge on real loopback sockets.
    slycoop::net::Host reservation;YES(reservation.listen("CLUE-QA","127.0.0.1",0));
    unsigned port=reservation.port();reservation.stop();
    Channel server;YES(server.setup(Role::host,"CLUE-QA","127.0.0.1",static_cast<std::uint16_t>(port)));
    Publisher hp;hp.observe(111,l,1);
    auto start=[&](Channel& c){YES(c.setup(Role::guest,"CLUE-QA","127.0.0.1",static_cast<std::uint16_t>(port)));};
    auto wait=[&](Channel& c,U32 wanted){
       auto until=Steady::now()+std::chrono::seconds(3);
       while(Steady::now()<until){server.tick(hp.snapshot());c.tick({});
          if(c.replica().snapshot()&&c.replica().snapshot()->taken==wanted)return true;
          std::this_thread::sleep_for(std::chrono::milliseconds(2));}
       return false;
    };
    {Channel c;start(c);YES(wait(c,1));YES(hp.observe(111,l,5));YES(wait(c,5));YES(c.replica().missing(l,1)==4u);}
    {Channel c;start(c);YES(wait(c,5));YES(c.replica().missing(l,0)==5u);
      slycoop::net::Client rogue;YES(rogue.connect("CLUE-QA","127.0.0.1",static_cast<std::uint16_t>(port)));
      bool sent=false; for(unsigned i=0;i<80;i++){server.tick(hp.snapshot());c.tick({});rogue.poll();if(!sent&&rogue.connected()){auto fake=*hp.snapshot();fake.taken=7;fake.revision++;sent=rogue.send(encode(fake));}std::this_thread::sleep_for(std::chrono::milliseconds(2));}
      YES(sent&&hp.snapshot()->taken==5&&c.replica().snapshot()->taken==5);
      hp.suspend();for(unsigned i=0;i<75;i++){server.tick(hp.snapshot());c.tick({});std::this_thread::sleep_for(std::chrono::milliseconds(2));}
      YES(!c.replica().snapshot());
    }
    std::cout<<checks<<" checks passed (codec, authority, replay, mismatch, late join, reconnect and real sockets).\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}