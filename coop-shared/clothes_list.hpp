// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// What the clothing shop (F4) sells, what this player owns and wears, and how the room hears of it. No engine types.
#include "share-v05469/wire.hpp"
#include <array>
#include <cstdint>
#include <iterator>
#include <string>
namespace slycoop::clothes {
struct Item{const char* name;int price;};
enum Shelf:int{hats,glasses,shelves};
inline constexpr Item hat_list[]={{"Party hat",100},{"Beanie",150},{"Bucket hat",200},{"Fez",250},{"Traffic cone",300},{"Propeller cap",400},{"Chef hat",450},{"Cowboy hat",600},{"Santa hat",650},{"Top hat",800},{"Sombrero",900},{"Viking helmet",1200},{"Wizard hat",1300},{"Mushroom",1500},{"Birthday cake",2000},{"Crown",3000}};
inline constexpr Item glasses_list[]={{"Round glasses",100},{"Sunglasses",200},{"3D glasses",250},{"Eye patch",300},{"Heart glasses",450},{"Star glasses",500},{"Ski goggles",700},{"Monocle",1000}};
inline constexpr int counts[shelves]={int(std::size(hat_list)),int(std::size(glasses_list))};
inline constexpr const Item& item(int shelf,int n){return shelf==hats?hat_list[n-1]:glasses_list[n-1];}   // n from 1; 0 is nothing
struct Worn{std::uint8_t hat{},glasses{};bool operator==(const Worn&)const=default;std::uint8_t at(int s)const{return s==hats?hat:glasses;}std::uint8_t& at(int s){return s==hats?hat:glasses;}};
inline Worn mine{};inline std::array<std::uint32_t,shelves> owned{};   // bit n-1
inline std::array<Worn,8> friends{};
inline int coins=0;inline int look_shelf=-1,look_item=0;               // looked at in the shop: shown on the player, bought or not
inline int want_shelf=-1,want_item=0;inline std::string said;          // the menu's wish, done by the game
inline bool has(int s,int n){return n>0&&n<=counts[s]&&(owned[std::size_t(s)]>>(n-1)&1u);}
inline Worn shown(){Worn w=mine;if(look_shelf>=0&&look_item>0)w.at(look_shelf)=std::uint8_t(look_item);return w;}
// Buys it (true: pay `pay`), or puts it on, or takes it off.
inline bool choose(int s,int n,int have,int& pay){pay=0;if(s<0||s>=shelves||n<1||n>counts[s])return false;const auto& i=item(s,n);
    if(!has(s,n)){if(have<i.price){said="Not enough coins for the "+std::string(i.name);return false;}pay=i.price;owned[std::size_t(s)]|=1u<<(n-1);mine.at(s)=std::uint8_t(n);said=std::string(i.name)+": yours";return true;}
    mine.at(s)=mine.at(s)==n?0:std::uint8_t(n);said=std::string(i.name)+(mine.at(s)?": on":": off");return true;}
inline constexpr std::uint8_t type=23;static_assert(type<=share::last_type);
inline share::Bytes encode(share::Header h,const Worn& w){h.type=share::Type(type);auto o=share::detail::head(h);o.u(w.hat);o.u(w.glasses);return o.b;}
inline std::optional<Worn> decode(std::span<const std::uint8_t> b){share::detail::In i{share::body(b)};Worn w;w.hat=i.u<std::uint8_t>();w.glasses=i.u<std::uint8_t>();   // a newer game may say more
    if(!i.ok)return {};if(w.hat>counts[hats])w.hat=0;if(w.glasses>counts[glasses])w.glasses=0;return w;}
}
