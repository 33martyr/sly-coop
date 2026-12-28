#include "bus_adapter.hpp"
#include "../session-bus-v05469/session_bus.hpp"
#include <iostream>
#include <memory>
#include <stdexcept>
namespace w=opensly::sharedworld;
namespace sb=slycoop::bus05469;
int checks=0;
void check(bool good,const char* s){++checks;if(!good)throw std::runtime_error(s);}
#define YES(x) check(bool(x),#x)
struct Native final:w::NativeValidator {
    w::U64 stamp=1;unsigned effects=0;bool verified=true;
    std::optional<w::NativeProof> validate(const w::Request& q,w::Peer p,const w::Record&)noexcept override{
        if(!verified)return {};
        return w::NativeProof{q.context,p,q.target,q.action,stamp};
    }
    w::NativeCommit commit(const w::NativeProof& p,const w::Record& old)noexcept override{
        if(p.action!=w::Intent::collect)return {};
        ++effects;auto n=old;n.stock=0;n.life=w::Life::consumed;return {w::CommitStatus::applied,n};
    }
};
struct Fixture {
    struct Frame{unsigned slot;sb::Bytes bytes;};
    std::vector<Frame> towardHost,towardGuest;
    sb::Core host;
    std::array<std::unique_ptr<sb::Core>,8> client;
    w::HostRegistry registry;w::Replica repl[8];Native native;
    sb::Config config{sb::native_roots|sb::controls|sb::world,sb::world};
    w::U64 now=0;
    bool resyncRequired{};
    Fixture():host(true,[this](w::U8 slot,std::span<const w::U8> b){towardGuest.push_back({slot,{b.begin(),b.end()}});return true;},[](w::U8,bool){}){}
    void start(){YES(host.start_host(config,1234,3,now));YES(w::bus::configure_host(registry,host.context()));}
    void attach(unsigned slot){
        client[slot]=std::make_unique<sb::Core>(false,
            [this,slot](w::U8 dest,std::span<const w::U8> b){if(dest!=0)return false;towardHost.push_back({slot,{b.begin(),b.end()}});return true;},
            [](w::U8,bool){});
        YES(client[slot]->configure(config));host.connected(w::U8(slot),++now);client[slot]->connected(w::U8(slot),now);
        pump();YES(client[slot]->ready());YES(w::bus::configure_host(registry,host.context()));
        YES(w::bus::configure_guest(repl[slot],client[slot]->context()));YES(!repl[slot].ready());
    }
    void pump(){
        for(unsigned tries=0;tries<32;++tries){
            if(towardHost.empty()&&towardGuest.empty())return;
            auto in=std::exchange(towardHost,{});for(const auto& f:in)host.ingest(w::U8(f.slot),f.bytes,now);
            auto out=std::exchange(towardGuest,{});for(const auto& f:out)if(client[f.slot])client[f.slot]->ingest(0,f.bytes,now);
        }
        throw std::runtime_error("message loop did not finish");
    }
    void send_snapshot(unsigned slot){
        YES(w::bus::send_snapshot(host,sb::Channel::objects,w::U8(slot),registry));pump();
        auto a=client[slot]->take();unsigned n=0;for(auto& m:a.messages)if(m.channel==sb::Channel::objects){
            YES(w::bus::guest_message(repl[slot],m)==w::Receipt::accepted);++n;}
        YES(n==1&&repl[slot].ready());
    }
    w::Result request(unsigned slot,w::Request q){
        YES(client[slot]->send(sb::Channel::objects,w::wire::encode(q)));pump();
        auto a=host.take();auto result=w::Result::invalid;unsigned n=0;
        for(auto& m:a.messages)if(m.channel==sb::Channel::objects){result=w::bus::host_request(registry,m,native);++n;}
        YES(n==1);return result;
    }
    void events(unsigned slot){
        auto a=client[slot]->take();unsigned n=0;
        for(auto& m:a.messages)if(m.channel==sb::Channel::objects){
            auto r=w::bus::guest_message(repl[slot],m);YES(r==w::Receipt::accepted||r==w::Receipt::duplicate);++n;}
        YES(n>0);
    }
};
int main(){
    try{
        Fixture f;f.start();f.attach(1);f.attach(2);
        auto context=f.registry.snapshot().context;
        auto k=f.registry.spawn(930, w::Kind::pickup,w::Life::present,1);YES(k);
        f.send_snapshot(1);f.send_snapshot(2);
        w::Request collect{context,*k,w::Intent::collect};
        f.native.verified=false;YES(f.request(1,collect)==w::Result::denied);YES(f.native.effects==0);
        f.native.verified=true;YES(f.request(1,collect)==w::Result::applied);
        YES(w::bus::broadcast_last(f.host,sb::Channel::objects,f.registry));f.pump();f.events(1);f.events(2);
        YES(f.repl[1].snapshot()==f.repl[2].snapshot()&&f.native.effects==1);
        YES(f.request(2,collect)==w::Result::unavailable&&f.native.effects==1);
        const auto first=f.client[1]->identity();
        f.host.disconnected(1);f.client[1]->disconnected(0);f.repl[1].disconnect();
        YES(w::bus::configure_host(f.registry,f.host.context())&&!f.registry.known(w::bus::peer(first)));
        f.client[1].reset();f.attach(1);YES(f.client[1]->identity().generation>first.generation);
        f.send_snapshot(1);YES(f.repl[1].snapshot()==f.repl[2].snapshot());
        YES(f.request(1,collect)==w::Result::unavailable&&f.native.effects==1);
        // Same native world number, new actual world epoch.
        YES(f.host.set_world(3));f.pump();YES(w::bus::configure_host(f.registry,f.host.context()));
        YES(w::bus::configure_guest(f.repl[1],f.client[1]->context())&&!f.repl[1].ready());
        YES(w::bus::configure_guest(f.repl[2],f.client[2]->context())&&!f.repl[2].ready());
        YES(f.registry.snapshot().context.world_epoch>context.world_epoch&&f.registry.snapshot().records.empty());
        auto r=f.registry.spawn(930,w::Kind::pickup,w::Life::consumed);YES(r);
        f.send_snapshot(1);f.send_snapshot(2);YES(f.request(2,collect)==w::Result::wrong_context);
        YES(f.native.effects==1);std::cout<<checks<<" checks passed with the real SessionBus Core handshake, roster, messages, reconnect and epoch.\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL check "<<checks<<": "<<e.what()<<"\n";return 1;}
}
