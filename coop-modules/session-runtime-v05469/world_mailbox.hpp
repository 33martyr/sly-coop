// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original private R12 adapter: one existing Bus, no extra socket or capability advertisement.
// A guest can ask for fresh snapshots only. No guest world-coordinate, pickup, AI or damage command.
#include "../guard-view-v05469/guard_view.hpp"
#include <utility>
#include <cstdlib>
#include <string_view>
namespace opensly::sharedworld::mailbox {
namespace sb=slycoop::bus05469;
inline bool observe_enabled()noexcept{const char* q=std::getenv("S2COOP_WORLD_QA");return q&&std::string_view(q)=="1";}
inline bool capable(const sb::SessionContext& s,sb::Identity id){
    return id&&s.self&&s.world&&id.session==s.self.session&&id.world_epoch==s.self.world_epoch&&
        s.peers[id.slot].identity==id&&(s.peers[id.slot].capabilities&sb::world);
}
inline bool family_context(const sb::SessionContext& s,std::span<const U8> bytes,bool from_host){
    const Context c=bus::context(s.self,s.world);const auto generation=s.peers[0].identity.generation;
    if(!c.valid()||!generation||!capable(s,s.self)||!capable(s,s.peers[0].identity)||bytes.size()>sb::max_data)return false;
    if(!from_host){auto f=wire::refresh(bytes);return f&&*f==c;}
    if(auto f=wire::snapshot(bytes))return f->context==c&&f->host_generation==generation;
    if(auto f=wire::event(bytes))return f->context==c&&f->host_generation==generation;
    if(auto f=guard_view::decode(bytes))return f->context==c&&f->host_generation==generation;
    return false;
}
inline bool incoming(const sb::SessionContext& s,const sb::Message& m){
    if(!m.sequence||m.channel!=sb::Channel::objects||m.world!=s.world||!capable(s,m.from)||m.from==s.self||
       (s.self.slot!=0&&m.from.slot!=0))return false;
    return family_context(s,m.data,m.from.slot==0);
}
inline bool host_send(const sb::SessionContext& s,U8 guest,std::span<const U8> data){
    return s.self.slot==0&&guest>0&&guest<sb::slots&&capable(s,s.peers[guest].identity)&&family_context(s,data,true);
}
inline bool guest_send(const sb::SessionContext& s,std::span<const U8> data){
    return s.self.slot>0&&s.self.slot<sb::slots&&family_context(s,data,false);
}
struct Batch {std::vector<sb::Message> messages;bool resync{};};
class Inbox {
    static constexpr std::size_t count_limit=32,byte_limit=128*1024;
    sb::Identity self_{};U32 world_{};
    std::vector<sb::Message> queue_;std::size_t bytes_{};
    std::array<unsigned,sb::slots> per_{};bool overflow_{};
    void clear_data(){queue_.clear();bytes_=0;per_={};}
public:
    void reset(){clear_data();self_={};world_=0;overflow_=false;}
    bool bind(const sb::SessionContext& s,bool mapped){
        if(!mapped||!capable(s,s.self)||!capable(s,s.peers[0].identity)){reset();return false;}
        if(self_!=s.self||world_!=s.world){reset();self_=s.self;world_=s.world;}
        return true;
    }
    bool push(const sb::SessionContext& s,bool mapped,const sb::Message& m){
        if(!bind(s,mapped)||!incoming(s,m)||overflow_)return false;
        // Guest refresh is only a request for the same absolute snapshot; at most 4 per guest per drain.
        if(self_.slot==0&&per_[m.from.slot]>=4)return false;
        if(queue_.size()>=count_limit||bytes_+m.data.size()>byte_limit){
            clear_data();overflow_=true;return false;
        }
        queue_.push_back(m);bytes_+=m.data.size();++per_[m.from.slot];return true;
    }
    Batch take(const sb::SessionContext& s,bool mapped){
        if(!bind(s,mapped))return {};
        Batch out{{},overflow_};overflow_=false;
        // A message queued before leave/rejoin or a world epoch change is never applied to a reused identity.
        for(auto& m:queue_)if(incoming(s,m))out.messages.push_back(std::move(m));
        clear_data();return out;
    }
};
}
