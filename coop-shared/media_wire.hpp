// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The DJ table and the TVs: what plays in the room, and the DJ's own songs as they are heard, a quarter of their size.
// Engine-free.
#include "share-v05469/wire.hpp"
#include <algorithm>
#include <string>
#include <vector>
namespace slycoop::media {
using namespace slycoop::share;
inline constexpr U8 state_type=18,sound_type=19;static_assert(sound_type<=last_type);inline constexpr unsigned rate=32000,block=1600;   // 50 ms
enum class What:U8{song,film};
enum class From:U8{off,game,own};   // a file every installation has, or one of the DJ's, sent as it plays
struct State{What what{};From from{};U16 serial{};U32 ms{};std::string file;bool operator==(const State&)const=default;};   // ms: how far it is
struct Sound{U16 serial{};U32 at{};std::int16_t first{};U8 step{};std::vector<U8> nibbles;bool operator==(const Sound&)const=default;};   // at: which block
inline bool good_name(const std::string& s){   // a plain file name, never a path
    if(s.size()>80)return false;for(char c:s)if(U8(c)<32||c=='/'||c=='\\'||c==':')return false;return s.find("..")==std::string::npos;
}
// A YouTube film is named by its eleven letters alone; they become part of an address, so nothing else may pass.
inline bool tube_id(const std::string& s){if(s.size()!=11)return false;for(char c:s)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;return true;}
inline std::string tube_find(const std::string& t){   // in a link somebody copied
    for(const char* k:{"youtu.be/","youtube.com/watch?","youtube.com/shorts/","youtube.com/live/","youtube.com/embed/"}){auto p=t.find(k);if(p==std::string::npos)continue;p+=std::string(k).size();
        if(std::string(k)=="youtube.com/watch?"){auto v=t.find("v=",p);while(v!=std::string::npos&&v!=p&&t[v-1]!='&')v=t.find("v=",v+1);if(v==std::string::npos)continue;p=v+2;}
        const auto id=t.substr(p,11);if(tube_id(id)&&(p+11>=t.size()||!tube_id(t.substr(p+1,11))))return id;}
    return {};}
inline Bytes encode(Header h,const State& s){h.type=Type(state_type);auto o=share::detail::head(h);o.u(U8(s.what));o.u(U8(s.from));o.u(s.serial);o.u(s.ms);o.u(U8(s.file.size()));o.b.insert(o.b.end(),s.file.begin(),s.file.end());return o.b;}
inline std::optional<State> state(std::span<const U8> b){
    share::detail::In i{share::body(b)};State s;const U8 w=i.u<U8>(),f=i.u<U8>();s.serial=i.u<U16>();s.ms=i.u<U32>();const U8 n=i.u<U8>();if(!i.ok||w>1||f>2||i.b.size()!=n||s.ms>4u*3600u*1000u)return {};
    s.what=What(w);s.from=From(f);s.file.assign(i.b.begin(),i.b.end());if(!good_name(s.file)||(s.from==From::off)!=s.file.empty()||(s.what==What::film&&s.from==From::own&&!tube_id(s.file)))return {};return s;
}
inline Bytes encode(Header h,const Sound& s){h.type=Type(sound_type);auto o=share::detail::head(h);o.u(s.serial);o.u(s.at);o.u(U16(s.first));o.u(s.step);o.b.insert(o.b.end(),s.nibbles.begin(),s.nibbles.end());return o.b;}
inline std::optional<Sound> sound(std::span<const U8> b){
    share::detail::In i{share::body(b)};Sound s;s.serial=i.u<U16>();s.at=i.u<U32>();s.first=std::int16_t(i.u<U16>());s.step=i.u<U8>();if(!i.ok||s.step>88||i.b.size()!=block/2)return {};s.nibbles.assign(i.b.begin(),i.b.end());return s;
}
// IMA ADPCM: four bits a sample. Each block starts from its own values, so a lost one is only a gap.
struct Packer{
    int value=0,step=0;
    static int size(int i){static constexpr int t[89]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};return t[std::clamp(i,0,88)];}
    int apply(int code){
        const int s=size(step);int d=s>>3;if(code&4)d+=s;if(code&2)d+=s>>1;if(code&1)d+=s>>2;value=std::clamp(value+(code&8?-d:d),-32768,32767);
        static constexpr int turn[8]={-1,-1,-1,-1,2,4,6,8};step=std::clamp(step+turn[code&7],0,88);return value;
    }
    int code(int sample)const{int d=sample-value,c=0;if(d<0)c=8,d=-d;int s=size(step);if(d>=s)c|=4,d-=s;s>>=1;if(d>=s)c|=2,d-=s;s>>=1;if(d>=s)c|=1;return c;}
};
inline Sound pack(Packer& p,std::span<const std::int16_t> pcm){Sound s;s.first=std::int16_t(p.value);s.step=U8(p.step);s.nibbles.assign(block/2,0);for(unsigned i=0;i<block;++i){const int c=p.code(i<pcm.size()?pcm[i]:0);p.apply(c);s.nibbles[i/2]|=U8(c<<(i%2*4));}return s;}
inline std::vector<std::int16_t> unpack(const Sound& s){Packer p{s.first,s.step};std::vector<std::int16_t> v(s.nibbles.size()*2);for(std::size_t i=0;i<v.size();++i)v[i]=std::int16_t(p.apply(s.nibbles[i/2]>>(i%2*4)&15));return v;}
// How loud something is from where the listener stands: full beside it, gone a street away.
inline float loud(float distance){const float k=std::clamp(1.f-(distance-250.f)/2600.f,0.f,1.f);return k*k;}
}
