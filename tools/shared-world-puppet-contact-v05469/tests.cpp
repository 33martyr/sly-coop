#include "contact_policy.hpp"
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
namespace w=opensly::sharedworld;
namespace pc=w::puppet_contact;
namespace sb=slycoop::bus05469;
namespace pp=slycoop::puppet05469;
int checks=0;
void check(bool good,const char* s){++checks;if(!good)throw std::runtime_error(s);}
#define YES(x) check(bool(x),#x)

// Synthetic handle shape ONLY. Actual native PeerHandle/NativePuppet::contact_stamp calls are compiled
// in native_compile.cpp; no forged ContactStamp is used in the production resolver.
struct Handle {
    pp::Identity id{};
    std::uint32_t world{},native_serial{};
    std::int32_t root_oid=-1;
    const void* local_native_root{};
    const void* detached_controller{};
    std::uint64_t pose_sequence{},host_tick{};
    bool visual_ready{},native_contact_candidate{},solid_contact_verified{};
};
struct BusFixture {
    struct Frame{unsigned slot;sb::Bytes bytes;};
    std::vector<Frame> towardHost,towardGuest;
    sb::Core host;
    std::array<std::unique_ptr<sb::Core>,8> client;
    w::U64 now=0;
    const sb::Config config{sb::world|sb::native_clone|sb::solid_contact,sb::world};
    const sb::Config visualConfig{sb::world|sb::native_clone,sb::world};
    BusFixture():host(true,[this](w::U8 slot,std::span<const w::U8> b){towardGuest.push_back({slot,{b.begin(),b.end()}});return true;},[](w::U8,bool){}){}
    void start(sb::Config cfg){YES(host.start_host(cfg,10001,3,now));}
    void attach(unsigned slot,sb::Config cfg){
        client[slot]=std::make_unique<sb::Core>(false,
            [this,slot](w::U8 dest,std::span<const w::U8> bytes){if(dest!=0)return false;towardHost.push_back({slot,{bytes.begin(),bytes.end()}});return true;},
            [](w::U8,bool){});
        YES(client[slot]->configure(cfg));
        host.connected(w::U8(slot),++now);client[slot]->connected(w::U8(slot),now);
        pump();YES(client[slot]->ready());YES(host.context().peers[slot]);
    }
    void leave(unsigned slot){
        host.disconnected(w::U8(slot));client[slot]->disconnected(0);client[slot].reset();pump();
        YES(!host.context().peers[slot]);
    }
    void pump(){
        for(unsigned tries=0;tries<32;++tries){
            if(towardHost.empty()&&towardGuest.empty())return;
            auto in=std::exchange(towardHost,{});for(const auto& f:in)host.ingest(w::U8(f.slot),f.bytes,now);
            auto out=std::exchange(towardGuest,{});for(const auto& f:out)if(client[f.slot])client[f.slot]->ingest(0,f.bytes,now);
        }
        throw std::runtime_error("message loop overflow");
    }
};
int main(){
    try{
        BusFixture f;f.start(f.config);f.attach(1,f.config);f.attach(2,f.visualConfig);
        const auto& live=f.host.context();
        pc::Gate g{{live.self.session,live.self.world_epoch,live.world},771,90};
        const auto id=live.peers[1].identity;
        w::Peer actor{id.slot,id.generation};
        const auto visual=live.peers[2].identity;
        w::Peer visualPeer{visual.slot,visual.generation};
        w::Request q{g.context,{3245,1,w::Kind::pickup},w::Intent::collect};
        YES(pc::preliminary(live,g,q,actor)==pc::Verdict::approved);
        // Current actor capability is false in production; this fixture fabricates a future successful arrangement
        // solely to exercise every gate. It can never enter a native commit.
        int graph=1,pad=2;
        auto goodH=Handle{pc::puppet_id(id),g.context.world,g.native_serial,401001,&graph,&pad,17,g.host_tick,true,true,true};
        auto goodS=pp::ContactStamp{pc::puppet_id(id),g.context.world,g.native_serial,g.host_tick,17,
            pp::RootSample{17,g.host_tick,100,200,75,0.5,75,true,true},true,true};
        auto verdict=[&](Handle h,std::optional<pp::ContactStamp> stamp){return pc::approve(live,g,q,actor,std::optional<Handle>{h},stamp);};
        YES(verdict(goodH,{}).verdict==pc::Verdict::no_stamp);
        YES(!verdict(goodH,{}));
        auto h=goodH;h.solid_contact_verified=false;YES(verdict(h,goodS).verdict==pc::Verdict::unverified);
        auto s=goodS;s.solid_contact_verified=false;YES(verdict(goodH,s).verdict==pc::Verdict::unverified);
        // A diagnostic candidate_status-shaped stamp, even matching positions, cannot grant.
        h=goodH;h.solid_contact_verified=false;s=goodS;s.solid_contact_verified=false;
        YES(!verdict(h,s));
        h=goodH;h.native_contact_candidate=false;YES(!verdict(h,goodS));h=goodH;h.visual_ready=false;YES(!verdict(h,goodS));
        s=goodS;s.native_candidate_registered=false;YES(!verdict(goodH,s));s=goodS;s.root.grounded=false;YES(!verdict(goodH,s));
        s=goodS;s.root.host_validated=false;YES(!verdict(goodH,s));s=goodS;s.root.x=std::numeric_limits<double>::quiet_NaN();YES(!verdict(goodH,s));
        s=goodS;s.root.origin_height=200.;YES(!verdict(goodH,s));s=goodS;s.root.sequence++;YES(!verdict(goodH,s));
        s=goodS;s.root.host_tick--;YES(!verdict(goodH,s));s=goodS;s.pose_sequence++;YES(!verdict(goodH,s));
        s=goodS;s.host_tick--;YES(!verdict(goodH,s));s=goodS;s.native_serial--;YES(!verdict(goodH,s));
        s=goodS;s.world++;YES(!verdict(goodH,s));s=goodS;s.id.generation++;YES(!verdict(goodH,s));
        s=goodS;s.id.world_epoch++;YES(!verdict(goodH,s));s=goodS;s.id.session++;YES(!verdict(goodH,s));
        h=goodH;h.id.slot=2;YES(!verdict(h,goodS));h=goodH;h.id.generation++;YES(!verdict(h,goodS));
        h=goodH;h.host_tick--;YES(!verdict(h,goodS));h=goodH;h.pose_sequence=0;YES(!verdict(h,goodS));
        h=goodH;h.native_serial--;YES(!verdict(h,goodS));h=goodH;h.world++;YES(!verdict(h,goodS));
        h=goodH;h.root_oid=-1;YES(!verdict(h,goodS));h=goodH;h.local_native_root=nullptr;YES(!verdict(h,goodS));
        h=goodH;h.detached_controller=nullptr;YES(!verdict(h,goodS));
        YES(pc::approve(live,g,q,actor,std::optional<Handle>{},goodS).verdict==pc::Verdict::no_handle);
        auto approved=verdict(goodH,goodS);YES(approved&&approved.action_stamp==g.host_tick&&approved.action_stamp!=goodH.pose_sequence);
        // Capability, role, action and world boundaries using the ACTUAL admitted SessionBus roster, not a packet identity.
        YES(pc::preliminary(live,g,q,visualPeer)==pc::Verdict::unsupported_capability);
        YES(pc::preliminary(f.client[1]->context(),g,q,actor)==pc::Verdict::wrong_context); // guest no authority
        YES(pc::preliminary(live,g,q,{0,live.self.generation})==pc::Verdict::wrong_peer);
        YES(pc::preliminary(live,g,q,{1,actor.generation+1})==pc::Verdict::wrong_peer);
        auto bad=q;bad.action=w::Intent::hit;bad.target.kind=w::Kind::guard;YES(pc::preliminary(live,g,bad,actor)==pc::Verdict::invalid_request);
        bad=q;bad.action=w::Intent::steal;bad.target.kind=w::Kind::pocket;YES(pc::preliminary(live,g,bad,actor)==pc::Verdict::invalid_request);
        bad=q;bad.target.spawn++;YES(pc::preliminary(live,g,bad,actor)==pc::Verdict::invalid_request);
        bad=q;bad.context.world++;YES(pc::preliminary(live,g,bad,actor)==pc::Verdict::wrong_context);
        auto noTick=g;noTick.host_tick=0;YES(pc::preliminary(live,noTick,q,actor)==pc::Verdict::wrong_context);
        auto noSerial=g;noSerial.native_serial=0;YES(pc::preliminary(live,noSerial,q,actor)==pc::Verdict::wrong_context);
        f.leave(1);YES(pc::preliminary(live,g,q,actor)==pc::Verdict::wrong_peer);
        f.attach(1,f.config);YES(live.peers[1].identity.generation>actor.generation);
        const auto newId=live.peers[1].identity;w::Peer newPeer{newId.slot,newId.generation};
        YES(pc::preliminary(live,g,q,actor)==pc::Verdict::wrong_peer);
        YES(!pc::approve(live,g,q,newPeer,std::optional<Handle>{goodH},goodS)); // old puppet proof cannot survive rejoin
        YES(f.host.set_world(3));f.pump();YES(pc::preliminary(live,g,q,newPeer)==pc::Verdict::wrong_context);
        // Host without real contact capability cannot give it to a guest who happens to advertise it.
        BusFixture weak;weak.start(weak.visualConfig);weak.attach(1,weak.config);
        const auto& wl=weak.host.context();pc::Gate wg{{wl.self.session,wl.self.world_epoch,wl.world},2,3};
        w::Request wq{wg.context,{24,1,w::Kind::pickup},w::Intent::collect};
        w::Peer wp{1,wl.peers[1].identity.generation};
        YES(pc::preliminary(wl,wg,wq,wp)==pc::Verdict::unsupported_capability);
        std::cout<<checks<<" puppet-contact gate checks passed (actual SessionBus Core roster; synthetic contact stamps only).\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL check "<<checks<<": "<<e.what()<<"\n";return 1;}
}
