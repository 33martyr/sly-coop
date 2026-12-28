// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Text chat, player names and notices ("Ana joined"). No engine types: the window feeds keys, the room carries lines.
#include "share-v05469/wire.hpp"
#include <algorithm>
#include <deque>
#include <string>
namespace slycoop::chat {
using namespace slycoop::share;
inline constexpr U8 type=11;inline constexpr std::size_t max_line=120,max_name=16,max_log=100;
enum class Kind:U8{say=0,name=1};
struct Say{Kind kind{};U16 serial{};std::string text;bool operator==(const Say&)const=default;};
inline std::string clean(std::string s,std::size_t most){   // printable ASCII, what the games' font can draw
    std::string o;for(char c:s)if(c>=32&&c<127&&o.size()<most)o+=c;while(!o.empty()&&o.back()==' ')o.pop_back();while(!o.empty()&&o.front()==' ')o.erase(0,1);return o;
}
inline Bytes encode(Header h,const Say& v){h.type=Type(type);auto o=share::detail::head(h);o.u(U8(v.kind));o.u(v.serial);o.u(U8(v.text.size()));o.b.insert(o.b.end(),v.text.begin(),v.text.end());return o.b;}
inline std::optional<Say> decode(std::span<const U8> b){
    share::detail::In i{share::body(b)};Say v;const U8 k=i.u<U8>();v.serial=i.u<U16>();const U8 n=i.u<U8>();if(!i.ok||k>1||i.b.size()!=n||n>max_line||!n)return {};
    v.kind=Kind(k);v.text.assign(i.b.begin(),i.b.end());if(v.text!=clean(v.text,k?max_name:max_line))return {};return v;
}
struct Line{std::string text;U64 at{};U8 slot{255};};   // slot 255: a notice
struct Room{
    std::deque<Line> log;std::array<std::string,max_slots> names{};std::array<bool,max_slots> here{};std::array<U16,max_slots> last{};
    std::string mine,typing;bool open{};unsigned back{};std::vector<std::string> out;U16 serial{};U64 told{};bool scoped{};
    std::string name(unsigned s)const{return s<max_slots&&!names[s].empty()?names[s]:"Player "+std::to_string(s+1);}
    void add(std::string t,U64 now,U8 slot=255){log.push_back({std::move(t),now,slot});if(log.size()>max_log)log.pop_front();}
    // The keyboard, once per frame. True: chat has the keyboard and the player stands still.
    struct Keys{bool t{},enter{},escape{},erase{},up{},down{};char typed{};};
    bool keys(const Keys& k,bool can_open){
        if(!open){if(k.t&&can_open){open=true;typing.clear();back=0;return true;}return false;}
        if(k.escape){open=false;return true;}
        if(k.enter){const auto s=clean(typing,max_line);if(!s.empty())out.push_back(s);open=false;return true;}
        if(k.erase&&!typing.empty())typing.pop_back();
        if(k.up)back=std::min<unsigned>(back+1,log.empty()?0:unsigned(log.size()-1));if(k.down&&back)--back;
        if(k.typed&&typing.size()<max_line)typing+=k.typed;return true;
    }
    void receive(const Say& v,U8 from,U64 now){
        if(from>=max_slots)return;if(v.kind==Kind::name){names[from]=v.text;return;}
        if(last[from]&&std::int16_t(v.serial-last[from])<=0)return;last[from]=v.serial;add(name(from)+": "+v.text,now,from);
    }
    // Who is in the room now. Names first, so that a join is announced by name when it is known.
    void roster(const std::array<bool,max_slots>& now_here,unsigned self,U64 now){
        for(unsigned s=0;s<max_slots;++s){if(now_here[s]&&!here[s]){last[s]=0;if(s!=self&&scoped)add(name(s)+" joined",now);}
            else if(!now_here[s]&&here[s]){if(s!=self)add(name(s)+" left",now);names[s].clear();last[s]=0;}}
        here=now_here;scoped=true;
    }
    void reset(){here={};last={};names={};scoped=false;}
};
inline Room room;
}
