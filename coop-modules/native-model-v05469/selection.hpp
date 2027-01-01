// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Independent local-only selection schema. These are logical IDs, never remote
// object identifiers or commands to another player. Pinned to SafeHouse v0.5.469.
#include <cstdint>
#include <charconv>
#include <optional>
#include <string_view>

namespace slycoop::select05469 {
using Id=std::uint16_t;
inline constexpr Id sly=1,bentley=2,murray=3,carmelita=4,carmelita_snow=5,carmelita_tango=6,sly_tango=7,first_extra=0x100,last_extra=0x11e,guru=0x11f,panda_king=0x120,penelope=0x121;
inline constexpr int extra_native_count=35,first_boss=31;
enum class Kind {hero,puppet,outfit,guard,boss};
struct Choice {
    Id id{};Kind kind{};int native_index=-1,hero_class=-1,hero_oid=-1;
    bool operator==(const Choice&) const=default;
};
inline std::optional<Choice> choice(Id id) {
    switch(id){
    case sly:return Choice{id,Kind::hero,-1,S3CID(0x35),24};
    case bentley:return Choice{id,Kind::hero,-1,S3CID(0x37),25};
    case murray:return Choice{id,Kind::hero,-1,S3CID(0x36),26};
    case guru:return Choice{id,Kind::hero,-1,sly3::CID_GURU,29};
    case panda_king:return Choice{id,Kind::hero,-1,sly3::CID_PANDA_KING,30};
    case penelope:return Choice{id,Kind::hero,-1,sly3::CID_PENELOPE,31};
    default:   // Sly 3's guards and bosses (pcguard.cpp)
        if(id>=first_extra&&id<=last_extra){
            const int index=int(id-first_extra)+4;
            return Choice{id,index>=first_boss?Kind::boss:Kind::guard,index,S3CID(0x35),24};
        }
        return {};
    }
}
inline std::optional<Id> parse(std::string_view text) {
    if(text.empty()||text.size()>5||(text.size()>1&&text.front()=='0'))return {};
    unsigned n=0;auto [p,e]=std::from_chars(text.data(),text.data()+text.size(),n);
    if(e!=std::errc{}||p!=text.data()+text.size()||n>65535||!choice(static_cast<Id>(n)))return {};
    return static_cast<Id>(n);
}
inline bool offline(std::string_view role){return role.empty()||role=="off";}
// Startup adapter is one-shot. It cannot change a different loaded world or
// a remote player's choice. Transition invalidation is fail-closed.
struct Fence {
    std::uint32_t serial{};
    bool done{};
    bool bind(std::uint32_t generation){
        if(done||!generation)return false;
        if(!serial)serial=generation;
        if(serial!=generation){done=true;return false;}
        return true;
    }
    void stop(){done=true;}
};
} // namespace slycoop::select05469
