// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// The room list and the router, against a pretend router on this PC. Nothing here reaches the real network.
#include <optional>
#include <cstdio>
#include <thread>
#include <atomic>
#include "net.hpp"
using namespace slylauncher::net;
static int bad=0,all=0;static void check(bool ok,const char* w){++all;if(!ok){++bad;std::printf("FAIL %s\n",w);}}
int main(){
    Wsa w;std::atomic<bool> stop{false};S seen;bool foreign=false,refuse=false,evil=false;
    Sock udp(SOCK_DGRAM,IPPROTO_UDP),tcp(SOCK_STREAM,IPPROTO_TCP),room(SOCK_DGRAM,IPPROTO_UDP);
    const auto bindto=[](Sock& s){auto a=at("127.0.0.1",0);bind(s.s,reinterpret_cast<sockaddr*>(&a),sizeof a);int n=sizeof a;getsockname(s.s,reinterpret_cast<sockaddr*>(&a),&n);return unsigned(ntohs(a.sin_port));};
    const unsigned up=bindto(udp),tp=bindto(tcp),rp=bindto(room);listen(tcp.s,4);
    std::thread t([&]{while(!stop){
        char b[4096];sockaddr_in f{};int n=sizeof f;int k=recvfrom(udp.s,b,sizeof b,0,reinterpret_cast<sockaddr*>(&f),&n);
        if(k>0){const S r="HTTP/1.1 200 OK\r\nST: x\r\nLocation: http://"+S(evil?"192.168.77.1":"127.0.0.1")+":"+std::to_string(tp)+"/d.xml\r\n\r\n";sendto(udp.s,r.data(),int(r.size()),0,reinterpret_cast<sockaddr*>(&f),n);}
        n=sizeof f;k=recvfrom(room.s,b,sizeof b,0,reinterpret_cast<sockaddr*>(&f),&n);if(k>0&&S(b,std::size_t(k))==guard::ask){const auto r=guard::encode({3,2,8,42950,"Ana"});sendto(room.s,reinterpret_cast<const char*>(r.data()),int(r.size()),0,reinterpret_cast<sockaddr*>(&f),n);}
        const SOCKET c=accept(tcp.s,nullptr,nullptr);if(c==INVALID_SOCKET){Sleep(2);continue;}
        u_long z=0;ioctlsocket(c,FIONBIO,&z);S q;for(;;){k=recv(c,b,sizeof b,0);if(k<=0)break;q.append(b,std::size_t(k));const auto h=q.find("\r\n\r\n");if(h!=S::npos&&q.size()>=h+4+std::strtoul(between(q,"Content-Length: ","\r\n").c_str(),nullptr,10))break;}
        S body,code="200 OK";const auto answer=[](const S& in){return "<s:Envelope><s:Body>"+in+"</s:Body></s:Envelope>";};
        if(q.starts_with("GET /d.xml"))body="<root><service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1</serviceType><controlURL>/no</controlURL></service><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><controlURL>/ctl</controlURL></service></root>";
        else if(q.starts_with("POST /ctl")){const S what=between(q,"WANIPConnection:1#","\"");seen+=what+" ";
            if(what=="GetExternalIPAddress")body=answer("<NewExternalIPAddress>81.2.69.142</NewExternalIPAddress>");
            else if(what=="GetSpecificPortMappingEntry"){if(foreign)body=answer("<NewInternalClient>192.168.1.99</NewInternalClient>");else code="500 No";}
            else if(what=="AddPortMapping"){if(refuse)code="500 No";else{body=answer("ok");seen+=between(q,"<NewInternalClient>","</NewInternalClient>")+":"+between(q,"<NewExternalPort>","</NewExternalPort>")+"/"+between(q,"<NewLeaseDuration>","</NewLeaseDuration>")+" ";}}
            else body=answer("ok");
        }else code="404 No";
        const S r="HTTP/1.1 "+code+"\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;send(c,r.data(),int(r.size()),0);shutdown(c,SD_SEND);closesocket(c);}});
    const auto v=rooms(500,{"127.0.0.1"},rp);check(v.size()==1&&v[0].ip=="127.0.0.1"&&v[0].room==guard::Room{3,2,8,42950,"Ana"},"room found once");
    check(rooms(200,{"127.0.0.1"},up).empty(),"other answers are no rooms");
    auto r=find_router("127.0.0.1",1500,"127.0.0.1",up,true);check(bool(r)&&r.control.path=="/ctl","router found");
    check(r.outside()=="81.2.69.142","outside address");seen.clear();check(r.open(42950)&&seen.find("127.0.0.1:42950/14400")!=S::npos,"port opened for four hours");
    seen.clear();r.close();check(seen=="DeletePortMapping ","closed again");seen.clear();r.close();check(seen.empty(),"only once");
    foreign=true;seen.clear();check(!r.open(42950)&&seen.find("Add")==S::npos,"another PC's rule stays");foreign=false;
    refuse=true;check(!r.open(42950)&&!r.opened,"refusal is noticed");refuse=false;
    check(!find_router("127.0.0.1",300,"127.0.0.1",up,false),"this PC is no router");evil=true;check(!find_router("127.0.0.1",300,"127.0.0.1",up,true),"it may only speak for itself");evil=false;
    check(!url("http://81.2.69.142/x",false)&&!url("http://example.com/x",false)&&!url("https://192.168.1.1/",false)&&url("http://192.168.1.1:5000/a",false)->port==5000,"home addresses only");
    check(look_up("localhost")=="127.0.0.1"&&look_up("no-such-name.invalid").empty(),"names");
    stop=true;t.join();std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad!=0;
}
