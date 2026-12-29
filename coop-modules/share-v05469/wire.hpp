// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Shared world (clues, guards, tasks): message format and ownership rules. No engine types, so it is testable alone.
// Trust model: invited friends in one room. The host checks who a message is from, not whether a guest is cheating.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <vector>

namespace slycoop::share {
using U8=std::uint8_t;using U16=std::uint16_t;using U32=std::uint32_t;using U64=std::uint64_t;using I32=std::int32_t;
using Bytes=std::vector<U8>;
inline constexpr unsigned max_slots=8,max_guards=40,max_tasks=1200,max_bytes=8192;inline constexpr U8 last_type=19;   // the highest message number in use
inline bool enabled()noexcept{static const bool on=[]{const char* v=std::getenv("S2COOP_SHARE");return !(v&&v[0]=='0'&&!v[1]);}();return on;}
enum class Type:U8{clues=1,guards=2,tasks=3,task_done=4,hero=5,life=6,hit=7,look=8};
struct Header{Type type{};U8 origin{};U32 world{},epoch{};bool operator==(const Header&)const=default;};

struct Clues{U8 count{};U32 mask{};bool operator==(const Clues&)const=default;};
// One logical guard. gid: the slot that first ran it and its serial there; rev: raised by every change of control.
struct Gid{U8 slot{};U16 serial{};auto operator<=>(const Gid&)const=default;};
enum GuardFlag:U8{knocked_out=1,engaged=2,spawned=4};
struct Guard{
    Gid gid;U16 rev{};I32 oid{},proxy{};float x{},y{},z{},yaw{};U64 mask{};std::int8_t mode{-1};U8 flags{};
    std::int16_t hp{};U8 pocket{},ko_bit{};float ko_x{},ko_y{};
    bool operator==(const Guard&)const=default;
};
struct Task{I32 oid{};std::int8_t state{};bool operator==(const Task&)const=default;};
struct Tasks{I32 job{-1},task{-1};U16 attempt{};std::vector<Task> rows;bool operator==(const Tasks&)const=default;};

namespace detail{
struct Out{Bytes b;
    template<class T>void u(T v){for(unsigned i=0;i<sizeof(T);++i)b.push_back(U8(U64(v)>>(8*i)));}
    void f(float v){u(std::bit_cast<U32>(v));}};
struct In{std::span<const U8> b;bool ok=true;
    template<class T>T u(){if(b.size()<sizeof(T)){ok=false;return T{};}U64 v=0;for(unsigned i=0;i<sizeof(T);++i)v|=U64(b[i])<<(8*i);b=b.subspan(sizeof(T));return T(v);}
    float f(){return std::bit_cast<float>(u<U32>());}};
inline Out head(const Header& h){Out o;o.b={'S','H','R',1};o.u(U8(h.type));o.u(h.origin);o.u(h.world);o.u(h.epoch);return o;}
inline bool pos_ok(float v){return std::isfinite(v)&&std::fabs(v)<1e6f;}
}
inline bool family(std::span<const U8> b){return b.size()>=14&&b[0]=='S'&&b[1]=='H'&&b[2]=='R'&&b[3]==1;}
inline std::optional<Header> header(std::span<const U8> b){
    if(!family(b)||b.size()>max_bytes)return {};
    detail::In i{b.subspan(4)};Header h;const U8 t=i.u<U8>();h.origin=i.u<U8>();h.world=i.u<U32>();h.epoch=i.u<U32>();
    if(t<1||t>last_type||h.origin>=max_slots||!h.world||!h.epoch)return {};
    h.type=Type(t);return h;
}
inline std::span<const U8> body(std::span<const U8> b){return b.subspan(14);}
inline Bytes encode(Header h,const Clues& c){h.type=Type::clues;auto o=detail::head(h);o.u(c.count);o.u(c.mask);return o.b;}
inline std::optional<Clues> clues(std::span<const U8> b){
    detail::In i{body(b)};Clues c;c.count=i.u<U8>();c.mask=i.u<U32>();
    if(!i.ok||!i.b.empty()||c.count>32||(c.count<32&&(c.mask>>c.count)))return {};
    return c;
}
inline Bytes encode(Header h,std::span<const Guard> v){
    if(v.size()>max_guards)return {};
    h.type=Type::guards;auto o=detail::head(h);o.u(U8(v.size()));
    for(const auto& g:v){o.u(g.gid.slot);o.u(g.gid.serial);o.u(g.rev);o.u(U32(g.oid));o.u(U32(g.proxy));o.f(g.x);o.f(g.y);o.f(g.z);o.f(g.yaw);
        o.u(g.mask);o.u(U8(g.mode));o.u(g.flags);o.u(U16(g.hp));o.u(g.pocket);o.u(g.ko_bit);o.f(g.ko_x);o.f(g.ko_y);}
    return o.b;
}
inline std::optional<std::vector<Guard>> guards(std::span<const U8> b){
    detail::In i{body(b)};const unsigned n=i.u<U8>();if(!i.ok||n>max_guards)return {};
    std::vector<Guard> v;
    for(unsigned k=0;k<n;++k){
        Guard g;g.gid.slot=i.u<U8>();g.gid.serial=i.u<U16>();g.rev=i.u<U16>();g.oid=I32(i.u<U32>());g.proxy=I32(i.u<U32>());
        g.x=i.f();g.y=i.f();g.z=i.f();g.yaw=i.f();g.mask=i.u<U64>();g.mode=std::int8_t(i.u<U8>());g.flags=i.u<U8>();
        g.hp=std::int16_t(i.u<U16>());g.pocket=i.u<U8>();g.ko_bit=i.u<U8>();g.ko_x=i.f();g.ko_y=i.f();
        if(!i.ok||g.gid.slot>=max_slots||g.oid<0||g.proxy<0||!detail::pos_ok(g.x)||!detail::pos_ok(g.y)||!detail::pos_ok(g.z)||
           !std::isfinite(g.yaw)||(g.flags&~7)||g.pocket>8||g.ko_bit>31||!detail::pos_ok(g.ko_x)||!detail::pos_ok(g.ko_y))return {};
        for(const auto& old:v)if(old.gid==g.gid)return {};
        v.push_back(g);
    }
    return i.b.empty()?std::optional(std::move(v)):std::nullopt;
}
inline Bytes encode(Header h,const Tasks& t){
    if(t.rows.size()>max_tasks)return {};
    h.type=Type::tasks;auto o=detail::head(h);o.u(U32(t.job));o.u(U32(t.task));o.u(t.attempt);o.u(U16(t.rows.size()));
    for(const auto& r:t.rows){o.u(U32(r.oid));o.u(U8(r.state));}return o.b;
}
inline std::optional<Tasks> tasks(std::span<const U8> b){
    detail::In i{body(b)};Tasks t;t.job=I32(i.u<U32>());t.task=I32(i.u<U32>());t.attempt=i.u<U16>();const unsigned n=i.u<U16>();
    if(!i.ok||n>max_tasks||i.b.size()!=n*5u)return {};
    for(unsigned k=0;k<n;++k){Task r;r.oid=I32(i.u<U32>());r.state=std::int8_t(i.u<U8>());if(r.oid<=0||r.state<-1||r.state>3)return {};t.rows.push_back(r);}
    return t;
}
inline Bytes encode_done(Header h,const Task& r){h.type=Type::task_done;auto o=detail::head(h);o.u(U32(r.oid));o.u(U8(r.state));return o.b;}
inline std::optional<Task> task_done(std::span<const U8> b){
    detail::In i{body(b)};Task r;r.oid=I32(i.u<U32>());r.state=std::int8_t(i.u<U8>());
    return i.ok&&i.b.empty()&&r.oid>0&&(r.state==2||r.state==3)?std::optional(r):std::nullopt;
}

inline Bytes encode_hero(Header h,U8 cid){h.type=Type::hero;auto o=detail::head(h);o.u(cid);return o.b;}
inline std::optional<U8> hero(std::span<const U8> b){detail::In i{body(b)};const U8 c=i.u<U8>();return i.ok&&i.b.empty()&&((c>=0x34&&c<=0x37)||(c>=0x61&&c<=0x83))?std::optional(c):std::nullopt;}

enum class Stand:U8{up=0,down=1,out=2};   // out: nobody came in time
inline constexpr U8 no_target=255;
// left: what remains of the 15 s. target/held: the friend this player is helping and for how long.
struct Life{Stand state{};U16 episode{},left{};I32 job{-1};U8 target{no_target};U16 target_episode{},held{};bool operator==(const Life&)const=default;};
inline Bytes encode(Header h,const Life& v){h.type=Type::life;auto o=detail::head(h);o.u(U8(v.state));o.u(v.episode);o.u(v.left);o.u(U32(v.job));o.u(v.target);o.u(v.target_episode);o.u(v.held);return o.b;}
inline std::optional<Life> life(std::span<const U8> b){
    detail::In i{body(b)};Life v;const U8 s=i.u<U8>();v.episode=i.u<U16>();v.left=i.u<U16>();v.job=I32(i.u<U32>());v.target=i.u<U8>();v.target_episode=i.u<U16>();v.held=i.u<U16>();
    if(!i.ok||!i.b.empty()||s>2||v.left>15000||v.held>3000||v.job< -1||(v.target!=no_target&&v.target>=max_slots)||(s&&v.target!=no_target)||(v.target==no_target&&v.held))return {};
    v.state=Stand(s);return v;
}

// Who runs a guard: the later change of control, and for two at once the lower slot. Every game reaches the same answer.
struct Claim{U16 rev{};U8 slot{};};
inline bool beats(Claim a,Claim b){return a.rev!=b.rev?std::int16_t(a.rev-b.rev)>0:a.slot<b.slot;}
// Two games each started the same authored guard: a chase in progress keeps it, else the lower slot.
inline bool keep_mine(bool mine_engaged,U8 mine,bool other_engaged,U8 other){return mine_engaged!=other_engaged?mine_engaged:mine<other;}
// A guard notices only the player of the game that runs it, so it goes to the clearly nearer player unless it is busy.
inline bool should_take(float my_distance,float owner_distance,bool owner_engaged){
    return !owner_engaged&&my_distance<1500.f&&my_distance<.7f*owner_distance;
}
// The task step this game may ask its engine for, -1 none. The engine unlocks 0 to 1 by itself.
inline int next_step(int local,int host){return local==1&&host>=2?2:local==2&&host==3?3:-1;}
}
