// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "game_bridge.hpp"
#include "net_transport.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

namespace slycoop::bridge {
namespace {
constexpr double tau = 2.0 * std::numbers::pi_v<double>;
using Bytes = std::vector<std::uint8_t>;
using Clock = PresenceRoom::Clock;
constexpr auto interval = std::chrono::milliseconds(67); // at most 15 Hz
constexpr auto stale = std::chrono::milliseconds(2000);
struct Entry { std::uint32_t world; state::Pose pose; Clock::time_point at; };
using Table = std::array<std::optional<Entry>, state::max_players>;
std::optional<std::int32_t> mm(double native, double scale) noexcept {
    const double n = std::round(native * (1000.0 / scale));
    if (!std::isfinite(n) || n < (std::numeric_limits<std::int32_t>::min)()
                          || n > (std::numeric_limits<std::int32_t>::max)()) return {};
    return static_cast<std::int32_t>(n);
}
bool valid_scale(double d) noexcept { return std::isfinite(d) && d > 0.0; }
bool fresh(const Entry& e, Clock::time_point now) { return e.at <= now && now-e.at <= stale; }
Bytes header(std::uint8_t type) { return {'S','2','P',1,type}; }
bool has_header(std::span<const std::uint8_t> in, std::uint8_t type) {
    return in.size() >= 5 && in[0]=='S' && in[1]=='2' && in[2]=='P' && in[3]==1 && in[4]==type;
}
void u16(Bytes& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v >> 8)); b.push_back(static_cast<std::uint8_t>(v));
}
void u32(Bytes& b, std::uint32_t v) { u16(b,static_cast<std::uint16_t>(v >> 16)); u16(b,static_cast<std::uint16_t>(v)); }
unsigned get16(std::span<const std::uint8_t> b, std::size_t n) {
    return (static_cast<unsigned>(b[n]) << 8) | b[n+1];
}
std::uint32_t get32(std::span<const std::uint8_t> b, std::size_t n) {
    return (static_cast<std::uint32_t>(get16(b,n)) << 16) | get16(b,n+2);
}
// One record is exactly 20 bytes (world, three millimetre axes, yaw, animation).
void pack(Bytes& b,const Entry& e) {
    u32(b,e.world); u32(b,std::bit_cast<std::uint32_t>(e.pose.x_mm));
    u32(b,std::bit_cast<std::uint32_t>(e.pose.y_mm)); u32(b,std::bit_cast<std::uint32_t>(e.pose.z_mm));
    u16(b,e.pose.yaw); u16(b,e.pose.animation);
}
Entry unpack(std::span<const std::uint8_t> b, std::size_t at, Clock::time_point now) {
    state::Pose p{std::bit_cast<std::int32_t>(get32(b,at+4)),std::bit_cast<std::int32_t>(get32(b,at+8)),
                  std::bit_cast<std::int32_t>(get32(b,at+12)),static_cast<std::uint16_t>(get16(b,at+16)),
                  static_cast<std::uint16_t>(get16(b,at+18))};
    return {get32(b,at),p,now};
}
Bytes roster(const Table& t, Clock::time_point now) {
    auto b=header(2); b.reserve(6+state::max_players*21); b.push_back(0);
    for (std::size_t i=0;i<t.size();++i) if(t[i] && fresh(*t[i],now)) {
        ++b[5]; b.push_back(static_cast<std::uint8_t>(i)); pack(b,*t[i]);
    }
    return b;
}
bool parse_roster(std::span<const std::uint8_t> in, Table& dest, Clock::time_point now) {
    if (!has_header(in,2) || in.size()<6 || in[5]>state::max_players ||
        in.size()!=6U+21U*in[5]) return false;
    Table next{};
    for (std::size_t i=0;i<in[5];++i) {
        const auto n=6U+21U*i; const auto id=in[n];
        if(id>=next.size() || next[id]) return false;
        next[id]=unpack(in,n+1,now);
    }
    dest=std::move(next); return true;
}
}

std::optional<state::Pose> to_wire(const EnginePose& p,double scale) noexcept {
    if (!valid_scale(scale) || !std::isfinite(p.yaw_radians)) return {};
    const auto x=mm(p.x,scale), y=mm(p.z,scale), z=mm(-p.y,scale);
    if(!x || !y || !z) return {};
    double angle=std::fmod(p.yaw_radians,tau); if(angle<0) angle+=tau;
    const auto turns=static_cast<std::uint32_t>(std::llround(angle*(65536.0/tau))) & 0xFFFFU;
    return state::Pose{*x,*y,*z,static_cast<std::uint16_t>(turns),p.animation};
}
std::optional<EnginePose> from_wire(const state::Pose& p,double scale) noexcept {
    if (!valid_scale(scale)) return {};
    const double unit=scale/1000.0;
    EnginePose r{static_cast<double>(p.x_mm)*unit,-static_cast<double>(p.z_mm)*unit,
                 static_cast<double>(p.y_mm)*unit,p.yaw*(tau/65536.0),p.animation};
    if (!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.z)) return {};
    return r;
}

struct PresenceRoom::Impl {
    Config cfg;
    std::unique_ptr<net::Host> host;
    std::unique_ptr<net::Client> guest;
    std::array<bool,state::max_players> joined{};
    Table table{};
    std::optional<Entry> local;
    std::optional<Clock::time_point> sent;
    state::PlayerId id{state::no_player};
    std::string error;
};

PresenceRoom::PresenceRoom() : p_(std::make_unique<Impl>()) {}
PresenceRoom::~PresenceRoom() = default;
void PresenceRoom::close() { p_=std::make_unique<Impl>(); }
bool PresenceRoom::open(const Config& cfg) {
    close(); auto& p=*p_; p.cfg=cfg;
    if (!valid_scale(cfg.units_per_metre)) {p.error="Invalid coordinate scale";return false;}
    if (cfg.role==Role::host) {
        p.host=std::make_unique<net::Host>();
        if(!p.host->listen(cfg.room,cfg.address,cfg.port)) {
            p.error=p.host->last_error(); p.host.reset(); return false;
        }
        p.id=state::host_id; p.joined[p.id]=true; return true;
    }
    if (!cfg.port) {p.error="Guest port must not be zero";return false;}
    p.guest=std::make_unique<net::Client>();
    if(!p.guest->connect(cfg.room,cfg.address,cfg.port)) {
        p.error=p.guest->last_error(); p.guest.reset(); return false;
    }
    return true;
}
void PresenceRoom::update(std::optional<LocalSample> sample,Clock::time_point now) {
    auto& p=*p_; if(!p.host && !p.guest) return;
    p.local.reset();
    if(sample) if (auto q=to_wire(sample->pose,p.cfg.units_per_metre)) p.local=Entry{sample->world,*q,now};
    const bool due=!p.sent || now<*p.sent || now-*p.sent>=interval;
    if(p.host) {
        p.table[0]=p.local;
        for(auto& ev:p.host->poll()) {
            const auto id=ev.peer; if(id==0 || id>=p.table.size()) continue;
            if(ev.kind==net::Kind::joined) {p.joined[id]=true; p.table[id].reset(); continue;}
            if(ev.kind==net::Kind::left) {p.joined[id]=false; p.table[id].reset(); continue;}
            const auto in=std::span<const std::uint8_t>(ev.data);
            if(ev.kind!=net::Kind::message || !p.joined[id] || !has_header(in,1)) continue;
            if(in.size()==6 && in[5]==0) p.table[id].reset();
            if(in.size()==26 && in[5]==1) p.table[id]=unpack(in,6,now);
        }
        if(due) {p.host->broadcast(roster(p.table,now));p.sent=now;}
    } else {
        for(auto& ev:p.guest->poll()) {
            switch(ev.kind) {
            case net::Kind::joined:
                p.id=ev.peer; p.table={}; p.sent.reset(); break;
            case net::Kind::message:
                if(ev.peer==0 && p.id!=state::no_player) parse_roster(ev.data,p.table,now);
                break;
            case net::Kind::disconnected: case net::Kind::rejected:
                p.error=ev.kind==net::Kind::rejected ? "Room rejected (wrong code or full)" : "Host disconnected";
                p.id=state::no_player; p.table={}; break;
            default: break;
            }
        }
        if((due || !p.sent) && p.guest->connected() && p.id!=state::no_player) {
            auto b=header(1);b.push_back(p.local ? 1 : 0);if(p.local) pack(b,*p.local);
            p.guest->send(b);p.sent=now;
        }
    }
}
void PresenceRoom::capture(const Callbacks& cb, Clock::time_point now) {
    LocalSample sample;
    if (cb.sample && cb.sample(cb.user,sample)) update(sample,now); else update(std::nullopt,now);
}
std::size_t PresenceRoom::markers(std::array<Marker,state::max_players>& out,Clock::time_point now) const {
    const auto& p=*p_; std::size_t n=0;
    if (!p.local || !fresh(*p.local,now) || !connected()) return 0;
    for(std::size_t i=0;i<p.table.size();++i) {
        const auto& e=p.table[i];
        if (i==p.id || !e || !fresh(*e,now) || e->world!=p.local->world) continue;
        if(auto pose=from_wire(e->pose,p.cfg.units_per_metre))
            out[n++]={static_cast<state::PlayerId>(i),*pose};
    }
    return n;
}
void PresenceRoom::render(const Callbacks& cb, Clock::time_point now) const {
    if (!cb.draw) return;
    std::array<Marker,state::max_players> out{}; const auto n=markers(out,now);
    for(std::size_t i=0;i<n;++i) cb.draw(cb.user,out[i]);
}
bool PresenceRoom::connected() const { return bool(p_->host) || (p_->guest && p_->guest->connected() && p_->id!=state::no_player); }
std::uint16_t PresenceRoom::port() const { return p_->host ? p_->host->port() : p_->guest ? p_->cfg.port : 0; }
const std::string& PresenceRoom::last_error() const { return p_->error; }
} // namespace slycoop::bridge
