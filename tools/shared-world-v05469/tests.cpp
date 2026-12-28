#include "bus_adapter.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace opensly::sharedworld;
unsigned checks=0;
void check(bool v,const char* expr){++checks;if(!v)throw std::runtime_error(expr);}
#define YES(x) check(bool(x),#x)

struct Model final:NativeValidator {
    U64 stamp=1;bool geometry=true,uncertain=false,badProof=false,badActual=false;
    unsigned validates=0,commits=0;HostRegistry* recurse{};
    std::optional<NativeProof> validate(const Request& q,Peer p,const Record&)noexcept override {
        ++validates;
        if(!geometry)return {};
        if(recurse&&recurse->spawn(991,Kind::pickup,Life::present,1))std::terminate();
        return NativeProof{q.context,p,q.target,badProof?Intent::interact:q.action,stamp};
    }
    NativeCommit commit(const NativeProof& p,const Record& old)noexcept override {
        ++commits;if(uncertain)return {CommitStatus::uncertain,{}};
        auto n=old;
        switch(p.action){
        case Intent::collect:n.stock=0;n.life=Life::consumed;break;
        case Intent::steal:--n.stock;if(!n.stock)n.life=Life::consumed;break;
        case Intent::hit:n.hp=U16(n.hp>7?n.hp-7:0);n.state_mask=9;break; // synthetic host-determined effect
        case Intent::interact:++n.state_mask;break;
        }
        if(badActual)n.key.spawn++;
        return {CommitStatus::applied,n};
    }
};
namespace test_bus {
struct Identity{U64 session{};U8 slot{255};U32 generation{},world_epoch{};};
enum class Channel:U8 {objects=7,combat=6};
struct PeerRow {Identity identity;U64 capabilities{};};
struct Session {Identity self;U32 world{};std::array<PeerRow,max_peers> peers{};};
struct Message {Identity from;U32 world{};Channel channel{};U64 sequence{};wire::Bytes data;};
struct Endpoint{
    U8 to{};Channel ch{};wire::Bytes data;
    bool send_to(U8 slot,Channel c,std::span<const U8> bytes){to=slot;ch=c;data.assign(bytes.begin(),bytes.end());return true;}
    bool broadcast(Channel c,std::span<const U8> bytes){to=255;ch=c;data.assign(bytes.begin(),bytes.end());return true;}
};
}

int main(){try{
    Context w{8888,1,3},newWorld{8888,2,3};
    Peer host{0,41},alice{1,5},bob{2,9},returning{1,6};
    HostRegistry r;
    YES(!r.start({},41));YES(!r.start(w,0));YES(r.start(w,41));
    YES(r.set_peer(alice,true)&&r.set_peer(bob,true));YES(!r.set_peer({0,55},true));
    YES(!r.set_peer({3,0},true)&&!r.set_peer({8,9},true));
    auto pick=r.spawn(111,Kind::pickup,Life::present,1);
    auto pocket=r.spawn(222,Kind::pocket,Life::present,3);
    auto guard=r.spawn(222,Kind::guard,Life::present,0,50,50,0,3);
    auto mech=r.spawn(333,Kind::mechanism,Life::present,0,0,0,0,9);
    YES(pick&&pocket&&guard&&mech&&r.snapshot().valid());YES(!r.spawn(111,Kind::pickup,Life::present,1));
    YES(r.ai_owner(*guard,host)&&!r.ai_owner(*guard,alice)&&!r.ai_owner(*pick,host));
    Request qa{w,*pick,Intent::collect},qp{w,*pocket,Intent::steal},qh{w,*guard,Intent::hit},qm{w,*mech,Intent::interact};
    YES(wire::request(wire::encode(qa))==qa);
    auto bad=wire::encode(qa);bad.push_back(4);YES(!wire::request(bad)); // no extra pose/damage allowed
    auto forged=qa;forged.context.world_epoch++;Model n;
    YES(r.request(alice,1,forged,n)==Result::wrong_context);YES(n.validates==0&&n.commits==0);
    YES(r.request({1,4},1,qa,n)==Result::wrong_peer&&r.request(host,1,qa,n)==Result::wrong_peer);
    YES(r.request(alice,0,qa,n)==Result::invalid);
    n.geometry=false;YES(r.request(alice,1,qa,n)==Result::denied);YES(n.commits==0);
    n.geometry=true;YES(r.request(alice,1,qa,n)==Result::duplicate);YES(n.commits==0);
    n.badProof=true;YES(r.request(alice,2,qa,n)==Result::denied);
    n.badProof=false;n.recurse=&r;YES(r.request(alice,3,qa,n)==Result::applied);
    auto firstCollection=*r.last_event();YES(firstCollection.valid()&&n.commits==1);
    YES(r.find(*pick)->life==Life::consumed);YES(r.request(bob,1,qa,n)==Result::unavailable);
    YES(r.local_contact(host,qa,n)==Result::unavailable&&n.commits==1);
    YES(r.start(w,41)&&r.find(*pick)->stock==0);YES(!r.start(w,42));
    // Same native stamp on distinct target is allowed once, but replaying with a new network sequence is not.
    YES(r.request(alice,4,qp,n)==Result::applied&&r.find(*pocket)->stock==2);
    YES(r.request(alice,5,qp,n)==Result::duplicate&&r.find(*pocket)->stock==2);
    n.stamp=2;YES(r.request(alice,6,qp,n)==Result::applied&&r.find(*pocket)->stock==1);
    n.stamp=1;YES(r.request(alice,7,qp,n)==Result::duplicate&&r.find(*pocket)->stock==1);
    n.stamp=2;YES(r.request(alice,8,qh,n)==Result::applied&&r.find(*guard)->hp==43);
    YES(r.request(alice,9,qh,n)==Result::duplicate&&r.find(*guard)->hp==43);
    // Mismatched action can never grant guard damage or manipulate an ordinary collectible.
    auto badKind=qh;badKind.action=Intent::collect;YES(r.request(alice,10,badKind,n)==Result::unavailable);
    n.stamp=3;YES(r.request(alice,11,qh,n)==Result::applied&&r.find(*guard)->hp==36);
    n.stamp=4;n.uncertain=true;YES(r.request(alice,12,qp,n)==Result::native_uncertain);
    YES(r.needs_native_refresh()==pocket);YES(r.request(alice,13,qh,n)==Result::blocked);
    auto absolute=*r.find(*pocket);absolute.stock=0;absolute.life=Life::consumed;
    unsigned committed=n.commits;YES(r.observe(absolute)==Result::applied&&!r.needs_native_refresh());
    n.uncertain=false;YES(r.request(alice,14,qp,n)==Result::unavailable&&n.commits==committed);
    // Invalid native result fails closed until an authoritative absolute observation, never retried automatically.
    n.badActual=true;n.stamp=5;YES(r.request(alice,15,qm,n)==Result::native_uncertain);
    n.badActual=false;YES(r.observe(*r.find(*mech))==Result::unchanged);
    YES(r.request(alice,16,qm,n)==Result::duplicate);n.stamp=6;
    YES(r.request(alice,17,qm,n)==Result::applied);
    // A native re-spawn is explicit host-owned life cycle and old target generation remains invalid.
    auto newPick=r.spawn(111,Kind::pickup,Life::present,1);YES(newPick&&newPick->spawn==2);
    YES(!r.find(*pick)&&r.find(*newPick)->stock==1);
    n.stamp=7;YES(r.request(alice,18,qa,n)==Result::unavailable);
    Request qa2{w,*newPick,Intent::collect};
    YES(r.request(alice,17,qa2,n)==Result::stale_sequence);
    YES(r.set_peer(alice,false));YES(!r.set_peer(alice,true));YES(r.set_peer(returning,true));
    YES(r.request(alice,20,qa2,n)==Result::wrong_peer);n.stamp=1;
    YES(r.request(returning,1,qa2,n)==Result::applied);
    // Replica snapshots are absolute. No delta effect replay for late join.
    Replica rep;YES(rep.bind(w,41));YES(rep.accept(r.snapshot())==Receipt::accepted);
    YES(rep.ready()&&rep.ai_owner(*guard,host)&&!rep.ai_owner(*guard,bob));
    YES(rep.accept(firstCollection)==Receipt::duplicate);
    auto snap=r.snapshot();auto bytes=wire::encode(snap);YES(wire::snapshot(bytes)==snap);
    for(std::size_t i=0;i<bytes.size();++i)YES(!wire::snapshot(std::span<const U8>(bytes).first(i)));
    auto malformed=bytes;malformed.push_back(0);YES(!wire::snapshot(malformed));
    malformed=bytes;malformed[3]=9;YES(!wire::snapshot(malformed));malformed=bytes;malformed[33]=2;YES(!wire::snapshot(malformed));
    auto rollback=snap;rollback.revision++;
    auto at=lineage_place(rollback.records,*newPick);at->key.spawn=1;YES(rollback.valid()&&rep.accept(rollback)==Receipt::invalid);
    rollback=snap;rollback.revision++;rollback.records.pop_back();YES(rep.accept(rollback)==Receipt::invalid);
    rollback=snap;rollback.revision++;at=lineage_place(rollback.records,*newPick);at->life=Life::present;at->stock=1;
    YES(rep.accept(rollback)==Receipt::invalid);
    // Apply real deltas once, gap requires full snapshot; do not perform missed one-shot event after refresh.
    n.stamp=2;YES(r.request(returning,2,qh,n)==Result::applied);
    auto event=*r.last_event();YES(wire::event(wire::encode(event))==event);
    for(std::size_t i=0;i<wire::encode(event).size();++i)YES(!wire::event(std::span<const U8>(wire::encode(event)).first(i)));
    YES(rep.accept(event)==Receipt::accepted&&rep.accept(event)==Receipt::duplicate);
    n.stamp=3;YES(r.request(returning,3,qh,n)==Result::applied);auto missed=*r.last_event();
    n.stamp=4;YES(r.request(returning,4,qh,n)==Result::applied);
    YES(rep.accept(*r.last_event())==Receipt::need_snapshot&&rep.needs_snapshot()&&!rep.ready());
    YES(rep.accept(missed)==Receipt::need_snapshot);
    YES(rep.accept(r.snapshot())==Receipt::accepted&&rep.ready());
    YES(rep.accept(missed)==Receipt::duplicate);
    // Host-only authority for guard state, no owner migration to a guest.
    auto dead=*r.find(*guard);dead.life=Life::despawned;YES(r.observe(dead)==Result::applied&&!r.ai_owner(*guard,host));
    auto guard2=r.spawn(222,Kind::guard,Life::present,0,30,30);YES(guard2&&guard2->spawn==2&&r.ai_owner(*guard2,host));
    // Strict capacity including tombstones, bounded proof fanout.
    HostRegistry capacity;YES(capacity.start(w,41));YES(capacity.set_peer(alice,true));
    for(unsigned i=0;i<max_records;i++)YES(capacity.spawn(i,Kind::pickup,Life::present,1));
    YES(!capacity.spawn(999,Kind::pickup,Life::present,1));
    YES(wire::encode(capacity.snapshot()).size()<16384&&wire::snapshot(wire::encode(capacity.snapshot()))==capacity.snapshot());
    Model capped;capped.stamp=100;
    for(unsigned i=0;i<max_contacts_per_action;i++)YES(capacity.request(alice,i+1,{w,{i,1,Kind::pickup},Intent::collect},capped)==Result::applied);
    YES(capacity.request(alice,100,{w,{18,1,Kind::pickup},Intent::collect},capped)==Result::duplicate);
    capped.stamp=101;YES(capacity.request(alice,101,{w,{18,1,Kind::pickup},Intent::collect},capped)==Result::applied);
    // SessionBus envelope integration: only real sender identity/epoch/sequence, no spoofed peer or host payload.
    test_bus::Session hs{};hs.self={w.session,0,41,w.world_epoch};hs.world=w.world;
    hs.peers[0].identity=hs.self;hs.peers[1].identity={w.session,1,6,w.world_epoch};
    HostRegistry busHost;YES(bus::configure_host(busHost,hs));
    auto target=busHost.spawn(8,Kind::pickup,Life::present,1);YES(target);
    auto mb=wire::encode(Request{w,*target,Intent::collect});
    test_bus::Message msg{hs.peers[1].identity,w.world,test_bus::Channel::objects,1,mb};
    Model busNative;auto wrong=msg;wrong.from.generation=5;
    YES(bus::host_request(busHost,wrong,busNative)==Result::wrong_peer);
    wrong=msg;wrong.from.session++;YES(bus::host_request(busHost,wrong,busNative)==Result::wrong_context);
    wrong=msg;wrong.channel=test_bus::Channel::combat;YES(bus::host_request(busHost,wrong,busNative)==Result::wrong_context);
    wrong=msg;wrong.data=wire::encode(busHost.snapshot());YES(bus::host_request(busHost,wrong,busNative)==Result::invalid);
    test_bus::Session gs=hs;gs.self=gs.peers[1].identity;Replica guest;YES(bus::configure_guest(guest,gs));
    test_bus::Endpoint out;YES(bus::send_snapshot(out,test_bus::Channel::objects,1,busHost));
    test_bus::Message fromHost{hs.self,w.world,test_bus::Channel::objects,1,out.data};
    auto spoof=fromHost;spoof.from=hs.peers[1].identity;YES(bus::guest_message(guest,spoof)==Receipt::wrong_context);
    YES(bus::guest_message(guest,fromHost)==Receipt::accepted);
    YES(bus::host_request(busHost,msg,busNative)==Result::applied);YES(bus::broadcast_last(out,test_bus::Channel::objects,busHost));
    fromHost.sequence=2;fromHost.data=out.data;YES(bus::guest_message(guest,fromHost)==Receipt::accepted);
    YES(guest.snapshot()==busHost.snapshot());
    auto refresh=msg;refresh.data=wire::refresh(w);YES(bus::snapshot_requested(busHost,refresh));
    refresh.from.slot=0;YES(!bus::snapshot_requested(busHost,refresh));
    hs.peers[1]={};YES(bus::configure_host(busHost,hs)&&!busHost.known(returning));
    // Genuine reload advances epoch, old world events/request are rejected even with same native map number.
    YES(rep.bind(newWorld,41)&&!rep.ready());YES(rep.accept(event)==Receipt::wrong_context);
    YES(r.start(newWorld,41)&&r.snapshot().records.empty());YES(!r.start(w,41));
    YES(r.set_peer(returning,true));YES(r.request(returning,1,qa2,n)==Result::wrong_context);
    std::cout<<checks<<" shared-world checks passed (authority, exact-once, native failure fence, spawn generations, bus envelope, snapshots).\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL check "<<checks<<": "<<e.what()<<"\n";return 1;}}