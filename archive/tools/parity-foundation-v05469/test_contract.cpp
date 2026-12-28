// Cross-module integration contract only, no game code or network socket.
// Uses actual in-memory SessionBus admission and module public APIs. Delivery candidates untouched.
#include "../session-bus-v05469/session_bus.hpp"
#include "../session-bus-v05469/native_root_bus.hpp"
#include "../shared-world-v05469/bus_adapter.hpp"
#include "../lifecycle-v05469/lifecycle.hpp"
#include "../lobby-menu-v05469/bus_adapter.hpp"
#include "../editor-contract-v05469/editor.hpp"
#include "../cops-robbers-v05469/rules.hpp"
#include <cstdio>
#include <cstdlib>
namespace sb=slycoop::bus05469;
namespace nb=sb::native_bridge;
namespace wo=opensly::sharedworld;
namespace life=slycoop::life05469;
namespace ui=slycoop::lobby05469;
#define CHECK(b) do{++checks;if(!(b)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#b);std::exit(1);}}while(0)
unsigned checks=0;
struct Packet{bool host;std::uint8_t slot;sb::Bytes bytes;};
struct Fixture {
    std::vector<Packet> queue;std::uint64_t clock=100;
    sb::Core host{true,[&](std::uint8_t i,std::span<const std::uint8_t> b){queue.push_back({true,i,sb::Bytes(b.begin(),b.end())});return true;},[](std::uint8_t,bool){}};
    sb::Core guest{false,[&](std::uint8_t,std::span<const std::uint8_t> b){queue.push_back({false,1,sb::Bytes(b.begin(),b.end())});return true;},[](std::uint8_t,bool){}};
    void pump(){for(unsigned i=0;i<32&&!queue.empty();++i){auto q=std::exchange(queue,{});for(const auto& p:q){
        if(p.host)guest.ingest(0,p.bytes,clock);else host.ingest(p.slot,p.bytes,clock);
    }}CHECK(queue.empty());}
};
struct DenyNative final:wo::NativeValidator {
    unsigned reads{},commits{};
    std::optional<wo::NativeProof> validate(const wo::Request&,wo::Peer,const wo::Record&) noexcept override{++reads;return {};}
    wo::NativeCommit commit(const wo::NativeProof&,const wo::Record& r) noexcept override{++commits;return {wo::CommitStatus::no_effect,r};}
};
int main(){
    Fixture f;
    constexpr auto caps=sb::native_roots|sb::controls|sb::world|sb::mission|sb::chat;
    CHECK(f.host.start_host({caps,0},12345,0,f.clock));
    CHECK(f.guest.configure({caps,0}));f.host.connected(1,f.clock);f.guest.connected(1,f.clock);f.pump();
    f.clock+=250;f.host.tick(f.clock);f.guest.tick(f.clock);f.pump();
    CHECK(f.host.ready()&&f.guest.ready());
    CHECK(f.host.context().world==0&&f.guest.context().world==0);
    CHECK(f.host.set_world(3));f.pump();
    f.clock+=250;f.host.tick(f.clock);f.guest.tick(f.clock);f.pump();
    const auto& hc=f.host.context();const auto& gc=f.guest.context();
    CHECK(hc.world==3&&gc.world==3&&hc.peers[1].identity==gc.self&&hc.self==gc.peers[0].identity);
    auto uc=ui::context_from(hc);CHECK(ui::valid_context(uc)&&uc.peers[1].capabilities==caps);
    static_assert(ui::cap::combat==sb::combat&&ui::cap::native_clone==sb::native_clone);
    CHECK(!(uc.peers[0].capabilities&ui::cap::combat)&&!(uc.peers[1].capabilities&ui::cap::native_clone));
    life::Authority party;life::NativeFrame n{};n.serial=17;n.world=3;n.episode=1;n.hero_ready=true;
    const auto scope=life::Scope{hc.self.session,hc.world,hc.self.world_epoch};
    CHECK(party.bind_world(scope,n));CHECK(party.join(life::from_bus(hc.self)));
    CHECK(party.join(life::from_bus(hc.peers[1].identity)));CHECK(party.spawn(life::from_bus(hc.self),{}));
    CHECK(party.spawn(life::from_bus(gc.self),{2000,0,0}));
    // Local guest menu doesn't change shared world/identity or freeze the host's body.
    CHECK(party.local_menu(life::from_bus(gc.self),true));
    CHECK(!party.can_drive(life::from_bus(gc.self))&&party.can_drive(life::from_bus(hc.self)));
    CHECK(party.local_menu(life::from_bus(gc.self),false));
    const auto originalEpoch=hc.self.world_epoch;
    wo::HostRegistry world;wo::Replica replica;
    CHECK(wo::bus::configure_host(world,hc)&&wo::bus::configure_guest(replica,gc));
    const auto clue=world.spawn(42,wo::Kind::pickup,wo::Life::present,1);CHECK(clue);
    nb::HostRoots roots;nb::GuestRoots remote;nb::Observer hObs,gObs;
    const sb::native_bridge::st::Pose hp{0,751,0,0,0xA011},gp{2000,751,-400,3000,0xA013};
    CHECK(roots.local(hc,3,*hObs.sample(hc,3,hp),f.clock));
    auto sample=gObs.sample(gc,3,gp);CHECK(sample);
    CHECK(f.guest.send(sb::Channel::pose,nb::encode(*sample)));f.pump();
    auto hostMessages=f.host.take();bool observed=false;
    for(const auto& m:hostMessages.messages)if(m.channel==sb::Channel::pose){CHECK(roots.accept(hc,m,3,f.clock));observed=true;}
    CHECK(observed&&roots.remote(hc,3,1,f.clock)->pose==gp&&!roots.remote(hc,3,0,f.clock));
    CHECK(f.host.send_to(1,sb::Channel::pose,nb::encode_roster(roots.frame(hc,3,f.clock))));
    CHECK(wo::bus::send_snapshot(f.host,sb::Channel::objects,1,world));f.pump();
    auto messages=f.guest.take();std::optional<sb::Message> oldRoot,oldWorld;
    for(const auto& m:messages.messages){
        if(m.channel==sb::Channel::pose){CHECK(remote.accept(gc,m,3,f.clock));oldRoot=m;}
        if(m.channel==sb::Channel::objects){CHECK(wo::bus::guest_message(replica,m)==wo::Receipt::accepted);oldWorld=m;}
    }
    CHECK(oldRoot&&oldWorld&&replica.ready()&&remote.remote(gc,3,0,f.clock)->pose==hp&&!remote.remote(gc,3,1,f.clock));
    // A genuine visual root still cannot authorize a world contact.
    DenyNative validator;const wo::Request request{world.snapshot().context,*clue,wo::Intent::collect};
    CHECK(f.guest.send(sb::Channel::objects,wo::wire::encode(request)));f.pump();
    bool denied=false;for(const auto& m:f.host.take().messages)if(m.channel==sb::Channel::objects){
        CHECK(wo::bus::host_request(world,m,validator)==wo::Result::denied);denied=true;
    }
    CHECK(denied&&validator.reads==1&&validator.commits==0&&world.snapshot().records[0].stock==1);
    // Confirmed same-map native reload: one epoch for every module, no stale roots/events/life identity.
    CHECK(f.host.set_world(3));f.pump();CHECK(hc.self.world_epoch>originalEpoch&&gc.self.world_epoch==hc.self.world_epoch);
    const auto nextScope=life::Scope{hc.self.session,hc.world,hc.self.world_epoch};
    CHECK(!party.bind_world(nextScope,n));++n.serial;CHECK(party.bind_world(nextScope,n));
    CHECK(!party.can_drive(life::Identity{scope.session,1,gc.self.generation,scope.world_epoch}));
    CHECK(wo::bus::configure_host(world,hc)&&wo::bus::configure_guest(replica,gc)&&!replica.ready());
    CHECK(!remote.remote(gc,3,0,f.clock)&&!remote.accept(gc,*oldRoot,3,f.clock));
    CHECK(wo::bus::guest_message(replica,*oldWorld)==wo::Receipt::wrong_context);
    std::printf("PASS %u cross-module checks: actual one Bus identity/context, root exact sequence/self filter, UI capabilities, local pause, world authoritative denial, same-map epoch rejects old roots/events. No game launched.\n",checks);
}
