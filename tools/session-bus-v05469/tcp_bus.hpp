// Real loopback-only transport wrapper for the independent SessionBus core.
#pragma once
#include "session_bus.hpp"
#include "net_transport.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <random>
#include <string>
#include <string_view>

namespace slycoop::bus05469 {
inline bool valid_endpoint_ip(std::string_view ip,bool private_lan_opt_in)noexcept{
 // Always allow loopback. Allow canonical RFC1918 unicast ONLY on explicit opt-in.
 if(ip=="127.0.0.1")return true;
 if(!private_lan_opt_in||ip.empty()||ip.size()>15)return false;
 std::array<unsigned,4> v{};
 for(unsigned i=0;i<4;++i){
  const auto dot=ip.find('.');
  if((i==3)!=(dot==std::string_view::npos))return false;
  const auto oct=ip.substr(0,dot);
  if(oct.empty()||oct.size()>3||(oct[0]=='0'&&oct.size()>1))return false;
  const auto [end,e]=std::from_chars(oct.data(),oct.data()+oct.size(),v[i]);
  if(e!=std::errc{}||end!=oct.data()+oct.size()||v[i]>255)return false;
  if(i<3)ip.remove_prefix(dot+1);
 }
 if(v[3]==0||v[3]==255)return false;
 return v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168);
}
inline std::uint64_t steady_ms(){
 return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
  std::chrono::steady_clock::now().time_since_epoch()).count());
}
inline bool valid_room(const std::string&s){
 return s.size()>=4&&s.size()<=32&&std::all_of(s.begin(),s.end(),[](char c){
  return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-';});
}
inline std::uint64_t session_nonce(){
 // A room incarnation, not a credential. Fail closed if random_device fails.
 try {
  std::random_device r;
  const auto x=(static_cast<std::uint64_t>(r())<<32)^static_cast<std::uint64_t>(r());
  return x;
 }catch(...){return 0;}
}
class HostBus {
 net::Host transport_;
 Core core_{true,[this](std::uint8_t slot,std::span<const std::uint8_t>b){return transport_.send(slot,b);},
   [this](std::uint8_t slot,bool drain){transport_.disconnect(slot,drain);}};
public:
 bool listen(std::string room,Config cfg,std::uint32_t world,std::uint16_t port=0,
             std::string address="127.0.0.1",bool private_lan=false){
  stop();
  if(!valid_endpoint_ip(address,private_lan)||!valid_room(room)||!valid(cfg))return false;
  auto nonce=session_nonce();if(!nonce||!transport_.listen(room,address,port))return false;
  if(!core_.start_host(cfg,nonce,world,steady_ms())){stop();return false;}return true;
 }
 std::uint16_t port()const{return transport_.port();}
 const SessionContext& context()const{return core_.context();}
 const Stats& stats()const{return core_.stats();}
 Identity identity()const{return core_.identity();}
 const std::array<Peer,slots>& peers()const{return core_.peers();}
 bool ready()const{return core_.ready();}
 bool set_world(std::uint32_t world_id){return core_.set_world(world_id);}
 bool send_to(std::uint8_t slot,Channel c,std::span<const std::uint8_t>b){return core_.send_to(slot,c,b);}
 unsigned broadcast(Channel c,std::span<const std::uint8_t>b){return core_.broadcast(c,b);}
 unsigned relay(const Message&m){return core_.relay(m);}
 PollResult poll(std::uint64_t now=steady_ms()){
  for(const auto&e:transport_.poll()){
   switch(e.kind){
    case net::Kind::joined:core_.connected(e.peer,now);break;
    case net::Kind::left:core_.disconnected(e.peer);break;
    case net::Kind::message:core_.ingest(e.peer,e.data,now);break;
    default:break;
   }
  }
  core_.tick(now);return core_.take();
 }
 void stop(){transport_.stop();core_.reset();}
};
class ClientBus {
 net::Client transport_;
 std::string room_,address_;
 std::uint16_t port_{};
 bool wanted_{},running_{};
 std::uint64_t now_{},retry_at_{},backoff_{250};
 Core core_{false,[this](std::uint8_t slot,std::span<const std::uint8_t>b){return slot==0&&transport_.send(b);},
   [this](std::uint8_t,bool){drop();}};
 void drop(){
  transport_.close();running_=false;
  retry_at_=now_+backoff_;backoff_=std::min<std::uint64_t>(2000,backoff_*2);
 }
public:
 bool connect(std::string room,std::uint16_t port,Config cfg,std::string address="127.0.0.1",bool private_lan=false){
  close();
  if(!port||!valid_endpoint_ip(address,private_lan)||!valid_room(room)||!core_.configure(cfg))return false;
  room_=std::move(room);address_=std::move(address);port_=port;wanted_=true;retry_at_=steady_ms();return true;
 }
 const SessionContext& context()const{return core_.context();}
 const Stats& stats()const{return core_.stats();}
 Identity identity()const{return core_.identity();}
 const std::array<Peer,slots>& peers()const{return core_.peers();}
 bool ready()const{return core_.ready();}
 bool terminal()const{return core_.terminal();}
 bool send(Channel c,std::span<const std::uint8_t>b){return core_.send(c,b);}
 PollResult poll(std::uint64_t now=steady_ms()){
  now_=std::max(now_,now);
  if(wanted_&&!core_.terminal()&&!running_&&now_>=retry_at_){
   running_=transport_.connect(room_,address_,port_);
   if(!running_)drop();
  }
  if(running_){
   auto events=transport_.poll();
   for(const auto&e:events){
    if(!running_)break;
    switch(e.kind){
     case net::Kind::joined:core_.connected(e.peer,now_);break;
     case net::Kind::message:core_.ingest(0,e.data,now_);break;
     case net::Kind::rejected:{
      auto reason=(!e.data.empty()&&e.data[0]==static_cast<unsigned>(net::RejectReason::wrong_room))
          ?RejectReason::wrong_room:RejectReason::full;
      core_.reject_transport(reason);drop();break;
     }
     case net::Kind::disconnected:core_.disconnected(0);drop();break;
     default:break;
    }
   }
  }
  core_.tick(now_);
  if(core_.ready())backoff_=250;
  return core_.take();
 }
 void close(){transport_.close();core_.reset();wanted_=running_=false;now_=retry_at_=0;backoff_=250;room_.clear();address_.clear();port_=0;}
};
} // namespace slycoop::bus05469
