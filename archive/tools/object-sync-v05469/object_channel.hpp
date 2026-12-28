#pragma once
#include "object_state.hpp"
#include "net_transport.hpp"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>

namespace opensly::objects {
using Clock=std::chrono::steady_clock;
inline unsigned port(std::string_view s){
    unsigned n=0;if(s.empty())return 0;auto p=std::from_chars(s.data(),s.data()+s.size(),n);
    return p.ec==std::errc{}&&p.ptr==s.data()+s.size()&&n&&n<=65535?n:0;
}
inline bool endpoint(std::string_view ip,bool lan){
    if(ip=="127.0.0.1")return true;if(!lan)return false;
    std::array<unsigned,4> v{};
    for(std::size_t i=0;i<4;i++){auto next=ip.find('.');if((i==3)!=(next==std::string_view::npos))return false;
        auto t=ip.substr(0,next);if(t.empty()||(t.size()>1&&t.front()=='0'))return false;
        auto p=std::from_chars(t.data(),t.data()+t.size(),v[i]);if(p.ec!=std::errc{}||p.ptr!=t.data()+t.size()||v[i]>255)return false;
        if(i<3)ip.remove_prefix(next+1);
    }
    return v[3]!=0&&v[3]!=255&&(v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168));
}
inline std::string get_env(const char* key){const char* q=std::getenv(key);return q?q:"";}
struct Config{
    std::string role,room,address;unsigned port{};
    bool enabled{},lan{},trace{};
    static Config local(){
        Config c;c.enabled=get_env("S2COOP_OBJECT_SYNC")=="1";c.lan=get_env("S2COOP_OBJECT_LAN")=="1";c.trace=get_env("S2COOP_OBJECT_TRACE")=="1";
        c.role=get_env("S2COOP_ROLE");c.room=get_env("S2COOP_ROOM");c.address=get_env("S2COOP_ADDRESS");if(c.address.empty())c.address="127.0.0.1";
        c.port=objects::port(get_env("S2COOP_OBJECT_PORT"));return c;
    }
    bool valid()const{
        if(!enabled||(role!="host"&&role!="guest")||port<1||port>65535||!endpoint(address,lan)||room.size()<4||room.size()>32)return false;
        return std::all_of(room.begin(),room.end(),[](unsigned char v){return v=='-'||(v>='0'&&v<='9')||(v>='a'&&v<='z')||(v>='A'&&v<='Z');});
    }
    bool distinct() const{
        const auto m=get_env("S2COOP_PORT");unsigned main=m.empty()?42642:objects::port(m);
        if(!main||main==port)return false;
        const auto w=get_env("S2COOP_WORLD_PORT");unsigned clue=w.empty()?(main<65535?main+1:0):objects::port(w);
        if(clue&&(get_env("S2COOP_WORLD_SYNC")=="1"||!w.empty())&&clue==port)return false;
        for(auto key:{"S2COOP_MPORT","S2COOP_MOTOR_PORT"}){auto s=get_env(key);if(!s.empty()&&objects::port(s)==port)return false;}
        return true;
    }
};
class Channel {
    using Host=slycoop::net::Host;using Guest=slycoop::net::Client;
    std::unique_ptr<Host> h_;std::unique_ptr<Guest> g_;
    Config cfg_;Replica replica_;Clock::time_point retry_{},seen_{},lastBroadcast_{};bool attempted_{},reject_{},fresh_{};
public:
    bool open(Config cfg){cfg_=std::move(cfg);if(!cfg_.valid()||!cfg_.distinct())return false;
        if(cfg_.role=="host"){auto h=std::make_unique<Host>();if(!h->listen(cfg_.room,cfg_.address,U16(cfg_.port)))return false;h_=std::move(h);}
        else g_=std::make_unique<Guest>();
        return true;
    }
    bool host()const{return bool(h_);}
    bool guest()const{return bool(g_);}
    bool ready()const{return host()||guest();}
    const Replica& replica()const{return replica_;}
    void poll(std::optional<Snapshot> snapshot,bool broadcast,bool active,Clock::time_point now=Clock::now()){
        fresh_=false;
        if(h_){
            bool join=false;for(const auto& e:h_->poll())if(e.kind==slycoop::net::Kind::joined)join=true;
            // Host never accepts state/commands from this sidecar's guest socket.
            if(join||broadcast||now-lastBroadcast_>=std::chrono::milliseconds(750)){
                auto b=active&&snapshot ? encode(*snapshot):suspended();if(!b.empty())h_->broadcast(b);lastBroadcast_=now;
            }
        }else if(g_){
            if(!attempted_&&!reject_&&now>=retry_){attempted_=g_->connect(cfg_.room,cfg_.address,U16(cfg_.port));retry_=now+std::chrono::seconds(2);}
            if(!attempted_)return;
            for(const auto& ev:g_->poll()){
                if(ev.kind==slycoop::net::Kind::joined){replica_.disconnect();seen_=now;}
                else if(ev.kind==slycoop::net::Kind::disconnected||ev.kind==slycoop::net::Kind::rejected){
                    reject_=ev.kind==slycoop::net::Kind::rejected;replica_.disconnect();fresh_=false;attempted_=false;retry_=now+std::chrono::seconds(2);
                }else if(ev.kind==slycoop::net::Kind::message&&ev.peer==0){
                    if(ev.data==suspended()){replica_.suspend();fresh_=false;seen_=now;}
                    else if(replica_.ingest(ev.data)){fresh_=true;seen_=now;}
                }
            }
            if(g_->connected()&&now-seen_>std::chrono::seconds(4)){g_->close();attempted_=false;replica_.disconnect();retry_=now+std::chrono::seconds(2);fresh_=false;}
            if(!active)fresh_=false;  // never apply a previously captured state across guest world transitions
        }
    }
    std::optional<Snapshot> take(bool active){
        if(!active||!fresh_||!replica_.state())return {};fresh_=false;return replica_.state();
    }
};
}
