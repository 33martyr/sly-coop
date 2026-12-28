// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Real loopback-only transport wrapper for the independent SessionBus core.
#pragma once
#include "session_bus.hpp"
#include "net_transport.hpp"
#include "coop-shared/net_guard.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <random>
#include <string>
#include <string_view>

namespace slycoop::bus05469 {
inline bool valid_endpoint_ip(std::string_view ip,bool private_lan_opt_in)noexcept{
 return guard::usable(ip,private_lan_opt_in);   // this PC, or anywhere once the player switched that on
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
 net::Host transport_;net::Beacon beacon_;
 Core core_{true,[this](std::uint8_t slot,std::span<const std::uint8_t>b){return transport_.send(slot,b);},
   [this](std::uint8_t slot,bool drain){transport_.disconnect(slot,drain);}};
public:
 bool listen(std::string room,Config cfg,std::uint32_t world,std::uint16_t port=0,
             std::string address="127.0.0.1",bool private_lan=false){
  stop();
  if(!valid_endpoint_ip(address,private_lan)||!valid_room(room)||!valid(cfg))return false;
  auto nonce=session_nonce();if(!nonce||!transport_.listen(room,address,port))return false;
  if(!core_.start_host(cfg,nonce,world,steady_ms())){stop();return false;}
  if(guard::reach(address)==guard::Reach::home)(void)beacon_.open(address,guard::ask_port);
  return true;
 }
 bool kick(std::uint8_t slot,bool ban){if(ban)(void)transport_.ban(slot);return core_.kick(slot,ban?RejectReason::banned:RejectReason::kicked);}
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
  core_.tick(now);
  if(core_.ready()&&guard::host_game){
   guard::Room r{guard::host_game,0,8,transport_.port(),guard::host_name};for(const auto& p:core_.peers())if(p)++r.players;
   beacon_.poll(guard::encode(r));
  }
  return core_.take();
 }
 void stop(){beacon_.close();transport_.stop();core_.reset();}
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
          ?RejectReason::wrong_room:(!e.data.empty()&&e.data[0]==static_cast<unsigned>(net::RejectReason::banned))?RejectReason::banned:RejectReason::full;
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
