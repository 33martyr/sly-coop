#include "editor.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::editor05469;
namespace{
int checks{};
#define CHECK(...) do{++checks;if(!(__VA_ARGS__)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#__VA_ARGS__<<"\n";std::exit(1);}}while(false)
constexpr Bounds bounds{{-100000,-100000,-100000},{100000,100000,100000}};
constexpr std::array assets{
    Asset{1,Kind::prop,101,true,false,false},
    Asset{2,Kind::platform,202,true,true,false},
    Asset{3,Kind::light,303,true,false,true},
    Asset{4,Kind::portal,404,true,false,false},
    Asset{5,Kind::prop,505,false,false,false}
};
constexpr PeerRef host{0,1},guest{1,1},guest2{2,1};
constexpr Scope origin{70,5,9};
PropSpec spec(U16 asset=1){PropSpec p{};p.asset=asset;return p;}
Request create(Scope c,U64 s,PropSpec p){return {c,s,Action::create,0,0,p};}
Request modify(Scope c,U64 s,U32 id,U32 v,PropSpec p){return {c,s,Action::modify,id,v,p};}
Request erase(Scope c,U64 s,U32 id,U32 v){return {c,s,Action::erase,id,v,{}};}
}
int main(){
    Catalog cat(assets);
    CHECK(bounds.valid()&&bounds.contains({0,0,0}));
    CHECK(!Bounds{{0,0,0},{0,1,1}}.valid());
    CHECK(!bounds.contains({100001,0,0}));CHECK(bounds.contains({-100000,100000,0}));
    CHECK(cat.valid(spec(),bounds));CHECK(!cat.valid(spec(0),bounds));CHECK(!cat.valid(spec(99),bounds));
    auto p=spec();p.scale=200;CHECK(cat.valid(p,bounds));p.scale=5000;CHECK(cat.valid(p,bounds));p.scale=199;CHECK(!cat.valid(p,bounds));p.scale=5001;CHECK(!cat.valid(p,bounds));
    p=spec();p.bounce=2000;CHECK(!cat.valid(p,bounds));p=spec(2);p.bounce=250;CHECK(cat.valid(p,bounds));p.bounce=4000;CHECK(cat.valid(p,bounds));p.bounce=249;CHECK(!cat.valid(p,bounds));p.bounce=4001;CHECK(!cat.valid(p,bounds));
    p=spec(3);p.light={10,20,30,255};CHECK(cat.valid(p,bounds));
    p.light={10,20,30,0};CHECK(!cat.valid(p,bounds));p.light={};CHECK(cat.valid(p,bounds));
    p=spec(1);p.light={1,2,3,1};CHECK(!cat.valid(p,bounds));
    p=spec(5);p.scale=1200;CHECK(!cat.valid(p,bounds));
    p=spec(1);p.portal_slot=1;CHECK(!cat.valid(p,bounds));p=spec(4);CHECK(!cat.valid(p,bounds));
    p.portal_slot=64;CHECK(cat.valid(p,bounds));p.portal_slot=65;CHECK(!cat.valid(p,bounds));
    constexpr std::array duplicate{assets[0],assets[0]};CHECK(!Catalog(duplicate).find(1));
    constexpr std::array malformed{Asset{6,Kind::prop,12,false,true,false},Asset{7,Kind::portal,12,false,false,true},
        Asset{8,Kind::light,0,true,false,true}};
    CHECK(!Catalog(malformed).find(6));CHECK(!Catalog(malformed).find(7));CHECK(!Catalog(malformed).find(8));

    Host g;CHECK(!g.snapshot());CHECK(!g.join(host));
    CHECK(!g.begin({},1,bounds));CHECK(!g.begin(origin,0,bounds));CHECK(g.begin(origin,1,bounds));
    CHECK(g.snapshot()&&valid_snapshot(*g.snapshot(),cat,bounds)&&g.snapshot()->count==0);
    CHECK(!g.begin(origin,1,bounds));CHECK(!g.join(host));CHECK(!g.join({8,1}));CHECK(!g.join({1,0}));
    CHECK(g.join(guest));CHECK(g.join(guest2));CHECK(!g.join({1,2}));
    CHECK(g.apply(guest,create(origin,1,spec()),cat).result==Result::forbidden);
    CHECK(g.permit(guest,true));CHECK(!g.permit(host,false));
    CHECK(g.apply(guest,create(origin,1,spec()),cat).result==Result::duplicate);
    auto old_scope=origin;old_scope.epoch--;
    CHECK(g.apply(guest,create(old_scope,2,spec()),cat).result==Result::stale_scope);
    CHECK(g.apply({1,2},create(origin,2,spec()),cat).result==Result::not_admitted);
    CHECK(g.apply(guest,create(origin,0,spec()),cat).result==Result::duplicate);
    p=spec(99);CHECK(g.apply(guest,create(origin,2,p),cat).result==Result::unavailable);
    auto a=g.apply(guest,create(origin,3,spec()),cat);CHECK(a.result==Result::applied&&a.id==1&&a.version==1);
    CHECK(g.snapshot()->count==1&&g.snapshot()->revision==2);
    auto x=modify(origin,4,a.id,2,spec());CHECK(g.apply(guest,x,cat).result==Result::conflict);
    p=spec(2);p.position={123,456,789};p.bounce=2500;p.scale=3000;
    auto b=g.apply(host,modify(origin,1,a.id,1,p),cat);CHECK(b.result==Result::applied&&b.version==2);
    CHECK(g.apply(guest,modify(origin,5,a.id,1,spec()),cat).result==Result::conflict);
    CHECK(g.snapshot()->objects[0].spec==p);
    p=spec(4);p.portal_slot=1;p.position={10,20,30};auto portal_a=g.apply(host,create(origin,2,p),cat);CHECK(portal_a.result==Result::applied);
    CHECK(g.apply(guest,create(origin,6,p),cat).result==Result::portal_conflict);
    CHECK(!g.pair_hint(origin,portal_a.id,cat));
    p.portal_slot=2;p.position={-20,50,100};p.yaw=20;
    auto portal_b=g.apply(host,create(origin,3,p),cat);CHECK(portal_b.result==Result::applied);
    auto hint=g.pair_hint(origin,portal_a.id,cat);CHECK(hint&&hint->source==portal_a.id&&hint->target==portal_b.id&&hint->position==p.position&&hint->yaw==20);
    CHECK(g.pair_hint(origin,portal_b.id,cat)->target==portal_a.id);
    CHECK(g.authorize(guest,origin,*hint,cat,true,true,true));
    CHECK(!g.authorize(guest,origin,*hint,cat,false,true,true));
    CHECK(!g.authorize(guest,origin,*hint,cat,true,false,true));
    CHECK(!g.authorize(guest,origin,*hint,cat,true,true,false));
    CHECK(!g.authorize({1,2},origin,*hint,cat,true,true,true));
    CHECK(!g.authorize(guest,old_scope,*hint,cat,true,true,true));
    auto tampered=*hint;tampered.position.x++;CHECK(!g.authorize(guest,origin,tampered,cat,true,true,true));
    p.position.x+=10;
    auto move=g.apply(host,modify(origin,4,portal_b.id,1,p),cat);CHECK(move.result==Result::applied);
    CHECK(!g.authorize(guest,origin,*hint,cat,true,true,true));
    hint=g.pair_hint(origin,portal_a.id,cat);CHECK(hint&&g.authorize(guest,origin,*hint,cat,true,true,true));
    auto bad_delete=erase(origin,7,portal_b.id,2);bad_delete.spec.asset=1;
    CHECK(g.apply(guest,bad_delete,cat).result==Result::malformed);
    CHECK(g.apply(guest,erase(origin,8,portal_b.id,1),cat).result==Result::conflict);
    CHECK(g.apply(guest,erase(origin,9,portal_b.id,2),cat).result==Result::applied);
    CHECK(!g.pair_hint(origin,portal_a.id,cat));
    CHECK(g.apply(host,erase(origin,5,portal_a.id,1),cat).result==Result::applied);
    CHECK(g.snapshot()->count==1&&valid_snapshot(*g.snapshot(),cat,bounds));
    CHECK(g.join({3,1}));CHECK(g.apply({3,1},create(origin,1,spec()),cat).result==Result::forbidden);
    CHECK(g.leave(guest));CHECK(!g.permit(guest,true));CHECK(!g.join(guest));CHECK(g.join({1,2}));
    CHECK(g.apply(guest,create(origin,10,spec()),cat).result==Result::not_admitted);
    CHECK(g.apply({1,2},create(origin,1,spec()),cat).result==Result::forbidden);
    CHECK(g.permit({1,2},true));
    auto n=g.apply({1,2},create(origin,2,spec()),cat);CHECK(n.result==Result::applied&&n.id>portal_b.id);

    // Independent layout replacement is atomic and issues fresh IDs.
    const std::array valid_layout{spec(1),spec(2),spec(3)};
    auto bad_layout=valid_layout;bad_layout[1].position.x=100001;
    const auto revision=g.snapshot()->revision;
    CHECK(!g.replace_layout(bad_layout,cat));CHECK(g.snapshot()->revision==revision&&g.snapshot()->count==2);
    auto q=spec(4);q.portal_slot=3;std::array duplicate_portals{q,q};
    CHECK(!g.replace_layout(duplicate_portals,cat));CHECK(g.snapshot()->revision==revision);
    CHECK(g.replace_layout(valid_layout,cat));CHECK(g.snapshot()->count==3&&g.snapshot()->objects[0].id>n.id);
    CHECK(valid_snapshot(*g.snapshot(),cat,bounds));
    auto layout=g.export_layout();CHECK(layout[0]==valid_layout[0]&&layout[2]==valid_layout[2]);
    CHECK(layout[3]==PropSpec{});
    // Authoritative full-state replica: late join receives only current,
    // validated props; wrong source/scope/revision/unknown assets rejected.
    Replica r;CHECK(!r.bind({},1));CHECK(r.bind(origin,1));
    auto snap=*g.snapshot();
    CHECK(!r.accept(guest,snap,cat,bounds));CHECK(!r.accept({0,2},snap,cat,bounds));
    CHECK(r.accept(host,snap,cat,bounds));CHECK(r.latest()&&r.latest()->count==3);
    CHECK(!r.accept(host,snap,cat,bounds));auto corrupted=snap;corrupted.revision++;
    corrupted.objects[1].id=corrupted.objects[0].id;CHECK(!r.accept(host,corrupted,cat,bounds));
    corrupted=snap;corrupted.revision++;corrupted.objects[0].spec.asset=99;CHECK(!r.accept(host,corrupted,cat,bounds));
    corrupted=snap;corrupted.revision++;corrupted.objects[5]=corrupted.objects[0];CHECK(!r.accept(host,corrupted,cat,bounds));
    corrupted=snap;corrupted.revision++;corrupted.count=max_props+1;CHECK(!r.accept(host,corrupted,cat,bounds));
    CHECK(r.latest()->revision==snap.revision);
    // Capacity and clean layout reset; never reuse an ID within this scope.
    std::array<PropSpec,max_props> many{};for(auto& it:many)it=spec();
    CHECK(g.replace_layout(many,cat)&&g.snapshot()->count==max_props);
    CHECK(g.apply(host,create(origin,6,spec()),cat).result==Result::full);
    CHECK(valid_snapshot(*g.snapshot(),cat,bounds));
    CHECK(g.replace_layout({},cat)&&g.snapshot()->count==0);
    CHECK(g.apply(host,create(origin,7,spec()),cat).result==Result::applied);
    const auto before_epoch=*g.snapshot();
    Scope advanced=origin;advanced.epoch++;advanced.world++;
    CHECK(!g.begin(advanced,2,bounds));CHECK(g.begin(advanced,1,bounds));
    CHECK(g.snapshot()->count==0);CHECK(g.apply(host,create(origin,8,spec()),cat).result==Result::stale_scope);
    CHECK(g.apply({1,2},create(advanced,1,spec()),cat).result==Result::forbidden);
    CHECK(g.apply(host,create(advanced,1,spec()),cat).result==Result::applied);
    CHECK(r.bind(advanced,1)&&!r.latest());CHECK(!r.accept(host,before_epoch,cat,bounds));
    CHECK(r.accept(host,*g.snapshot(),cat,bounds));
    CHECK(!r.bind(origin,1));CHECK(!r.bind(advanced,2));
    CHECK(g.leave(host)&&!g.snapshot());CHECK(!g.begin(advanced,2,bounds));
    CHECK(!g.apply({0,2},create(advanced,2,spec()),cat).id);
    r.disconnect();CHECK(!r.latest());CHECK(!r.accept(host,snap,cat,bounds));
    std::cout<<"editor state: "<<checks<<" checks passed\n";
}
