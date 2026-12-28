// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "panel.hpp"
#include <span>
namespace slycoop::roomui05469 {
// Independent option-state family for Channel::lobby, never original protocol.
// Body contains only revision and option mask; sender identity/world/epoch
// come from the already authenticated/admitted SessionBus Message envelope.
inline constexpr std::size_t option_frame_bytes=13;
using OptionFrame=std::array<U8,option_frame_bytes>;
constexpr std::optional<OptionFrame> encode_options(U64 revision,U8 mask)noexcept{
    if(!revision||(mask&~lb::option_mask))return {};
    OptionFrame f{'S','L','O',1};
    for(unsigned i=0;i<8;i++)f[4+i]=static_cast<U8>(revision>>(56-8*i));
    f[12]=mask;return f;
}
struct OptionValue{U64 revision{};U8 mask{};};
inline std::optional<OptionValue> decode_options(std::span<const U8> bytes)noexcept{
    if(bytes.size()!=option_frame_bytes||bytes[0]!='S'||bytes[1]!='L'||bytes[2]!='O'||bytes[3]!=1)return {};
    U64 revision=0;for(unsigned i=4;i<12;i++)revision=(revision<<8)|bytes[i];
    if(!revision||(bytes[12]&~lb::option_mask))return {};
    return OptionValue{revision,bytes[12]};
}
inline bool is_option_family(std::span<const U8> p)noexcept{
    return p.size()>=3&&p[0]=='S'&&p[1]=='L'&&p[2]=='O';
}
inline bool receive_options(Panel& panel,const sb::Message& message){
    if(message.channel!=sb::Channel::lobby||message.from.slot!=0||!message.sequence)return false;
    auto decoded=decode_options(message.data);if(!decoded)return false;
    return panel.apply_authoritative_options({lb::identity_from(message.from),message.world,decoded->revision,decoded->mask});
}
class HostOptions{
    lb::Identity scope_{};U32 world_{};U64 revision_{};
    U8 wanted_=lb::option_bit(lb::Option::name_tags)|lb::option_bit(lb::Option::pvp);   // the host's choice, kept while a switch cannot apply yet
    static U8 possible(const Panel& panel)noexcept{U8 m=0;for(unsigned i=0;i<4;i++){auto o=static_cast<lb::Option>(i);if(panel.model().option_gate(o)==lb::Gate::allowed)m|=lb::option_bit(o);}return m;}
    bool bind(const Panel& panel)noexcept{
        const auto* c=panel.model().room();if(!c||c->self.slot!=0)return false;
        if(scope_!=c->self||world_!=c->world){
            scope_=c->self;world_=c->world;revision_=0;
        }
        return true;
    }
    static U8 current(const Panel& panel)noexcept{
        U8 mask=0;for(unsigned i=0;i<4;i++){auto o=static_cast<lb::Option>(i);if(panel.model().enabled(o))mask|=lb::option_bit(o);}
        return mask;
    }
    std::optional<OptionFrame> publish(Panel& panel,U8 mask){
        if(!bind(panel)||revision_==std::numeric_limits<U64>::max())return {};
        const auto next=revision_+1;auto frame=encode_options(next,mask);
        if(!frame||!panel.apply_authoritative_options({scope_,world_,next,mask}))return {};
        revision_=next;return frame;
    }
public:
    // Called ONLY by the coordinator/game-loop room authority after taking a
    // local host UI intent. Revalidate current gates and identity on commit.
    std::optional<OptionFrame> commit(Panel& panel,const lb::OptionRequest& r){
        if(!bind(panel)||r.requester!=scope_||r.world!=world_||panel.model().option_gate(r.option)!=lb::Gate::allowed)return {};
        const auto bit=lb::option_bit(r.option);if(!bit)return {};
        if(r.enabled)wanted_|=bit;else wanted_&=static_cast<U8>(~bit);
        return publish(panel,wanted_&possible(panel));
    }
    // Send latest acknowledged, capability-clamped complete state to a
    // newly admitted guest (or after a confirmed roster transition). Adapter
    // broadcasts through existing HostBus only. No UI packet can enable game logic.
    std::optional<OptionFrame> snapshot(Panel& panel){return publish(panel,wanted_&possible(panel));}
};
}
