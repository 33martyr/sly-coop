#include "rules.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::cnr05469;
namespace {
int checks{};
#define CHECK(...) do{++checks;if(!(__VA_ARGS__)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#__VA_ARGS__<<"\n";std::exit(1);}}while(false)
// Values intentionally short for deterministic fixtures. No original timing
// or hit-count is claimed from the text evidence.
constexpr Rules base{2,3,2,2,8,2,2,2,Team::robbers};
constexpr Peer host{0,1},rob1{1,1},rob2{2,1},cop2{3,1},rob3{4,1},extra{5,1};
void setup(Game& g,Rules r=base){
    CHECK(g.configure(r));CHECK(g.join(host));CHECK(g.join(rob1));CHECK(g.join(rob2));
    CHECK(g.choose_team(host,Team::cops,true));CHECK(g.choose_team(rob1,Team::robbers,true));
    CHECK(g.choose_team(rob2,Team::robbers,true));
}
void start(Game& g,U32 context=5){
    CHECK(g.start_match(context));CHECK(g.snapshot().context==context);
    while(g.snapshot().phase==Phase::countdown)CHECK(g.tick());
    CHECK(g.snapshot().phase==Phase::active);
}
Event event(const Game& g,Peer p,U32 serial){
    const auto& s=g.snapshot();return {p,s.context,s.round_id,serial};
}
void end_timer(Game& g){
    unsigned n=0;
    while(g.snapshot().phase==Phase::active){CHECK(g.tick());CHECK(++n<=max_time);}
}
}
int main(){
    static_assert(base.valid());
    CHECK(!Rules{}.valid());auto bad=base;bad.cops_capacity=0;CHECK(!bad.valid());
    bad=base;bad.robbers_capacity=8;CHECK(!bad.valid());bad=base;bad.points_to_win=0;CHECK(!bad.valid());
    bad=base;bad.points_to_win=101;CHECK(!bad.valid());bad=base;bad.hits_to_jail=0;CHECK(!bad.valid());
    bad=base;bad.hits_to_jail=9;CHECK(!bad.valid());bad=base;bad.round_ticks=0;CHECK(!bad.valid());
    bad=base;bad.round_ticks=max_time+1;CHECK(!bad.valid());bad=base;bad.release_delay_ticks=9;CHECK(!bad.valid());
    bad=base;bad.hit_protection_ticks=9;CHECK(!bad.valid());bad=base;bad.rescue_protection_ticks=9;CHECK(!bad.valid());
    bad=base;bad.timeout_winner=Team::none;CHECK(!bad.valid());bad=base;bad.timeout_winner=static_cast<Team>(255);CHECK(!bad.valid());

    Game g;CHECK(!g.start_match(5));CHECK(!g.configure(bad));CHECK(!g.join({8,1}));CHECK(!g.join({0,0}));
    setup(g);CHECK(!g.join(host));CHECK(!g.join({0,2}));CHECK(!g.join({1,1}));
    CHECK(!g.choose_team({1,2},Team::cops,true));
    CHECK(!g.choose_team(rob1,static_cast<Team>(255),true));CHECK(!g.choose_team(rob1,Team::cops,false));
    CHECK(g.join(cop2));CHECK(g.choose_team(cop2,Team::cops,true));
    CHECK(g.join(rob3));CHECK(g.choose_team(rob3,Team::robbers,true));
    CHECK(g.join(extra));CHECK(!g.choose_team(extra,Team::robbers,true));CHECK(!g.choose_team(extra,Team::cops,true));
    bad=base;bad.robbers_capacity=2;CHECK(!g.configure(bad));
    CHECK(!g.start_match(0));CHECK(g.start_match(55));CHECK(g.snapshot().round_id==1);
    CHECK(g.snapshot().phase==Phase::countdown&&g.snapshot().round_left==base.round_ticks);
    CHECK(g.snapshot().countdown_left==2);
    CHECK(!g.choose_team(rob1,Team::cops,true));CHECK(!g.choose_team(extra,Team::robbers,true));
    CHECK(!g.configure(base));CHECK(!g.start_match(55));CHECK(!g.next_round(55));
    CHECK(g.observed_hit(event(g,host,1),rob1,true,false)==Result::not_active);
    CHECK(g.observed_key_pickup(event(g,rob1,1),true)==Result::not_active);
    CHECK(g.tick()&&g.snapshot().countdown_left==1);CHECK(g.tick());
    CHECK(g.snapshot().phase==Phase::active&&g.snapshot().round_left==8);
    CHECK(g.movement_barrier(host,true)==Barrier::pass);
    CHECK(g.movement_barrier(rob1,true)==Barrier::block);
    CHECK(g.movement_barrier(rob1,false)==Barrier::pass);
    CHECK(g.movement_barrier(extra,true)==Barrier::not_applicable);
    CHECK(g.movement_barrier({0,2},true)==Barrier::not_applicable);
    CHECK(!g.mega_jump_allowed(host)&&!g.mega_jump_allowed(rob1)&&g.mega_jump_allowed(extra));

    auto e=event(g,host,1);++e.context;CHECK(g.observed_hit(e,rob1,true,false)==Result::stale_context);
    e=event(g,host,1);++e.round_id;CHECK(g.observed_hit(e,rob1,true,false)==Result::stale_context);
    CHECK(g.observed_hit(event(g,{0,2},1),rob1,true,false)==Result::not_connected);
    CHECK(g.observed_hit(event(g,extra,1),rob1,true,false)==Result::wrong_role);
    CHECK(g.observed_hit(event(g,rob1,1),rob2,true,false)==Result::wrong_role);
    CHECK(g.observed_hit(event(g,host,0),rob1,true,false)==Result::stale_event);
    CHECK(g.observed_hit(event(g,host,1),{3,1},true,false)==Result::invalid_target);
    CHECK(g.observed_hit(event(g,host,2),rob1,false,false)==Result::not_validated);
    CHECK(g.observed_hit(event(g,host,3),rob1,true,true)==Result::blocked);
    CHECK(g.observed_hit(event(g,host,3),rob1,true,false)==Result::stale_event);
    CHECK(g.snapshot().members[1].hits==0);
    CHECK(g.observed_hit(event(g,host,4),rob1,true,false)==Result::accepted);
    CHECK(g.snapshot().members[1].hits==1&&g.snapshot().members[1].protection_ticks==2);
    CHECK(g.observed_hit(event(g,cop2,1),rob1,true,false)==Result::protected_target);
    CHECK(g.tick()&&g.snapshot().members[1].protection_ticks==1);
    CHECK(g.observed_hit(event(g,cop2,2),rob1,true,false)==Result::protected_target);
    CHECK(g.tick()&&g.snapshot().members[1].protection_ticks==0);
    CHECK(g.observed_hit(event(g,cop2,3),rob1,true,false)==Result::captured);
    CHECK(g.snapshot().members[1].jailed);
    CHECK(g.movement_barrier(rob1,true)==Barrier::not_applicable);
    CHECK(g.observed_hit(event(g,host,5),rob1,true,false)==Result::already_jailed);
    CHECK(g.observed_key_pickup(event(g,rob1,2),true)==Result::wrong_role);
    CHECK(g.observed_key_pickup(event(g,host,6),true)==Result::wrong_role);
    CHECK(g.observed_rescue(event(g,rob2,1),true)==Result::no_key);
    CHECK(g.observed_key_pickup(event(g,rob2,2),false)==Result::not_validated);
    CHECK(g.observed_key_pickup(event(g,rob2,3),true)==Result::accepted);
    CHECK(g.snapshot().key_owner==rob2);
    CHECK(g.observed_key_pickup(event(g,rob3,1),true)==Result::already_held);
    CHECK(g.observed_rescue(event(g,rob3,2),true)==Result::no_key);
    CHECK(g.observed_rescue(event(g,rob2,4),false)==Result::not_validated);
    CHECK(g.snapshot().key_owner==rob2&&g.snapshot().members[1].jailed);
    CHECK(g.observed_rescue(event(g,rob2,4),true)==Result::stale_event);
    CHECK(g.observed_rescue(event(g,rob2,5),true)==Result::released);
    CHECK(!g.snapshot().key_owner&& !g.snapshot().members[1].jailed);
    CHECK(g.snapshot().members[1].hits==0&&g.snapshot().members[1].protection_ticks==2);
    CHECK(g.observed_hit(event(g,host,7),rob1,true,false)==Result::protected_target);
    CHECK(g.observed_key_pickup(event(g,rob2,6),true)==Result::accepted);
    CHECK(g.observed_rescue(event(g,rob2,7),true)==Result::no_prisoners);
    CHECK(g.snapshot().key_owner==rob2);
    CHECK(g.leave(rob2));CHECK(!g.snapshot().key_owner);
    CHECK(g.snapshot().phase==Phase::active); CHECK(!g.join(rob2));
    CHECK(g.join({rob2.slot,2}));CHECK(g.snapshot().members[2].team==Team::none);
    CHECK(!g.choose_team({2,2},Team::robbers,true));
    CHECK(g.observed_key_pickup(event(g,rob2,8),true)==Result::not_connected);
    CHECK(g.observed_key_pickup(event(g,{2,2},1),true)==Result::wrong_role);
    end_timer(g);
    CHECK(g.snapshot().phase==Phase::intermission&&g.snapshot().round_winner==Team::robbers);
    CHECK(g.snapshot().reason==Reason::time_elapsed&&g.snapshot().robbers_score==1&&g.snapshot().cops_score==0);
    CHECK(g.snapshot().round_left==0&&!g.snapshot().key_owner);
    CHECK(!g.snapshot().members[1].jailed);
    CHECK(g.mega_jump_allowed(host)&&g.movement_barrier(host,true)==Barrier::not_applicable);
    CHECK(!g.tick());CHECK(!g.return_to_lobby());
    CHECK(g.next_round(55));CHECK(g.snapshot().round_id==2);
    CHECK(g.tick()&&g.tick());
    e=event(g,host,10);--e.round_id;CHECK(g.observed_hit(e,rob1,true,false)==Result::stale_context);
    end_timer(g);
    CHECK(g.snapshot().phase==Phase::finished&&g.snapshot().match_winner==Team::robbers);
    CHECK(g.snapshot().robbers_score==2&&!g.next_round(55));
    CHECK(g.return_to_lobby());CHECK(g.snapshot().context==0&&g.snapshot().round_id==2&&g.snapshot().robbers_score==0);
    CHECK(!g.choose_team({2,1},Team::robbers,true));CHECK(g.choose_team({2,2},Team::robbers,true));
    CHECK(g.start_match(56));CHECK(g.snapshot().round_id==3);
    CHECK(g.cancel(Reason::arena_lost));CHECK(g.snapshot().phase==Phase::aborted);
    CHECK(g.snapshot().reason==Reason::arena_lost);CHECK(!g.snapshot().key_owner);
    CHECK(g.return_to_lobby());CHECK(g.snapshot().round_id==3);

    // Every capture gives one point at most. A score target of two
    // distinguishes round completion from match completion.
    auto single=base;single.hits_to_jail=1;single.release_delay_ticks=0;
    Game score;setup(score,single);start(score);
    CHECK(score.observed_key_pickup(event(score,rob1,1),true)==Result::accepted);
    CHECK(score.observed_hit(event(score,host,1),rob1,true,false)==Result::captured);
    CHECK(!score.snapshot().key_owner);
    CHECK(score.observed_hit(event(score,host,2),rob2,true,false)==Result::scored);
    CHECK(score.snapshot().phase==Phase::intermission&&score.snapshot().cops_score==1);
    CHECK(score.snapshot().round_winner==Team::cops&&score.snapshot().reason==Reason::all_jailed);
    CHECK(score.observed_hit(event(score,host,2),rob2,true,false)==Result::not_active);
    CHECK(score.snapshot().cops_score==1);
    CHECK(score.next_round(6));
    CHECK(score.observed_hit(event(score,host,1),rob1,true,false)==Result::captured);
    CHECK(score.observed_hit(event(score,host,2),rob2,true,false)==Result::scored);
    CHECK(score.snapshot().phase==Phase::finished&&score.snapshot().match_winner==Team::cops);
    CHECK(score.snapshot().cops_score==2);

    // An independently configured opposite timeout outcome is supported.
    auto cop_timeout=single;cop_timeout.timeout_winner=Team::cops;cop_timeout.points_to_win=1;
    Game timeout;setup(timeout,cop_timeout);start(timeout);end_timer(timeout);
    CHECK(timeout.snapshot().phase==Phase::finished&&timeout.snapshot().match_winner==Team::cops);
    CHECK(timeout.snapshot().reason==Reason::time_elapsed);

    // Participant loss never turns a disconnect into a scored capture.
    Game lost;setup(lost,single);start(lost);
    CHECK(lost.observed_hit(event(lost,host,1),rob1,true,false)==Result::captured);
    CHECK(lost.leave(rob2));
    CHECK(lost.snapshot().phase==Phase::aborted&&lost.snapshot().reason==Reason::participant_left);
    CHECK(lost.snapshot().cops_score==0&&!lost.snapshot().members[1].jailed);
    Game team_lost;setup(team_lost,single);start(team_lost);
    CHECK(team_lost.leave(rob1));CHECK(team_lost.snapshot().phase==Phase::active);
    CHECK(team_lost.leave(rob2));CHECK(team_lost.snapshot().reason==Reason::team_empty);
    Game host_lost;setup(host_lost);start(host_lost);
    CHECK(host_lost.leave(host));CHECK(host_lost.snapshot().phase==Phase::aborted);
    CHECK(host_lost.snapshot().reason==Reason::host_left&&!host_lost.return_to_lobby());
    CHECK(host_lost.join({0,2}));CHECK(host_lost.return_to_lobby());
    CHECK(host_lost.choose_team({0,2},Team::cops,true));
    CHECK(host_lost.start_match(8));
    CHECK(host_lost.cancel(Reason::host_left));CHECK(host_lost.snapshot().phase==Phase::aborted);
    CHECK(!host_lost.cancel());
    std::cout<<"cnr rules: "<<checks<<" checks passed\n";
}
