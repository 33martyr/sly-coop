#include "menu.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::lobby05469;
namespace ca=slycoop::custom05469;
namespace{
int checks{};
#define CHECK(...) do{++checks;if(!(__VA_ARGS__)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#__VA_ARGS__<<"\n";std::exit(1);}}while(false)
constexpr U64 full=cap::known;
constexpr U64 minimal=cap::native_roots|cap::controls;
Context context(U8 self=0,U64 caps=full,bool guest=true,U32 epoch=9,U64 session=77){
    Context c{};c.world=5;c.self={session,self,1,epoch};
    c.peers[0]={{session,0,1,epoch},caps};
    if(guest)c.peers[1]={{session,1,1,epoch},caps};
    return c;
}
Options opts(const Context& c,U64 r,U8 mask){
    return {c.peers[0].identity,c.world,r,mask};
}
constexpr std::array chars{
    ca::CharacterSpec{ca::Character::sly,10,ca::bit(ca::Part::shirt),0},
    ca::CharacterSpec{ca::Character::murray,20,0,0},
    ca::CharacterSpec{ca::Character::carmelita_prologue,30,0,0}
};
constexpr std::array common{ca::Character::sly,ca::Character::carmelita_prologue};
}
int main(){
    CHECK(room_code_valid("A-b9"));CHECK(room_code_valid(std::string(32,'z')));
    CHECK(!room_code_valid("abc"));CHECK(!room_code_valid(std::string(33,'z')));
    CHECK(!room_code_valid("A B1"));CHECK(!room_code_valid("AAAA!"));CHECK(!room_code_valid(" AAAA"));
    CHECK(!room_code_valid("AAAA\n"));CHECK(!room_code_valid("A\x80""AA"));
    CHECK(endpoint_valid("127.0.0.1",false));CHECK(!endpoint_valid("127.0.0.2",false));
    CHECK(!endpoint_valid("192.168.1.12",false));CHECK(endpoint_valid("192.168.1.12",true));
    CHECK(endpoint_valid("10.0.0.1",true));CHECK(endpoint_valid("172.16.0.1",true));CHECK(endpoint_valid("172.31.0.254",true));
    CHECK(!endpoint_valid("172.32.0.1",true));CHECK(!endpoint_valid("192.168.1.0",true));CHECK(!endpoint_valid("192.168.1.255",true));
    CHECK(!endpoint_valid("0.0.0.0",true));CHECK(!endpoint_valid("8.8.8.8",true));CHECK(!endpoint_valid("192.168.01.3",true));
    CHECK(!endpoint_valid("192.168.1",true));CHECK(!endpoint_valid("localhost",true));CHECK(!endpoint_valid("192.168.1.999",true));

    Menu m;auto c=context();
    CHECK(m.state()==State::offline&&m.count()==0&&!m.room());
    CHECK(m.feature(Feature::pvp)==Gate::not_in_room);
    CHECK(!m.request_start(Role::host,"BAD","127.0.0.1",7777,false));CHECK(m.failure()==Failure::bad_code);
    CHECK(!m.request_start(Role::guest,"ABCD","8.8.8.8",7777,true));CHECK(m.failure()==Failure::bad_endpoint);
    CHECK(!m.request_start(Role::guest,"ABCD","127.0.0.1",0,false));CHECK(m.failure()==Failure::bad_port);
    CHECK(!m.request_start(Role::guest,"ABCD","127.0.0.1",65536,false));
    auto req=m.request_start(Role::host,"CooP-01","127.0.0.1",0,false);
    CHECK(req&&req->task==Task::start_host&&req->code=="CooP-01"&&req->port==0);
    CHECK(m.state()==State::creating&&!m.room()&&m.count()==0);
    CHECK(!m.request_start(Role::guest,"AAAA","127.0.0.1",7777,false));
    CHECK(!m.admitted(req->ticket+1,c,1,true));CHECK(!m.room());
    CHECK(!m.admitted(req->ticket,context(1),1,true));CHECK(m.state()==State::creating);
    auto bad=c;bad.peers[1].identity.slot=2;CHECK(!m.admitted(req->ticket,bad,1,true));
    bad=c;bad.peers[0]={};CHECK(!m.admitted(req->ticket,bad,1,true));
    bad=c;bad.peers[1].identity.generation=0;CHECK(!m.admitted(req->ticket,bad,1,true));
    bad=c;bad.peers[2].capabilities=full;CHECK(!m.admitted(req->ticket,bad,1,true));
    bad=c;bad.peers[1].identity.session++;CHECK(!m.admitted(req->ticket,bad,1,true));
    bad=c;bad.peers[1].identity.world_epoch++;CHECK(!m.admitted(req->ticket,bad,1,true));
    bad=c;bad.peers[1].capabilities|=U64(1)<<35;CHECK(!m.admitted(req->ticket,bad,1,true));
    CHECK(m.admitted(req->ticket,c,1,true));CHECK(m.state()==State::hosting);
    CHECK(m.count()==2&&m.room()&&m.common_capabilities()==full);
    auto rows=m.roster();CHECK(rows[0].present&&rows[0].host&&rows[0].local&&rows[1].present&&!rows[1].local&&!rows[1].host);
    CHECK(!rows[2].present);
    m.show(true);CHECK(m.visible()&&m.room()->self==c.self);
    m.show(false);CHECK(!m.visible()&&m.room()->self==c.self&&m.roster_revision()==1);
    // Option proposal does not mutate state; accepted current authority required.
    CHECK(m.feature(Feature::pvp)==Gate::allowed&&m.option_gate(Option::pvp)==Gate::allowed);
    auto prop=m.propose(Option::pvp,true);CHECK(prop&&prop->requester==c.self);CHECK(!m.enabled(Option::pvp));
    auto badopt=opts(c,1,option_bit(Option::pvp));badopt.authority=c.peers[1].identity;
    CHECK(!m.apply_options(badopt));
    CHECK(m.apply_options(opts(c,1,option_bit(Option::pvp)|option_bit(Option::editor))));
    CHECK(m.enabled(Option::pvp)&&m.enabled(Option::editor));
    CHECK(!m.apply_options(opts(c,1,0)));CHECK(m.enabled(Option::pvp));
    CHECK(!m.apply_options(opts(c,2,0x80)));
    // Common hero/tint catalog must be negotiated with the exact roster and
    // locally valid. Capability alone is insufficient to offer every model.
    ca::Catalog cat(chars);CHECK(m.hero_choice(ca::Character::sly,cat)==Gate::no_common_selection);
    CHECK(!m.confirm_catalog(c.peers[1].identity,1,common,cat));
    CHECK(!m.confirm_catalog(c.peers[0].identity,2,common,cat));
    constexpr std::array dup{ca::Character::sly,ca::Character::sly};
    CHECK(!m.confirm_catalog(c.peers[0].identity,1,dup,cat));
    constexpr std::array missing{ca::Character::last_extra};
    CHECK(!m.confirm_catalog(c.peers[0].identity,1,missing,cat));
    CHECK(m.confirm_catalog(c.peers[0].identity,1,common,cat));
    CHECK(m.hero_choice(ca::Character::sly,cat)==Gate::allowed);
    CHECK(m.hero_choice(ca::Character::carmelita_prologue,cat)==Gate::allowed);
    CHECK(m.hero_choice(ca::Character::murray,cat)==Gate::no_common_selection);
    ca::Appearance a{};a.tint[static_cast<unsigned>(ca::Part::shirt)]={1,2,3,200};
    CHECK(m.appearance_choice(a,cat,ca::Character::sly,true)==Gate::allowed);
    CHECK(m.appearance_choice(a,cat,ca::Character::murray,true)==Gate::no_common_selection);
    CHECK(m.appearance_choice(a,cat,ca::Character::sly,false)==Gate::no_common_selection);
    a.tint[static_cast<unsigned>(ca::Part::skin)]={1,2,3,1};
    CHECK(m.appearance_choice(a,cat,ca::Character::sly,true)==Gate::no_common_selection);

    // One member losing a required capability immediately clears that option,
    // invalidates old catalog, and cannot silently turn PvP back on later.
    auto limited=c;limited.peers[1].capabilities&=~(cap::combat|cap::native_clone);
    CHECK(m.observe(limited,2));CHECK(!m.enabled(Option::pvp)&&!m.enabled(Option::editor));
    CHECK(m.feature(Feature::pvp)==Gate::missing_capability&&m.feature(Feature::appearance)==Gate::missing_capability);
    CHECK(!m.propose(Option::pvp,true));CHECK(!m.apply_options(opts(limited,2,option_bit(Option::pvp))));
    CHECK(!m.observe(c,1));CHECK(m.observe(c,3));
    CHECK(m.feature(Feature::pvp)==Gate::allowed&&!m.enabled(Option::pvp));
    CHECK(m.hero_choice(ca::Character::sly,cat)==Gate::no_common_selection);
    CHECK(m.apply_options(opts(c,3,option_bit(Option::pvp))));CHECK(m.enabled(Option::pvp));
    auto departed=c;departed.peers[1]={};CHECK(m.observe(departed,4));
    CHECK(m.count()==1&&!m.enabled(Option::pvp)&&m.feature(Feature::pvp)==Gate::need_two_players);
    CHECK(!m.observe(c,5)); // stale generation after leave is invalid
    auto rejoined=c;rejoined.peers[1].identity.generation=2;
    CHECK(m.observe(rejoined,5)&&m.roster()[1].generation==2);
    CHECK(!m.observe(c,6));CHECK(!m.enabled(Option::pvp));
    auto changedhost=rejoined;changedhost.peers[0].identity.generation++;changedhost.self.generation++;
    CHECK(!m.observe(changedhost,6));
    auto newworld=rejoined;newworld.world++;CHECK(!m.observe(newworld,6));
    newworld.self.world_epoch++;newworld.peers[0].identity.world_epoch++;newworld.peers[1].identity.world_epoch++;
    CHECK(m.observe(newworld,6));CHECK(!m.enabled(Option::pvp));CHECK(!m.observe(rejoined,7));
    CHECK(!m.apply_options(opts(rejoined,9,option_bit(Option::pvp))));
    CHECK(m.apply_options(opts(newworld,1,option_bit(Option::pvp))));
    CHECK(m.enabled(Option::pvp));
    auto stop=m.request_stop();CHECK(stop&&stop->task==Task::stop&&stop->prior_ticket==req->ticket&&stop->session==c.self.session);
    CHECK(m.state()==State::leaving&&!m.room()&&!m.count());CHECK(!m.request_stop());
    CHECK(!m.stopped(stop->ticket-1));CHECK(m.stopped(stop->ticket)&&m.state()==State::offline);

    auto join=m.request_start(Role::guest,"ABCD","192.168.2.3",7777,true);
    CHECK(join&&join->task==Task::start_join);
    CHECK(m.rejected(join->ticket,Failure::wrong_room));CHECK(m.failure()==Failure::wrong_room&&m.state()==State::failed);
    join=m.request_start(Role::guest,"ABCD","127.0.0.1",7777,false);
    CHECK(m.rejected(join->ticket,Failure::full));CHECK(m.failure()==Failure::full);
    join=m.request_start(Role::guest,"ABCD","127.0.0.1",7777,false);
    CHECK(!m.admitted(join->ticket,context(1),1,false));CHECK(m.failure()==Failure::version_mismatch&&!m.room());
    join=m.request_start(Role::guest,"ABCD","127.0.0.1",7777,false);
    auto cancel=m.request_stop();CHECK(cancel&&cancel->task==Task::cancel_pending&&cancel->prior_ticket==join->ticket&&cancel->session==0);
    CHECK(!m.admitted(join->ticket,context(1),1,true));
    CHECK(m.stopped(cancel->ticket));join=m.request_start(Role::guest,"ABCD","127.0.0.1",7777,false);
    auto guest=context(1);CHECK(m.admitted(join->ticket,guest,1,true));
    CHECK(m.state()==State::joined&&!m.propose(Option::pvp,true)&&m.option_gate(Option::pvp)==Gate::host_only);
    CHECK(m.apply_options(opts(guest,1,option_bit(Option::pvp)))&&m.enabled(Option::pvp));
    CHECK(!m.lost(guest.self.session+1)&&m.room());CHECK(m.lost(guest.self.session));
    CHECK(m.state()==State::failed&&m.failure()==Failure::host_lost&&!m.room()&&!m.enabled(Option::pvp));
    join=m.request_start(Role::guest,"ABCD","127.0.0.1",7777,false);
    auto fresh=context(1,minimal,true,9,78);CHECK(m.admitted(join->ticket,fresh,1,true));
    CHECK(m.feature(Feature::pvp)==Gate::missing_capability);
    CHECK(m.feature(Feature::hero)==Gate::missing_capability);
    CHECK(m.feature(Feature::appearance)==Gate::missing_capability);
    CHECK(m.feature(Feature::editor)==Gate::missing_capability);
    CHECK(m.feature(Feature::role_mode)==Gate::missing_capability);
    CHECK(m.feature(Feature::chat)==Gate::missing_capability);
    CHECK(!m.apply_options(opts(fresh,1,option_bit(Option::pvp))));
    CHECK(!m.confirm_catalog(fresh.peers[0].identity,1,common,cat));
    // Structural conversion of the exact bus field names.
    struct BI{U64 session;U8 slot;U32 generation,world_epoch;};
    struct BP{BI identity;U64 capabilities;};
    struct BC{BI self;U32 world;std::array<BP,slots> peers;};
    BC bc{{77,1,1,9},5,{}};
    for(auto& p:bc.peers)p.identity={0,unassigned,0,0};
    bc.peers[0]={{77,0,1,9},full};bc.peers[1]={{77,1,1,9},full};
    CHECK(context_from(bc)==context(1));
    std::cout<<"room menu: "<<checks<<" checks passed\n";
}
