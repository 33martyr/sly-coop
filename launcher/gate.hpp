// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Two launchers find each other by the room code and carry the game's connection between them, over whatever way works:
// the home network, Radmin VPN, Hamachi, or straight through the internet. The games themselves only talk to their own PC.
//
//   Note      a small sealed letter with a player's addresses. It goes to everybody on the local networks, and through a
//             public message board (ntfy.sh) under a name made from the code. Only somebody with the code can read it.
//   Line      a reliable, sealed connection over UDP. Both sides write to each other at the same time, which is what lets
//             them through most home routers without opening a port.
//   Gate      runs a room (host) or joins one (guest): sockets, addresses, notes, lines and the game's local connection.
#include "net.hpp"
#include <bcrypt.h>
#include <wincrypt.h>
#include <winhttp.h>
#include <array>
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <cmath>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
namespace slylauncher::gate {
using net::S;using U8=std::uint8_t;using U16=std::uint16_t;using U32=std::uint32_t;using U64=std::uint64_t;using Bytes=std::vector<U8>;using Span=std::span<const U8>;
using net::now;namespace guard=net::guard;
inline constexpr U8 wire=1;                    // both launchers must speak the same
inline constexpr unsigned usual_port=42950;
inline void random(void* p,std::size_t n){if(BCryptGenRandom(nullptr,static_cast<PUCHAR>(p),ULONG(n),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)std::abort();}
struct Out{Bytes b;Out& u8(U8 v){b.push_back(v);return *this;}Out& u16(U16 v){return u8(U8(v)).u8(U8(v>>8));}Out& u32(U32 v){return u16(U16(v)).u16(U16(v>>16));}Out& u64(U64 v){return u32(U32(v)).u32(U32(v>>32));}Out& raw(Span s){b.insert(b.end(),s.begin(),s.end());return *this;}};
struct In{Span b;bool ok=true;U8 u8(){if(b.empty()){ok=false;return 0;}const U8 v=b[0];b=b.subspan(1);return v;}U16 u16(){const U16 a=u8();return U16(a|u8()<<8);}U32 u32(){const U32 a=u16();return a|U32(u16())<<16;}U64 u64(){const U64 a=u32();return a|U64(u32())<<32;}
    template<std::size_t N> std::array<U8,N> raw(){std::array<U8,N> a{};for(auto& v:a)v=u8();return a;}};

// ---- Sealing (AES-256-GCM, from Windows) ----
using Key=std::array<U8,32>;using Nonce=std::array<U8,12>;
class Seal{
    BCRYPT_ALG_HANDLE alg_{};BCRYPT_KEY_HANDLE key_{};
public:
    explicit Seal(const Key& k){if(BCryptOpenAlgorithmProvider(&alg_,BCRYPT_AES_ALGORITHM,nullptr,0)<0)return;
        BCryptSetProperty(alg_,BCRYPT_CHAINING_MODE,reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),sizeof BCRYPT_CHAIN_MODE_GCM,0);
        BCryptGenerateSymmetricKey(alg_,&key_,nullptr,0,const_cast<PUCHAR>(k.data()),ULONG(k.size()),0);}
    ~Seal(){if(key_)BCryptDestroyKey(key_);if(alg_)BCryptCloseAlgorithmProvider(alg_,0);}
    Seal(const Seal&)=delete;Seal& operator=(const Seal&)=delete;
    Bytes shut(const Nonce& n,Span head,Span in)const{
        Bytes out(in.size()+16);BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO i;BCRYPT_INIT_AUTH_MODE_INFO(i);i.pbNonce=const_cast<PUCHAR>(n.data());i.cbNonce=12;i.pbAuthData=const_cast<PUCHAR>(head.data());i.cbAuthData=ULONG(head.size());i.pbTag=out.data()+in.size();i.cbTag=16;
        ULONG got=0;if(BCryptEncrypt(key_,const_cast<PUCHAR>(in.data()),ULONG(in.size()),&i,nullptr,0,out.data(),ULONG(in.size()),&got,0)<0)return {};return out;}
    std::optional<Bytes> open(const Nonce& n,Span head,Span in)const{
        if(in.size()<16)return {};Bytes out(in.size()-16);BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO i;BCRYPT_INIT_AUTH_MODE_INFO(i);i.pbNonce=const_cast<PUCHAR>(n.data());i.cbNonce=12;i.pbAuthData=const_cast<PUCHAR>(head.data());i.cbAuthData=ULONG(head.size());i.pbTag=const_cast<PUCHAR>(in.data()+out.size());i.cbTag=16;
        ULONG got=0;U8 none=0;if(BCryptDecrypt(key_,const_cast<PUCHAR>(in.data()),ULONG(out.size()),&i,nullptr,0,out.empty()?&none:out.data(),ULONG(out.size()),&got,0)<0)return {};return out;}
};
inline Key derive(Span secret,std::string_view what,Span more={}){Bytes b(what.begin(),what.end());b.push_back('|');b.insert(b.end(),secret.begin(),secret.end());b.push_back('|');b.insert(b.end(),more.begin(),more.end());return guard::sha256(b);}

// ---- The room code ----
inline constexpr std::string_view letters="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // no I, O, 0 or 1 to mix up
inline S new_code(){std::array<U8,10> r{};random(r.data(),r.size());S s="SLY-";for(std::size_t i=0;i<10;++i){if(i==5)s+='-';s+=letters[r[i]%32];}return s;}
// As people type it: small letters, spaces, with or without SLY and dashes. Empty when it is no such code.
inline S tidy(std::string_view in){
    S t;for(char c:in){if(c>='a'&&c<='z')c=char(c-32);if(c=='0')c='O';if((c>='A'&&c<='Z')||(c>='1'&&c<='9'))t+=c;else if(c!=' '&&c!='-'&&c!='_'&&c!='\t')return {};}
    if(t.size()==13&&t.starts_with("SLY"))t.erase(0,3);if(t.size()!=10)return {};for(char c:t)if(letters.find(c)==letters.npos)return {};
    return "SLY-"+t.substr(0,5)+"-"+t.substr(5);
}
struct Room{S code,board;Key key{};};   // board: the name on the message board
inline Room room_of(const S& code){
    Room r;r.code=code;static constexpr std::string_view salt="sly-co-op room 2";Key k{};BCRYPT_ALG_HANDLE a{};
    if(BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)>=0){   // slow on purpose: a caught letter does not give the code away
        (void)BCryptDeriveKeyPBKDF2(a,reinterpret_cast<PUCHAR>(const_cast<char*>(code.data())),ULONG(code.size()),reinterpret_cast<PUCHAR>(const_cast<char*>(salt.data())),ULONG(salt.size()),300000,k.data(),ULONG(k.size()),0);BCryptCloseAlgorithmProvider(a,0);}
    r.key=derive(k,"letters");const Key n=derive(k,"board");static constexpr char hex[]="0123456789abcdef";r.board="slycoop";for(int i=0;i<16;++i){r.board+=hex[n[std::size_t(i)]>>4];r.board+=hex[n[std::size_t(i)]&15];}return r;
}
inline S reply_board(const Room& r,U64 guest){Out o;o.u64(guest);const Key n=derive(r.key,"answer",o.b);static constexpr char hex[]="0123456789abcdef";S s="slycoop";for(int i=0;i<16;++i){s+=hex[n[std::size_t(i)]>>4];s+=hex[n[std::size_t(i)]&15];}return s;}

// ---- Letters ----
struct Addr{U32 ip=0;U16 port=0;auto operator<=>(const Addr&)const=default;};   // network order, as in sockaddr_in
inline Addr addr(const sockaddr_in& a){return {a.sin_addr.s_addr,a.sin_port};}
inline Addr addr(const S& ip,unsigned port){return addr(net::at(ip,port));}
inline sockaddr_in sock(const Addr& a){sockaddr_in s{};s.sin_family=AF_INET;s.sin_addr.s_addr=a.ip;s.sin_port=a.port;return s;}
inline S text(const Addr& a){return net::ip_of(sock(a))+":"+std::to_string(ntohs(a.port));}
struct Letter{enum Kind:U8{hello=1,answer=2,no=3};U8 kind=hello,speak=wire,game=2,why=0;U64 guest=0,host=0;std::vector<Addr> at;};   // why (kind no): 1 full, 2 another version
inline Bytes write(const Letter& l,const Key& k){
    Out o;o.u8(l.kind).u8(l.speak).u8(l.game).u8(l.why).u64(l.guest).u64(l.host).u8(U8(std::min<std::size_t>(l.at.size(),12)));for(std::size_t i=0;i<l.at.size()&&i<12;++i)o.u32(l.at[i].ip).u16(l.at[i].port);
    Nonce n;random(n.data(),n.size());Out p;p.u8(0xC6).raw(n);const Seal s(k);const U8 head=0xC6;p.raw(s.shut(n,{&head,1},o.b));return p.b;
}
inline std::optional<Letter> read(Span b,const Key& k){
    if(b.size()<13+16+21||b.size()>400||b[0]!=0xC6)return {};Nonce n;std::copy_n(b.begin()+1,12,n.begin());const Seal s(k);const U8 head=0xC6;const auto t=s.open(n,{&head,1},b.subspan(13));if(!t)return {};
    In i{*t};Letter l;l.kind=i.u8();l.speak=i.u8();l.game=i.u8();l.why=i.u8();l.guest=i.u64();l.host=i.u64();const U8 c=i.u8();if(c>12||l.kind<1||l.kind>3)return {};
    for(U8 x=0;x<c;++x){Addr a;a.ip=i.u32();a.port=i.u16();const auto r=guard::reach(net::ip_of(sock(a)));if(a.port&&r!=guard::Reach::invalid)l.at.push_back(a);}
    return i.ok&&i.b.empty()?std::optional(l):std::nullopt;
}
inline S to64(Span b){DWORD n=0;CryptBinaryToStringA(b.data(),DWORD(b.size()),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,nullptr,&n);S s(n,0);CryptBinaryToStringA(b.data(),DWORD(b.size()),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,s.data(),&n);s.resize(n);return s;}
inline Bytes from64(const S& s){DWORD n=0;if(s.empty()||s.size()>1000||!CryptStringToBinaryA(s.data(),DWORD(s.size()),CRYPT_STRING_BASE64,nullptr,&n,nullptr,nullptr))return {};Bytes b(n);if(!CryptStringToBinaryA(s.data(),DWORD(s.size()),CRYPT_STRING_BASE64,b.data(),&n,nullptr,nullptr))return {};b.resize(n);return b;}

// ---- The line: ordered bytes over UDP ----
// Pieces are numbered. The other side says which arrived; what is missing goes again after two later ones arrived, or in time.
class Line{
public:
    static constexpr std::size_t piece=1120;static constexpr U32 most=512;
    struct Sent{Bytes b;long long at=0,first=0;int times=0,passed=0;};
    explicit Line(long long t=0){last_ack=t;}
    void put(Span b){while(!b.empty()){if(!queue.empty()&&queue.back().size()<piece){auto& q=queue.back();const auto n=std::min(piece-q.size(),b.size());q.insert(q.end(),b.begin(),b.begin()+std::ptrdiff_t(n));b=b.subspan(n);}else queue.emplace_back();}}
    std::size_t waiting()const{return queue.size()+air.size();}
    // Pieces to send now. Each: number, bytes.
    template<class F> void send(long long t,F&& f){
        const long long wait=std::clamp<long long>(rtt+4*wobble+10,60,1500);
        for(auto& [n,s]:air){const bool again=s.passed>=2&&t-s.at>std::max<long long>(20,rtt*3/4),late=t-s.at>(wait<<std::min(s.times-1,4));
            if(!again&&!late)continue;if(t-cut>rtt){window=std::max(8.,late?window*.6:window*.8);cut=t;}s.at=t;++s.times;s.passed=0;++resent;f(n,Span(s.b));}
        while(!queue.empty()&&air.size()<std::size_t(window)){auto& s=air[next];s.b=std::move(queue.front());queue.pop_front();s.at=s.first=t;s.times=1;f(next,Span(s.b));++next;}
    }
    void acked(long long t,U32 upto,U64 bits){   // everything before upto, and upto+1+i for each bit
        U32 top=upto?upto-1:0;bool any=false;for(int i=63;i>=0;--i)if(bits>>i&1){top=std::max(top,upto+1+U32(i));break;}
        for(auto i=air.begin();i!=air.end();){const U32 n=i->first;const bool got=n<upto||(n>upto&&n-upto-1<64&&(bits>>(n-upto-1)&1));
            if(got){if(i->second.times==1){const double r=double(t-i->second.at);if(!measured){rtt=(long long)r;wobble=(long long)(r/2);measured=true;}else{wobble=(long long)(wobble*.75+std::fabs(r-double(rtt))*.25+.5);rtt=(long long)(double(rtt)*.875+r*.125+.5);}}
                window=std::min<double>(most,window+1/std::max(1.,window/8));any=true;i=air.erase(i);}
            else{if((any||bits)&&n<top)++i->second.passed;++i;}}
        if(any||air.empty())last_ack=t;
    }
    // A piece that arrived; hands over what is now in order. False: far off.
    template<class F> bool take(U32 n,Span b,F&& f){
        if(n>=want+most*2)return false;owed=true;if(n<want||early.count(n))return true;early.emplace(n,Bytes(b.begin(),b.end()));
        while(!early.empty()&&early.begin()->first==want){f(Span(early.begin()->second));early.erase(early.begin());++want;}return true;}
    std::pair<U32,U64> have()const{U64 bits=0;for(const auto& [n,b]:early)if(n>want&&n-want-1<64)bits|=1ull<<(n-want-1);return {want,bits};}
    bool known()const{return measured;}
    bool owed=false;long long rtt=120,wobble=60,last_ack=0;U64 resent=0;
private:
    std::deque<Bytes> queue;std::map<U32,Sent> air;std::map<U32,Bytes> early;U32 next=0,want=0;double window=48;long long cut=0;bool measured=false;
};

// ---- One friend ----
struct Peer{
    U64 guest=0,host=0;U32 id=0;bool mine=false;   // mine: this side is the host
    std::unique_ptr<Seal> out,in;U64 count=0,seen=0,seenBits=0;
    std::vector<Addr> at;Addr use{};bool open=false;long long born=0,heard=0,said=0,probed=0,opened=0;long long best=1<<30;Addr bestAt{};long long bestSince=0;
    Line line;SOCKET game=INVALID_SOCKET;U16 turn=0;bool linked=false,joining=false,talked=false;bool ending=false;Bytes parse,toGame;Addr lastFrom{};long long useHeard=0;
    Peer(U64 g,U64 h,const Room& r,bool isHost,long long t):guest(g),host(h),mine(isHost),born(t),heard(t),line(t){
        Out o;o.u64(g).u64(h);const Key s=derive(r.key,"line",o.b);out=std::make_unique<Seal>(derive(s,isHost?"to guest":"to host"));in=std::make_unique<Seal>(derive(s,isHost?"to host":"to guest"));const Key i=derive(s,"id");std::memcpy(&id,i.data(),4);}
    ~Peer(){if(game!=INVALID_SOCKET)closesocket(game);}
    Bytes seal(Span body){Out h;h.u8(0xC5).u32(id).u64(++count);Nonce n{};std::memcpy(n.data(),h.b.data()+5,8);const auto c=out->shut(n,h.b,body);h.raw(c);return h.b;}
    std::optional<Bytes> unseal(Span p){   // once each: a copied packet is not taken twice
        if(p.size()<13+16+1)return {};In i{p};i.u8();i.u32();const U64 c=i.u64();if(!c||(c<=seen&&(seen-c>=64||(seenBits>>(seen-c)&1))))return {};Nonce n{};std::memcpy(n.data(),p.data()+5,8);auto b=in->open(n,p.first(13),p.subspan(13));if(!b)return {};
        if(c>seen){seenBits=c-seen>=64?0:seenBits<<(c-seen);seenBits|=1;seen=c;}else seenBits|=1ull<<(seen-c);return b;}
};

// ---- The message board ----
// One thread listens (a long, quiet connection), another writes. Letters are not kept there.
struct Board{
    S host="ntfy.sh";U16 port=443;bool tls=true;   // the test uses its own
    static HINTERNET session(){return WinHttpOpen(L"Sly-Co-op",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);}
    bool post(const S& name,const S& body)const{
        const std::wstring h(host.begin(),host.end()),p=L"/"+std::wstring(name.begin(),name.end());bool ok=false;const HINTERNET s=session();if(!s)return false;WinHttpSetTimeouts(s,5000,5000,5000,5000);
        if(const HINTERNET c=WinHttpConnect(s,h.c_str(),port,0)){if(const HINTERNET r=WinHttpOpenRequest(c,L"POST",p.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,tls?WINHTTP_FLAG_SECURE:0)){
            if(WinHttpSendRequest(r,L"Cache: no\r\nFirebase: no\r\nContent-Type: text/plain\r\n",DWORD(-1),const_cast<char*>(body.data()),DWORD(body.size()),DWORD(body.size()),0)&&WinHttpReceiveResponse(r,nullptr)){DWORD code=0,n=sizeof code;WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr);ok=code==200;}
            WinHttpCloseHandle(r);}WinHttpCloseHandle(c);}WinHttpCloseHandle(s);return ok;}
};
class Ear{   // reads letters under one name until it is closed
    Board b_;S name_;std::function<void(Bytes)> got_;std::atomic<bool> stop_{false};std::mutex m_;HINTERNET now_{};std::thread t_;
    void run(){
        int fails=0;while(!stop_){bool heard=false;const HINTERNET s=Board::session();if(!s)return;WinHttpSetTimeouts(s,5000,5000,8000,90000);   // the board says something every 45 s
            const std::wstring h(b_.host.begin(),b_.host.end()),p=L"/"+std::wstring(name_.begin(),name_.end())+L"/json";const HINTERNET c=WinHttpConnect(s,h.c_str(),b_.port,0),r=c?WinHttpOpenRequest(c,L"GET",p.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,b_.tls?WINHTTP_FLAG_SECURE:0):nullptr;
            {std::lock_guard l(m_);now_=r;}
            if(r&&!stop_&&WinHttpSendRequest(r,nullptr,0,nullptr,0,0,0)&&WinHttpReceiveResponse(r,nullptr)){DWORD code=0,n=sizeof code;WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr);S rest;char t[2048];
                if(code==200){heard=true;ready=true;for(DWORD k=0,here=0;!stop_&&WinHttpQueryDataAvailable(r,&here)&&here&&WinHttpReadData(r,t,std::min<DWORD>(here,sizeof t),&k)&&k;){rest.append(t,k);for(std::size_t i;(i=rest.find('\n'))!=S::npos;rest.erase(0,i+1)){const S line=rest.substr(0,i);if(line.find("\"event\":\"message\"")==S::npos)continue;auto b=from64(net::between(line,"\"message\":\"","\""));if(!b.empty())got_(std::move(b));}if(rest.size()>65536)break;}}}
            bool mine=false;{std::lock_guard l(m_);mine=now_==r;now_=nullptr;}if(r&&mine)WinHttpCloseHandle(r);if(c)WinHttpCloseHandle(c);WinHttpCloseHandle(s);ready=false;
            fails=heard?0:fails+1;for(int i=0;i<std::min(5+fails*20,300)&&!stop_;++i)Sleep(100);}
    }
public:
    std::atomic<bool> ready{false};
    Ear(Board b,S name,std::function<void(Bytes)> f):b_(std::move(b)),name_(std::move(name)),got_(std::move(f)),t_([this]{run();}){}
    ~Ear(){stop_=true;{std::lock_guard l(m_);if(now_){WinHttpCloseHandle(now_);now_=nullptr;}}t_.join();}   // closing it ends a read that waits
};

// ---- What a player sees ----
enum class State:U8{starting,waiting,searching,reaching,linked,lost,refused,failed};
struct Status{State state=State::starting;int friends=0,ping=0;S way,why;U8 game=0;bool board=false,strict=false;};   // strict: this router gives every friend another door
inline S way_of(const Addr& a){   // by the address the friend answers from
    const auto* b=reinterpret_cast<const U8*>(&a.ip);if(b[0]==26)return "Radmin VPN";if(b[0]==25)return "Hamachi";if(b[0]==100&&b[1]>=64&&b[1]<128)return "private network";
    const auto r=guard::reach(net::ip_of(sock(a)));return r==guard::Reach::this_pc?"this PC":r==guard::Reach::home?"home network":"internet";}
struct Config{bool host=false;U8 game=2;unsigned game_port=0,port=usual_port;S code;Board board;bool use_board=true,use_lan=true;std::vector<std::pair<S,unsigned>> stun{{"stun.l.google.com",19302},{"stun.cloudflare.com",3478}};std::vector<Addr> extra;   // more addresses of this PC (a port the router opened)
    std::function<int(SOCKET,const char*,int,const sockaddr_in&)> post;std::function<bool(char*,int&,sockaddr_in&)> got;};   // post: the test's bad line

class Gate{
    Config c_;Room room_;SOCKET udp_=INVALID_SOCKET,listen_=INVALID_SOCKET;WSAEVENT wake_=WSA_INVALID_EVENT;std::thread t_,post_;std::atomic<bool> stop_{false};
    mutable std::mutex m_;Status s_;std::deque<std::pair<Bytes,Addr>> letters_;std::deque<std::pair<S,S>> outbox_;std::vector<Addr> extra_;std::unique_ptr<Ear> ear_;
    std::map<U32,std::unique_ptr<Peer>> peers_;std::vector<Addr> own_;std::map<U32,Addr> outside_;std::map<U64,Letter> answered_;std::vector<std::pair<sockaddr_in,std::array<U8,12>>> stun_;std::set<U32> stunAsked_;
    U64 guest_=0;long long hello_=0,asked_=0,looked_=0,since_=0;unsigned local_=0;int hellos_=0;U8 why_=0;
    void send(Span b,const Addr& a){auto s=sock(a);if(c_.post)(void)c_.post(udp_,reinterpret_cast<const char*>(b.data()),int(b.size()),s);else (void)sendto(udp_,reinterpret_cast<const char*>(b.data()),int(b.size()),0,reinterpret_cast<sockaddr*>(&s),sizeof s);}
    void look(){   // this PC's addresses: home network, Radmin, Hamachi, whatever is there
        ULONG n=65536;Bytes b(n);auto* a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());const ULONG f=GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER;std::vector<Addr> v,all;
        ULONG e=GetAdaptersAddresses(AF_INET,f,nullptr,a,&n);if(e==ERROR_BUFFER_OVERFLOW){b.resize(n);a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());e=GetAdaptersAddresses(AF_INET,f,nullptr,a,&n);}
        if(e==NO_ERROR)for(;a;a=a->Next)if(a->OperStatus==IfOperStatusUp&&a->IfType!=IF_TYPE_SOFTWARE_LOOPBACK)for(auto* u=a->FirstUnicastAddress;u;u=u->Next){auto q=*reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);if(guard::reach(net::ip_of(q))==guard::Reach::invalid)continue;
            q.sin_port=htons(u_short(port));v.push_back(addr(q));const unsigned bits=std::min<unsigned>(u->OnLinkPrefixLength,32);if(bits>=8&&bits<32){const u_long mask=htonl(0xFFFFFFFFu<<(32-bits));q.sin_addr.s_addr|=~mask;q.sin_port=htons(u_short(usual_port));all.push_back(addr(q));}}
        if(!c_.use_lan){v.clear();all.clear();}own_=std::move(v);everyone_=std::move(all);
    }
    std::vector<Addr> everyone_;
    std::vector<Addr> mine(){std::vector<Addr> v=own_;for(const auto& [k,a]:outside_)v.push_back(a);{std::lock_guard l(m_);v.insert(v.end(),extra_.begin(),extra_.end());}std::vector<Addr> u;for(const auto& a:v)if(std::find(u.begin(),u.end(),a)==u.end())u.push_back(a);if(u.size()>12)u.resize(12);return u;}
    void ask_outside(){   // "which address do you see me at?" - twice, to learn whether the router keeps one door for everybody
        if(stun_.empty())return;for(auto& [to,id]:stun_){random(id.data(),id.size());Out o;o.u8(0).u8(1).u16(0).u8(0x21).u8(0x12).u8(0xA4).u8(0x42).raw(id);send(o.b,addr(to));}}
    bool outside(Span b,const sockaddr_in&){
        if(b.size()<20||b[0]!=1||b[1]!=1||b[4]!=0x21||b[5]!=0x12)return false;U32 k=0;for(auto& [to,id]:stun_){++k;if(!std::equal(id.begin(),id.end(),b.begin()+8))continue;
            for(std::size_t i=20;i+4<=b.size();){const unsigned type=unsigned(b[i]<<8|b[i+1]),len=unsigned(b[i+2]<<8|b[i+3]);if(i+4+len>b.size())break;const U8* v=b.data()+i+4;
                if((type==0x20||type==1)&&len>=8&&v[1]==1){Addr a;U8 q[6];std::copy_n(v+2,6,q);if(type==0x20){const U8 x[6]{0x21,0x12,0x21,0x12,0xA4,0x42};for(int j=0;j<6;++j)q[j]^=x[j];}std::memcpy(&a.port,q,2);std::memcpy(&a.ip,q+2,4);if(guard::reach(net::ip_of(sock(a)))!=guard::Reach::invalid){outside_[k]=a;fresh_=true;}break;}
                i+=4+((len+3)&~3u);}
            if(outside_.size()>=2){const auto x=outside_.begin()->second,y=std::next(outside_.begin())->second;std::lock_guard l(m_);s_.strict=x.ip!=y.ip||x.port!=y.port;}return true;}
        return true;}
    bool fresh_=false;
    void board(const S& name,Span b){if(!c_.use_board)return;std::lock_guard l(m_);if(outbox_.size()<16)outbox_.push_back({name,to64(b)});}
    void hello(long long t,bool wide){Letter l;l.kind=Letter::hello;l.game=c_.game;l.guest=guest_;l.at=mine();const auto b=write(l,room_.key);for(const auto& a:everyone_)send(b,a);send(b,addr("127.0.0.1",usual_port));if(c_.port!=usual_port&&c_.port)send(b,addr("127.0.0.1",c_.port));if(wide)board(room_.board,b);hello_=t;}
    void answer(const Letter& q,std::optional<Addr> from,long long t){   // host: somebody with the code wants in
        auto old=answered_.find(q.guest);Letter r;const bool again=old!=answered_.end();if(again)r=old->second;else{r.kind=Letter::answer;r.guest=q.guest;random(&r.host,8);if(q.speak!=wire){r.kind=Letter::no;r.why=2;}else if(peers_.size()>=7){r.kind=Letter::no;r.why=1;}}
        r.game=c_.game;r.speak=wire;r.at=mine();
        if(r.kind==Letter::answer){Peer* p=nullptr;for(auto& [i,x]:peers_)if(x->guest==q.guest)p=x.get();
            if(!p&&again){random(&r.host,8);}   // their line ended: a new one
            if(!p){auto n=std::make_unique<Peer>(q.guest,r.host,room_,true,t);p=n.get();peers_[n->id]=std::move(n);}
            for(const auto& a:q.at)add(*p,a);if(from)add(*p,*from);}
        if(answered_.size()>64)answered_.clear();answered_[q.guest]=r;const auto b=write(r,room_.key);if(from)send(b,*from);else board(reply_board(room_,q.guest),b);
    }
    static void add(Peer& p,const Addr& a){if(p.at.size()<20&&std::find(p.at.begin(),p.at.end(),a)==p.at.end())p.at.push_back(a);}
    void letter(Span b,std::optional<Addr> from,long long t){
        const auto l=read(b,room_.key);if(!l)return;
        if(c_.host){if(l->kind==Letter::hello)answer(*l,from,t);return;}
        if(l->guest!=guest_||l->kind==Letter::hello)return;{std::lock_guard k(m_);s_.game=l->game;}
        if(l->kind==Letter::no){why_=l->why?l->why:1;return;}if(l->game!=c_.game){why_=3;return;}why_=0;
        Peer* p=peers_.empty()?nullptr:peers_.begin()->second.get();if(p&&p->host!=l->host){if(p->open&&t-p->heard<4000)return;drop(*p);peers_.clear();p=nullptr;}
        if(!p){auto n=std::make_unique<Peer>(guest_,l->host,room_,false,t);p=n.get();peers_[n->id]=std::move(n);}for(const auto& a:l->at)add(*p,a);if(from)add(*p,*from);
    }
    // Inside a sealed packet: 1 are you there / 2 yes (time) / 3 a piece / 4 what arrived / 5 goodbye.
    void say(Peer& p,Span body,const Addr& a,long long t){send(p.seal(body),a);p.said=t;}
    void probe(Peer& p,const Addr& a,long long t){Out o;o.u8(1).u64(U64(t));say(p,o.b,a,t);}
    static int worth(const Addr& a){const S w=way_of(a);return w=="this PC"||w=="home network"?0:w=="internet"?1:2;}   // Radmin and Hamachi may go through somebody's server
    void packet(Span b,const Addr& from,long long t){
        In h{b};h.u8();const auto i=peers_.find(h.u32());if(i==peers_.end())return;Peer& p=*i->second;const auto body=p.unseal(b);if(!body)return;p.heard=t;p.lastFrom=from;if(from==p.use)p.useHeard=t;add(p,from);In q{*body};const U8 kind=q.u8();
        if(kind==1){Out o;o.u8(2).u64(q.u64()).u8(p.open&&p.use==from);say(p,o.b,from,t);if(!p.open)probe(p,from,t);}
        else if(kind==2){const long long r=t-(long long)q.u64();if(r<0||r>20000)return;
            if(!p.mine){   // the guest picks the way: the quickest to answer, and a home network before the rest
                const long long cost=r+worth(from)*15;if(!p.open&&cost<p.best){p.best=cost;p.bestAt=from;if(!p.bestSince)p.bestSince=t;}
                else if(p.open&&from==p.use)p.best=(p.best*7+cost)/8;}
        }else if(kind==3||kind==4){
            if(p.mine){p.use=from;if(!p.open){p.open=true;p.opened=t;}}else if(!p.open)return;
            const U32 upto=q.u32();const U64 bits=q.u64();if(!q.ok)return;p.line.acked(t,upto,bits);
            if(kind==3){const U32 n=q.u32();if(q.ok)p.line.take(n,q.b,[&](Span s){p.parse.insert(p.parse.end(),s.begin(),s.end());});unpack(p,t);}
        }else if(kind==5){drop(p);p.heard=-1;}
    }
    void flush(Peer& p,long long t){
        if(!p.open)return;p.line.send(t,[&](U32 n,Span s){Out o;const auto [u,b]=p.line.have();o.u8(3).u32(u).u64(b).u32(n).raw(s);p.line.owed=false;say(p,o.b,p.use,t);});
        if(p.line.owed){const auto [u,b]=p.line.have();Out o;o.u8(4).u32(u).u64(b);p.line.owed=false;say(p,o.b,p.use,t);}
    }
    // On the line: kind (1 the game opened a connection, 2 bytes, 3 it closed), which connection, length.
    static void frame(Peer& p,U8 kind,U16 turn,Span b){Out o;o.u8(kind).u16(turn).u16(U16(b.size())).raw(b);p.line.put(o.b);}
    void unpack(Peer& p,long long t){
        std::size_t at=0;while(p.parse.size()-at>=5){In i{Span(p.parse).subspan(at)};const U8 kind=i.u8();const U16 turn=i.u16(),n=i.u16();if(p.parse.size()-at<5u+n)break;const Span b=Span(p.parse).subspan(at+5,n);at+=5u+n;p.talked=true;
            if(kind==1&&p.mine){close_game(p);p.turn=turn;open_game(p,t);}
            else if(turn!=p.turn)continue;else if(kind==2)p.toGame.insert(p.toGame.end(),b.begin(),b.end());else if(kind==3){p.linked=p.linked&&!p.toGame.empty();if(!p.linked)close_game(p);else p.ending=true;}}
        if(at)p.parse.erase(p.parse.begin(),p.parse.begin()+std::ptrdiff_t(at));
    }
    static void close_game(Peer& p){if(p.game!=INVALID_SOCKET)closesocket(p.game);p.game=INVALID_SOCKET;p.linked=p.joining=p.ending=false;p.toGame.clear();}
    void open_game(Peer& p,long long){   // each friend comes from a local address of their own, so a ban meets only them
        SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(s==INVALID_SOCKET)return;u_long n=1;ioctlsocket(s,FIONBIO,&n);const BOOL y=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&y),sizeof y);
        auto me=net::at("127.0.0."+std::to_string(number(p.use)),0);bind(s,reinterpret_cast<sockaddr*>(&me),sizeof me);const auto to=net::at("127.0.0.1",c_.game_port);
        if(connect(s,reinterpret_cast<const sockaddr*>(&to),sizeof to)&&WSAGetLastError()!=WSAEWOULDBLOCK){closesocket(s);frame(p,3,p.turn,{});return;}
        p.game=s;p.joining=true;WSAEventSelect(s,wake_,FD_CONNECT|FD_READ|FD_WRITE|FD_CLOSE);}
    std::map<U32,unsigned> numbers_;unsigned number(const Addr& a){const auto [i,neu]=numbers_.try_emplace(a.ip,10+unsigned(numbers_.size())%240);return i->second;}
    void drop(Peer& p){if(p.game!=INVALID_SOCKET)close_game(p);}
    void pump_game(Peer& p,long long t){
        if(p.game==INVALID_SOCKET)return;
        if(p.joining){fd_set w,e;FD_ZERO(&w);FD_ZERO(&e);FD_SET(p.game,&w);FD_SET(p.game,&e);timeval z{};if(select(0,nullptr,&w,&e,&z)<=0)return;if(FD_ISSET(p.game,&e)){close_game(p);frame(p,3,p.turn,{});return;}p.joining=false;p.linked=true;}
        while(!p.toGame.empty()){const int k=::send(p.game,reinterpret_cast<const char*>(p.toGame.data()),int(std::min<std::size_t>(p.toGame.size(),65536)),0);if(k<=0){if(WSAGetLastError()==WSAEWOULDBLOCK)break;frame(p,3,p.turn,{});close_game(p);return;}p.toGame.erase(p.toGame.begin(),p.toGame.begin()+k);}
        if(p.ending&&p.toGame.empty()){close_game(p);return;}
        for(int turns=0;turns<16&&p.line.waiting()<256;++turns){char b[4096];const int k=recv(p.game,b,sizeof b,0);if(k>0){frame(p,2,p.turn,{reinterpret_cast<U8*>(b),std::size_t(k)});continue;}
            if(k<0&&WSAGetLastError()==WSAEWOULDBLOCK)break;frame(p,3,p.turn,{});close_game(p);return;}
        (void)t;
    }
    void guest_game(long long){   // the game knocks on our local door
        for(;;){const SOCKET s=accept(listen_,nullptr,nullptr);if(s==INVALID_SOCKET)return;Peer* p=peers_.empty()?nullptr:peers_.begin()->second.get();
            if(!p||!p->open){closesocket(s);continue;}   // not there yet: the game tries again by itself
            u_long n=1;ioctlsocket(s,FIONBIO,&n);const BOOL y=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&y),sizeof y);
            if(p->game!=INVALID_SOCKET)close_game(*p);++p->turn;frame(*p,1,p->turn,{});p->game=s;p->linked=true;WSAEventSelect(s,wake_,FD_READ|FD_WRITE|FD_CLOSE);}
    }
    void peers(long long t){
        for(auto i=peers_.begin();i!=peers_.end();){Peer& p=*i->second;
            const bool gone=p.heard<0||t-p.heard>(p.open?15000:25000);if(gone){close_game(p);if(!c_.host){std::lock_guard l(m_);s_.state=State::lost;hellos_=0;since_=t;}i=peers_.erase(i);continue;}
            if(!p.open&&t-p.probed>=200){p.probed=t;for(std::size_t k=0;k<p.at.size();++k)probe(p,p.at[k],t);}
            if(!p.mine&&!p.open&&p.bestSince&&t-p.bestSince>=250){p.open=true;p.opened=t;p.use=p.bestAt;Out o;o.u8(4).u32(0).u64(0);say(p,o.b,p.use,t);}
            if(p.open){pump_game(p,t);flush(p,t);if(t-p.probed>=1000){p.probed=t;probe(p,p.use,t);
                    if(!p.mine&&t-p.heard>3000)for(const auto& a:p.at)probe(p,a,t);if(!p.mine&&!p.talked){Out o;o.u8(4).u32(p.line.have().first).u64(p.line.have().second);say(p,o.b,p.use,t);}}
                if(!p.mine&&t-p.heard<200&&p.lastFrom!=Addr{}&&p.lastFrom!=p.use&&t-p.useHeard>4000)p.use=p.lastFrom;}   // that way died, another still answers
            ++i;}
    }
    void tell(long long t){
        std::lock_guard l(m_);int n=0;long long ping=0;S way;for(auto& [i,p]:peers_)if(p->open){++n;if(p->line.known())ping=std::max(ping,p->line.rtt);way=way_of(p->use);}s_.friends=n;s_.ping=int(ping);s_.board=ear_&&ear_->ready;
        if(c_.host){s_.state=State::waiting;s_.way=n==1?way:"";return;}
        s_.why=why_==1?"full":why_==2?"version":why_==3?"game":"";
        if(why_)s_.state=State::refused;else if(n){s_.state=State::linked;s_.way=way;}else if(!peers_.empty())s_.state=t-peers_.begin()->second->born>20000?State::failed:State::reaching;else if(s_.state!=State::lost||t-since_>5000)s_.state=State::searching;
    }
    void run(){
        const long long start=now();since_=start;look();for(const auto& [h,port]:c_.stun){if(stop_)return;const S ip=guard::reach(h)!=guard::Reach::invalid?h:net::look_up(h);if(!ip.empty())stun_.push_back({net::at(ip,port),{}});}
        if(c_.use_board){const auto took=[this](Bytes b){std::lock_guard l(m_);if(letters_.size()<64)letters_.push_back({std::move(b),{}});WSASetEvent(wake_);};ear_=std::make_unique<Ear>(c_.board,c_.host?room_.board:reply_board(room_,guest_),took);}
        ask_outside();asked_=now();looked_=now();Bytes b(2048);
        while(!stop_){
            WSAWaitForMultipleEvents(1,&wake_,FALSE,busy()?5:50,FALSE);WSAResetEvent(wake_);const long long t=now();
            for(int i=0;i<400;++i){sockaddr_in f{};int n=sizeof f;const int k=recvfrom(udp_,reinterpret_cast<char*>(b.data()),int(b.size()),0,reinterpret_cast<sockaddr*>(&f),&n);if(k<=0){if(k<0&&WSAGetLastError()==WSAECONNRESET)continue;break;}
                int kk=k;if(c_.got&&!c_.got(reinterpret_cast<char*>(b.data()),kk,f))continue;if(kk<=0)continue;const Span s(b.data(),std::size_t(kk));const Addr a=addr(f);if(s[0]==0xC5)packet(s,a,t);else if(s[0]==0xC6)letter(s,a,t);else (void)outside(s,f);}
            {std::deque<std::pair<Bytes,Addr>> q;{std::lock_guard l(m_);q.swap(letters_);}for(auto& [x,a]:q)letter(x,{},t);}
            if(!stun_.empty()&&t-asked_>(outside_.empty()&&t-start<10000?500:20000)){ask_outside();asked_=t;}   // also keeps the router's door open while the host waits
            if(t-looked_>10000){look();looked_=t;}
            if(!c_.host){guest_game(t);if(peers_.empty()&&(!why_||t-hello_>5000)){const bool door=!ear_||ear_->ready||t-start>6000,known=!outside_.empty()||stun_.empty()||t-start>1500;
                if(t-hello_>=(hellos_<1?300:1000)&&known){const bool wide=door&&(hellos_==0||t-wide_>=(hellos_<4?4000:hellos_<12?10000:30000));if(wide){++hellos_;wide_=t;}hello(t,wide);}}}
            peers(t);tell(t);
        }
        for(auto& [i,p]:peers_){if(p->open)for(int k=0;k<3;++k){Out o;o.u8(5);say(*p,o.b,p->use,now());}}   // goodbye
    }
    long long wide_=0;
    bool busy()const{for(auto& [i,p]:peers_)if(!p->open||p->line.waiting())return true;return false;}
    void writer(){while(!stop_){std::pair<S,S> x;{std::lock_guard l(m_);if(!outbox_.empty()){x=std::move(outbox_.front());outbox_.pop_front();}}if(x.first.empty()){Sleep(40);continue;}(void)c_.board.post(x.first,x.second);}}
public:
    unsigned port=0;
    // Host: give the game's port. Guest: local_port() is where the game must connect.
    explicit Gate(Config c):c_(std::move(c)),room_(room_of(c_.code)){
        extra_=c_.extra;udp_=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);u_long n=1;ioctlsocket(udp_,FIONBIO,&n);const BOOL y=1;setsockopt(udp_,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&y),sizeof y);const int big=1<<20;setsockopt(udp_,SOL_SOCKET,SO_RCVBUF,reinterpret_cast<const char*>(&big),sizeof big);
        auto a=net::at("0.0.0.0",c_.host?c_.port:0);a.sin_addr.s_addr=INADDR_ANY;if(bind(udp_,reinterpret_cast<sockaddr*>(&a),sizeof a)){a.sin_port=0;bind(udp_,reinterpret_cast<sockaddr*>(&a),sizeof a);}
        int k=sizeof a;getsockname(udp_,reinterpret_cast<sockaddr*>(&a),&k);port=ntohs(a.sin_port);wake_=WSACreateEvent();WSAEventSelect(udp_,wake_,FD_READ);
        if(!c_.host){random(&guest_,8);listen_=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);ioctlsocket(listen_,FIONBIO,&n);auto l=net::at("127.0.0.1",0);bind(listen_,reinterpret_cast<sockaddr*>(&l),sizeof l);listen(listen_,4);k=sizeof l;getsockname(listen_,reinterpret_cast<sockaddr*>(&l),&k);local_=ntohs(l.sin_port);WSAEventSelect(listen_,wake_,FD_ACCEPT);}
        t_=std::thread([this]{run();});if(c_.use_board)post_=std::thread([this]{writer();});}
    ~Gate(){stop_=true;WSASetEvent(wake_);t_.join();if(post_.joinable())post_.join();ear_.reset();peers_.clear();if(udp_!=INVALID_SOCKET)closesocket(udp_);if(listen_!=INVALID_SOCKET)closesocket(listen_);WSACloseEvent(wake_);}
    Gate(const Gate&)=delete;Gate& operator=(const Gate&)=delete;
    Status status()const{std::lock_guard l(m_);return s_;}
    unsigned local_port()const{return local_;}
    void also_at(const Addr& a){std::lock_guard l(m_);if(std::find(extra_.begin(),extra_.end(),a)==extra_.end())extra_.push_back(a);}
};
}
