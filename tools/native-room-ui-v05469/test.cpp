#include "option_channel.hpp"
#include <iostream>
#include <cstdlib>
#include <vector>
#include <utility>
using namespace slycoop::roomui05469;
int checks{};
#define CHECK(...) do{++checks;if(!(__VA_ARGS__)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#__VA_ARGS__<<"\n";std::exit(1);}}while(false)
struct Packet{bool from_host{};std::uint8_t slot{};sb::Bytes bytes;};
struct WireFixture{
    std::vector<Packet> messages;
    std::uint64_t t=10;
    sb::Core h{true,[&](U8 i,std::span<const U8> bytes){messages.push_back({true,i,sb::Bytes(bytes.begin(),bytes.end())});return true;},[](U8,bool){}};
    sb::Core g{false,[&](U8,std::span<const U8> bytes){messages.push_back({false,1,sb::Bytes(bytes.begin(),bytes.end())});return true;},[](U8,bool){}};
    void pump(){
        for(unsigned n=0;!messages.empty()&&n<20;n++){
            auto copy=std::exchange(messages,{});
            for(auto& p:copy)if(p.from_host)g.ingest(0,p.bytes,t);else h.ingest(p.slot,p.bytes,t);
        }
        CHECK(messages.empty());
    }
    void tick(){t+=250;h.tick(t);g.tick(t);pump();}
};
void down(Panel& p,unsigned n=1){while(n--)p.input({.down=true});}
void up(Panel& p,unsigned n=1){while(n--)p.input({.up=true});}
void choose(Panel& p){p.input({.choose=true});}
void back(Panel& p){p.input({.back=true});}
void type(Panel& p,std::string_view s){for(char c:s)p.input({.typed=c});}
void enter_code(Panel& p,std::string_view code){
    p.show(true);choose(p);CHECK(p.editing());type(p,code);p.input({.commit_edit=true});CHECK(!p.editing());
}
bool contains(const View& v,std::string_view text){
    for(auto& s:v.facts)if(s.find(text)!=std::string::npos)return true;
    for(auto& r:v.rows)if(r.label.find(text)!=std::string::npos)return true;
    return v.error.find(text)!=std::string::npos||v.hint.find(text)!=std::string::npos;
}
int main(){
    Panel h,g;CHECK(!h.visible());CHECK(!h.take_command());h.input({.choose=true});CHECK(!h.editing());
    h.input({.toggle=true});CHECK(h.visible());CHECK(contains(h.view(),"Offline"));
    choose(h);CHECK(h.editing());type(h,"Bad!& Code"); // only ASCII alnum/hyphen accepted
    back(h);CHECK(!h.editing()&&contains(h.view(),"(enter code)"));
    choose(h);type(h,"Paris-");h.input({.add_palette=true}); // A
    h.input({.right=true});h.input({.add_palette=true}); // B
    h.input({.erase=true});h.input({.commit_edit=true});CHECK(contains(h.view(),"Paris-A"));
    down(h);choose(h);h.input({.clear=true});type(h,"192.168.1.10");h.input({.commit_edit=true});CHECK(contains(h.view(),"192.168.1.10"));
    down(h,3);CHECK(h.view().selected==4);choose(h);
    CHECK(contains(h.view(),"loopback only")&&!h.take_command());
    up(h,3);choose(h);h.input({.clear=true});type(h,"127.0.0.1");h.input({.commit_edit=true});
    down(h);choose(h);h.input({.clear=true});type(h,"999999");h.input({.commit_edit=true});
    down(h,2);choose(h);CHECK(contains(h.view(),"port from 0 to 65535"));CHECK(!h.take_command());
    up(h,2);choose(h);h.input({.clear=true});type(h,"0");h.input({.commit_edit=true});
    down(h,2);choose(h);
    auto hc=h.take_command();CHECK(hc&&hc->kind==Command::Kind::transport&&hc->transport);
    CHECK(hc->transport->task==lb::Task::start_host&&hc->transport->code=="Paris-A"&&hc->transport->port==0);
    CHECK(contains(h.view(),"Waiting for SessionBus admission")&&!h.model().room());
    h.show(false);CHECK(!h.visible()&&!h.take_command());
    auto ticket=hc->transport->ticket;
    CHECK(!h.observe_bus(ticket+1,true,{},12345));CHECK(!h.observe_bus(ticket,false,{},0));
    // Guest navigates the same form independently.
    enter_code(g,"Paris-A");down(g,5);choose(g);
    auto gc=g.take_command();CHECK(gc&&gc->transport&&gc->transport->task==lb::Task::start_join);
    CHECK(gc->transport->port==7777);const auto gt=gc->transport->ticket;
    CHECK(contains(g.view(),"Joining room"));
    // Actual admitted Core instances over in-memory packet queues, not sockets.
    WireFixture f;CHECK(f.h.start_host({sb::known_capabilities,0},55,0,f.t));
    CHECK(h.observe_bus(ticket,f.h.ready(),f.h.context(),7777));
    CHECK(h.model().state()==lb::State::hosting&&h.model().count()==1&&h.model().room()->world==0);
    CHECK(contains(h.view(),"Hosting private room")&&contains(h.view(),"127.0.0.1:7777"));
    CHECK(!h.visible());CHECK(h.model().feature(lb::Feature::pvp)==lb::Gate::world_not_ready);
    CHECK(f.g.configure({sb::known_capabilities,0}));f.h.connected(1,f.t);f.g.connected(1,f.t);f.pump();f.tick();
    CHECK(f.h.ready()&&f.g.ready());CHECK(h.observe_bus(ticket,true,f.h.context()));
    CHECK(g.observe_bus(gt,true,f.g.context()));CHECK(h.model().count()==2&&g.model().count()==2);
    CHECK(f.h.set_world(4));f.pump();f.tick();
    CHECK(h.observe_bus(ticket,true,f.h.context()));CHECK(g.observe_bus(gt,true,f.g.context()));
    CHECK(h.model().room()->world==4&&g.model().room()->world==4);
    // Roster from actual bus, own seat marked. Guest cannot emit option requests.
    h.show(true);choose(h);CHECK(contains(h.view(),"Seat 1: Host (you)")&&contains(h.view(),"Seat 2: Player"));
    back(h);down(h);choose(h);CHECK(contains(h.view(),"PvP: Off"));
    g.show(true);choose(g);CHECK(contains(g.view(),"Seat 2: Player (you)"));back(g);down(g);choose(g);
    CHECK(contains(g.view(),"Host only"));down(g);choose(g);CHECK(!g.take_command());
    down(h);choose(h);auto toggle=h.take_command();CHECK(toggle&&toggle->option&&toggle->option->option==lb::Option::pvp);
    CHECK(!h.model().enabled(lb::Option::pvp)&&!g.model().enabled(lb::Option::pvp));
    HostOptions authority;auto frame=authority.commit(h,*toggle->option);CHECK(frame&&decode_options(*frame));
    CHECK(h.model().enabled(lb::Option::pvp)&&!g.model().enabled(lb::Option::pvp));
    CHECK(f.h.broadcast(sb::Channel::lobby,*frame)==1);f.pump();
    auto msgs=f.g.take().messages;CHECK(msgs.size()==1&&receive_options(g,msgs.front()));
    CHECK(g.model().enabled(lb::Option::pvp));
    CHECK(!receive_options(g,msgs.front())); // stale revision
    // Corrupt/synthetic guest/controller messages never change global options.
    auto invalid=msgs.front();invalid.from=f.g.identity();CHECK(!receive_options(g,invalid));
    invalid=msgs.front();invalid.channel=sb::Channel::world;CHECK(!receive_options(g,invalid));
    invalid=msgs.front();invalid.data[12]=0xFF;CHECK(!receive_options(g,invalid));
    invalid=msgs.front();invalid.sequence=0;CHECK(!receive_options(g,invalid));
    for(std::size_t n=0;n<option_frame_bytes;n++)CHECK(!decode_options(std::span(*frame).first(n)));
    auto malformed=*frame;malformed[3]=2;CHECK(!decode_options(malformed));
    CHECK(!encode_options(0,0));CHECK(!encode_options(1,0xF0));
    CHECK(!authority.commit(h,lb::OptionRequest{lb::identity_from(f.g.identity()),4,lb::Option::pvp,false}));
    frame=authority.snapshot(h);CHECK(frame);
    CHECK(f.h.broadcast(sb::Channel::lobby,*frame)==1);f.pump();msgs=f.g.take().messages;
    CHECK(msgs.size()==1&&receive_options(g,msgs.front()));
    back(g);CHECK(g.model().room());down(g,2);choose(g);auto close=g.take_command();
    CHECK(close&&close->transport&&close->transport->task==lb::Task::stop&&close->transport->session==55);
    CHECK(g.model().state()==lb::State::leaving&&!g.model().room());
    CHECK(!g.closed(gt));CHECK(g.closed(close->transport->ticket)&&g.model().state()==lb::State::offline);
    // Loss/failed admission/cancel are tied to the previous actual ticket.
    CHECK(h.observe_bus(ticket,false,{},0));CHECK(contains(h.view(),"Host connection lost"));
    CHECK(!h.model().room()&&!h.model().enabled(lb::Option::pvp));
    Panel fail;enter_code(fail,"ABCD");down(fail,5);choose(fail);auto req=fail.take_command();CHECK(req&&req->transport);
    CHECK(!fail.admission_rejected(req->transport->ticket+1,sb::RejectReason::full));
    CHECK(fail.admission_rejected(req->transport->ticket,sb::RejectReason::full));
    CHECK(contains(fail.view(),"Room is full"));
    down(fail,5);choose(fail);req=fail.take_command();CHECK(req&&req->transport);
    choose(fail);auto can=fail.take_command();CHECK(can&&can->transport&&can->transport->task==lb::Task::cancel_pending);
    CHECK(!fail.observe_bus(req->transport->ticket,true,f.g.context()));
    CHECK(fail.closed(can->transport->ticket));
    // Trusted private-LAN capability must be explicitly available+opted in.
    Panel lan({true});enter_code(lan,"abcd");down(lan);choose(lan);
    lan.input({.clear=true});type(lan,"192.168.5.7");lan.input({.commit_edit=true});
    down(lan,3);choose(lan);CHECK(!lan.take_command());CHECK(contains(lan.view(),"trusted LAN address"));
    up(lan);choose(lan);CHECK(contains(lan.view(),"LAN: On"));down(lan);choose(lan);
    auto li=lan.take_command();CHECK(li&&li->transport&&li->transport->lan_opt_in&&li->transport->address=="192.168.5.7");
    // Pure local-only input fence: never touches a second player's sample.
    InputFence fence;LocalInput own{0x0001,{0.8f,0.f,0.f,-0.5f}},other{0xFFFF,{1,1,1,1}};
    auto masked=fence.filter(own,true);CHECK(masked.buttons==0&&masked.sticks[0]==0&&masked.sticks[3]==0);
    CHECK(other.buttons==0xFFFF&&other.sticks[0]==1);
    auto released=fence.filter(own,false);CHECK(released.buttons==0&&released.sticks[0]==0);
    released=fence.filter({0,{0,0,0,0}},false);CHECK(released.buttons==0);
    released=fence.filter(own,false);CHECK(released.buttons==1&&released.sticks[0]==0.8f);
    std::cout<<"room panel / options / local-input seam: "<<checks<<" checks passed\n";
}
