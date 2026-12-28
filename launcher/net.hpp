// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The launcher's own network work: rooms on the home network, and asking the router to open one port while a room
// is open (UPnP). It talks to the home network only; there is no outside service.
#include "../coop-shared/net_guard.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <algorithm>
#include <optional>
#include <chrono>
#include <string>
#include <vector>
namespace slylauncher::net {
namespace guard=slycoop::guard;using S=std::string;
struct Wsa{Wsa(){WSADATA w{};WSAStartup(MAKEWORD(2,2),&w);}~Wsa(){WSACleanup();}};
struct Sock{SOCKET s=INVALID_SOCKET;Sock(int kind,int proto):s(socket(AF_INET,kind,proto)){u_long n=1;if(s!=INVALID_SOCKET)ioctlsocket(s,FIONBIO,&n);}~Sock(){if(s!=INVALID_SOCKET)closesocket(s);}Sock(const Sock&)=delete;Sock& operator=(const Sock&)=delete;
    bool wait(bool write,int ms)const{fd_set f,e;FD_ZERO(&f);FD_ZERO(&e);FD_SET(s,&f);FD_SET(s,&e);timeval t{ms/1000,(ms%1000)*1000};return select(0,write?nullptr:&f,write?&f:nullptr,&e,&t)>0&&FD_ISSET(s,&f);}};
inline sockaddr_in at(const S& ip,unsigned port){sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(u_short(port));inet_pton(AF_INET,ip.c_str(),&a.sin_addr);return a;}
inline S ip_of(const sockaddr_in& a){char b[16]{};inet_ntop(AF_INET,&a.sin_addr,b,sizeof b);return b;}
inline long long now(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
struct Adapter{S ip,all;};   // this PC's address there, and the address that reaches everyone there
inline std::vector<Adapter> adapters(){
    ULONG n=32768;std::vector<BYTE> b(n);auto* a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());const ULONG f=GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER;
    ULONG e=GetAdaptersAddresses(AF_INET,f,nullptr,a,&n);if(e==ERROR_BUFFER_OVERFLOW){b.resize(n);a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());e=GetAdaptersAddresses(AF_INET,f,nullptr,a,&n);}
    std::vector<Adapter> v;if(e!=NO_ERROR)return v;
    for(;a;a=a->Next)if(a->OperStatus==IfOperStatusUp)for(auto* u=a->FirstUnicastAddress;u;u=u->Next){
        auto q=*reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);const S ip=ip_of(q);if(guard::reach(ip)!=guard::Reach::home)continue;
        const unsigned bits=std::min<unsigned>(u->OnLinkPrefixLength,32);const u_long mask=bits?htonl(0xFFFFFFFFu<<(32-bits)):0;q.sin_addr.s_addr|=~mask;v.push_back({ip,ip_of(q)});}
    return v;
}
struct Found{guard::Room room;S ip;};
// Ask every home network this PC is on; rooms answer within a moment. The test names its own targets.
inline std::vector<Found> rooms(int ms=900,std::vector<S> to={},unsigned port=guard::ask_port){
    Wsa w;if(to.empty())for(const auto& a:adapters()){to.push_back(a.all);to.push_back(a.ip);}
    Sock s(SOCK_DGRAM,IPPROTO_UDP);std::vector<Found> v;if(s.s==INVALID_SOCKET||to.empty())return v;
    const BOOL yes=TRUE;setsockopt(s.s,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&yes),sizeof yes);
    const auto ask=[&]{for(const auto& t:to){const auto a=at(t,port);sendto(s.s,guard::ask.data(),int(guard::ask.size()),0,reinterpret_cast<const sockaddr*>(&a),sizeof a);}};
    ask();const auto start=now();bool again=false;
    while(now()-start<ms&&v.size()<32){
        if(!again&&now()-start>ms/3){again=true;ask();}
        if(!s.wait(false,50))continue;
        char b[64];sockaddr_in from{};int n=sizeof from;const int got=recvfrom(s.s,b,sizeof b,0,reinterpret_cast<sockaddr*>(&from),&n);if(got<=0)continue;
        const auto r=guard::decode({reinterpret_cast<const std::uint8_t*>(b),std::size_t(got)});const S ip=ip_of(from);
        if(r&&std::none_of(v.begin(),v.end(),[&](const Found& f){return f.ip==ip&&f.room.port==r->port;}))v.push_back({*r,ip});
    }
    std::sort(v.begin(),v.end(),[](const Found& a,const Found& b){return a.room.name<b.room.name;});return v;
}

// The IPv4 address behind a name; empty when there is none.
inline S look_up(const S& name){
    Wsa w;addrinfo want{},*got=nullptr;want.ai_family=AF_INET;want.ai_socktype=SOCK_STREAM;if(getaddrinfo(name.c_str(),nullptr,&want,&got)||!got)return {};
    S ip;for(auto* a=got;a&&ip.empty();a=a->ai_next){const S t=ip_of(*reinterpret_cast<const sockaddr_in*>(a->ai_addr));if(guard::reach(t)!=guard::Reach::invalid)ip=t;}freeaddrinfo(got);return ip;
}

// ---- The router ----
inline S low(S s){for(char& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
inline S between(const S& s,const S& a,const S& b,std::size_t from=0){const auto i=s.find(a,from);if(i==S::npos)return {};const auto j=s.find(b,i+a.size());return j==S::npos?S():s.substr(i+a.size(),j-i-a.size());}
struct Url{S ip;unsigned port=80;S path="/";};
inline std::optional<Url> url(const S& u,bool testing){   // only an address on the home network
    if(low(u.substr(0,7))!="http://")return {};const auto slash=u.find('/',7);S h=u.substr(7,slash==S::npos?S::npos:slash-7);Url r;if(slash!=S::npos)r.path=u.substr(slash);
    if(const auto c=h.find(':');c!=S::npos){unsigned p=0;const auto t=h.substr(c+1);const auto [e,x]=std::from_chars(t.data(),t.data()+t.size(),p);if(x!=std::errc{}||e!=t.data()+t.size()||!p||p>65535)return {};r.port=p;h.resize(c);}
    r.ip=h;const auto k=guard::reach(h);if(k!=guard::Reach::home&&!(testing&&k==guard::Reach::this_pc))return {};
    for(char c:r.path)if(static_cast<unsigned char>(c)<=32||static_cast<unsigned char>(c)>126)return {};return r;
}
inline S http(const Url& u,const S& head,const S& body={}){
    Sock s(SOCK_STREAM,IPPROTO_TCP);const auto a=at(u.ip,u.port);if(s.s==INVALID_SOCKET)return {};
    if(connect(s.s,reinterpret_cast<const sockaddr*>(&a),sizeof a)&&(WSAGetLastError()!=WSAEWOULDBLOCK||!s.wait(true,2500)))return {};
    const S q=head+"Host: "+u.ip+":"+std::to_string(u.port)+"\r\nConnection: close\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
    for(std::size_t n=0;n<q.size();){if(!s.wait(true,2500))return {};const int k=send(s.s,q.data()+n,int(q.size()-n),0);if(k<=0)return {};n+=std::size_t(k);}
    S r;char b[4096];const auto start=now();while(r.size()<256*1024&&now()-start<5000){
        if(!s.wait(false,2500))break;const int k=recv(s.s,b,sizeof b,0);if(k<=0)break;r.append(b,std::size_t(k));
        if(const auto h=r.find("\r\n\r\n");h!=S::npos){const S l=between(low(r.substr(0,h+2)),"content-length:","\r\n");if(!l.empty()&&r.size()>=h+4+std::size_t(std::strtoul(l.c_str(),nullptr,10)))break;}}
    return r;
}
struct Router{
    Url control;S service,own;bool testing=false;unsigned opened=0;S kind="TCP";
    explicit operator bool()const{return !service.empty();}
    S call(const S& what,const S& args)const{
        const S body="<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:"+what+" xmlns:u=\""+service+"\">"+args+"</u:"+what+"></s:Body></s:Envelope>\r\n";
        const S r=http(control,"POST "+control.path+" HTTP/1.1\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \""+service+"#"+what+"\"\r\n",body);
        return r.size()>12&&r.compare(9,3,"200")==0?r:S();
    }
    S outside()const{return between(call("GetExternalIPAddress",""),"<NewExternalIPAddress>","</NewExternalIPAddress>");}
    // Open for four hours at most, so a crash cannot leave the port open for good.
    bool open(unsigned port,const S& what="TCP"){
        kind=what;
        const auto args=[&](const char* lease){const S p=std::to_string(port);return "<NewRemoteHost></NewRemoteHost><NewExternalPort>"+p+"</NewExternalPort><NewProtocol>"+kind+"</NewProtocol><NewInternalPort>"+p+"</NewInternalPort><NewInternalClient>"+own+
            "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Sly Co-op</NewPortMappingDescription><NewLeaseDuration>"+S(lease)+"</NewLeaseDuration>";};
        // Someone else's rule for this port stays.
        const S there=call("GetSpecificPortMappingEntry","<NewRemoteHost></NewRemoteHost><NewExternalPort>"+std::to_string(port)+"</NewExternalPort><NewProtocol>"+kind+"</NewProtocol>");
        if(!there.empty()&&between(there,"<NewInternalClient>","</NewInternalClient>")!=own)return false;
        if(call("AddPortMapping",args("14400")).empty())return false;
        opened=port;return true;
    }
    void close(){if(opened)(void)call("DeletePortMapping","<NewRemoteHost></NewRemoteHost><NewExternalPort>"+std::to_string(opened)+"</NewExternalPort><NewProtocol>"+kind+"</NewProtocol>");opened=0;}
};
// The part of the router's description that names the connection service.
inline std::pair<S,S> service_in(const S& x){
    for(const char* kind:{"WANIPConnection:2","WANIPConnection:1","WANPPPConnection:1"})for(std::size_t i=0;(i=x.find("<service>",i))!=S::npos;++i){
        const S b=between(x,"<service>","</service>",i),t=between(b,"<serviceType>","</serviceType>"),c=between(b,"<controlURL>","</controlURL>");
        if(t==S("urn:schemas-upnp-org:service:")+kind&&!c.empty())return {t,c};}
    return {};
}
inline Router find_router(const S& own,int ms=2500,const S& to="239.255.255.250",unsigned port=1900,bool testing=false){
    Router r;r.own=own;r.testing=testing;Sock s(SOCK_DGRAM,IPPROTO_UDP);if(s.s==INVALID_SOCKET)return r;
    in_addr via{};inet_pton(AF_INET,own.c_str(),&via);setsockopt(s.s,IPPROTO_IP,IP_MULTICAST_IF,reinterpret_cast<const char*>(&via),sizeof via);
    const auto a=at(to,port);for(const char* st:{"urn:schemas-upnp-org:device:InternetGatewayDevice:1","urn:schemas-upnp-org:device:InternetGatewayDevice:2"}){
        const S q=S("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ")+st+"\r\n\r\n";sendto(s.s,q.data(),int(q.size()),0,reinterpret_cast<const sockaddr*>(&a),sizeof a);}
    for(const auto start=now();now()-start<ms;){
        if(!s.wait(false,100))continue;char b[2048];sockaddr_in from{};int fn=sizeof from;const int n=recvfrom(s.s,b,sizeof b,0,reinterpret_cast<sockaddr*>(&from),&fn);if(n<=0)continue;
        const S h(b,std::size_t(n));const auto i=low(h).find("\r\nlocation:");if(i==S::npos)continue;S l=between(h.substr(i+2)+"\r\n",":","\r\n");while(!l.empty()&&l[0]==' ')l.erase(0,1);
        const auto u=url(l,testing);if(!u||u->ip!=ip_of(from))continue;   // it may only speak for itself
        const S x=http(*u,"GET "+u->path+" HTTP/1.1\r\n");const auto [type,path]=service_in(x);if(type.empty())continue;
        auto c=*u;if(low(path.substr(0,7))=="http://"){const auto v=url(path,testing);if(!v||v->ip!=u->ip)continue;c=*v;}else c.path=path[0]=='/'?path:"/"+path;
        r.control=c;r.service=type;return r;
    }
    return r;
}
}
