#include "wire.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::cnr05469;
namespace w=slycoop::cnr05469::wire;
namespace sb=slycoop::bus05469;
namespace {
int checks{};
#define CHECK(...) do{++checks;if(!(__VA_ARGS__)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#__VA_ARGS__<<"\n";std::exit(1);}}while(false)
constexpr Rules base{2,3,2,2,8,2,2,2,Team::robbers};
constexpr Peer host{0,1},guest{1,1},guest2{2,1};
constexpr U32 epoch=9,world=5;constexpr U64 session=77;
sb::Message message(Peer p,w::Bytes bytes,U64 seq=1,U32 e=epoch,U64 s=session){
    return {{s,p.slot,p.generation,e},world,sb::Channel::mode,seq,std::move(bytes)};
}
Event event(const Game& g,Peer p,U32 serial){
    const auto& s=g.snapshot();return {p,s.context,s.round_id,serial};
}
void setup(Game& g,Rules r=base){
    CHECK(g.configure(r));CHECK(g.join(host));CHECK(g.join(guest));CHECK(g.join(guest2));
    CHECK(g.choose_team(host,Team::cops,true));CHECK(g.choose_team(guest,Team::robbers,true));CHECK(g.choose_team(guest2,Team::robbers,true));
}
std::optional<w::Projection> projected(const Game& g,U64 seq=1,U32 e=epoch){
    auto b=w::encode_snapshot(g.snapshot(),e);
    CHECK(b&&b->size()==w::snapshot_bytes&&b->size()<=sb::max_data);
    return w::read_snapshot(message(host,*b,seq,e));
}
}
int main(){
    auto role=w::encode_role(Team::robbers);CHECK(role&&role->size()==w::role_bytes);
    auto req=w::read_role(message(guest,*role,42));CHECK(req&&req->source==guest&&req->sequence==42&&req->desired==Team::robbers);
    CHECK(req->session==session&&req->epoch==epoch&&req->world==world);
    CHECK(w::encode_role(Team::none));CHECK(w::encode_role(Team::cops));CHECK(!w::encode_role(static_cast<Team>(255)));
    CHECK(!w::read_role(message(host,*role,1)));CHECK(!w::read_role(message(guest,*role,0)));
    for(std::size_t n=0;n<role->size();n++){auto bad=*role;bad.resize(n);CHECK(!w::read_role(message(guest,bad)));}
    auto extra=*role;extra.push_back(1);CHECK(!w::read_role(message(guest,extra)));
    extra=*role;extra[3]=9;CHECK(!w::read_role(message(guest,extra)));extra=*role;extra[5]=77;CHECK(!w::read_role(message(guest,extra)));
    auto bmsg=message(guest,*role);bmsg.channel=sb::Channel::combat;CHECK(!w::read_role(bmsg));
    Game g;setup(g);auto lobby=projected(g);CHECK(lobby&&lobby->state.phase==Phase::lobby);
    CHECK(lobby->state.context==0&&lobby->state.members[1].team==Team::robbers);
    w::Replica replica;CHECK(replica.bind({session,0,1,epoch},world));CHECK(replica.accept(*lobby));
    CHECK(!replica.accept(*lobby));CHECK(replica.latest()->state.revision==lobby->state.revision);
    auto m=g.snapshot();m.members[0].connected=false;CHECK(!w::encode_snapshot(m,epoch));
    m=g.snapshot();m.cops_score=1;CHECK(!w::encode_snapshot(m,epoch));
    m=g.snapshot();m.members[4].team=Team::cops;CHECK(!w::encode_snapshot(m,epoch));
    CHECK(g.start_match(epoch));auto countdown=projected(g);CHECK(countdown&&countdown->state.countdown_left==2);
    CHECK(replica.accept(*countdown));CHECK(g.tick()&&g.tick());
    auto active=projected(g);CHECK(active&&active->state.phase==Phase::active);CHECK(replica.accept(*active));
    CHECK(!w::encode_snapshot(g.snapshot(),epoch+1));
    CHECK(g.observed_hit(event(g,host,1),guest,true,false)==Result::accepted);
    auto hit=projected(g);CHECK(hit&&hit->state.members[1].hits==1&&hit->state.members[1].protection_ticks==2);
    CHECK(g.snapshot().members[0].last_event==1&&hit->state.members[0].last_event==0);CHECK(replica.accept(*hit));
    auto forged=*hit;forged.state.members[0].last_event=88;forged.state.revision++;CHECK(!replica.accept(forged));
    CHECK(g.tick()&&g.tick());CHECK(g.observed_hit(event(g,host,2),guest,true,false)==Result::captured);
    auto jailed=projected(g);CHECK(jailed&&jailed->state.members[1].jailed);CHECK(replica.accept(*jailed));
    CHECK(g.observed_key_pickup(event(g,guest2,1),true)==Result::accepted);
    auto key=projected(g);CHECK(key&&key->state.key_owner==guest2);CHECK(replica.accept(*key));
    CHECK(g.observed_rescue(event(g,guest2,2),true)==Result::released);
    auto release=projected(g);CHECK(release&&!release->state.key_owner&&!release->state.members[1].jailed);CHECK(replica.accept(*release));
    // Decode unsafe values, stale/wrong authority, malformed or oversized body.
    auto data=*w::encode_snapshot(g.snapshot(),epoch);
    CHECK(!w::read_snapshot(message(guest,data)));CHECK(!w::read_snapshot(message({0,2},data)));
    CHECK(!w::read_snapshot(message(host,data,0)));CHECK(!w::read_snapshot(message(host,data,1,epoch+1)));
    for(std::size_t n=0;n<data.size();n++){auto b=data;b.resize(n);CHECK(!w::read_snapshot(message(host,b)));}
    auto b=data;b.push_back(0);CHECK(!w::read_snapshot(message(host,b)));
    b=data;b[3]=2;CHECK(!w::read_snapshot(message(host,b)));
    b=data;b[5]=0;CHECK(!w::read_snapshot(message(host,b)));
    b=data;b[26]=255;CHECK(!w::read_snapshot(message(host,b))); // phase
    b=data;b[56]=2;CHECK(!w::read_snapshot(message(host,b))); // connected bool
    b=data;b[62]=2;CHECK(!w::read_snapshot(message(host,b))); // jailed bool
    b=data;b[b.size()-1]=1;CHECK(!w::read_snapshot(message(host,b))); // no-owner generation must be zero
    auto view=*release;view.session++;view.state.revision++;CHECK(!replica.accept(view));
    view=*release;view.world++;view.state.revision++;CHECK(!replica.accept(view));
    view=*release;view.authority.generation++;view.state.revision++;CHECK(!replica.accept(view));
    view=*release;view.epoch++;view.state.revision++;CHECK(!replica.accept(view));
    while(g.snapshot().phase==Phase::active)CHECK(g.tick());
    auto round=projected(g);CHECK(round&&round->state.phase==Phase::intermission&&round->state.robbers_score==1);
    CHECK(replica.accept(*round));
    CHECK(g.next_round(epoch));CHECK(g.tick()&&g.tick());
    while(g.snapshot().phase==Phase::active)CHECK(g.tick());
    auto finished=projected(g);CHECK(finished&&finished->state.phase==Phase::finished&&finished->state.match_winner==Team::robbers);
    CHECK(replica.accept(*finished));CHECK(!replica.accept(*round));CHECK(!w::encode_snapshot(g.snapshot(),epoch+1));
    CHECK(g.return_to_lobby());lobby=projected(g);CHECK(lobby&&replica.accept(*lobby));
    CHECK(replica.bind({session,0,1,epoch+1},world+1)&&!replica.latest());
    CHECK(!replica.accept(*lobby));CHECK(!replica.bind({session,0,1,epoch},world));CHECK(!replica.bind({session,0,2,epoch+1},world+1));
    replica.disconnect();CHECK(!replica.latest()&&!replica.accept(*lobby));
    // Aborted authoritative state keeps role data, restores capture state.
    Game abort;setup(abort);CHECK(abort.start_match(epoch));CHECK(abort.cancel(Reason::arena_lost));
    auto aborted=projected(abort);CHECK(aborted&&aborted->state.phase==Phase::aborted);
    CHECK(abort.leave(host));CHECK(!w::encode_snapshot(abort.snapshot(),epoch)); // host gone: transport loss handles cleanup
    // Team score at capture can finish a round or match; both modeled.
    auto one=base;one.hits_to_jail=1;one.points_to_win=1;one.release_delay_ticks=0;
    Game score;setup(score,one);CHECK(score.start_match(epoch));
    CHECK(score.observed_hit(event(score,host,1),guest,true,false)==Result::captured);
    CHECK(score.observed_hit(event(score,host,2),guest2,true,false)==Result::scored);
    auto cops=projected(score);CHECK(cops&&cops->state.match_winner==Team::cops);
    auto impossible=score.snapshot();impossible.reason=Reason::time_elapsed;
    CHECK(!w::encode_snapshot(impossible,epoch));
    std::cout<<"SCN1 role/state codec: "<<checks<<" checks passed\n";
}
