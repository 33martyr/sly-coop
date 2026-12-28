#include "wire.hpp"
#include <iostream>
#include <cstdlib>
using namespace slycoop::editor05469;
namespace w=slycoop::editor05469::wire;
namespace sb=slycoop::bus05469;
int checks{};
#define CHECK(...) do{++checks;if(!(__VA_ARGS__)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#__VA_ARGS__<<"\n";std::exit(1);}}while(false)
constexpr Bounds bounds{{-20000,-20000,-20000},{20000,20000,20000}};
constexpr std::array assets{Asset{1,Kind::prop,101,true,false,false},Asset{2,Kind::portal,102,true,false,false}};
constexpr Scope origin{70,5,9};constexpr PeerRef host{0,1},guest{1,2};
sb::Message message(PeerRef p,Scope scope,U64 serial,w::Bytes bytes){
    return {{scope.session,p.slot,p.generation,scope.epoch},scope.world,sb::Channel::objects,serial,std::move(bytes)};
}
PropSpec spec(U16 asset=1){PropSpec s{};s.asset=asset;return s;}
int main(){
    Catalog cat(assets);Host h;CHECK(h.begin(origin,1,bounds));CHECK(h.join(guest));CHECK(h.permit(guest,true));
    auto p=spec();p.position={-12000,5000,0};p.yaw=65535;p.scale=5000;
    Request r{origin,1,Action::create,0,0,p};
    auto frame=w::encode_request(r);CHECK(frame&&frame->size()==w::request_bytes&&w::family(*frame));
    auto m=message(guest,origin,22,*frame);auto req=w::read_request(m);
    CHECK(req&&req->source==guest&&req->request.scope==origin&&req->request.sequence==22&&req->request.spec==p);
    auto created=h.apply(req->source,req->request,cat);CHECK(created.result==Result::applied);
    CHECK(h.apply(req->source,req->request,cat).result==Result::duplicate);
    CHECK(!w::read_request(message(host,origin,1,*frame)));
    auto bad=m;bad.channel=sb::Channel::mission;CHECK(!w::read_request(bad));
    bad=m;bad.from.generation=0;CHECK(!w::read_request(bad));bad=m;bad.sequence=0;CHECK(!w::read_request(bad));
    for(std::size_t n=0;n<frame->size();n++){bad=m;bad.data.resize(n);CHECK(!w::read_request(bad));}
    bad=m;bad.data.push_back(0);CHECK(!w::read_request(bad));
    bad=m;bad.data[3]=9;CHECK(!w::read_request(bad));
    bad=m;bad.data[5]=0;CHECK(!w::read_request(bad));
    r.action=Action::modify;r.id=created.id;r.expected_version=1;r.spec.asset=1;
    frame=w::encode_request(r);CHECK(frame);
    req=w::read_request(message(guest,origin,23,*frame));CHECK(req&&req->request.expected_version==1);
    CHECK(h.apply(req->source,req->request,cat).result==Result::applied);
    r.action=Action::erase;r.expected_version=2;r.spec={};frame=w::encode_request(r);CHECK(frame);
    req=w::read_request(message(guest,origin,24,*frame));CHECK(req);
    CHECK(h.apply(req->source,req->request,cat).result==Result::applied);
    r.spec.asset=1;CHECK(!w::encode_request(r));r.spec={};r.expected_version=0;CHECK(!w::encode_request(r));
    // Full 256 prop snapshot fits exactly two bounded frames. Each prop's
    // object ID differs from any raw game OID.
    std::array<PropSpec,max_props> layout{};for(auto& x:layout)x=spec();
    layout[0]=spec(2);layout[0].portal_slot=1;layout[255]=spec(2);layout[255].portal_slot=2;
    CHECK(h.replace_layout(layout,cat));const auto s=*h.snapshot();CHECK(s.count==max_props);
    auto b0=w::encode_page(s,0,cat,bounds), b1=w::encode_page(s,1,cat,bounds);
    CHECK(b0&&b1&&b0->size()==w::max_page_bytes&&b1->size()==w::max_page_bytes&&b0->size()<=sb::max_data);
    CHECK(!w::encode_page(s,2,cat,bounds));
    auto f0=message(host,origin,10,*b0), f1=message(host,origin,11,*b1);
    auto a=w::read_page(f0,cat,bounds),b=w::read_page(f1,cat,bounds);
    CHECK(a&&b&&a->page.total==max_props&&b->page.page==1&&b->page.count==128);
    CHECK(!w::read_page(message(guest,origin,1,*b0),cat,bounds));
    CHECK(!w::read_page(message(host,origin,0,*b0),cat,bounds));
    bad=f0;bad.channel=sb::Channel::lobby;CHECK(!w::read_page(bad,cat,bounds));
    bad=f0;bad.data[3]=8;CHECK(!w::read_page(bad,cat,bounds));
    bad=f0;bad.data.push_back(0);CHECK(!w::read_page(bad,cat,bounds));
    bad=f0;bad.data.pop_back();CHECK(!w::read_page(bad,cat,bounds));
    bad=f0;bad.data[15]=2;CHECK(!w::read_page(bad,cat,bounds));
    bad=f0;bad.data[13]=2;CHECK(!w::read_page(bad,cat,bounds)); // total exceeds max
    bad=f0;bad.data[16]=0xFF;CHECK(!w::read_page(bad,cat,bounds));
    w::Assembler assemble;CHECK(assemble.bind(origin,1));
    CHECK(assemble.accept(*b,cat,bounds)==w::Assembly::partial&&!assemble.latest());
    CHECK(assemble.accept(*b,cat,bounds)==w::Assembly::duplicate);
    auto tampered=*b;tampered.page.props[0].spec.yaw++;
    CHECK(assemble.accept(tampered,cat,bounds)==w::Assembly::conflict);
    CHECK(assemble.accept(*a,cat,bounds)==w::Assembly::complete);
    CHECK(assemble.latest()&&assemble.latest()->count==max_props&&assemble.latest()->objects[255]==s.objects[255]);
    CHECK(assemble.accept(*a,cat,bounds)==w::Assembly::stale);
    // New revision can supersede incomplete old pages. Cross-page portal/ID
    // conflicts must fail atomically, retaining latest previous snapshot.
    auto c=*a,d=*b;c.page.revision++;d.page.revision++;
    d.page.props[127].spec.portal_slot=1;
    CHECK(assemble.accept(c,cat,bounds)==w::Assembly::partial);
    CHECK(assemble.accept(d,cat,bounds)==w::Assembly::invalid);
    CHECK(assemble.latest()->revision==s.revision);
    CHECK(assemble.accept(c,cat,bounds)==w::Assembly::stale);
    c=*a;d=*b;c.page.revision+=2;d.page.revision+=2;
    d.page.props[0].id=c.page.props[127].id;
    CHECK(assemble.accept(c,cat,bounds)==w::Assembly::partial);
    CHECK(assemble.accept(d,cat,bounds)==w::Assembly::invalid);
    CHECK(assemble.latest()->revision==s.revision);
    c=*a;d=*b;c.page.revision+=3;d.page.revision+=3;
    CHECK(assemble.accept(c,cat,bounds)==w::Assembly::partial);
    auto future=c;future.page.revision++;
    CHECK(assemble.accept(future,cat,bounds)==w::Assembly::partial);
    CHECK(assemble.accept(d,cat,bounds)==w::Assembly::stale);
    d.page.revision=future.page.revision;CHECK(assemble.accept(d,cat,bounds)==w::Assembly::complete);
    CHECK(assemble.latest()->revision==future.page.revision);
    Scope next=origin;next.epoch++;CHECK(assemble.bind(next,1)&&!assemble.latest());
    CHECK(assemble.accept(*a,cat,bounds)==w::Assembly::invalid);
    CHECK(!assemble.bind(origin,1));CHECK(!assemble.bind(next,2));
    Snapshot empty{};empty.scope=next;empty.revision=1;auto e=w::encode_page(empty,0,cat,bounds);
    CHECK(e&&e->size()==w::page_header);CHECK(!w::encode_page(empty,1,cat,bounds));
    auto ep=w::read_page(message(host,next,1,*e),cat,bounds);
    CHECK(ep&&assemble.accept(*ep,cat,bounds)==w::Assembly::complete&&assemble.latest()->count==0);
    CHECK(!w::read_page(message(host,next,1,*e),cat,Bounds{}));
    assemble.disconnect();CHECK(!assemble.latest());CHECK(assemble.accept(*ep,cat,bounds)==w::Assembly::invalid);
    std::cout<<"SED1 codec and atomic pages: "<<checks<<" checks passed\n";
}
