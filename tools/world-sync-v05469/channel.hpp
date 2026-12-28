#pragma once
#include "clue_sync.hpp"
#include "net_transport.hpp"
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>

namespace opensly::clues {
using Steady=std::chrono::steady_clock;
inline bool private_v4(std::string_view s){
    unsigned v[4]{};
    for(unsigned i=0;i<4;i++){auto next=s.find('.');
        if((i==3)!=(next==std::string_view::npos))return false;
        auto t=s.substr(0,next);if(t.empty()||(t.size()>1&&t.front()=='0'))return false;
        auto p=std::from_chars(t.data(),t.data()+t.size(),v[i]);if(p.ec!=std::errc{}||p.ptr!=t.data()+t.size()||v[i]>255)return false;
        if(i<3)s.remove_prefix(next+1);
    }
    return v[0]==127||v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168);
}
inline std::string get_env(const char* k){const char* v=std::getenv(k);return v?v:"";}
inline std::uint16_t side_port(std::string main,std::string override_){
    auto parse=[](const std::string& s)->unsigned{unsigned n=0;auto p=std::from_chars(s.data(),s.data()+s.size(),n);
        return (p.ec==std::errc{}&&p.ptr==s.data()+s.size()&&n&&n<=65535u)?n:0u;};
    const unsigned base=main.empty()?42642u:parse(main);
    const unsigned selected=override_.empty()?(base<65535u?base+1u:0u):parse(override_);
    return base&&selected!=base?static_cast<std::uint16_t>(selected):0;
}
inline Bytes suspended(){return {'S','C','B',1,0};}
enum class Role{off,host,guest};
class Channel {
    Role role_{Role::off};
    std::string key_,addr_;std::uint16_t port_{};
    std::unique_ptr<slycoop::net::Host> host_;
    std::unique_ptr<slycoop::net::Client> guest_;
    Steady::time_point retry_{},lastBroadcast_{},lastRx_{};
    bool attempted_{},permanentReject_{};
    std::string lastNote_;
    Bytes previous_;
    Replica replica_;
    void note(const std::string& s){if(s!=lastNote_){std::fprintf(stderr,"[Coop clues] %s\n",s.c_str());lastNote_=s;}}
public:
    bool setup(Role role,std::string key,std::string addr,std::uint16_t port) {
        if(role==Role::off||!port||!private_v4(addr)||key.empty())return false;
        role_=role;key_=std::move(key);addr_=std::move(addr);port_=port;
        if(role_==Role::host){
            host_=std::make_unique<slycoop::net::Host>();
            if(!host_->listen(key_,addr_,port_)){note(host_->last_error());host_.reset();return false;}
        } else guest_=std::make_unique<slycoop::net::Client>();
        return true;
    }
    const Replica& replica() const{return replica_;}
    void tick(const std::optional<Snapshot>& s,Steady::time_point now=Steady::now()){
        if(host_){
            bool join=false;
            for(const auto& e:host_->poll()) if(e.kind==slycoop::net::Kind::joined)join=true;
            // Deliberately no guest command or position handler on this socket.
            const bool heartbeat=now-lastBroadcast_>=std::chrono::seconds(1);
            const auto payload=s?encode(*s):suspended();
            if(join||heartbeat||payload!=previous_){host_->broadcast(payload);previous_=payload;lastBroadcast_=now;}
        }else if(guest_){
            if(!attempted_&&!permanentReject_&&now>=retry_){
                attempted_=guest_->connect(key_,addr_,port_);retry_=now+std::chrono::seconds(2);
                if(!attempted_)note(guest_->last_error());
            }
            if(!attempted_)return;
            for(auto& e:guest_->poll()){
                if(e.kind==slycoop::net::Kind::joined){replica_.reset();lastRx_=now;note("Ligado ao anfitriao.");}
                if(e.kind==slycoop::net::Kind::disconnected||e.kind==slycoop::net::Kind::rejected){
                    replica_.reset();permanentReject_=e.kind==slycoop::net::Kind::rejected;
                    attempted_=false;retry_=now+std::chrono::seconds(2);note(guest_->last_error());
                }
                if(e.kind==slycoop::net::Kind::message&&e.peer==0){
                    if(e.data==suspended()){replica_.reset();lastRx_=now;}
                    else if(replica_.ingest(e.data))lastRx_=now;
                }
            }
            if(guest_->connected()&&now-lastRx_>std::chrono::seconds(5)){
                guest_->close();attempted_=false;replica_.reset();retry_=now+std::chrono::seconds(2);note("Snapshot expirou.");
            }
        }
    }
};
}
