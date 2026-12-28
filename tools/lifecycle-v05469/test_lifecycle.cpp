#include "wire.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::life05469;
int checks;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<"FAILED "<<__LINE__<<": "<<#b<<'\n';std::exit(1);}}while(0)
Identity key(Scope s,unsigned p,U32 g=1){return {s.session,static_cast<std::uint8_t>(p),g,s.world_epoch};}
NativeFrame free_world(){NativeFrame n{};n.serial=17;n.world=3;n.episode=1;n.hero_ready=true;n.checkpoint_point=394;return n;}
int main(){
    ReleaseFence fence;CHECK(fence.allow(false,false));CHECK(!fence.allow(true,false));CHECK(!fence.allow(false,false));CHECK(!fence.allow(false,true));CHECK(fence.allow(false,false));fence.require_release();CHECK(!fence.allow(false,false));fence.new_world();CHECK(fence.allow(false,false));
    Scope sc{77,3,1};auto n=free_world();NativeLoadObserver load;
    CHECK(load.observe(n)==LoadNotice::waiting);CHECK(load.observe(n)==LoadNotice::new_load);CHECK(load.observe(n)==LoadNotice::none);
    auto ui=n;ui.local_menu=true;CHECK(load.observe(ui)==LoadNotice::none);
    auto wipe=n;wipe.transition_busy=true;CHECK(load.observe(wipe)==LoadNotice::waiting);CHECK(load.observe(n)==LoadNotice::none);
    auto corrupt=n;corrupt.world=4;CHECK(load.observe(corrupt)==LoadNotice::inconsistent);
    auto re=n;re.serial++;CHECK(load.observe(re)==LoadNotice::waiting);CHECK(load.observe(re)==LoadNotice::new_load);CHECK(load.observe(n)==LoadNotice::inconsistent);
    Authority a;CHECK(!a.join({0,0,1,0}));CHECK(!a.bind_world(sc,wipe));CHECK(a.bind_world(sc,n));
    CHECK(a.join(key(sc,0)));CHECK(a.join(key(sc,1)));CHECK(!a.join(key(sc,1)));
    CHECK(a.spawn(key(sc,0),{0,0,0}));CHECK(a.spawn(key(sc,1),{600,0,0}));
    const auto oldEpoch=a.view().mission_epoch;
    CHECK(a.local_menu(key(sc,0),true));CHECK(!a.can_drive(key(sc,0)));CHECK(a.can_simulate_body(key(sc,0)));CHECK(a.can_drive(key(sc,1)));
    CHECK(a.view().scope==sc&&a.view().mission_epoch==oldEpoch&&a.view().paused==running);
    CHECK(a.local_menu(key(sc,0),false));CHECK(a.can_drive(key(sc,0)));
    CHECK(a.damage(key(sc,1),100));CHECK(a.view().members[1].life==Life::spectating);CHECK(!a.can_drive(key(sc,1)));CHECK(a.free_respawn(key(sc,1),{600,0,0}));
    // Satellite native source IDs; world=2+1, job 1760, task/checkpoint 1761.
    n.job=1760;n.task=1761;n.checkpoint=1761;n.started=true;CHECK(a.observe(n));n.started=false;
    CHECK(a.view().stage==Stage::job&&a.view().mission_epoch>oldEpoch);const auto jobEpoch=a.view().mission_epoch;
    CHECK(!a.can_drive(key(sc,0)));CHECK(a.spawn(key(sc,0),{0,0,0}));CHECK(a.spawn(key(sc,1),{600,0,0}));
    n.task=1762;CHECK(a.observe(n));CHECK(a.view().mission_epoch==jobEpoch&&a.view().scope==sc); // objective stage only
    CHECK(a.damage(key(sc,1),100));CHECK(a.view().members[1].life==Life::down&&a.view().members[1].down_left==450);
    CHECK(a.can_drive(key(sc,0))&&!a.can_drive(key(sc,1))&&!a.can_simulate_body(key(sc,1)));
    CHECK(!a.spawn(key(sc,1),{0,0,0}));CHECK(!a.free_respawn(key(sc,1),{0,0,0}));
    CHECK(a.join(key(sc,2)));CHECK(a.view().members[2].life==Life::waiting);CHECK(!a.can_drive(key(sc,2)));
    U64 seq=1;HoldIntent hold{jobEpoch,1,1,true};
    CHECK(a.intent(key(sc,0),3,seq++,hold)==Result::ok);
    for(unsigned i=0;i<10;i++)a.tick();
    CHECK(a.view().members[0].held_ticks==10&&a.view().members[1].down_left==440);
    auto cut=n;cut.cutscene_busy=true;CHECK(a.observe(cut));const auto frozen=a.view().clock_ticks;
    for(unsigned i=0;i<500;i++)a.tick();
    CHECK(a.view().clock_ticks==frozen&&a.view().members[1].down_left==440&&!a.view().members[0].held_ticks);
    CHECK(a.intent(key(sc,0),3,seq++,hold)==Result::blocked);
    CHECK(a.observe(n));CHECK(a.intent(key(sc,0),3,seq++,hold)==Result::ok);
    for(unsigned i=0;i<16;i++)a.tick();
    CHECK(a.view().members[0].helper_target==no_slot); // stale held-button lease
    CHECK(a.pose(key(sc,0),{10000,0,0}));CHECK(a.intent(key(sc,0),3,seq++,hold)==Result::out_of_range);
    CHECK(a.pose(key(sc,0),{0,0,0}));CHECK(a.intent(key(sc,0),3,seq++,hold)==Result::ok);
    CHECK(a.local_menu(key(sc,0),true));CHECK(a.view().members[0].helper_target==no_slot);
    auto before=a.view().members[1].down_left;a.tick();CHECK(a.view().members[1].down_left+1==before); // local menu doesn't freeze host clock
    CHECK(a.local_menu(key(sc,0),false));
    for(unsigned i=0;i<hold_ticks;i++){if(i%5==0)CHECK(a.intent(key(sc,0),3,seq++,hold)==Result::ok);a.tick();}
    CHECK(a.view().members[1].life==Life::down);auto request=a.revive(1);CHECK(request);auto bad=*request;bad.token++;CHECK(!a.confirm_revive(bad,{600,0,0}));
    CHECK(a.confirm_revive(*request,{600,0,0},50));CHECK(a.view().members[1].life==Life::alive&&a.view().members[1].health==50);
    CHECK(!a.confirm_revive(*request,{600,0,0}));CHECK(a.can_drive(key(sc,1)));CHECK(!a.revive(1));
    CHECK(a.damage(key(sc,1),50));
    for(unsigned i=0;i<down_ticks;i++)a.tick();
    CHECK(a.view().members[1].life==Life::spectating&&!a.view().members[1].down_left&&a.view().stage==Stage::job);
    // A changed checkpoint invalidates old mission commands, not the actual world epoch.
    n.task=1764;n.checkpoint=1764;n.checkpoint_point=777;CHECK(a.observe(n));
    const auto newMission=a.view().mission_epoch;CHECK(newMission>jobEpoch&&a.view().scope==sc);
    CHECK(a.intent(key(sc,0),3,seq++,hold)==Result::stale);
    // Party wipe waits for actual native restart; no auto-alive core state or late join bypass.
    CHECK(a.damage(key(sc,0),100));CHECK(a.view().stage==Stage::restarting&&a.view().mission_epoch>newMission);
    CHECK(!a.spawn(key(sc,2),{0,0,0}));CHECK(!a.take_restart(cut));
    auto wrong=n;wrong.checkpoint++;CHECK(!a.take_restart(wrong));auto ticket=a.take_restart(n);CHECK(ticket);CHECK(!a.take_restart(n));
    CHECK(!a.confirm_same_world_restart(*ticket,n)); // local request is not confirmation
    CHECK(a.join(key(sc,3)));CHECK(!a.spawn(key(sc,3),{0,0,0}));
    auto next=n;next.serial++;Scope retry{77,3,2};
    CHECK(!a.bind_world(sc,next));CHECK(a.bind_world(retry,next));CHECK(a.view().stage==Stage::job&&a.view().scope==retry);
    CHECK(a.view().members[0].life==Life::waiting&&a.view().members[1].life==Life::waiting);
    CHECK(!a.spawn(key(sc,0),{}));CHECK(a.spawn(key(retry,0),{}));CHECK(a.spawn(key(retry,1),{1000,0,0}));
    // Old session/slot/mission/revision rejected after leave/rejoin.
    CHECK(a.leave(key(retry,1)));CHECK(!a.join(key(retry,1)));CHECK(a.join(key(retry,1,2)));CHECK(!a.spawn(key(retry,1),{}));CHECK(a.spawn(key(retry,1,2),{1000,0,0}));
    CHECK(a.intent(key(retry,1),retry.world,1,{a.view().mission_epoch,no_slot,0,false})==Result::stale);
    // Actual door to another map while in same job: no stale pose or auto revival.
    const auto aliveHealth=a.view().members[0].health;CHECK(a.damage(key(retry,1,2),100));auto door=next;door.serial++;door.world=4;
    Scope nextMap{77,4,3};CHECK(!a.bind_world(nextMap,next));CHECK(a.bind_world(nextMap,door));CHECK(a.view().members[1].life==Life::spectating);
    CHECK(a.view().members[0].life==Life::alive&&a.view().members[0].health==aliveHealth&&!a.view().members[0].pose_ready);
    CHECK(!a.can_drive(key(nextMap,0)));CHECK(a.spawn(key(nextMap,0),{}));CHECK(a.can_drive(key(nextMap,0)));
    // Host-native completion explicit; missing job pointer does not mark success.
    auto absent=door;absent.job=0;CHECK(!a.observe(absent));CHECK(a.view().stage==Stage::job&&a.view().paused==transition);
    auto done=door;done.complete=true;CHECK(a.observe(done));CHECK(a.view().stage==Stage::completed);
    CHECK(a.observe(absent));CHECK(a.view().stage==Stage::free_roam);
    // Snapshot codec & guest stale/rejoin guard, after all transitions.
    auto s=snapshot(a.view());CHECK(valid(s));auto b=encode(s);CHECK(b.size()==snapshot_bytes);CHECK(decode_snapshot(b)==s);
    for(std::size_t z=0;z<b.size();z++)CHECK(!decode_snapshot(std::span(b).first(z)));
    auto extra=b;extra.push_back(0);CHECK(!decode_snapshot(extra));auto tamper=b;tamper[4]=0;CHECK(!decode_snapshot(tamper));
    tamper=b;tamper[67+4]=3;CHECK(!decode_snapshot(tamper));tamper=b;tamper[41]=255;CHECK(!decode_snapshot(tamper));
    Replica guest;CHECK(!guest.scope(nextMap,3,true));CHECK(guest.scope(nextMap,4,true));
    CHECK(!guest.receive(key(nextMap,1,2),4,b));CHECK(!guest.receive(key(sc,0),4,b));CHECK(!guest.receive(key(nextMap,0,99),4,b));
    CHECK(guest.receive(key(nextMap,0),4,b));CHECK(!guest.receive(key(nextMap,0),4,b));CHECK(guest.latest());
    CHECK(!guest.scope(nextMap,4,false));CHECK(!guest.latest());CHECK(guest.scope(nextMap,4,true));CHECK(!guest.receive(key(nextMap,0),4,b));
    CHECK(a.spawn(key(nextMap,0),{}));auto fresh=encode(snapshot(a.view()));CHECK(guest.receive(key(nextMap,0),4,fresh));
    CHECK(!guest.scope(sc,3,true));guest.disconnect();CHECK(!guest.latest());
    auto h=encode(HoldIntent{1,1,8,true});CHECK(h.size()==intent_bytes&&decode_intent(h));CHECK(!decode_intent(b));h.back()=2;CHECK(!decode_intent(h));
    CHECK(encode(HoldIntent{1,0,0,true}).empty());CHECK(encode(HoldIntent{1,2,2,false}).empty());
    // Native restart WITHOUT new SW: still explicit ack + exact ticket.
    Authority z;auto m=free_world();m.job=1760;m.task=m.checkpoint=1761;CHECK(z.bind_world(sc,m));CHECK(z.join(key(sc,0)));CHECK(z.spawn(key(sc,0),{}));CHECK(z.damage(key(sc,0),100));
    auto req=z.take_restart(m);CHECK(req);m.restart_confirmed=true;auto forged=*req;forged.token++;CHECK(!z.confirm_same_world_restart(forged,m));CHECK(z.confirm_same_world_restart(*req,m));CHECK(!z.confirm_same_world_restart(*req,m));CHECK(z.view().scope==sc&&z.view().stage==Stage::job);
    std::cout<<"PASS "<<checks<<" assertions: 30 Hz pause-aware down/revive, spectator, native-wipe tickets, load/job/checkpoint epochs, Esc local-only, stale/rejoin and strict snapshot bytes\n";
}
