// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Our own DJ table, TV and mirror, for the builder: plain shapes with their own colours, in a material of this map.
#include "engine.hpp"
#include "scene.h"
#include "alo.h"
#include "sw.h"
#include <array>
#include <cmath>
#include <memory>
#include <vector>
void OpenShareUpload(GLOBSET& gs);                                     // render.cpp
void CoopScreenBind(int oid,int screen);                               // paint_gl.inc: 0 plain white, 1 the film, 2 the DJ's lights
namespace slycoop::furniture {
enum class Piece{dj,tv,mirror};
struct Rgb{int r,g,b;};
struct Part{std::vector<VTXGLOB> v;std::vector<std::uint32_t> tri;int screen=0;};
struct Builder{
    std::vector<Part> part;Part* p{};
    static std::uint32_t ink(Rgb c,float k){const auto f=[&](int x){return std::uint32_t(std::min(255.f,std::max(0.f,float(x)*k*.5f)));};return 0x80000000u|f(c.b)<<16|f(c.g)<<8|f(c.r);}   // half is full light
    static float light(glm::vec3 n){return .46f+.24f*n.z-.10f*n.x+.06f*n.y;}
    void quad(glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d,Rgb col,float glow=0){   // anticlockwise from outside
        const auto n=glm::normalize(glm::cross(b-a,c-a));const auto at=std::uint32_t(p->v.size());const glm::vec2 uv[4]={{0,1},{1,1},{1,0},{0,0}};int i=0;
        for(const auto& q:{a,b,c,d}){VTXGLOB x{};x.pos=q;x.normal=n;x.uv=uv[i++];x.rgbaA=x.rgbaSrc=ink(col,glow>0?glow:light(n));x.rgbaB=0x80000000u;p->v.push_back(x);}for(std::uint32_t k:{0u,1u,2u,0u,2u,3u})p->tri.push_back(at+k);}
    void box(glm::vec3 l,glm::vec3 h,Rgb c,float glow=0){
        quad({l.x,h.y,l.z},{l.x,l.y,l.z},{l.x,l.y,h.z},{l.x,h.y,h.z},c,glow);quad({h.x,l.y,l.z},{h.x,h.y,l.z},{h.x,h.y,h.z},{h.x,l.y,h.z},c,glow);quad({l.x,l.y,l.z},{h.x,l.y,l.z},{h.x,l.y,h.z},{l.x,l.y,h.z},c,glow);
        quad({h.x,h.y,l.z},{l.x,h.y,l.z},{l.x,h.y,h.z},{h.x,h.y,h.z},c,glow);quad({l.x,l.y,h.z},{h.x,l.y,h.z},{h.x,h.y,h.z},{l.x,h.y,h.z},c,glow);quad({l.x,h.y,l.z},{h.x,h.y,l.z},{h.x,l.y,l.z},{l.x,l.y,l.z},c,glow);}
    // A disc: lying (axis z) or facing the player (axis x, towards -x).
    void disc(glm::vec3 o,float r,float thick,bool lying,Rgb c,float glow=0){
        constexpr int n=20;const auto at=[&](int i,float t){const float a=6.2831853f*float(i)/n;return lying?o+glm::vec3(r*std::cos(a),r*std::sin(a),t):o+glm::vec3(-t,-r*std::cos(a),r*std::sin(a));};
        for(int i=0;i<n;++i){quad(at(i,0),at(i+1,0),at(i+1,thick),at(i,thick),c,glow);const auto m=o+(lying?glm::vec3(0,0,thick):glm::vec3(-thick,0,0));quad(m,at(i,thick),at(i+1,thick),m+glm::vec3(1e-3f,1e-3f,1e-3f),c,glow);}}
    void next(int screen){part.push_back({});p=&part.back();p->screen=screen;}
};
inline std::vector<Part> shape(Piece what){
    Builder b;b.part.reserve(4);b.next(0);
    if(what==Piece::dj){
        const Rgb wood{70,40,110},dark{38,38,46},metal{150,152,165},black{22,22,26};
        b.box({-26,-92,0},{30,92,72},wood);b.box({-34,-100,72},{36,100,78},dark);
        for(int s:{-1,1}){b.disc({0,55.f*float(s),78},27,3,true,metal);b.disc({0,55.f*float(s),81},24,1.5f,true,black);b.disc({0,55.f*float(s),82.5f},8,.6f,true,s<0?Rgb{235,60,60}:Rgb{60,150,235});b.box({18,55.f*float(s)-2,81},{22,55.f*float(s)+20,85},metal);
            b.box({-22,132.f*float(s)-26,0},{26,132.f*float(s)+26,128},dark);b.disc({-22,132.f*float(s),38},21,3,false,metal);b.disc({-25,132.f*float(s),38},16,1,false,black);b.disc({-22,132.f*float(s),92},14,3,false,metal);b.disc({-25,132.f*float(s),92},9,1,false,black);}
        b.box({-22,-19,78},{24,19,86},metal);for(int i=0;i<3;++i)for(int j=-1;j<2;++j)b.box({-14.f+12.f*float(i),11.f*float(j)-2.5f,86},{-9.f+12.f*float(i),11.f*float(j)+2.5f,89},i==0?Rgb{250,190,60}:i==1?Rgb{70,220,120}:Rgb{235,80,170},1.3f);
        b.next(2);b.quad({-26.6f,84,12},{-26.6f,-84,12},{-26.6f,-84,62},{-26.6f,84,62},{255,255,255},1.f);
    }else if(what==Piece::tv){
        const Rgb wood{120,74,40},dark{40,38,40},metal{170,170,180};
        b.box({-12,-46,0},{32,46,8},dark);b.box({2,-12,8},{18,12,38},dark);b.box({-18,-86,38},{30,86,168},wood);b.box({-20,-79,45},{-18,79,161},dark);b.box({30,-60,52},{46,60,150},dark);
        b.box({6,-3,168},{12,3,172},metal);for(int s:{-1,1})for(int i=0;i<8;++i)b.box({8,float(s)*(2.f+4.5f*float(i))-1.6f,170.f+5.5f*float(i)},{10,float(s)*(2.f+4.5f*float(i))+1.6f,176.5f+5.5f*float(i)},metal);
        b.next(1);b.quad({-20.6f,74,48},{-20.6f,-74,48},{-20.6f,-74,158},{-20.6f,74,158},{255,255,255},1.15f);
    }else{
        const Rgb gold{225,170,60},glass{150,205,235},shine{225,245,255},dark{90,60,30};
        b.box({-6,-52,6},{6,52,178},gold);b.box({-16,-40,0},{16,-30,8},dark);b.box({-16,30,0},{16,40,8},dark);b.quad({-6.5f,43,15},{-6.5f,-43,15},{-6.5f,-43,169},{-6.5f,43,169},glass,.85f);
        b.quad({-6.9f,30,60},{-6.9f,18,40},{-6.9f,-26,130},{-6.9f,-14,150},shine,1.05f);b.quad({-6.9f,34,40},{-6.9f,30,33},{-6.9f,-6,90},{-6.9f,-2,97},shine,1.05f);
    }
    return b.part;
}
struct Made{std::shared_ptr<GLOBSET> gs;int screen=0;};
inline const void* made_in=nullptr;inline unsigned made_serial=0;inline std::array<std::vector<Made>,3> made;
// A solid material this map already draws with, in two layers (its own colour, then the lamps' light); its picture is
// swapped for ours.
inline const GLOBSET* like(SW* sw,const GLOB*& glob,const SUBGLOB*& sub){
    for(const auto& p:sw->aploAll)if(const auto* a=dynamic_cast<const ALO*>(p.get());a&&a->pglobset)for(const auto& g:a->pglobset->aglob)if(g.meshk==MESHK_Strips&&!g.avtx.empty()&&g.abone.empty()&&g.pgl&&g.rtck==-1&&!g.psaa&&!g.pwrbg&&g.iSpec<0)
        for(const auto& s:g.asubglob)if(s.pshd&&s.pshd->shdk==SHDK2_Lit&&s.pshd->grfshd==2&&!s.pshd->psaa&&!s.psaa&&!s.pshd->unSelfIllum&&s.pshd->atex.size()==1&&s.pshd->atex[0].apbmp.size()==1&&s.pshd->argba[0]==0xFFFFFFFFu){glob=&g;sub=&s;return a->pglobset.get();}
    return nullptr;
}
inline std::shared_ptr<GLOBSET> made_from(const GLOBSET* from,const GLOB* g0,const SUBGLOB* s0,Part& p){auto gs=std::make_shared<GLOBSET>(*from);GLOB g=*g0;SUBGLOB s=*s0;g.pgl=nullptr;g.abone.clear();g.iglobTemplate=-1;g.fMatrix=false;g.dmat=glm::mat4(1.f);g.oidOwner=-1;g.pvtxLitKey=nullptr;s.pgpu=nullptr;s.ivtxFirst=0;s.cvtx=std::uint32_t(p.v.size());s.firstIndex=0;s.indexCount=std::uint32_t(p.tri.size());
        glm::vec3 lo(1e9f),hi(-1e9f);for(const auto& v:p.v)lo=glm::min(lo,v.pos),hi=glm::max(hi,v.pos);g.avtx=std::move(p.v);g.aindex=std::move(p.tri);g.posCenter=(lo+hi)*.5f;g.sRadius=glm::length(hi-lo)*.5f;g.asubglob.assign(1,s);gs->aglob.clear();gs->aglob.push_back(std::move(g));gs->sRadius=glm::length(glm::max(glm::abs(lo),glm::abs(hi)));OpenShareUpload(*gs);return gs;}
inline std::shared_ptr<GLOBSET> made_of(SW* sw,Part p){const GLOB* g0=nullptr;const SUBGLOB* s0=nullptr;const auto* from=like(sw,g0,s0);return from?made_from(from,g0,s0,p):nullptr;}
inline const std::vector<Made>& pieces(SW* sw,Piece what){
    if(made_in!=sw||made_serial!=sw->serial){made_in=sw;made_serial=sw->serial;for(auto& m:made)m.clear();}auto& out=made[std::size_t(what)];if(!out.empty())return out;
    static const void* told=nullptr;const GLOB* g0=nullptr;const SUBGLOB* s0=nullptr;const auto* from=like(sw,g0,s0);if(!from){if(told!=sw){told=sw;std::fprintf(stderr,"[Build] no plain material here\n");}return out;}
    for(auto& p:shape(what))out.push_back({made_from(from,g0,s0,p),p.screen});
    return out;
}
inline void picture(SW* sw,Piece what,const glm::mat4& m,int oid,float size,std::vector<SCENEGLOBSET>& out){
    int k=0;for(const auto& p:pieces(sw,what)){if(!p.gs->aglob[0].pgl)continue;SCENEGLOBSET e;e.oid=oid+0x400000*k++;e.pglobset=p.gs;e.fTransform=true;e.amatGlob.assign(1,m);e.aamatBone.resize(1);e.afVisible.assign(1,1);e.fBounds=true;e.posBounds=glm::vec3(m*glm::vec4(p.gs->aglob[0].posCenter,1.f));e.sBoundsRadius=p.gs->aglob[0].sRadius*size*1.2f;e.sMRD=100000.f;CoopScreenBind(e.oid,p.screen);out.push_back(std::move(e));}
}
struct Ball{glm::vec3 at;float r;};   // what holds a player off it
inline std::vector<Ball> balls(Piece what){std::vector<Ball> v;const float half=what==Piece::dj?135.f:what==Piece::tv?62.f:34.f,r=what==Piece::dj?42.f:what==Piece::tv?36.f:18.f,top=what==Piece::dj?78.f:168.f;for(float y=-half;y<=half+.1f;y+=what==Piece::dj?45.f:what==Piece::tv?62.f:34.f)for(float z=r*.7f;z<=top;z+=r*1.3f)v.push_back({{0,y,z},r});return v;}
}
