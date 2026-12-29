// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Two launchers' gates on this PC: a pretend message board, pretend routers and a bad line. Nothing here reaches the internet.
#include "gate.hpp"
#include "open_rooms.hpp"
#include <ctime>
#include <cstdio>
#include <mmsystem.h>
#include <random>
using namespace slylauncher;using namespace slylauncher::gate;
static int bad=0,all=0;static void check(bool ok,const char* w){++all;if(!ok){++bad;std::printf("FAIL %s\n",w);std::fflush(stdout);}}
template<class F> static bool until(F&& f,int ms=8000){const auto t=now();while(now()-t<ms){if(f())return true;Sleep(5);}return false;}
static unsigned port_of(SOCKET s){sockaddr_in a{};int n=sizeof a;getsockname(s,reinterpret_cast<sockaddr*>(&a),&n);return ntohs(a.sin_port);}
static SOCKET bound(int kind){SOCKET s=socket(AF_INET,kind,0);auto a=net::at("127.0.0.1",0);bind(s,reinterpret_cast<sockaddr*>(&a),sizeof a);return s;}
// Speaks like ntfy.sh: POST /name gives the text to everybody reading GET /name/json.
struct Pretend{
    SOCKET s=bound(SOCK_STREAM);unsigned port=port_of(s);std::atomic<bool> stop{false};std::atomic<int> posts{0};std::mutex m;std::map<S,std::vector<SOCKET>> ears;std::vector<S> seen;std::map<S,S> kept;std::vector<std::thread> v;std::thread t;
    Pretend(){listen(s,16);t=std::thread([this]{for(;;){const SOCKET c=accept(s,nullptr,nullptr);if(c==INVALID_SOCKET||stop)return;v.emplace_back([this,c]{one(c);});}});}
    void one(SOCKET c){S q;char b[4096];for(;;){const int k=recv(c,b,sizeof b,0);if(k<=0){closesocket(c);return;}q.append(b,std::size_t(k));const auto h=q.find("\r\n\r\n");if(h!=S::npos&&q.size()>=h+4+std::strtoul(net::between(q,"Content-Length: ","\r\n").c_str(),nullptr,10))break;}
        const S path=net::between(q,"/"," ");if(q.starts_with("GET")&&path.find("poll=1")!=S::npos){S body;{std::lock_guard l(m);body=kept[path.substr(0,path.find('/'))];}const S r="HTTP/1.1 200 OK\r\nContent-Length: "+std::to_string(body.size())+"\r\nConnection: close\r\n\r\n"+body;send(c,r.data(),int(r.size()),0);shutdown(c,SD_SEND);closesocket(c);return;}
        if(q.starts_with("GET")){const S name=path.substr(0,path.find('/')),r="HTTP/1.1 200 OK\r\nContent-Type: application/x-ndjson\r\nTransfer-Encoding: chunked\r\n\r\n14\r\n{\"event\":\"open\"}   \n\r\n";send(c,r.data(),int(r.size()),0);std::lock_guard l(m);ears[name].push_back(c);return;}
        const S text=q.substr(q.find("\r\n\r\n")+4),line="{\"id\":\"x\",\"event\":\"message\",\"topic\":\""+path+"\",\"message\":\""+text+"\"}\n";char n[16];std::snprintf(n,sizeof n,"%zx\r\n",line.size());{std::lock_guard l(m);++posts;seen.push_back(text);kept[path]+="{\"id\":\"x\",\"time\":"+std::to_string((long long)std::time(nullptr))+",\"event\":\"message\",\"message\":\""+text+"\"}\n";for(SOCKET e:ears[path]){const S r=n+line+"\r\n";send(e,r.data(),int(r.size()),0);}}
        const S r="HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}";send(c,r.data(),int(r.size()),0);shutdown(c,SD_SEND);closesocket(c);}
    Board board()const{return {"127.0.0.1",U16(port),false};}
    ~Pretend(){stop=true;closesocket(s);t.join();{std::lock_guard l(m);for(auto& [n,e]:ears)for(SOCKET x:e)closesocket(x);}for(auto& x:v)x.join();}
};
// A home router: one outside door per inside player (or a new one per friend, if `strict`), and only those written to may answer.
struct RouterBox{
    bool strict;std::mutex m;struct Door{SOCKET s;std::set<Addr> wrote;};std::map<Addr,Door> doors;SOCKET in=bound(SOCK_DGRAM);std::atomic<bool> stop{false};std::atomic<int> dropped{0};Addr inner{};std::thread t;
    explicit RouterBox(bool st):strict(st){t=std::thread([this]{while(!stop){Sleep(1);std::lock_guard l(m);for(auto& [k,d]:doors)for(;;){char b[2048];sockaddr_in f{};int n=sizeof f;const int c=recvfrom(d.s,b+6,sizeof b-6,0,reinterpret_cast<sockaddr*>(&f),&n);if(c<=0)break;
        const Addr a=addr(f);if(!d.wrote.count(a)){++dropped;continue;}std::memcpy(b,&a.ip,4);std::memcpy(b+4,&a.port,2);if(inner.port){auto to=sock(inner);sendto(in,b,c+6,0,reinterpret_cast<sockaddr*>(&to),sizeof to);}}}});}
    ~RouterBox(){stop=true;t.join();for(auto& [k,d]:doors)closesocket(d.s);closesocket(in);}
    int post(SOCKET s,const char* b,int n,const sockaddr_in& to){std::lock_guard l(m);if(!inner.port)inner=addr("127.0.0.1",port_of(s));const Addr a=addr(to);auto& d=doors[strict?a:Addr{}];if(!d.s){d.s=bound(SOCK_DGRAM);u_long y=1;ioctlsocket(d.s,FIONBIO,&y);}d.wrote.insert(a);auto q=to;return sendto(d.s,b,n,0,reinterpret_cast<sockaddr*>(&q),sizeof q);}
    static bool got(char* b,int& n,sockaddr_in& f){if(n<6)return false;Addr a;std::memcpy(&a.ip,b,4);std::memcpy(&a.port,b+4,2);f=sock(a);n-=6;std::memmove(b,b+6,std::size_t(n));return true;}
};
struct Stun{SOCKET s=bound(SOCK_DGRAM);unsigned port=port_of(s);std::thread t{[this]{for(;;){char b[600];sockaddr_in f{};int n=sizeof f;const int k=recvfrom(s,b,sizeof b,0,reinterpret_cast<sockaddr*>(&f),&n);if(k<=0){if(WSAGetLastError()==WSAECONNRESET)continue;return;}if(k<20||b[0]!=0||b[1]!=1)continue;
        U8 r[32]{1,1,0,12};std::memcpy(r+4,b+4,16);r[20]=0;r[21]=0x20;r[23]=8;r[25]=1;const U8 x[6]{0x21,0x12,0x21,0x12,0xA4,0x42};std::memcpy(r+26,&f.sin_port,2);std::memcpy(r+28,&f.sin_addr,4);for(int i=0;i<6;++i)r[26+i]^=x[i];sendto(s,reinterpret_cast<char*>(r),32,0,reinterpret_cast<sockaddr*>(&f),n);}}};~Stun(){closesocket(s);t.join();}};
// The host's game: echoes, and remembers where each friend came from.
struct Echo{SOCKET s=bound(SOCK_STREAM);unsigned port=port_of(s);std::mutex m;std::vector<S> from;std::vector<std::thread> v;std::thread t;Echo(){listen(s,8);t=std::thread([this]{for(;;){sockaddr_in f{};int n=sizeof f;const SOCKET c=accept(s,reinterpret_cast<sockaddr*>(&f),&n);if(c==INVALID_SOCKET)return;{std::lock_guard l(m);from.push_back(net::ip_of(f));}
        v.emplace_back([c]{char b[8192];for(;;){const int k=recv(c,b,sizeof b,0);if(k<=0)break;for(int i=0;i<k;){const int q=send(c,b+i,k-i,0);if(q<=0)break;i+=q;}}closesocket(c);});}});}~Echo(){closesocket(s);t.join();for(auto& x:v)x.join();}};
static SOCKET call(unsigned port){SOCKET s=socket(AF_INET,SOCK_STREAM,0);const auto a=net::at("127.0.0.1",port);if(connect(s,reinterpret_cast<const sockaddr*>(&a),sizeof a)){closesocket(s);return INVALID_SOCKET;}DWORD ms=15000;setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<char*>(&ms),sizeof ms);const BOOL y=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&y),sizeof y);return s;}
// Sends `total` bytes and wants the same back.
static bool same_back(SOCKET s,std::size_t total){std::mt19937 g(5);Bytes out(total),in;for(auto& b:out)b=U8(g());std::thread w([&]{for(std::size_t i=0;i<total;){const int k=send(s,reinterpret_cast<char*>(out.data()+i),int(std::min<std::size_t>(total-i,7000)),0);if(k<=0)return;i+=std::size_t(k);}});char b[8192];while(in.size()<total){const int k=recv(s,b,sizeof b,0);if(k<=0)break;in.insert(in.end(),b,b+k);}w.join();return in==out;}
static double round_trip(SOCKET s,int n){double sum=0,top=0;for(int i=0;i<n;++i){char b[200]{char(i)};LARGE_INTEGER a,z,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);send(s,b,sizeof b,0);int k=0;while(k<int(sizeof b)){const int q=recv(s,b+k,int(sizeof b)-k,0);if(q<=0)return 1e9;k+=q;}QueryPerformanceCounter(&z);const double ms=double(z.QuadPart-a.QuadPart)*1000/double(f.QuadPart);sum+=ms;top=std::max(top,ms);Sleep(10);}std::printf("  answer in %.1f ms on average, %.0f at worst\n",sum/n,top);return sum/n;}
static void open_list(){
    using rooms::read;using rooms::write;using rooms::sort;using rooms::look;using rooms::clean;using rooms::Sign;using rooms::old;using Line_=rooms::Room;const Line_ r{true,3,2,"SLY-ABCDE-FGHJK","Ana"};check(read(write(r))==r,"a line of the list");Line_ u=r;u.name="";check(read(write(u))==u,"a host without a name");u.open=false;check(read(write(u))==u,"a closed one");
    for(const char* w:{"","SLYROOM1","SLYROOM1 open 4 SLY-ABCDE-FGHJK 1 A","SLYROOM1 open 2 SLY-ABCDE-FGH1K 1 A","SLYROOM1 open 2 http://x 1 A","SLYROOM1 open 2 SLY-ABCDE-FGHJK 9 A","SLYROOM1 open 2 SLY-ABCDE-FGHJK 1 <b>A","SLYROOM1 open 2 SLY-ABCDE-FGHJK 1 A name far too long to be one","SLYROOM2 open 2 SLY-ABCDE-FGHJK 1 A"})check(!read(w),w);
    check(clean("  <Ana> \"x\\ ")=="Ana x","names are cleaned");
    const auto line=[](long long at,const Line_& x){return "{\"id\":\"q\",\"time\":"+std::to_string(at)+",\"event\":\"message\",\"message\":\""+write(x)+"\"}\n";};Line_ b=r;b.code="SLY-22222-33333";b.name="Rui";Line_ gone=b;gone.open=false;Line_ full=r;full.code="SLY-44444-55555";full.players=8;
    auto v=sort(line(1000,r)+line(1100,b)+line(1050,full),1200);check(v.size()==2&&v[0].name=="Rui"&&v[1].name=="Ana","newest first, full ones left out");
    check(sort(line(1000,r)+line(1100,b)+line(1150,gone),1200).size()==1,"closed goes");check(sort(line(1150,gone)+line(1100,b),1200).empty(),"whatever the order");check(sort(line(1000,r),1000+old+1).empty(),"old goes");check(sort(line(5000,r),1000).empty(),"nothing from the future");check(sort("rubbish\n{\"event\":\"message\",\"message\":\"x\"}\n",1000).empty(),"rubbish");
    Pretend web;const long long t=(long long)std::time(nullptr);{Sign s(web.board(),r);s.step(0,0);s.step(1,0);check(web.posts==1,"said once");const auto l=look(web.board(),t);check(l&&l->size()==1&&(*l)[0].players==1&&(*l)[0].name=="Ana","found by others");s.step(70,2);check(web.posts==2,"again when friends come");const auto k=look(web.board(),t);check(k&&(*k)[0].players==3,"how many");s.step(100,2);check(web.posts==2,"not too often");}
    const auto l=look(web.board(),t);check(l&&l->empty(),"gone when the host stops");check(!look(Board{"127.0.0.1",1,false},t),"no answer is said");
}
int main(int argc,char** argv){net::Wsa sockets_;open_list();
    net::Wsa w;timeBeginPeriod(1);
    // codes and letters
    const bool live=argc>1&&S(argv[1])=="live";const S code=new_code();check(code.size()==15&&tidy(code)==code&&tidy(" sly "+code.substr(4,5)+" "+code.substr(10))==code,"a code survives typing");check(tidy("hello").empty()&&tidy("SLY-ABCDE-FGH1J").empty()&&tidy("").empty(),"other words are no code");
    const Room r=room_of(code),r2=room_of(new_code());check(r.board!=r2.board&&r.board.find(code.substr(4,5))==S::npos&&r.key!=r2.key,"the code does not show on the board");
    Letter l;l.guest=7;l.at={addr("192.168.1.5",42950),addr("26.1.2.3",42950)};auto b=write(l,r.key);const auto back=read(b,r.key);check(back&&back->guest==7&&back->at==l.at,"letter");check(!read(b,r2.key),"unread without the code");b[20]^=1;check(!read(b,r.key),"changed letters are refused");
    check(way_of(addr("26.1.2.3",1))=="private network"&&way_of(addr("25.1.2.3",1))=="private network"&&way_of(addr("192.168.1.2",1))=="home network"&&way_of(addr("81.2.69.142",1))=="internet","names of the ways");
    Pretend post;Echo game;
    const auto config=[&](bool host,const S& c){Config q;q.host=host;q.code=c;q.game_port=host?game.port:0;q.port=0;q.board=post.board();q.use_lan=true;q.stun.clear();return q;};
    {   // the same network
        Gate h(config(true,code)),g(config(false,code)),other(config(false,new_code()));check(until([&]{return g.status().state==State::linked;}),"found by the code");check(g.status().game==2,"knows the game");
        const SOCKET s=call(g.local_port());check(s!=INVALID_SOCKET&&same_back(s,300000),"bytes there and back");check(round_trip(s,30)<15,"no noticeable delay");closesocket(s);
        const SOCKET s2=call(g.local_port());check(same_back(s2,5000),"the game may connect again");closesocket(s2);check(h.status().friends==1&&other.status().state==State::searching,"only with the right code");
        {std::lock_guard k(game.m);check(game.from.size()==2&&game.from[0]==game.from[1]&&game.from[0].starts_with("127.0.0.")&&game.from[0]!="127.0.0.1","a friend keeps their local address");}
        std::lock_guard k(post.m);bool plain=false;for(const auto& x:post.seen)plain|=from64(x).empty();check(!plain&&!post.seen.empty(),"only sealed letters on the board");}
    const auto homes=[&](bool strictA,bool strictB,double lose,int late,const char* name,bool works,std::size_t bytes){
        std::printf("%s\n",name);std::fflush(stdout);RouterBox A(strictA),B(strictB);Stun s1,s2;std::mt19937 rnd(3);std::mutex rm;const auto lost=[&]{std::lock_guard k(rm);return std::uniform_real_distribution<double>(0,1)(rnd)<lose;};
        struct Late{long long at;Bytes b;SOCKET s;sockaddr_in to;RouterBox* r;};std::deque<Late> q;std::mutex qm;std::atomic<bool> stop{false};std::thread mail([&]{while(!stop){Sleep(1);for(;;){Late x;{std::lock_guard k(qm);if(q.empty()||q.front().at>now())break;x=std::move(q.front());q.pop_front();}x.r->post(x.s,reinterpret_cast<char*>(x.b.data()),int(x.b.size()),x.to);}}});
        const auto cfg=[&](bool host,RouterBox& box){Config c=config(host,code);c.use_lan=false;c.stun={{"127.0.0.1",s1.port},{"127.0.0.1",s2.port}};c.got=RouterBox::got;c.post=[&,bx=&box](SOCKET s,const char* d,int n,const sockaddr_in& to){if(ntohs(to.sin_port)==usual_port)return n;if(lost())return n;if(!late)return bx->post(s,d,n,to);std::lock_guard k(qm);q.push_back({now()+late,Bytes(d,d+n),s,to,bx});return n;};return c;};
        {Gate h(cfg(true,A)),g(cfg(false,B));const bool in=until([&]{return g.status().state==State::linked;},works?15000:6000);check(in==works,name);if(strictB)check(g.status().strict,"a strict router is noticed");
        if(in&&works){const SOCKET s=call(g.local_port());check(s!=INVALID_SOCKET&&same_back(s,bytes),"whole and in order");const double ms=round_trip(s,60);check(ms<2.5*late+(lose>0?90:20),"quick enough");std::printf("  way: %s, ping %d ms\n",g.status().way.c_str(),g.status().ping);closesocket(s);}}
        stop=true;mail.join();};
    homes(false,false,0,0,"two homes, no port opened",true,200000);
    homes(false,false,.05,40,"two homes, 5% lost, 40 ms each way",true,200000);
    homes(false,true,0,0,"a strict router on one side only knows its written doors",false,0);
    {   // the host leaves, the friend is told, and the same code works again
        auto h=std::make_unique<Gate>(config(true,code));Gate g(config(false,code));check(until([&]{return g.status().state==State::linked;}),"linked");h.reset();check(until([&]{return g.status().state!=State::linked;},3000),"goodbye is heard");h=std::make_unique<Gate>(config(true,code));check(until([&]{return g.status().state==State::linked;},12000),"back with the same code");}
    {   // the internet goes away for longer than the line waits, and comes back: the same game goes on
        std::atomic<bool> cut{false};const auto wire=[&](SOCKET s,const char* d,int n,const sockaddr_in& to){if(cut)return n;auto q=to;return sendto(s,d,n,0,reinterpret_cast<sockaddr*>(&q),sizeof q);};
        auto a=config(true,code),c=config(false,code);a.post=c.post=wire;Gate h(a),g(c);check(until([&]{return g.status().state==State::linked;}),"linked before the break");SOCKET s=call(g.local_port());check(same_back(s,20000),"playing");
        cut=true;Sleep(3000);cut=false;check(same_back(s,20000),"three seconds away: the same connection goes on");
        cut=true;check(until([&]{return g.status().state!=State::linked;},20000),"a long break is noticed");char b;check(recv(s,&b,1,0)<=0,"the game is told");closesocket(s);Sleep(2000);cut=false;
        check(until([&]{return g.status().state==State::linked;},25000),"found again");check(until([&]{s=call(g.local_port());if(s==INVALID_SOCKET)return false;const bool ok=same_back(s,5000);closesocket(s);return ok;},8000),"the game may go on");check(h.status().friends==1,"counted once");}
    {   // no board at all: the local networks are enough
        auto a=config(true,code),c=config(false,code);a.port=usual_port;a.use_board=c.use_board=false;Gate h(a),g(c);check(until([&]{return g.status().state==State::linked;},5000),"works without the internet");}
    {auto a=config(true,code),c=config(false,code);a.game=3;Gate h(a),g(c);check(until([&]{return g.status().state==State::refused;})&&g.status().why=="game"&&g.status().game==3,"the other game is noticed");}
    {std::vector<std::unique_ptr<Gate>> v;Gate h(config(true,code));for(int i=0;i<8;++i)v.push_back(std::make_unique<Gate>(config(false,code)));check(until([&]{return h.status().friends==7;},15000),"seven friends");check(until([&]{int n=0;for(auto& x:v)n+=x->status().state==State::refused&&x->status().why=="full";return n==1;},9000),"the eighth hears it is full");}
    if(live){std::printf("live: message board and outside address\n");Config a=config(true,code),c=config(false,code);a.board=c.board=Board{};a.stun=c.stun=Config{}.stun;a.use_lan=c.use_lan=false;Gate h(a),g(c);const bool ok=until([&]{return g.status().state==State::linked;},20000);std::printf("  %s, letters %s, board %d, strict router %d, way %s\n",ok?"linked":"not linked (one router seldom lets two of its own meet outside)",ok||g.status().state==State::reaching||g.status().state==State::failed?"went there and back":"did not arrive",int(g.status().board),int(g.status().strict),g.status().way.c_str());}
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad!=0;
}
