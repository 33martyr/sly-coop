// Real loopback R10 motor/session integration. No SafeHouse executable or game data.
#include "session.hpp"
#include <chrono>
#include <thread>
#include <memory>
#include <cstdio>
#include <cstdlib>
using namespace slycoop::motor05469;
using namespace std::chrono_literals;
unsigned checks{},views{},inputs{};
#define CHECK(v) do{++checks;if(!(v)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#v);std::exit(1);}}while(0)
struct Floor {
    Hit cast(V a,V d,Shape)const{
        if(d.z<0&&a.z>=0&&a.z+d.z<=0)return {-a.z/d.z,{0,0,1},true,false,true};
        return {};
    }
};
st::Pose native(st::PlayerId i,std::uint64_t sample){
    return {int(i)*5000+int(sample)*7,751,int(i)*-3600-int(sample)*3,static_cast<std::uint16_t>(sample%65536),0xA013};
}
struct Rig {
    AuthorityHost host;std::array<std::unique_ptr<AuthorityGuest>,7> guest{};
    Floor floor;std::array<std::uint64_t,8> seq{};std::array<bus::Identity,8> ids{};
    std::array<unsigned,7> serial{};bool neutralAll{};st::PlayerId forceJump{};
    Rig(){
        host.native_roots(true,false);CHECK(host.listen_loopback("S2R10TEST"));
        CHECK(host.begin(3,55));
        for(unsigned n=0;n<guest.size();n++)join(n,11);
    }
    void join(unsigned n,unsigned s){
        auto g=std::make_unique<AuthorityGuest>();g->native_roots(true,false);
        CHECK(g->connect_loopback("S2R10TEST",host.port()));serial[n]=s;g->local_world(3,s);guest[n]=std::move(g);
    }
    void serialise(unsigned n,unsigned s){serial[n]=s;guest[n]->local_world(3,s);}
    void poll(){
        host.poll();for(auto& g:guest)if(g)g->poll();
    }
    void cycle(bool spinMotor){
        poll();
        if(spinMotor){
            const auto hid=host.context().self;if(ids[0]!=hid){ids[0]=hid;seq[0]=0;}
            CHECK(host.fixed_step(floor,[](st::PlayerId i){return std::optional<Anchor>(Anchor{{100.*i,0,0},75,0});},native(0,++seq[0])));
        }
        for(auto& q:guest)if(q&&q->admitted()){
            const auto me=q->peer();CHECK(me>0&&me<8);
            const auto gid=q->context().self;
            if(ids[me]!=gid){ids[me]=gid;seq[me]=0;}
            if(spinMotor&&q->snapshot()){
                if(q->send_native(3,native(me,seq[me]+1)))++seq[me];
                if(q->eligible(3)){const st::Controls c=neutralAll?st::Controls{}:st::Controls{std::int8_t(me%2?70:-65),std::int8_t(me%3?34:-20),std::uint8_t(me==forceJump?jump:0)};CHECK(q->input(3,c));++inputs;}
                CHECK(!q->visual_root(me));
                for(st::PlayerId i=0;i<8;i++)if(auto r=q->visual_root(i)){
                    CHECK(r->pose==native(i,r->sample));++views;
                }
            }
        }
        if(spinMotor)for(st::PlayerId i=1;i<8;i++)if(auto r=host.visual_root(i)){
            CHECK(r->pose==native(i,r->sample));++views;
        }
    }
    void run(std::chrono::milliseconds length,bool motor=true){
        const auto end=std::chrono::steady_clock::now()+length;
        auto next=std::chrono::steady_clock::now();
        while(std::chrono::steady_clock::now()<end){
            poll();if(std::chrono::steady_clock::now()>=next){
                next+=33ms;cycle(motor);
            }
            std::this_thread::sleep_for(1ms);
        }
    }
    void all(){
        for(auto& q:guest)if(q){
            CHECK(q->admitted()&&q->snapshot()&&q->eligible(3));
            CHECK(q->context().self.session==host.context().self.session);
            CHECK(q->context().self.world_epoch==host.context().self.world_epoch);
            CHECK(q->visual_root(0));
            const auto i=q->peer();
            CHECK(host.context().peers[i].identity==q->context().self);
            CHECK(host.body(i)&&host.world().snapshot().players[i].last_sequence>0);
        }
    }
};
int main(int argc,char** argv){
    Rig r;r.run(2200ms);r.all();
    CHECK(r.host.admitted()&&r.host.context().world==3&&views>300&&inputs>100);
    // A snapshot from an old occupant with the same connected boolean cannot
    // be admitted against a current roster. Exact Bus generations are required.
    const auto first=r.guest[0]->peer();auto b=canonical_bytes(r.host.context(),r.host.world().snapshot());
    bus::Message m{r.host.context().self,3,bus::Channel::input,1,b};
    CHECK(canonical_snapshot(r.guest[0]->context(),m,3));m.data[20+4*first]^=1;
    CHECK(!canonical_snapshot(r.guest[0]->context(),m,3));
    // Own menu cancels pending motor edge, keeps host/others moving, leaves
    // global identity and epochs unchanged; release must be neutral first.
    const auto moveBefore=r.host.world().snapshot().tick;
    CHECK(r.guest[0]->local_menu(true));r.forceJump=first;r.run(350ms);
    CHECK(r.host.world().snapshot().tick>moveBefore&&neutral(r.host.world().snapshot().players[first].held));
    CHECK(r.host.body(first)&&r.host.body(first)->grounded);
    CHECK(r.guest[0]->local_menu(false));r.run(350ms);
    CHECK(neutral(r.host.world().snapshot().players[first].held)&&r.host.body(first)->grounded);
    r.forceJump=0;r.neutralAll=true;r.run(300ms);r.neutralAll=false;r.run(350ms);
    CHECK(!neutral(r.host.world().snapshot().players[first].held));
    const auto epoch=r.host.context().self.world_epoch;
    const auto legacyContext=r.host.world().snapshot().context;
    const auto before=r.host.world().snapshot().tick;
    r.host.suspend();r.run(1050ms,false);
    CHECK(r.host.context().self.world_epoch==epoch&&r.host.world().snapshot().context==legacyContext&&r.host.world().snapshot().tick==before);
    for(auto& q:r.guest)CHECK(q->admitted()&&!q->visual_root(0));
    CHECK(r.host.begin(3,55));r.run(500ms);r.all();
    CHECK(neutral(r.host.world().snapshot().players[first].held));
    r.neutralAll=true;r.run(300ms);r.neutralAll=false;r.run(450ms);
    CHECK(!neutral(r.host.world().snapshot().players[first].held));
    CHECK(r.host.context().self.world_epoch==epoch&&r.host.world().snapshot().context==legacyContext);
    // Host reload first: unchanged LOCAL serial must not receive same-map new state.
    CHECK(r.host.begin(3,56));r.run(750ms);CHECK(r.host.context().self.world_epoch>epoch);
    for(auto& q:r.guest){CHECK(q->admitted()&&!q->snapshot()&&!q->eligible(3)&&!q->visual_root(0));}
    for(unsigned n=0;n<r.guest.size();n++)r.serialise(n,12);
    r.run(1700ms);r.all();
    // Guest reload first: old host epoch cannot bind the new local native scene.
    const auto epoch2=r.host.context().self.world_epoch;
    for(unsigned n=0;n<r.guest.size();n++)r.serialise(n,13);
    r.run(650ms);for(auto& q:r.guest)CHECK(!q->snapshot()&&!q->eligible(3)&&!q->visual_root(0));
    CHECK(r.host.begin(3,57));r.run(1800ms);r.all();
    CHECK(r.host.context().self.world_epoch>epoch2);
    // Real socket reconnect reuses capacity with a new Bus generation.
    const auto old=r.guest[3]->context().self;r.guest[3].reset();r.run(550ms);
    CHECK(!r.host.context().peers[old.slot]&&!r.host.body(old.slot)&&!r.host.visual_root(old.slot));
    r.join(3,13);r.run(1800ms);r.all();
    CHECK(r.guest[3]->context().self.slot==old.slot&&r.guest[3]->context().self.generation!=old.generation);
    const unsigned longMs=argc>1?unsigned(std::atoi(argv[1])):30000u;
    CHECK(longMs>=1000&&longMs<=60000);
    const auto startViews=views,startInputs=inputs;const auto startTick=r.host.world().snapshot().tick;
    r.run(std::chrono::milliseconds(longMs));r.all();
    const auto ticks=r.host.world().snapshot().tick-startTick;
    CHECK(ticks>=longMs/35&&views>startViews&&inputs>startInputs);
    std::printf("PASS %u checks, 8 real loopback sockets/one Bus, %u exact root samples, %u input enqueues, sustained %u ms/%llu motor ticks, both reload orders, ordinary suspend, real reconnect generation. No game launched.\n",
        checks,views-startViews,inputs-startInputs,longMs,static_cast<unsigned long long>(ticks));
}
