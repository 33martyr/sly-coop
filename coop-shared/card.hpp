// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The player card: what everybody in the room has done since they joined. Each game counts for its own player and tells
// the others; a friend beaten in PvP is counted by the one who fell, so nobody can be credited twice.
#include "share-v05469/wire.hpp"
namespace slycoop::card {
using namespace slycoop::share;
inline constexpr U8 type=21;static_assert(type<=last_type);
struct Card{U16 guards{},falls{};std::array<U16,max_slots> by{};bool operator==(const Card&)const=default;};
inline Bytes encode(Header h,const Card& c){h.type=Type(type);auto o=share::detail::head(h);o.u(c.guards);o.u(c.falls);for(U16 v:c.by)o.u(v);return o.b;}
inline std::optional<Card> decode(std::span<const U8> b){share::detail::In i{share::body(b)};Card c;c.guards=i.u<U16>();c.falls=i.u<U16>();for(U16& v:c.by)v=i.u<U16>();return i.ok&&i.b.empty()?std::optional(c):std::nullopt;}
inline Card mine{};inline std::array<Card,max_slots> all{};inline bool show=false;
inline void more(U16& n){if(n<65535)++n;}
// Friends somebody has beaten: what everybody here says about them.
inline unsigned beaten(unsigned slot,const std::array<bool,max_slots>& here){unsigned n=0;for(unsigned s=0;s<max_slots;++s)if(here[s]&&s!=slot)n+=all[s].by[slot];return n;}
inline void left(unsigned slot){all[slot]={};mine.by[slot]=0;for(auto& c:all)c.by[slot]=0;}
}
