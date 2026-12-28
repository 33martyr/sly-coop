#include "bus_adapter.hpp"
#include <iostream>
#include <cstdlib>
#include <vector>
#include <utility>
namespace lb=slycoop::lobby05469;
namespace sb=slycoop::bus05469;
int checks{};
#define CHECK(...) do{++checks;if(!(__VA_ARGS__)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#__VA_ARGS__<<"\n";std::exit(1);}}while(false)
struct Packet{bool from_host{};std::uint8_t slot{};sb::Bytes bytes;};
struct WireFixture{
    std::vector<Packet> messages;
    std::uint64_t time=11;
    sb::Core host{true,[&](std::uint8_t i,std::span<const std::uint8_t> b){
        messages.push_back({true,i,sb::Bytes(b.begin(),b.end())});return true;
    },[](std::uint8_t,bool){}};
    sb::Core guest{false,[&](std::uint8_t,std::span<const std::uint8_t> b){
        messages.push_back({false,1,sb::Bytes(b.begin(),b.end())});return true;
    },[](std::uint8_t,bool){}};
    void pump(){
        for(unsigned n=0;!messages.empty()&&n<20;++n){
            auto copy=std::exchange(messages,{});
            for(auto& p:copy)if(p.from_host)guest.ingest(0,p.bytes,time);
                else host.ingest(p.slot,p.bytes,time);
        }
        CHECK(messages.empty());
    }
};
int main(){
    using namespace lb;
    WireFixture f; Menu h,g;
    auto hi=h.request_start(Role::host,"Sly1","127.0.0.1",7001,false);
    auto gi=g.request_start(Role::guest,"Sly1","127.0.0.1",7001,false);
    CHECK(hi&&gi&&!h.room()&&!g.room());
    CHECK(!observe_admitted(h,hi->ticket,f.host,1));
    CHECK(!observe_admitted(g,gi->ticket,f.guest,1));
    // Run the real in-memory SessionBus core admission, no sockets.
    // Host is ready at lobby world==0, but gameplay features stay unavailable.
    CHECK(f.host.start_host({sb::known_capabilities,0},78,0,f.time));
    CHECK(observe_admitted(h,hi->ticket,f.host,1));
    CHECK(h.count()==1&&h.room()->world==0&&h.feature(Feature::hero)==Gate::world_not_ready);
    CHECK(h.feature(Feature::chat)==Gate::allowed);
    // Guest declares only basic root/control/clone/contact and chat, no combat,
    // appearance, native hero, editor or mode. Consensus must be restrictive.
    CHECK(f.guest.configure({sb::native_roots|sb::controls|sb::native_clone|sb::solid_contact|sb::chat,0}));
    f.host.connected(1,f.time);f.guest.connected(1,f.time);f.pump();
    f.time+=250;f.host.tick(f.time);f.guest.tick(f.time);f.pump();
    CHECK(f.host.ready()&&f.guest.ready());
    CHECK(observe_roster(h,f.host,2));
    CHECK(observe_admitted(g,gi->ticket,f.guest,1));
    CHECK(h.count()==2&&g.count()==2);
    CHECK(h.roster()[0].host&&g.roster()[1].local);
    CHECK(h.common_capabilities()==g.common_capabilities());
    CHECK(h.feature(Feature::pvp)==Gate::world_not_ready);
    const auto epoch=f.host.identity().world_epoch;
    h.show(true);h.show(false);CHECK(f.host.identity().world_epoch==epoch);
    CHECK(f.host.set_world(5));f.pump();f.time+=250;f.host.tick(f.time);f.guest.tick(f.time);f.pump();
    CHECK(observe_roster(h,f.host,3));CHECK(observe_roster(g,f.guest,2));
    CHECK(h.room()->world==5&&g.room()->world==5);
    CHECK(h.feature(Feature::pvp)==Gate::missing_capability);
    CHECK(g.feature(Feature::hero)==Gate::missing_capability);
    CHECK(h.feature(Feature::editor)==Gate::missing_capability);
    CHECK(h.feature(Feature::name_tags)==Gate::allowed);
    CHECK(!g.propose(Option::name_tags,true));
    auto o=h.propose(Option::name_tags,true);CHECK(o&&!h.enabled(Option::name_tags));
    Options ack{h.room()->self,5,1,option_bit(Option::name_tags)};
    CHECK(h.apply_options(ack)&&g.apply_options(ack));
    CHECK(h.enabled(Option::name_tags)&&g.enabled(Option::name_tags));
    CHECK(admission_failure(sb::RejectReason::wrong_room)==Failure::wrong_room);
    CHECK(admission_failure(sb::RejectReason::version)==Failure::version_mismatch);
    CHECK(admission_failure(sb::RejectReason::capability)==Failure::capability_mismatch);
    CHECK(admission_failure(sb::RejectReason::protocol)==Failure::protocol_error);
    CHECK(admission_failure(sb::RejectReason::queue)==Failure::protocol_error);
    CHECK(admission_failure(sb::RejectReason::timeout)==Failure::timeout);
    CHECK(admission_failure(sb::RejectReason::full)==Failure::full);
    CHECK(admission_failure(sb::RejectReason::transport)==Failure::connect_failed);
    auto stop=g.request_stop();CHECK(stop&&g.stopped(stop->ticket));
    CHECK(!g.room());
    std::cout<<"room menu/actual bus core seam: "<<checks<<" checks passed\n";
}
