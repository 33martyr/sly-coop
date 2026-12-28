#include "peer_lifecycle.hpp"
#include <iostream>
#include <stdexcept>
#include <set>
using namespace slycoop::puppet05469;
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
int main(){
    try{
        const Identity host{222,0,1,7},guest{222,1,2,7},other{222,2,1,7},rejoin{222,1,3,7};
        const Scope scope{host,3,100};
        CHECK(scope.admits(guest,3,100)&&scope.admits(other,3,100));
        CHECK(!scope.admits(host,3,100)&&!scope.admits(guest,4,100)&&!scope.admits(guest,3,101));
        CHECK(!scope.admits({223,1,2,7},3,100)&&!scope.admits({222,1,2,6},3,100));
        AdmissionLedger ledger;ledger.reset(scope);
        CHECK(ledger.accept(scope,guest,guest)&&ledger.contains(guest)&&!ledger.accept(scope,guest,other));
        CHECK(ledger.retire(guest)&&!ledger.contains(guest)&&!ledger.retire(guest)&&!ledger.accept(scope,guest,guest));
        CHECK(ledger.accept(scope,rejoin,rejoin)&&ledger.contains(rejoin)&&!ledger.contains(guest)&&!ledger.accept(scope,guest,guest));
        CHECK(!ledger.retire(guest)&&ledger.retire(rejoin));
        const Scope next_epoch{{222,0,1,8},3,101}; ledger.reset(next_epoch);
        CHECK(!ledger.accept(scope,guest,guest)&&ledger.accept(next_epoch,{222,1,1,8},{222,1,1,8}));
        LocalIds ids;std::set<std::int32_t> occupied{0xF0000,0xF0002};
        auto a=ids.allocate([&](auto v){return occupied.count(v)!=0;});CHECK(a&&*a==0xF0001);occupied.insert(*a);
        auto b=ids.allocate([&](auto v){return occupied.count(v)!=0;});CHECK(b&&*b==0xF0003&&*a!=*b);
        ControlState g,o;g.reset(guest);o.reset(other);
        CHECK(g.observe(guest,{1,127,0,jump})&&g.observe(guest,{2,0,0,0}));
        CHECK(g.observe(guest,{3,-127,10,attack}));
        CHECK(!g.observe(other,{4,0,0,attack})&&!g.observe(guest,{3,0,0,0})&&!g.observe(guest,{4,-128,0,0}));
        CHECK(o.queued()==0&&o.current().held==0);
        auto e=g.take();CHECK(e&&e->pressed==jump&&e->released==0);
        e=g.take();CHECK(e&&e->released==jump&&e->pressed==0);
        e=g.take();CHECK(e&&e->pressed==attack&&g.queued()==0);
        g.reset(rejoin);CHECK(!g.observe(guest,{5,0,0,jump})&&g.current().held==0&&g.queued()==0);
        CHECK(g.observe(rejoin,{1,0,0,jump}));
        for(unsigned i=2;i<=32;i++)CHECK(g.observe(rejoin,{i,0,0,std::uint16_t(i%2?jump:0)}));
        CHECK(g.queued()==32&&!g.observe(rejoin,{33,0,0,jump})&&g.current().sequence==32);
        CHECK(g.take()&&g.observe(rejoin,{33,0,0,jump}));
        RootSample pose{1,1,10,20,30,0.3,75,true,true};CHECK(pose.valid());
        pose.x=std::numeric_limits<double>::quiet_NaN();CHECK(!pose.valid());
        ContactStamp proof{};CHECK(!proof.native_candidate_registered&&!proof.solid_contact_verified);
        std::cout<<"PASS: native puppet session identity/epoch/serial isolation, distinct reserved OIDs, per-peer edge ownership/rejoin/backpressure, bounded root validation and unverified contact defaults.\n";
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
