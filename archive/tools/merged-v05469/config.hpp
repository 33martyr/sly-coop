#pragma once
// Original gate for the isolated combined v0.5.469 prototype. Sidecars own separate sessions;
// a slot from one connection family must not be interpreted as a slot in another family.
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string_view>

namespace open_sly_combined {
struct Config {
    std::string_view role, room, address, presencePort, cluePort, missionPort, motorPort;
    bool clues{}, mission{}, missionLan{}, motor{}, motorLan{};
};
inline std::optional<unsigned> port(std::string_view v) {
    unsigned n=0;if(v.empty())return {};
    const auto r=std::from_chars(v.data(),v.data()+v.size(),n);
    if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||!n||n>65535)return {};
    return n;
}
inline bool private_address(std::string_view ip) {
    if(ip=="127.0.0.1")return true;
    std::array<unsigned,4> a{};
    for(std::size_t i=0;i<4;i++){
        const auto dot=ip.find('.');
        if((i==3)!=(dot==std::string_view::npos))return false;
        const auto octet=dot==std::string_view::npos?ip:ip.substr(0,dot);
        if(octet.empty()||octet.size()>3||(octet.size()>1&&octet.front()=='0'))return false;
        const auto r=std::from_chars(octet.data(),octet.data()+octet.size(),a[i]);
        if(r.ec!=std::errc{}||r.ptr!=octet.data()+octet.size()||a[i]>255)return false;
        if(dot!=std::string_view::npos)ip.remove_prefix(dot+1);
    }
    if(a[3]==0||a[3]==255)return false;
    return a[0]==10||(a[0]==172&&a[1]>=16&&a[1]<=31)||(a[0]==192&&a[1]==168);
}
inline bool room_valid(std::string_view s) {
    if(s.size()<4||s.size()>32)return false;
    for(char c:s)if(!(c>='a'&&c<='z')&&!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='-')return false;
    return true;
}
inline const char* invalid(const Config& c) {
    if(!c.clues&&!c.mission&&!c.motor)return nullptr; // unmodified presence-only launcher remains compatible
    if((c.role!="host"&&c.role!="guest")||!room_valid(c.room))return "sidecars require the same configured presence room and role";
    const auto addr=c.address.empty()?std::string_view{"127.0.0.1"}:c.address;
    if(!private_address(addr))return "sidecars require loopback or a concrete RFC1918 address";
    if(c.motor&&addr!="127.0.0.1"&&!c.motorLan)return "private LAN motor mode requires explicit opt-in";
    if(c.mission&&addr!="127.0.0.1"&&!c.missionLan)return "private LAN mission mode requires explicit opt-in";
    const auto main=c.presencePort.empty()?std::optional<unsigned>{42642}:port(c.presencePort);
    if(!main)return "invalid presence port";
    std::array<unsigned,4> used{*main,0,0,0};std::size_t n=1;
    auto reserve=[&](std::optional<unsigned> p){if(!p)return false;for(std::size_t i=0;i<n;++i)if(used[i]==*p)return false;used[n++]=*p;return true;};
    if(c.clues||!c.cluePort.empty()){
        const auto p=c.cluePort.empty()?(*main<65535?std::optional<unsigned>{*main+1}:std::nullopt):port(c.cluePort);
        if(!reserve(p))return "invalid or overlapping world-sync port";
    }
    if((c.mission||!c.missionPort.empty())&&!reserve(port(c.missionPort)))return "invalid or overlapping mission port";
    if(c.motor&&!reserve(port(c.motorPort)))return "invalid or overlapping motor port";
    return nullptr;
}
inline std::string_view env(const char* key){const auto* p=std::getenv(key);return p?p:"";}
inline bool allow(){
    const Config c{
        env("S2COOP_ROLE"),env("S2COOP_ROOM"),env("S2COOP_ADDRESS"),env("S2COOP_PORT"),
        env("S2COOP_WORLD_PORT"),env("S2COOP_MPORT"),env("S2COOP_MOTOR_PORT"),
        env("S2COOP_WORLD_SYNC")=="1",env("S2COOP_MISSION")=="1",env("S2COOP_MISSION_LAN")=="1",
        !env("S2COOP_MOTOR_PORT").empty(),env("S2COOP_MOTOR_LAN")=="1"
    };
    if(const char* why=invalid(c)){std::fprintf(stderr,"[Combined prototype] refused: %s\n",why);return false;}
    return true;
}
}
