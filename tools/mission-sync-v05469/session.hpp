#pragma once
#include "native.hpp"
#include "net_transport.hpp"
#include <chrono>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

namespace slycoop::mission05469 {
class Session {
    using Host=slycoop::net::Host;using Client=slycoop::net::Client;using Kind=slycoop::net::Kind;
    std::unique_ptr<Host> host_;std::unique_ptr<Client> client_;
    static U64 ms(){return static_cast<U64>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
    static U64 mark(){const auto n=static_cast<U64>(std::chrono::steady_clock::now().time_since_epoch().count());return n?n:1;}
    Authority h_{mark()};Guest g_;
    std::optional<Sample> prev_;U64 lastHello_{},lastWitness_{},lastAck_{},lastApply_{};unsigned frames_{};
    bool wasConnected_{};
    static std::string get(const char* k){const char* v=std::getenv(k);return v?v:"";}
    static void report(const char* msg){std::fprintf(stderr,"[Mission SCM1] %s\n",msg);}
    static constexpr std::array<std::uint8_t,4> standby{'S','C','M','-'};
    static bool isStandby(const Bytes& b){return b.size()==4&&std::equal(b.begin(),b.end(),standby.begin());}
public:
    Session(){
        if(get("S2COOP_MISSION")!="1")return;
        auto role=get("S2COOP_ROLE"),room=get("S2COOP_ROOM"),ip=get("S2COOP_ADDRESS"),port=get("S2COOP_MPORT");
        // Always bind a single literal address. The optional trusted-LAN flag never
        // changes a firewall, router, DNS or public listener. Slot IDs stay local to THIS channel.
        if(ip.empty())ip="127.0.0.1";
        if(!private_endpoint(ip,get("S2COOP_MISSION_LAN")=="1")||room.empty()){report("disabled: explicit loopback or opted-in private LAN room/address required");return;}
        const unsigned n=port_number(port);
        const auto ps=get("S2COOP_PORT"),ws=get("S2COOP_WORLD_PORT");
        const unsigned base=ps.empty()?42642U:port_number(ps),world=ws.empty()?(base<65535?base+1U:0U):port_number(ws);
        if(!base||!n||n==base||(!ws.empty()&&!world)||(get("S2COOP_WORLD_SYNC")=="1"&&n==world)){report("disabled: invalid or conflicting mission port");return;}
        if(role=="host"){auto h=std::make_unique<Host>();if(h->listen(room,ip,static_cast<std::uint16_t>(n)))host_=std::move(h);}
        if(role=="guest"){auto g=std::make_unique<Client>();if(g->connect(room,ip,static_cast<std::uint16_t>(n)))client_=std::move(g);}
        if(host_||client_)report(ip=="127.0.0.1"?"enabled: read-only EU 2.01 Paris / Satellite Sabotage, loopback test":"enabled: read-only EU 2.01 Paris / Satellite Sabotage, explicitly selected trusted LAN");else report("disabled: mission transport could not open");
    }
    void step(SW* sw){
        if(!host_&&!client_)return;
        if(++frames_%3)return;
        auto v=inspect(sw);std::optional<Sample> s;if(v)s=v->state;
        const U64 t=ms();
        if(s&&(!prev_||*prev_!=*s))std::fprintf(stderr,"[Mission SCM1] native job=1760 dishes=%u/3 task=%u checkpoint=%u nativeComplete=%d baseline=%llu anchors=%d%d%d\n",unsigned(s->stage),unsigned(s->current),unsigned(s->checkpoint),int(s->done),static_cast<unsigned long long>(s->baseline),int(v->anchors[0].has_value()),int(v->anchors[1].has_value()),int(v->anchors[2].has_value()));
        if(s&&(!prev_||*prev_!=*s)&&s->stage<3&&get("S2COOP_MTRACE")=="1"){
            if(auto a=v->anchors[s->stage])std::fprintf(stderr,"[Mission SCM1 trace] available dish %u at %.1f %.1f %.1f\n",unsigned(s->stage+1),a->x,a->y,a->z);
        }
        if(!s&&prev_)report("native scope left; paused");
        if(host_){
            const bool invalidate=prev_&&(!s||s->serial!=prev_->serial||s->baseline!=prev_->baseline||s->stage<prev_->stage||(prev_->done&&!s->done));
            const bool changed=h_.update(s);
            if(invalidate)host_->broadcast(standby);
            std::optional<std::uint8_t> authorized;
            for(const auto& e:host_->poll()){
                if(e.kind==Kind::joined||e.kind==Kind::left){h_.leave(e.peer); continue;}
                if(e.kind!=Kind::message)continue;
                auto m=decode(e.data);if(!m)continue;
                if(m->type==Type::hello){if(auto r=h_.hello(e.peer,*m))host_->send(e.peer,encode(*r));}
                else if(m->type==Type::witness)h_.witness(e.peer,*m,t);
                else if(m->type==Type::claim&&!authorized&&v&&m->stage>=1&&m->stage<=3)authorized=h_.claim(e.peer,*m,t,v->anchors[m->stage-1]);
            }
            if(changed||t-lastAck_>=350){for(unsigned slot=1;slot<8;++slot)if(auto r=h_.now(slot))host_->send(static_cast<std::uint8_t>(slot),encode(*r));lastAck_=t;}
            if(authorized&&s&&apply(sw,*s,*authorized))std::fprintf(stderr,"[Mission SCM1] host requested locally available dish %u after guest witness\n",unsigned(*authorized));
        }else{
            g_.update(s);
            for(const auto& e:client_->poll()){
                if(e.kind==Kind::joined){report("guest joined mission channel");continue;}
                if(e.kind==Kind::rejected||e.kind==Kind::disconnected){g_.disconnected();continue;}
                if(e.kind!=Kind::message||e.peer!=0)continue;
                if(isStandby(e.data)){g_.disconnected();continue;}
                auto m=decode(e.data);if(!m||m->type!=Type::snapshot)continue;
                // Same revision heartbeats renew freshness but cannot replace data.
                auto cur=g_.latest();bool same=cur&&cur->token==m->token&&cur->session==m->session&&cur->epoch==m->epoch&&cur->rev==m->rev&&cur->baseline==m->baseline&&cur->stage==m->stage&&cur->current==m->current&&cur->checkpoint==m->checkpoint&&cur->done==m->done;
                if(g_.receive(e.peer,*m)){lastAck_=t;std::fprintf(stderr,"[Mission SCM1] accepted host epoch=%u rev=%u dishes=%u\n",unsigned(m->epoch),unsigned(m->rev),unsigned(m->stage));}
                else if(same)lastAck_=t;
            }
            bool connected=client_->connected();
            if(connected&&!wasConnected_)lastHello_=0;
            if(!connected)g_.disconnected();
            if(connected&&t-lastHello_>=250){if(auto p=g_.hello())client_->send(encode(*p));lastHello_=t;}
            if(connected&&g_.latest()&&t-lastAck_>1500)g_.disconnected();
            if(connected&&v&&g_.latest()){
                if(t-lastWitness_>=75&&v->player){if(auto w=g_.witness(*v->player))client_->send(encode(*w));lastWitness_=t;}
                if(auto m=g_.claim())client_->send(encode(*m));
                if(t-lastApply_>=250)if(auto target=g_.catchup()){
                    lastApply_=t;if(apply(sw,*s,*target))std::fprintf(stderr,"[Mission SCM1] guest requested locally available dish %u from host snapshot\n",unsigned(*target));
                }
            }
            wasConnected_=connected;
        }
        prev_=s;
    }
};
} // namespace slycoop::mission05469
