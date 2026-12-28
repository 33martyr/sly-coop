#include "runtime_proof.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::esc05469;
int checks;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<"FAILED "<<__LINE__<<": "<<#b<<'\n';std::exit(1);}}while(0)
bus::SessionContext room(){
    bus::SessionContext c{};c.world=3;c.self={42,0,1,7};c.peers[0]={c.self,bus::native_roots|bus::controls};
    c.peers[1]={{42,1,4,7},bus::native_roots|bus::controls};return c;
}
int main(){
    auto c=room();auto l=admitted_lease(c,true,3,200);CHECK(l&&l->epoch==7&&l->serial==200);
    CHECK(verified_admitted_lease(c,true,3,200,{3,200,7}));
    CHECK(!verified_admitted_lease(c,true,3,200,{3,199,7}));
    CHECK(!verified_admitted_lease(c,true,3,200,{3,200,6}));
    CHECK(!verified_admitted_lease(c,true,3,200,{4,200,7}));
    CHECK(!admitted_lease(c,false,3,200));CHECK(!admitted_lease(c,true,0,200));CHECK(!admitted_lease(c,true,4,200));CHECK(!admitted_lease(c,true,3,0));
    auto invalid=c;invalid.peers[1]={};CHECK(!admitted_lease(invalid,true,3,200));
    invalid=c;invalid.peers[0].capabilities=bus::controls;CHECK(!admitted_lease(invalid,true,3,200));
    invalid=c;invalid.peers[1].identity.world_epoch--;CHECK(!admitted_lease(invalid,true,3,200));
    invalid=c;invalid.peers[1].identity.session++;CHECK(!admitted_lease(invalid,true,3,200));
    invalid=c;invalid.self.generation++;CHECK(!admitted_lease(invalid,true,3,200));
    auto guest=c;guest.self=c.peers[1].identity;CHECK(admitted_lease(guest,true,3,123)->slot==1);
    Policy p;
    CHECK(p.shown(l,true).clock==ClockAction::keep_native); // generic ShowMenuWidget alone cannot soften
    p.tag_root({},true);CHECK(p.shown(l,true).clock==ClockAction::keep_native);
    p.tag_root(l,false);CHECK(p.shown(l,true).clock==ClockAction::keep_native);
    p.tag_root(l,true);CHECK(p.shown(l,false).clock==ClockAction::keep_native); // non-root actual page
    p.tag_root(l,true);auto d=p.shown(l,true);CHECK(d.clock==ClockAction::soft_open&&d.notify_open&&p.soft());
    CHECK(p.block_pad(false));CHECK(p.block_pad(true));CHECK(p.check(l,true).clock==ClockAction::keep_native);
    CHECK(p.closed(l).notify_close);CHECK(p.phase()==Phase::closed);
    CHECK(p.block_pad(false));CHECK(p.block_pad(false));CHECK(p.block_pad(true));CHECK(!p.block_pad(false));
    p.tag_root(l,true);CHECK(p.shown(l,true).clock==ClockAction::soft_open);
    // Option/card/foreign page or cutscene revokes soft mode permanently for current menu.
    CHECK(p.hard().clock==ClockAction::restore_hard&&p.phase()==Phase::hard);CHECK(!p.block_pad(false));CHECK(p.check(l,true).clock==ClockAction::keep_native);
    CHECK(p.hard().clock==ClockAction::keep_native);CHECK(p.closed(l).notify_close);CHECK(p.block_pad(true));CHECK(!p.block_pad(false));
    auto test_revoke=[&](std::optional<Lease> now,bool native_safe){
        p.tag_root(l,true);CHECK(p.shown(l,true).clock==ClockAction::soft_open);CHECK(p.check(now,native_safe).clock==ClockAction::restore_hard);
        CHECK(!p.soft());CHECK(p.check(l,true).clock==ClockAction::keep_native);CHECK(p.closed(now).notify_close);p.new_world();CHECK(!p.release_pending());
    };
    test_revoke({},true);test_revoke(l,false);
    auto stale=*l;stale.serial++;test_revoke(stale,true);stale=*l;stale.epoch++;test_revoke(stale,true);stale=*l;stale.session++;test_revoke(stale,true);stale=*l;stale.generation++;test_revoke(stale,true);
    p.tag_root(l,true);CHECK(p.shown(l,true).clock==ClockAction::soft_open);p.new_world();CHECK(!p.soft()&&!p.release_pending());
    PumpGate gate;CHECK(gate.due(0));CHECK(!gate.due(0));CHECK(!gate.due(15));CHECK(gate.due(16));CHECK(!gate.due(17));CHECK(!gate.due(15));CHECK(gate.due(32));CHECK(gate.due(10000));gate.reset();CHECK(gate.due(0));
    std::cout<<"PASS "<<checks<<" assertions: real roster-based admission rules, ordinary root tag, hard fallback/wipe/session revocation, actual release fence, wall-time pump deduplication\n";
}
