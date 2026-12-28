// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "coop_state.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace slycoop::state;

namespace {
void require(bool v,const char* expr,int line) {
    if(!v) throw std::runtime_error(std::string("line ")+std::to_string(line)+": "+expr);
}
#define CHECK(...) require(bool((__VA_ARGS__)),#__VA_ARGS__,__LINE__)

Pose at(std::int32_t x,std::int32_t y=0,std::int32_t z=0){ return {x,y,z,1234,17}; }

struct Fixture {
    HostState h;
    explicit Fixture(unsigned guests=2) {
        CHECK(h.load_world(10));
        for(PlayerId i=1;i<=guests;++i) CHECK(h.join(i));
        for(PlayerId i=0;i<=guests;++i) CHECK(h.set_pose(i,at(i*100)));
    }
    const Player& p(PlayerId i) const {return h.snapshot().players[i];}
    std::uint32_t ctx() const {return h.snapshot().context;}
    Command input(PlayerId i,Controls c={}) const {const auto& a=p(i); return Command::input(a.generation,a.last_sequence+1,ctx(),c);}
    Command collect(PlayerId i,std::uint32_t o) const {const auto& a=p(i); return Command::collect(a.generation,a.last_sequence+1,ctx(),o);}
    Command revive(PlayerId i,PlayerId ally) const {const auto& a=p(i); return Command::revive(a.generation,a.last_sequence+1,ctx(),ally);}
    Command release(PlayerId i) const {const auto& a=p(i); return Command::stop_revive(a.generation,a.last_sequence+1,ctx());}
    void ticks(unsigned n) {for(unsigned i=0;i<n;++i)h.tick();}
};

void slots_sequences_and_authority(){
    Fixture f(7); auto& h=f.h;
    CHECK(!h.join(7) && !h.join(8) && !h.join(255) && !h.leave(0)); 
    CHECK(std::count_if(h.snapshot().players.begin(),h.snapshot().players.end(),[](auto p){return p.connected;})==8);
    auto c=f.input(3,{-127,127,15}); auto future=c; ++future.sequence;
    const auto original=h.snapshot(); CHECK(h.apply(3,future)==Result::wrong_sequence); CHECK(h.snapshot()==original);
    CHECK(h.apply(8,c)==Result::not_connected);
    CHECK(h.apply(3,c)==Result::applied); CHECK(f.p(3).held==c.controls); CHECK(f.p(2).held==Controls{});
    CHECK(f.p(3).pose==original.players[3].pose && f.p(3).health==original.players[3].health);
    const auto ack=h.snapshot(); CHECK(h.apply(3,c)==Result::duplicate); CHECK(h.snapshot()==ack);
    auto bad=f.input(3); bad.target=1; CHECK(h.apply(3,bad)==Result::invalid);
    bad=f.input(3,{-128,0,0}); CHECK(h.apply(3,bad)==Result::invalid);
    bad=f.input(3,{0,0,16}); CHECK(h.apply(3,bad)==Result::invalid);
    CHECK(h.leave(3)); CHECK(h.apply(3,c)==Result::not_connected); CHECK(h.join(3));
    CHECK(!f.p(3).pose_ready && f.p(3).last_sequence==0 && f.p(3).generation==2);
    CHECK(h.apply(3,c)==Result::wrong_generation);
    const auto delayed=f.input(3); CHECK(h.begin_mission(17)); CHECK(h.apply(3,delayed)==Result::wrong_context);
    CHECK(h.apply(3,f.input(3))==Result::applied);
    CHECK(h.end_mission(true) && h.snapshot().phase==Phase::succeeded);
    CHECK(!h.end_mission(false)); CHECK(valid_snapshot(h.snapshot()));
}

void authoritative_objects_and_late_join(){
    Fixture f(1); auto& h=f.h;
    CHECK(h.set_pose(0,at(0)) && h.set_pose(1,at(9000)));
    CHECK(!h.set_pose(1,at(100000001)));
    CHECK(h.place_object(42,ObjectKind::pickup,at(pickup_radius_mm)));
    CHECK(h.place_object(7,ObjectKind::guard,at(-750,80,40)));
    CHECK(h.place_object(14,ObjectKind::prop,at(0))); CHECK(!h.place_object(0,ObjectKind::prop,at(0)));
    CHECK(h.snapshot().objects[0].id==7 && h.snapshot().objects[2].id==42);
    CHECK(h.set_guard_health(7,44)); CHECK(!h.set_guard_health(14,77) && !h.set_guard_health(7,101));
    auto away=f.collect(1,42);
    CHECK(h.apply(1,away)==Result::out_of_range); CHECK(f.p(1).last_sequence==0);
    CHECK(h.set_pose(1,at(0))); CHECK(h.apply(1,away)==Result::applied);
    CHECK(h.apply(1,away)==Result::duplicate); CHECK(f.p(1).pickups==1);
    CHECK(!h.place_object(42,ObjectKind::prop,at(0))); CHECK(h.place_object(42,ObjectKind::pickup,at(0)));
    CHECK(h.snapshot().objects[2].collected);
    CHECK(h.apply(0,f.collect(0,42))==Result::unavailable); CHECK(f.p(0).pickups==0);
    CHECK(h.join(2));
    const auto data=encode_snapshot(h.snapshot()); auto late=decode_snapshot(data); 
    CHECK(late && *late==h.snapshot()); CHECK(late->objects[0].health==44 && late->objects[2].collected);
    CHECK(late->players[1].pose.animation==17);
    const auto stale=f.input(0); CHECK(!h.load_world(0)); CHECK(h.load_world(11));
    CHECK(!h.snapshot().players[0].pose_ready && h.snapshot().objects.empty()); CHECK(h.apply(0,stale)==Result::wrong_context);
    CHECK(h.place_object(42,ObjectKind::pickup,at(0))); CHECK(h.apply(0,f.collect(0,42))==Result::out_of_range);
    CHECK(h.set_pose(0,at(0))); CHECK(h.apply(0,f.collect(0,42))==Result::applied);
}

void revives_require_continuous_proximity(){
    Fixture f; auto& h=f.h; CHECK(h.begin_mission(80)); CHECK(h.damage(2,100));
    CHECK(f.p(2).life==Life::downed && f.p(2).health==0 && f.p(2).down_ticks==down_duration);
    CHECK(h.apply(2,f.input(2,{1,0,0}))==Result::not_allowed); CHECK(!h.begin_mission(90));
    CHECK(h.apply(1,f.revive(1,2))==Result::applied);
    f.ticks(20); CHECK(f.p(1).revive_ticks==20);
    CHECK(h.set_pose(2,at(2101))); CHECK(f.p(1).revive_target==no_player && f.p(1).revive_ticks==0);
    CHECK(h.apply(1,f.revive(1,2))==Result::out_of_range);
    CHECK(h.set_pose(2,at(100))); CHECK(h.apply(0,f.revive(0,2))==Result::applied);
    f.ticks(20); CHECK(h.apply(0,f.release(0))==Result::applied); CHECK(f.p(0).revive_ticks==0);
    CHECK(h.apply(0,f.revive(0,2))==Result::applied); CHECK(h.apply(1,f.revive(1,2))==Result::applied);
    f.ticks(revive_duration-1); CHECK(f.p(2).life==Life::downed);
    CHECK(f.p(0).revive_ticks==revive_duration-1 && f.p(1).revive_ticks==revive_duration-1);
    const auto last=decode_snapshot(encode_snapshot(h.snapshot())); CHECK(last && *last==h.snapshot());
    f.ticks(1); CHECK(f.p(2).life==Life::alive && f.p(2).health==50 && f.p(2).down_ticks==0);
    CHECK(f.p(0).revive_target==no_player && f.p(1).revive_target==no_player);
    CHECK(h.damage(2,50)); CHECK(h.apply(0,f.revive(0,2))==Result::applied);
    CHECK(h.leave(2)); CHECK(f.p(0).revive_target==no_player);
    CHECK(valid_snapshot(h.snapshot()));
}

void mission_wipe_timeout_and_native_respawn(){
    Fixture f(1); auto& h=f.h; CHECK(h.damage(1,100)); CHECK(f.p(1).life==Life::out); 
    CHECK(h.respawn(1,at(300))); CHECK(!h.respawn(1,at(300)));
    CHECK(h.begin_mission(1)); CHECK(h.damage(1,100)); f.ticks(down_duration-1);
    CHECK(f.p(1).down_ticks==1 && f.p(1).life==Life::downed);
    f.ticks(1); CHECK(f.p(1).life==Life::out && h.snapshot().phase==Phase::active); CHECK(!h.respawn(1,at(700)));
    const auto ctx=f.ctx(); CHECK(h.damage(0,100));
    CHECK(h.snapshot().phase==Phase::failed && h.snapshot().mission==1 && f.ctx()>ctx);
    CHECK(f.p(0).life==Life::alive && f.p(1).life==Life::alive);
    CHECK(h.begin_mission(2)); CHECK(h.damage(0,100)); CHECK(h.leave(1));
    CHECK(h.snapshot().phase==Phase::failed); CHECK(h.begin_mission(3));
    CHECK(h.end_mission(true) && h.snapshot().phase==Phase::succeeded);
    const auto ended=h.snapshot().context;
    f.ticks(60); CHECK(h.snapshot().context==ended && h.snapshot().phase==Phase::succeeded);
    CHECK(valid_snapshot(h.snapshot()));
}

void canonical_codec_and_replay(){
    Fixture f(1); auto& h=f.h;
    const std::array<Command,4> cmds={f.input(0,{-1,127,5}), f.collect(0,0x01020304), f.revive(0,1), f.release(0)};
    const std::vector<std::uint8_t> expected={'S','C','O','P',0,1,1,0,1, 0,0,0,1, 0,0,0,1, 0,0,0,2, 255,127,5};
    CHECK(encode_command(cmds[0])==expected);
    for(const auto& c:cmds){
        auto bytes=encode_command(c); auto d=decode_command(bytes); CHECK(d && *d==c);
        for(std::size_t n=0;n<bytes.size();++n) CHECK(!decode_command(std::span(bytes).first(n)));
        bytes.push_back(0); CHECK(!decode_command(bytes));
    }
    for(std::size_t ix:{0,5,6,7,8,21,23}){
        auto bad=expected; if(ix==21) bad[ix]=128; else if(ix==7) bad[ix]=1; else bad[ix]=0xff;
        CHECK(!decode_command(bad));
    }
    auto bad=cmds[0]; bad.action=static_cast<Action>(64); CHECK(encode_command(bad).empty()); 
    bad=cmds[3]; bad.target=1; CHECK(encode_command(bad).empty());
    // An attacker cannot send a state packet or append a pose/health field in place of input.
    CHECK(!decode_command(encode_snapshot(h.snapshot()))); CHECK(!decode_snapshot(expected));
    auto injected=expected; injected.insert(injected.end(),17,0); CHECK(!decode_command(injected));
    for(std::uint32_t i=1;i<=max_objects;++i)
        CHECK(h.place_object(i,i%3?ObjectKind::prop:ObjectKind::guard,at(-50000+static_cast<std::int32_t>(i),700,1)));
    CHECK(!h.place_object(257,ObjectKind::prop,at(0))); CHECK(h.set_pose(1,{-99999999,0,100000000,65535,321}));
    auto bytes=encode_snapshot(h.snapshot()); CHECK(!bytes.empty() && bytes.size()<=max_wire_bytes);
    auto d=decode_snapshot(bytes); CHECK(d && *d==h.snapshot()); CHECK(encode_snapshot(*d)==bytes);
    for(std::size_t n=0;n<bytes.size();++n) CHECK(!decode_snapshot(std::span(bytes).first(n)));
    for(std::size_t ix:{0,5,6,7,36,37}){ auto b=bytes; b[ix]=0xfe; CHECK(!decode_snapshot(b)); }
    auto extra=bytes; extra.push_back(0); CHECK(!decode_snapshot(extra)); 
    extra.resize(max_wire_bytes+1); CHECK(!decode_snapshot(extra) && !decode_command(extra));
    auto count=bytes; const auto pos=bytes.size()-max_objects*23-2; count[pos]=0xff; count[pos+1]=0xff; CHECK(!decode_snapshot(count));
    auto invalid=h.snapshot(); invalid.players[0].health=0; CHECK(!valid_snapshot(invalid) && encode_snapshot(invalid).empty());
    invalid=h.snapshot(); invalid.objects[1].id=invalid.objects[0].id; CHECK(!valid_snapshot(invalid));
    invalid=h.snapshot(); invalid.players[0].revive_target=7; CHECK(!valid_snapshot(invalid));

    Replica r; const auto first=h.snapshot(); CHECK(r.accept(first)); CHECK(!r.accept(first));
    h.tick(); CHECK(r.accept(h.snapshot())); CHECK(!r.accept(first)); 
    auto rewind=h.snapshot(); ++rewind.revision; --rewind.tick; CHECK(!r.accept(rewind));
    rewind=h.snapshot(); ++rewind.revision; --rewind.context; CHECK(!r.accept(rewind)); 
    r.reset(); CHECK(!r.latest()); CHECK(r.accept(first));
}

void deterministic_simulation(){
    Fixture a(1),b(1);
    auto run=[](Fixture& f,unsigned n){
        if(n==3){CHECK(f.h.begin_mission(33)); CHECK(f.h.place_object(77,ObjectKind::pickup,at(0)));}
        if(n==4) CHECK(f.h.apply(0,f.collect(0,77))==Result::applied);
        if(n==10) CHECK(f.h.damage(1,100));
        if(n==11) CHECK(f.h.apply(0,f.revive(0,1))==Result::applied);
        CHECK(f.h.apply(0,f.input(0,{static_cast<std::int8_t>(n%70),-100,1}))==Result::applied);
        f.h.tick();
    };
    for(unsigned n=0;n<160;++n){
        run(a,n); run(b,n);
        CHECK(a.h.snapshot()==b.h.snapshot() && valid_snapshot(a.h.snapshot())); 
        const auto packet=encode_snapshot(a.h.snapshot()); auto projected=decode_snapshot(packet); CHECK(projected && *projected==b.h.snapshot());
    }
}
}
int main(){
    struct Case { const char* name; void (*run)(); };
    const Case cases[] = {
        {"slots_sequences_and_authority",slots_sequences_and_authority},
        {"authoritative_objects_and_late_join",authoritative_objects_and_late_join},
        {"revives_require_continuous_proximity",revives_require_continuous_proximity},
        {"mission_wipe_timeout_and_native_respawn",mission_wipe_timeout_and_native_respawn},
        {"canonical_codec_and_replay",canonical_codec_and_replay},
        {"deterministic_simulation",deterministic_simulation}
    };
    for(const auto& c:cases){
        try{c.run(); std::cout<<"PASS "<<c.name<<'\n';}
        catch(const std::exception& e){std::cerr<<"FAIL "<<c.name<<": "<<e.what()<<'\n'; return EXIT_FAILURE;}
    }
    return EXIT_SUCCESS;
}
