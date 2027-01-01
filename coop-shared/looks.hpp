// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// What each player looks like: colours per part for every character, and the colour of their name marker.
// Kept in the co-op profile (coop-looks.ini) and told to the room. No engine types.
#include "clothes_list.hpp"
#include "paint.hpp"
#include "share-v05469/wire.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
namespace slycoop::looks {
inline bool dressing=false;   // the Customize page is open: the camera shows the player from the front
using paint::Look;using paint::Tint;using paint::Who;
inline constexpr unsigned whos=5+paint::guests_most,slots=8;inline constexpr std::uint8_t type=8;
struct Style{Who who{};Look look{};Tint name{};std::uint8_t emblem{},mask{};Tint emblem_tint{},mask_tint{};std::uint8_t aura{};Tint aura_tint{};std::uint8_t top=8;   // top: how far the head is above the middle, in tens; aura: aura.hpp; Sly's belt and face (adorn.hpp)
    bool operator==(const Style&)const=default;};
inline std::array<Look,whos> mine{};inline Tint name{};inline std::uint8_t emblem=0,mask=0;inline Tint emblem_tint{},mask_tint{};inline std::uint8_t aura=0,top=8;inline Tint aura_tint{};     // this player's, for every character
inline std::array<Style,slots> friends{};                    // as they told us
inline Who playing=Who::none;inline unsigned revision=1;      // raised by every change here
inline int wanted=0;inline bool guests=false;                  // 0: the hero himself, else one of guest_list (guests: this game can)
inline constexpr const char* auras[]={"None","Light","Fireflies","Halo","Trail"};inline constexpr int aura_count=5;
struct Guest{int wanted;std::string name;};inline std::vector<Guest> guest_list{{0,"Sly"}};   // told by the game: SafeHouse's table of other characters
inline std::string guest_name(){for(const auto& g:guest_list)if(g.wanted==wanted)return g.name;return "Sly";}
inline void next_guest(int way){int at=0;const int n=int(guest_list.size());for(int i=0;i<n;++i)if(guest_list[std::size_t(i)].wanted==wanted)at=i;wanted=guest_list[std::size_t((at+way+n)%n)].wanted;}
// SafeHouse's number of a character (0..2 Carmelita, 3 an outfit, then guards and bosses) and ours
inline int carmelita_at=-1;   // Sly 3 has her among the guards
inline int police=1;          // whom Cops and Robbers dresses the police as
inline Who who_of(int index){return index<0?Who::none:index<3||index==carmelita_at?Who::carmelita:index>=4&&index-4<int(paint::guests_most)?Who(unsigned(Who::guest)+unsigned(index-4)):Who::none;}
inline std::array<std::array<Look,whos>,3> wardrobe{};inline unsigned place=0;   // three kept looks per character
inline bool dual_owned=false,dual_on=false;                   // Sly 2: the second cane
inline std::filesystem::path file;
inline Style own(){Style s{playing,mine[unsigned(playing)],name};if(playing==Who::sly){s.emblem=emblem;s.mask=mask;s.emblem_tint=emblem_tint;s.mask_tint=mask_tint;}s.aura=aura;s.aura_tint=aura_tint;s.top=top;return s;}
inline share::Bytes encode(share::Header h,const Style& s){
    h.type=share::Type(type);auto o=share::detail::head(h);o.u(std::uint8_t(s.who));
    const auto put=[&](const Tint& t){o.u(t.r);o.u(t.g);o.u(t.b);o.u(t.strength);};for(const auto& t:s.look)put(t);put(s.name);o.u(s.emblem);o.u(s.mask);put(s.emblem_tint);put(s.mask_tint);o.u(s.aura);put(s.aura_tint);o.u(s.top);return o.b;
}
inline std::optional<Style> decode(std::span<const std::uint8_t> b){
    share::detail::In i{share::body(b)};Style s;const auto w=i.u<std::uint8_t>();
    const auto get=[&](Tint& t){t.r=i.u<std::uint8_t>();t.g=i.u<std::uint8_t>();t.b=i.u<std::uint8_t>();t.strength=i.u<std::uint8_t>();if(!t.strength)t={};};
    for(auto& t:s.look)get(t);get(s.name);s.emblem=i.u<std::uint8_t>();s.mask=i.u<std::uint8_t>();get(s.emblem_tint);get(s.mask_tint);s.aura=i.u<std::uint8_t>();get(s.aura_tint);s.top=std::uint8_t(std::min<unsigned>(i.u<std::uint8_t>(),60));if(!i.ok||!i.b.empty()||w>=whos||s.aura>=aura_count)return {};s.who=Who(w);return s;
}
struct Names{std::string operator[](unsigned w)const{static constexpr const char* own[5]={"","Sly","Bentley","Murray","Carmelita"};if(w<5)return own[w];
    for(const auto& g:guest_list)if(g.wanted==int(w)-5+5)return g.name;return "Guest";}};
inline constexpr Names names{};
inline std::string key_of(unsigned w){return w<5?names[w]:"guest"+std::to_string(w-5);}   // in the file
inline void save(){
    if(file.empty())return;std::ofstream f(file,std::ios::binary);if(!f)return;char t[64];
    const auto put=[&](const std::string& k,const Tint& v){std::snprintf(t,sizeof t,"%u %u %u %u",v.r,v.g,v.b,v.strength);f<<k<<" = "<<t<<'\n';};
    for(unsigned w=1;w<whos;++w){const auto p=paint::parts(Who(w));for(std::size_t i=0;i<p.size();++i)if(mine[w][i].strength)put(key_of(w)+"."+p[i].key,mine[w][i]);}
    for(unsigned n=0;n<3;++n)for(unsigned w=1;w<whos;++w){const auto p=paint::parts(Who(w));for(std::size_t i=0;i<p.size();++i)if(wardrobe[n][w][i].strength)put("kept"+std::to_string(n+1)+"."+key_of(w)+"."+p[i].key,wardrobe[n][w][i]);}
    if(name.strength)put("name",name);
    if(dual_owned)f<<"dual_canes = 1 "<<int(dual_on)<<" 0 1\n";
    if(emblem)f<<"emblem = "<<int(emblem)<<" 0 0 1\n";if(mask)f<<"mask = "<<int(mask)<<" 0 0 1\n";if(emblem_tint.strength)put("emblem_color",emblem_tint);if(mask_tint.strength)put("mask_color",mask_tint);
    if(aura)f<<"effect = "<<int(aura)<<" 0 0 1\n";if(aura_tint.strength)put("effect_color",aura_tint);
    if(clothes::mine.hat)f<<"hat = "<<int(clothes::mine.hat)<<" 0 0 1\n";if(clothes::mine.glasses)f<<"glasses = "<<int(clothes::mine.glasses)<<" 0 0 1\n";
    for(int n=0;n<clothes::shelves;++n)if(const auto b=clothes::owned[std::size_t(n)])f<<"bought"<<n<<" = "<<(b&255)<<' '<<(b>>8&255)<<' '<<(b>>16&255)<<" 1\n";
    if(wanted)f<<"play_as = "<<wanted<<" 0 0 1\n";
}
inline void load(const std::filesystem::path& from){
    file=from;mine={};wardrobe={};name={};wanted=0;dual_owned=dual_on=false;emblem=mask=0;emblem_tint=mask_tint={};aura=0;aura_tint={};clothes::mine={};clothes::owned={};std::ifstream f(from);for(std::string l;std::getline(f,l);){
        const auto e=l.find(" = ");if(e==std::string::npos)continue;const auto k=l.substr(0,e);unsigned r,g,b,s;
        if(std::sscanf(l.c_str()+e+3,"%u %u %u %u",&r,&g,&b,&s)!=4||r>255||g>255||b>255||!s||s>255)continue;
        const Tint t{std::uint8_t(r),std::uint8_t(g),std::uint8_t(b),std::uint8_t(s)};if(k=="name"){name=t;continue;}
        if(k=="dual_canes"){dual_owned=r==1;dual_on=r==1&&g==1;continue;}
        if(k=="emblem"){emblem=r<64?std::uint8_t(r):0;continue;}if(k=="mask"){mask=r<64?std::uint8_t(r):0;continue;}if(k=="emblem_color"){emblem_tint=t;continue;}if(k=="mask_color"){mask_tint=t;continue;}
        if(k=="hat"){clothes::mine.hat=r<=unsigned(clothes::counts[0])?std::uint8_t(r):0;continue;}if(k=="glasses"){clothes::mine.glasses=r<=unsigned(clothes::counts[1])?std::uint8_t(r):0;continue;}
        if(k=="bought0"||k=="bought1"){clothes::owned[std::size_t(k[6]-48)]=r|g<<8|b<<16;continue;}
        if(k=="effect"){aura=r<unsigned(aura_count)?std::uint8_t(r):0;continue;}if(k=="effect_color"){aura_tint=t;continue;}
        if(k=="play_as"){wanted=r<=4+paint::guests_most&&r!=4?int(r):0;continue;}
        for(unsigned w=1;w<whos;++w){const auto p=paint::parts(Who(w));for(std::size_t i=0;i<p.size();++i){const auto key=key_of(w)+"."+p[i].key;if(k==key)mine[w][i]=t;for(unsigned n=0;n<3;++n)if(k=="kept"+std::to_string(n+1)+"."+key)wardrobe[n][w][i]=t;}}
    }
}
inline void set(std::size_t part,const Tint& t){if(part<paint::parts(playing).size())mine[unsigned(playing)][part]=t.strength?t:Tint{};else name=t.strength?t:Tint{};++revision;save();}
inline Tint get(std::size_t part){return part<paint::parts(playing).size()?mine[unsigned(playing)][part]:name;}
// 0: the original clothes; otherwise the outfit of that number. -1: the player's own mix.
inline int outfit(){const auto& l=mine[unsigned(playing)];if(!paint::any(l))return 0;for(std::size_t i=0;i<std::size(paint::outfits);++i)if(l==paint::dressed(playing,paint::outfits[i]))return int(i)+1;return -1;}
inline void wear(const Look& l){mine[unsigned(playing)]=l;++revision;save();}
inline void wear_outfit(int n){const int most=int(std::size(paint::outfits));n=n<0?most:n>most?0:n;wear(n?paint::dressed(playing,paint::outfits[n-1]):Look{});}
inline bool kept(){return paint::any(wardrobe[place][unsigned(playing)]);}
inline void keep(){wardrobe[place][unsigned(playing)]=mine[unsigned(playing)];save();}
inline void take(){if(kept())wear(wardrobe[place][unsigned(playing)]);}
inline void clear(){mine[unsigned(playing)]={};name={};++revision;save();}
}
