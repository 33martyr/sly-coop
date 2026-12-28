// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Who may connect where, the room code check, and the "any rooms here?" question on the home network.
// No engine types: the games, the launcher and the tests share it.
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace slycoop::guard {
using U8=std::uint8_t;using U16=std::uint16_t;using U32=std::uint32_t;using U64=std::uint64_t;
enum class Reach:U8{invalid,this_pc,home,internet};
inline Reach reach(std::string_view ip)noexcept{   // plain IPv4 numbers only
    if(ip.empty()||ip.size()>15)return Reach::invalid;
    std::array<unsigned,4> v{};
    for(unsigned i=0;i<4;++i){
        const auto dot=ip.find('.');if((i==3)!=(dot==std::string_view::npos))return Reach::invalid;
        const auto o=ip.substr(0,dot);if(o.empty()||o.size()>3||(o[0]=='0'&&o.size()>1))return Reach::invalid;
        const auto [end,e]=std::from_chars(o.data(),o.data()+o.size(),v[i]);if(e!=std::errc{}||end!=o.data()+o.size()||v[i]>255)return Reach::invalid;
        if(i<3)ip.remove_prefix(dot+1);
    }
    if(v[0]==127)return v[1]==0&&v[2]==0&&v[3]==1?Reach::this_pc:Reach::invalid;
    if(v[0]==0||v[0]>=224||v[3]==0||v[3]==255||(v[0]==169&&v[1]==254))return Reach::invalid;
    if(v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168)||(v[0]==100&&v[1]>=64&&v[1]<=127))return Reach::home;   // 100.64/10: private networks such as Tailscale
    return Reach::internet;
}
// Beyond this PC only when the player switched that on.
inline bool usable(std::string_view ip,bool beyond)noexcept{const auto r=reach(ip);return r==Reach::this_pc||(beyond&&r!=Reach::invalid);}

using Digest=std::array<U8,32>;
inline Digest sha256(std::span<const U8> in){
    static constexpr U32 k[64]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    U32 h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    std::vector<U8> m(in.begin(),in.end());m.push_back(0x80);while(m.size()%64!=56)m.push_back(0);
    const U64 bits=U64(in.size())*8;for(int i=7;i>=0;--i)m.push_back(U8(bits>>(8*i)));
    const auto r=[](U32 x,int n){return x>>n|x<<(32-n);};
    for(std::size_t at=0;at<m.size();at+=64){
        U32 w[64];for(int i=0;i<16;++i)w[i]=U32(m[at+4*i])<<24|U32(m[at+4*i+1])<<16|U32(m[at+4*i+2])<<8|m[at+4*i+3];
        for(int i=16;i<64;++i)w[i]=w[i-16]+(r(w[i-15],7)^r(w[i-15],18)^w[i-15]>>3)+w[i-7]+(r(w[i-2],17)^r(w[i-2],19)^w[i-2]>>10);
        U32 a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],j=h[7];
        for(int i=0;i<64;++i){const U32 x=j+(r(e,6)^r(e,11)^r(e,25))+((e&f)^(~e&g))+k[i]+w[i],y=(r(a,2)^r(a,13)^r(a,22))+((a&b)^(a&c)^(b&c));j=g;g=f;f=e;e=d+x;d=c;c=b;b=a;a=x+y;}
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=j;
    }
    Digest o{};for(int i=0;i<32;++i)o[std::size_t(i)]=U8(h[i/4]>>(24-8*(i%4)));return o;
}
// The host sends fresh random bytes; the guest answers with this. The code itself never travels.
inline Digest proof(std::string_view code,std::span<const U8> challenge){
    static constexpr std::string_view tag="sly-co-op room 1|";
    std::vector<U8> b(tag.begin(),tag.end());b.insert(b.end(),challenge.begin(),challenge.end());b.push_back('|');b.insert(b.end(),code.begin(),code.end());
    auto d=sha256(b);for(int n=0;n<2000;++n)d=sha256(d);   // slower to guess codes from a recording
    return d;
}
inline bool same(std::span<const U8> a,std::span<const U8> b)noexcept{if(a.size()!=b.size())return false;U8 x=0;for(std::size_t i=0;i<a.size();++i)x|=U8(a[i]^b[i]);return !x;}

// "Any rooms here?" A room answers who hosts it, which game and how full it is; never its code.
inline constexpr U16 ask_port=42949;inline constexpr std::string_view ask="SLYC?\x01";
struct Room{U8 game{},players{},most{8};U16 port{};std::string name;bool operator==(const Room&)const=default;};
inline std::vector<U8> encode(const Room& r){
    std::vector<U8> b{'S','L','Y','C','!',1,r.game,r.players,r.most,U8(r.port),U8(r.port>>8),U8(std::min<std::size_t>(r.name.size(),16))};
    b.insert(b.end(),r.name.begin(),r.name.begin()+b.back());return b;
}
inline std::optional<Room> decode(std::span<const U8> b){
    if(b.size()<12||std::memcmp(b.data(),"SLYC!\x01",6)||b.size()!=std::size_t(12+b[11])||b[11]>16)return {};
    Room r{b[6],b[7],b[8],U16(b[9]|b[10]<<8),std::string(b.begin()+12,b.end())};
    if((r.game!=2&&r.game!=3)||!r.players||r.players>r.most||r.most>8||!r.port)return {};
    for(char c:r.name)if(c<32||c>126)return {};return r;
}
inline std::string host_name;inline U8 host_game=0;   // what this game answers; set by the co-op runtime
}
