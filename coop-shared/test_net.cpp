// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// The room door: right and wrong codes, guessing, kick, ban, the room list. Only this PC (127.0.0.1).
#include "session-bus-v05469/tcp_bus.hpp"
#include <cstdio>
#include <functional>
#include <thread>
#include <winsock2.h>
#include <ws2tcpip.h>
using namespace slycoop;using namespace slycoop::bus05469;
static int bad=0,all=0;static void check(bool ok,const char* w){++all;if(!ok){++bad;std::printf("FAIL %s\n",w);}}
static std::string hex(const guard::Digest& d){std::string s;char t[3];for(auto b:d){std::snprintf(t,3,"%02x",b);s+=t;}return s;}
template<class F> bool until(F f,int ms=3000){for(int n=0;n<ms/5;++n){if(f())return true;std::this_thread::sleep_for(std::chrono::milliseconds(5));}return false;}
int main(){
    {   // one friend stops reading while another goes on: what the queue refused is missing whole, all else arrives as it was sent
        namespace n=slycoop::net;n::Host h;check(h.listen("TEST-SLOW"),"room for the slow line");n::Client slow,quick;check(slow.connect("TEST-SLOW","127.0.0.1",h.port())&&quick.connect("TEST-SLOW","127.0.0.1",h.port()),"two friends");
        std::uint8_t a=0;check(until([&]{(void)h.poll();for(auto& e:slow.poll())if(e.kind==n::Kind::joined)a=slow.peer_id();(void)quick.poll();return a&&quick.connected();}),"both in");const std::uint8_t b=quick.peer_id();
        const auto body=[](int t){std::vector<std::uint8_t> v(3000);for(std::size_t k=0;k<v.size();++k)v[k]=std::uint8_t(k*7+(k%19?0:t*(k%5+1))+(t*2654435761u>>(k%24)));v[0]=std::uint8_t(t);v[1]=std::uint8_t(t>>8);return v;};
        std::vector<int> sentSlow,sentQuick,gotSlow,gotQuick;bool whole=true;const auto take=[&](n::Client& x,std::vector<int>& got){for(auto& e:x.poll())if(e.kind==n::Kind::message){const int t=e.data[0]|e.data[1]<<8;whole=whole&&e.data==body(t);got.push_back(t);}};
        for(int t=0;t<3000;++t){const auto m=body(t);if(h.send(a,m))sentSlow.push_back(t);if(h.send(b,m))sentQuick.push_back(t);(void)h.poll();take(quick,gotQuick);}
        check(sentSlow.size()<2900,"the slow queue did fill");check(until([&]{(void)h.poll();take(slow,gotSlow);take(quick,gotQuick);return gotSlow.size()==sentSlow.size()&&gotQuick.size()==sentQuick.size();},20000),"nothing accepted is lost");
        for(int t=3000;t<3040;++t){if(h.send(a,body(t)))sentSlow.push_back(t);(void)h.poll();take(slow,gotSlow);}check(until([&]{(void)h.poll();take(slow,gotSlow);return gotSlow.size()==sentSlow.size();}),"and it goes on");check(whole&&gotSlow==sentSlow&&gotQuick==sentQuick,"every message whole, in order");
        std::printf("slow friend: %zu of 3040 accepted, all whole\n",sentSlow.size());}
    const auto bytes=[](std::string_view s){return std::span(reinterpret_cast<const std::uint8_t*>(s.data()),s.size());};
    check(hex(guard::sha256(bytes("abc")))=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","sha abc");
    check(hex(guard::sha256(bytes("")))=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","sha empty");
    check(hex(guard::sha256(bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")))=="248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1","sha 56");
    using R=guard::Reach;for(auto [ip,r]:std::initializer_list<std::pair<const char*,R>>{{"127.0.0.1",R::this_pc},{"127.0.0.2",R::invalid},{"192.168.1.20",R::home},{"10.0.0.5",R::home},{"172.16.0.9",R::home},{"172.32.0.9",R::internet},
        {"100.100.1.2",R::home},{"81.2.69.142",R::internet},{"0.0.0.0",R::invalid},{"255.255.255.255",R::invalid},{"224.0.0.1",R::invalid},{"169.254.1.1",R::invalid},{"1.2.3",R::invalid},{"01.2.3.4",R::invalid},{"1.2.3.4.5",R::invalid},{"localhost",R::invalid},{"192.168.1.0",R::invalid}})
        check(guard::reach(ip)==r,ip);
    check(!guard::usable("192.168.1.20",false)&&guard::usable("192.168.1.20",true)&&guard::usable("127.0.0.1",false),"switch");
    const guard::Room room{3,2,8,42950,"Ana"};check(guard::decode(guard::encode(room))==room,"room answer");
    {auto b=guard::encode(room);b.pop_back();check(!guard::decode(b),"short answer");b=guard::encode(room);b[6]=9;check(!guard::decode(b),"other game");}

    Config cfg{known_capabilities,0};HostBus host;check(host.listen("ROOM-CODE",cfg,3),"listen");const auto port=host.port();
    std::vector<Event> seen;const auto run=[&](std::vector<ClientBus*> cs,auto done,int ms=3000){return until([&]{for(auto& e:host.poll().events)seen.push_back(e);for(auto* c:cs)for(auto& e:c->poll().events)seen.push_back(e);return done();},ms);};
    ClientBus a,b,w;check(a.connect("ROOM-CODE",port,cfg)&&run({&a},[&]{return a.ready();}),"right code gets in");
    check(b.connect("ROOM-CODE",port,cfg)&&run({&a,&b},[&]{return b.ready()&&bool(a.peers()[2]);}),"second one too");
    seen.clear();check(w.connect("ROOM-CODF",port,cfg)&&run({&a,&b,&w},[&]{return w.terminal();}),"wrong code refused for good");
    check(std::any_of(seen.begin(),seen.end(),[](auto& e){return e.kind==EventKind::rejected&&e.reason==RejectReason::wrong_room;}),"says wrong room");
    const auto big=std::vector<std::uint8_t>(8000,7);bool got=false;check(a.send(Channel::chat,big)&&until([&]{for(auto& m:host.poll().messages)got|=m.data==big&&m.from.slot==1;(void)a.poll();(void)b.poll();return got;}),"messages pass");
    seen.clear();check(host.kick(2,false),"kick");check(run({&a,&b},[&]{return b.terminal()&&!a.peers()[2];}),"kicked one is out, the others see it");
    check(std::any_of(seen.begin(),seen.end(),[](auto& e){return e.kind==EventKind::rejected&&e.reason==RejectReason::kicked;}),"is told");
    check(a.ready()&&!host.kick(2,false)&&!host.kick(0,false)&&!host.kick(9,true),"only guests who are there");
    b.close();check(b.connect("ROOM-CODE",port,cfg)&&run({&a,&b},[&]{return b.ready();}),"kicked one may come back");
    seen.clear();check(host.kick(2,true)&&run({&a,&b},[&]{return b.terminal();}),"ban");b.close();seen.clear();
    check(b.connect("ROOM-CODE",port,cfg)&&run({&a,&b},[&]{return b.terminal();}),"banned one stays out");
    check(std::any_of(seen.begin(),seen.end(),[](auto& e){return e.kind==EventKind::rejected&&e.reason==RejectReason::banned;}),"is told why");check(a.ready(),"others stay");
    a.close();host.stop();check(host.listen("ROOM-CODE",cfg,3,port),"new room");check(a.connect("ROOM-CODE",port,cfg)&&run({&a},[&]{return a.ready();}),"a new room forgets bans");a.close();run({},[&]{return !host.peers()[1];});
    for(int n=0;n<10;++n){w.close();(void)w.connect("GUESS-"+std::to_string(1000+n),port,cfg);run({&w},[&]{return w.terminal();});}
    w.close();check(w.connect("ROOM-CODE",port,cfg)&&!run({&w},[&]{return w.ready();},700),"ten wrong codes: this address waits");w.close();
    // The room list
    net::Beacon beacon;check(beacon.open("127.0.0.1",42948),"beacon");SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);sockaddr_in to{};to.sin_family=AF_INET;to.sin_port=htons(42948);to.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    u_long nb=1;ioctlsocket(s,FIONBIO,&nb);const auto askit=[&](std::string_view q){sendto(s,q.data(),int(q.size()),0,reinterpret_cast<sockaddr*>(&to),sizeof(to));std::optional<guard::Room> r;until([&]{beacon.poll(guard::encode(room));char x[64];const int n=recv(s,x,64,0);if(n>0)r=guard::decode(bytes({x,std::size_t(n)}));return r.has_value();},300);return r;};
    check(askit(guard::ask)==room,"room answers");check(!askit("hello"),"other questions get nothing");closesocket(s);
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad!=0;
}
