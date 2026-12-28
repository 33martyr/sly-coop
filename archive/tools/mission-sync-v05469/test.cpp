#include "mission.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::mission05469;
int checks;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<"FAILED at line "<<__LINE__<<": "<<#b<<'\n';std::exit(1);}}while(0)
int main(){
    CHECK(private_endpoint("127.0.0.1",false));CHECK(!private_endpoint("192.168.1.5",false));
    for(auto a:{"10.12.20.35","172.16.0.1","172.31.254.1","192.168.10.2"})CHECK(private_endpoint(a,true));
    for(auto a:{"0.0.0.0","255.255.255.255","8.8.8.8","169.254.1.1","172.15.0.1","172.32.0.1","192.168.1.0","10.0.0.255","127.0.2.1","localhost","010.1.2.3","10.1.2.300","10.1..2","10.1.2.3 ","10.1.2.3:9","10.1.2.3.4","::1"})CHECK(!private_endpoint(a,true));
    CHECK(port_number("42123")==42123);CHECK(port_number("65535")==65535);for(auto p:{"","0","08","-1","12x","65536"})CHECK(!port_number(p));
    Sample s{11,1234,0,1,1,false},g0=s;g0.serial=424;
    CHECK(valid(s));CHECK(!valid({11,1234,2,1,1,true}));CHECK(!valid({0,1234,0,1,1,false}));CHECK(!valid({11,0,0,1,1,false}));
    Authority host(77);Guest guest;CHECK(host.update(s));guest.update(g0);
    auto hello=*guest.hello();auto b=encode(hello);CHECK(b.size()==37);CHECK(decode(b)->token==hello.token);
    for(std::size_t n=0;n<b.size();n++) CHECK(!decode(std::span(b).first(n)));
    auto extra=b;extra.push_back(0);CHECK(!decode(extra));auto bad=b;bad[3]='2';CHECK(!decode(bad));
    bad=b;bad[4]=0;CHECK(!decode(bad));bad=b;bad[36]=2;CHECK(!decode(bad));bad=b;bad[33]=250;CHECK(!decode(bad));
    CHECK(!host.hello(0,hello));CHECK(!host.hello(8,hello));auto wrong=hello;wrong.baseline++;CHECK(!host.hello(1,wrong));
    auto snap=*host.hello(1,hello);CHECK(snap.epoch==1&&snap.rev==1);CHECK(!guest.receive(3,snap));
    CHECK(guest.receive(0,snap));CHECK(!guest.receive(0,snap));CHECK(!guest.catchup());CHECK(!guest.claim());
    auto pos=*guest.witness({100,0,0});auto cb=encode(pos);CHECK(cb.size()==49);CHECK(decode(cb)->point.x==100);
    auto invalid=cb;invalid[37]=0xff;CHECK(!decode(invalid));auto nan=pos;nan.point.x=NAN;CHECK(encode(nan).empty());
    CHECK(host.witness(1,pos,900));CHECK(!host.witness(2,pos,900));
    g0.stage=1;guest.update(g0);auto c=*guest.claim();CHECK(!guest.claim());
    CHECK(!host.claim(1,c,950,std::nullopt));CHECK(!host.claim(1,c,950,Point{10000,0,0}));CHECK(!host.claim(1,c,2401,Point{100,0,0}));
    auto ahead=c;ahead.stage=2;CHECK(!host.claim(1,ahead,950,Point{100,0,0}));wrong=c;wrong.rev++;CHECK(!host.claim(1,wrong,950,Point{100,0,0}));
    wrong=c;wrong.token++;CHECK(!host.claim(1,wrong,950,Point{100,0,0}));wrong=c;wrong.session++;CHECK(!host.claim(1,wrong,950,Point{100,0,0}));
    CHECK(host.claim(1,c,950,Point{100,0,0})==1);CHECK(!host.claim(1,c,951,Point{100,0,0}));CHECK(host.now(1)->stage==0);
    s.stage=1;CHECK(host.update(s));auto n=*host.now(1);CHECK(n.rev>snap.rev&&n.epoch==snap.epoch&&n.stage==1);
    CHECK(guest.receive(0,n));CHECK(guest.witness({0,0,0}));CHECK(!host.witness(1,pos,952));
    s.stage=2;host.update(s);Guest late;Sample f=g0;f.serial=911;f.stage=0;late.update(f);
    auto state=*host.hello(2,*late.hello());CHECK(state.stage==2);CHECK(late.receive(0,state));CHECK(late.catchup()==1);f.stage=1;late.update(f);CHECK(late.catchup()==2);CHECK(!late.claim());f.stage=2;late.update(f);CHECK(!late.catchup());
    CHECK(!guest.receive(0,snap));auto foreign=n;foreign.session=8;foreign.rev+=99;CHECK(!guest.receive(0,foreign));
    auto epoch_jump=state;epoch_jump.stage=1;epoch_jump.rev++;CHECK(!late.receive(0,epoch_jump));
    CHECK(host.update({}));CHECK(!host.now(1)&&!host.now(2));f.serial++;late.update(f);CHECK(!late.receive(0,state));CHECK(!late.catchup());
    s.serial++;s.stage=0;CHECK(host.update(s));auto v=*host.hello(2,*late.hello());CHECK(v.epoch>state.epoch);CHECK(late.receive(0,v));
    CHECK(!late.claim());CHECK(!late.catchup());CHECK(!late.witness({0,0,0})); // local is ahead on host restart
    host.leave(2);CHECK(!host.now(2));CHECK(!host.witness(2,pos,1000));late.disconnected();CHECK(!late.latest()&&!late.hello());
    f.serial++;f.stage=0;late.update(f);auto v2=*host.hello(2,*late.hello());CHECK(late.receive(0,v2));CHECK(late.witness({0,0,0}));
    f.baseline++;late.update(f);CHECK(!late.receive(0,v2));CHECK(!host.hello(2,*late.hello()));CHECK(!guest.receive(0,hello));
    std::cout<<"PASS "<<checks<<" checks: codec, malformed/trailing data, host authority, late join, witnessed next dish, reload, stale revisions, mismatched maps, isolated peer slots\n";
}
