// Real loopback reconnect to a newly constructed host session. No game code.
#include "session.hpp"
#include "identity_fence.hpp"
#include <chrono>
#include <thread>
#include <memory>
#include <cstdio>
#include <cstdlib>
using namespace slycoop::motor05469;
using namespace std::chrono_literals;
unsigned checks{};
#define CHECK(v) do{++checks;if(!(v)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#v);std::exit(1);}}while(0)
struct Floor {
    Hit cast(V a,V d,Shape)const{
        if(d.z<0&&a.z>=0&&a.z+d.z<=0)return {-a.z/d.z,{0,0,1},true,false,true};
        return {};
    }
};
std::unique_ptr<AuthorityHost> make_host(unsigned port){
    auto h=std::make_unique<AuthorityHost>();h->native_roots(true,false);
    if(!h->listen_loopback("S2RESTART",static_cast<std::uint16_t>(port)))return {};
    CHECK(h->begin(3,55));return h;
}
void drive(AuthorityHost& h,AuthorityGuest& g,std::chrono::milliseconds length){
    Floor floor;const auto end=std::chrono::steady_clock::now()+length;
    auto next=std::chrono::steady_clock::now();
    while(std::chrono::steady_clock::now()<end){
        h.poll();g.poll();
        if(std::chrono::steady_clock::now()>=next){
            next+=33ms;
            CHECK(h.fixed_step(floor,[](st::PlayerId i){return std::optional<Anchor>(Anchor{{100.*i,0,0},75,0});},{st::Pose{0,751,0,0,0xA011}}));
            if(g.eligible(3)){(void)g.input(3,{});(void)g.send_native(3,{1500,751,0,0,0xA011});}
        }
        std::this_thread::sleep_for(1ms);
    }
}
int main(){
    auto h=make_host(0);CHECK(h);
    const auto port=h->port();
    AuthorityGuest g;g.native_roots(true,false);g.local_world(3,42);
    CHECK(g.connect_loopback("S2RESTART",port));drive(*h,g,1700ms);
    CHECK(g.admitted()&&g.eligible(3)&&g.visual_root(0));
    const auto first=g.context().self;const auto firstHost=g.context().peers[0].identity;
    const auto firstLegacy=g.snapshot()->players[g.peer()].generation;
    ScopedPlacement placement;ScopedAudit audit;
    CHECK(placement.bind(first,42,g.peer(),78)&&placement.request(g.snapshot()->context,{150,0,75}));
    CHECK(placement.confirm(g.snapshot()->context,{150,0,75})&&placement.done());
    CHECK(audit.observe(firstHost,1)&&!audit.observe(firstHost,1));
    h.reset();
    const auto disconnected=std::chrono::steady_clock::now()+4s;
    while(g.admitted()&&std::chrono::steady_clock::now()<disconnected){g.poll();std::this_thread::sleep_for(10ms);}
    CHECK(!g.admitted()&&!g.visual_root(0));
    // Try the same listen address; Windows exclusive bind may temporarily
    // retain the closed host port. If needed, use explicit new room endpoint.
    h=make_host(port);const bool automatic=bool(h);
    if(!h){h=make_host(0);CHECK(h);CHECK(g.connect_loopback("S2RESTART",h->port()));}
    drive(*h,g,2200ms);
    CHECK(g.admitted()&&g.eligible(3)&&g.visual_root(0));
    const auto second=g.context().self;const auto secondHost=g.context().peers[0].identity;
    CHECK(first.session!=second.session&&first.slot==second.slot&&first.generation==second.generation);
    CHECK(g.snapshot()->players[g.peer()].generation==firstLegacy);
    CHECK(firstHost.slot==secondHost.slot&&firstHost.generation==secondHost.generation);
    // Exact session nonce prevents reuse of an old successful initial placement;
    // legacy generation/slot/local scene serial/OID are deliberately identical.
    placement.observe(second);
    CHECK(!placement.done()&&!placement.attempted());
    CHECK(placement.bind(second,42,g.peer(),78)&&!placement.done());
    CHECK(placement.request(g.snapshot()->context,{250,0,75}));
    CHECK(!placement.confirm(g.snapshot()->context,{150,0,75}));
    CHECK(placement.confirm(g.snapshot()->context,{250,0,75}));
    CHECK(audit.observe(secondHost,1)&&!audit.observe(secondHost,1));
    std::printf("PASS %u checks, real new host session, same reused slot/generation/local serial; placement reset and audit sequence fenced by session nonce; reconnect=%s. No game launched.\n",
        checks,automatic?"automatic same port":"explicit new private port");
}
