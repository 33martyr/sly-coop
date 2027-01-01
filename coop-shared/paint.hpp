// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Colours for every character of both games. A part is found by its original colour (Sly's blue, Bentley's green...),
// so no texture has to be known in advance. Without engine types: testable alone.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>
namespace slycoop::paint {
enum class Who:std::uint8_t{none,sly,bentley,murray,carmelita,guest};   // guest and up: the guards and bosses, one each
inline constexpr unsigned guests_most=31;
struct Tint{std::uint8_t r{},g{},b{},strength{};bool operator==(const Tint&)const=default;};
// hue in degrees (lo may be above hi: over the red end), saturation and brightness 0..1
struct Range{float lo,hi,sat0,sat1,val0,val1;};
struct Part{const char* key;const char* label;Range range;};
inline constexpr std::size_t max_parts=6;
using Look=std::array<Tint,max_parts>;   // one per part, in the order of the table
inline std::span<const Part> parts(Who w){
    // The first matching row wins. Greys and near-blacks (outlines, eyes, mouth) are never touched.
    static constexpr Part sly[]{{"clothes","Shirt, hat and boots",{195,255,.35f,1,.12f,1}},{"gold","Gloves, belt and cane",{30,62,.45f,1,.35f,1}},{"red","Pouch and straps",{340,15,.45f,1,.2f,1}},{"fur","Fur",{0,360,.0f,.30f,.30f,.92f}},{"dark","Dark parts",{0,360,0,1,0,.17f}},{"eyes","Eyes",{0,0,2,2,2,2}}};
    static constexpr Part bentley[]{{"skin","Skin",{70,165,.18f,1,.18f,1}},{"clothes","Vest, tie and helmet",{20,69,.15f,1,.18f,1}},{"blue","Bow tie and trim",{180,260,.25f,1,.15f,1}},{"red","Red parts",{340,19,.4f,1,.2f,1}},{"dark","Dark parts",{0,360,0,1,0,.17f}}};
    static constexpr Part murray[]{{"skin","Skin",{261,334,.20f,1,.10f,1}},{"clothes","Shirt",{170,260,.25f,1,.12f,1}},{"gold","Buckle and yellow parts",{30,64,.40f,1,.3f,1}},{"red","Mask, gloves and shoes",{335,20,.61f,1,.13f,1}},{"dark","Dark parts",{0,360,0,1,0,.17f}},{"eyes","Eyes",{0,0,2,2,2,2}}};
    static constexpr Part carmelita[]{{"clothes","Jacket and skirt",{185,260,.25f,1,.12f,1}},{"fur","Fur",{12,40,.35f,1,.3f,1}},{"gold","Boots and gold",{41,64,.35f,1,.3f,1}},{"red","Red parts",{330,11,.4f,1,.2f,1}},{"dark","Dark parts",{0,360,0,1,0,.17f}},{"eyes","Eyes",{0,0,2,2,2,2}}};
    // Guards and bosses have no parts in common but their colours.
    static constexpr Part guest[]{{"red","Red parts",{335,18,.35f,1,.15f,1}},{"gold","Brown and yellow parts",{18,68,.28f,1,.15f,1}},{"green","Green parts",{68,165,.2f,1,.12f,1}},{"clothes","Blue parts",{165,262,.2f,1,.12f,1}},{"purple","Purple and pink parts",{262,335,.2f,1,.12f,1}},{"fur","White and grey parts",{0,360,.0f,.2f,.35f,1}}};
    if(w>=Who::guest&&unsigned(w)<unsigned(Who::guest)+guests_most)return guest;
    switch(w){case Who::sly:return sly;case Who::bentley:return bentley;case Who::murray:return murray;case Who::carmelita:return carmelita;default:return {};}
}
// Ready-made outfits, by part name, so one list dresses everybody.
struct Dye{const char* part;std::uint8_t r,g,b;};struct Outfit{const char* name;std::array<Dye,6> dyes;};
inline constexpr Outfit outfits[]={
    {"Midnight",{{{"clothes",38,34,78},{"gold",150,160,190},{"red",70,40,120},{"blue",60,50,130},{"dark",40,40,95}}}},
    {"Golden thief",{{{"clothes",235,180,40},{"gold",250,235,170},{"red",150,70,20},{"blue",190,120,30},{"dark",110,70,15}}}},
    {"Ice",{{{"clothes",150,220,250},{"gold",235,245,255},{"red",90,150,230},{"blue",120,190,250},{"dark",50,110,170}}}},
    {"Crimson",{{{"clothes",190,25,35},{"gold",40,36,40},{"red",250,200,80},{"blue",130,15,25},{"dark",95,10,20}}}},
    {"Forest",{{{"clothes",40,120,60},{"gold",170,120,60},{"red",120,70,30},{"blue",30,90,70},{"dark",25,70,35}}}},
    {"Royal",{{{"clothes",110,45,170},{"gold",250,200,70},{"red",200,40,90},{"blue",80,40,140},{"dark",70,25,115}}}},
    {"Candy",{{{"clothes",255,130,190},{"gold",150,235,240},{"red",255,240,130},{"blue",190,150,255},{"dark",190,60,130}}}},
    {"Shadow",{{{"clothes",48,48,54},{"gold",110,110,120},{"red",80,80,90},{"blue",40,40,48},{"fur",90,90,100},{"dark",70,70,80}}}},
    {"Neon",{{{"clothes",30,245,55},{"gold",255,60,220},{"red",60,220,255},{"blue",255,240,40},{"dark",0,190,170}}}},
    {"Snow",{{{"clothes",240,242,250},{"gold",190,215,240},{"red",170,190,215},{"blue",215,228,245},{"dark",120,145,175}}}}};
inline Look dressed(Who w,const Outfit& o){Look l{};const auto p=parts(w);for(std::size_t i=0;i<p.size();++i)for(const auto& d:o.dyes)if(d.part&&std::string_view(d.part)==p[i].key)l[i]={d.r,d.g,d.b,255};return l;}
struct Hsv{float h,s,v;};
inline Hsv hsv(std::uint8_t r,std::uint8_t g,std::uint8_t b){
    const float R=r/255.f,G=g/255.f,B=b/255.f,mx=std::max({R,G,B}),mn=std::min({R,G,B}),d=mx-mn;float h=0;
    if(d>1e-5f){if(mx==R)h=60.f*std::fmod((G-B)/d,6.f);else if(mx==G)h=60.f*((B-R)/d+2.f);else h=60.f*((R-G)/d+4.f);if(h<0)h+=360.f;}
    return {h,mx>0?d/mx:0.f,mx};
}
inline bool in(const Range& q,const Hsv& c){
    const bool hue=q.lo<=q.hi?c.h>=q.lo&&c.h<=q.hi:c.h>=q.lo||c.h<=q.hi;return hue&&c.s>=q.sat0&&c.s<=q.sat1&&c.v>=q.val0&&c.v<=q.val1;
}
inline int part_of(Who w,std::uint8_t r,std::uint8_t g,std::uint8_t b){
    const auto c=hsv(r,g,b);const auto p=parts(w);for(std::size_t i=0;i<p.size();++i)if(in(p[i].range,c))return int(i);return -1;
}
// The new colour keeps the light and dark of the old one, so folds and shading stay.
// Dark parts have hardly any light of their own: `dark` lifts them enough to show the colour.
inline void pixel(std::uint8_t* p,const Tint& t,bool dark=false){
    if(!t.strength)return;const float lum=(.299f*p[0]+.587f*p[1]+.114f*p[2])/255.f,k=(dark?.55f:.25f)+1.35f*lum,f=t.strength/255.f;const float to[3]={t.r*k,t.g*k,t.b*k};
    for(int i=0;i<3;++i)p[i]=std::uint8_t(std::clamp(p[i]+(std::min(to[i],255.f)-p[i])*f,0.f,255.f));
}
// An eye is a small picture with an orange iris and little else of that colour. Its iris is the part "eyes"; the white stays.
inline bool iris(const Hsv& c){return c.h>=8&&c.h<=52&&c.s>=.5f&&c.v>=.14f;}
inline bool eye(std::span<const std::uint8_t> rgba){
    const std::size_t n=rgba.size()/4;if(n<256||n>4096)return false;std::size_t a=0,b=0;for(std::size_t i=0;i+3<rgba.size();i+=4){const auto c=hsv(rgba[i],rgba[i+1],rgba[i+2]);a+=iris(c);b+=c.v<.08f;}
    return a*100>=n*2&&a*100<=n*20&&b*100>=n*2;}
inline bool any(const Look& l){return std::any_of(l.begin(),l.end(),[](const Tint& t){return t.strength!=0;});}
// rgba, 4 bytes a pixel. True when something changed.
inline bool apply(Who w,const Look& look,std::span<std::uint8_t> rgba){
    if(!any(look))return false;bool changed=false;const auto p=parts(w);const std::size_t last=p.size()-1;const bool eyes=!p.empty()&&std::string_view(p[last].key)=="eyes"&&eye(rgba);
    for(std::size_t i=0;i+3<rgba.size();i+=4){
        if(eyes&&iris(hsv(rgba[i],rgba[i+1],rgba[i+2]))){if(look[last].strength){pixel(&rgba[i],look[last]);changed=true;}continue;}
        if(const int k=part_of(w,rgba[i],rgba[i+1],rgba[i+2]);k>=0&&look[std::size_t(k)].strength){pixel(&rgba[i],look[std::size_t(k)],std::string_view(p[std::size_t(k)].key)=="dark");changed=true;}}
    return changed;
}
inline std::uint64_t key(Who w,const Look& l){std::uint64_t h=14695981039346656037ull;const auto put=[&](std::uint8_t b){h^=b;h*=1099511628211ull;};put(std::uint8_t(w));for(const auto& t:l){put(t.r);put(t.g);put(t.b);put(t.strength);}return h;}
}
