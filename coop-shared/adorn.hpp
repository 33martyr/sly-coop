// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The belt emblem and the mask on Sly, his own and his friends': our shapes (adorn_shapes.hpp) in the material of his cane's
// hook, whose gold the painting (paint_gl.inc) turns into the colour chosen.
#include "adorn_shapes.hpp"
#include "engine.hpp"
#include "looks.hpp"
#include <map>
#include <memory>
void OpenShareUpload(GLOBSET& gs);   // render.cpp
void CoopPaintBind(int oid,int slot);
void CoopPaintStyle(int slot,slycoop::paint::Who who,const slycoop::paint::Look& look);
namespace slycoop::adorn {
#if COOP_SLY3
inline constexpr int hips=345,head=7839;
#else
inline constexpr int hips=312,head=4260;
#endif
// Those two joints at rest: from their own space into the body's.
inline glm::mat4 rest_of(bool of_head){glm::mat4 m(1.f);if(of_head){m[0]={0,0,1,0};m[1]={-1,0,0,0};m[2]={0,-1,0,0};m[3]={-.2f,.2f,81.5f,1};}else{m[0]={0,0,1,0};m[1]={0,-1,0,0};m[2]={1,0,0,0};m[3]={-3.1f,0,8.3f,1};}return m;}
inline std::shared_ptr<GLOBSET> of_cane;inline std::map<std::pair<int,std::uint32_t>,std::shared_ptr<GLOBSET>> made;   // made from this world's cane
inline std::shared_ptr<GLOBSET> build(const Mesh& m,const paint::Tint& t){   // own: what the material adds in every light
    const std::uint32_t own=0x80000000u|std::uint32_t(t.b*45/100)<<16|std::uint32_t(t.g*45/100)<<8|std::uint32_t(t.r*45/100);
   
    const GLOB* like=nullptr;for(const auto& g:of_cane->aglob)if(g.meshk==MESHK_Strips&&!g.avtx.empty()&&!g.asubglob.empty()&&g.asubglob[0].pshd){like=&g;break;}
    if(!like||m.tri.empty())return nullptr;auto gs=std::make_shared<GLOBSET>(*of_cane);GLOB g=*like;g.pgl=nullptr;g.abone.clear();g.iglobTemplate=-1;g.fMatrix=false;g.dmat=glm::mat4(1.f);g.oidOwner=-1;g.grfMesh|=0x10;g.pvtxLitKey=nullptr;
    SUBGLOB s=like->asubglob[0];VTXGLOB base=like->avtx[std::min<std::size_t>(s.ivtxFirst,like->avtx.size()-1)];const auto light=[](const VTXGLOB& v){return (v.rgbaA&255)+(v.rgbaA>>8&255)+(v.rgbaA>>16&255);};for(std::uint32_t i=0;i<like->asubglob[0].cvtx&&like->asubglob[0].ivtxFirst+i<like->avtx.size();++i)if(const auto& v=like->avtx[like->asubglob[0].ivtxFirst+i];light(v)>light(base))base=v;s.pgpu=nullptr;s.ivtxFirst=0;s.cvtx=std::uint32_t(m.v.size());s.firstIndex=0;s.indexCount=std::uint32_t(m.tri.size());g.asubglob.assign(1,s);
    g.avtx.clear();glm::vec3 lo(1e9f),hi(-1e9f);for(const auto& v:m.v){VTXGLOB x=base;x.pos={v.at[0],v.at[1],v.at[2]};x.normal={v.n[0],v.n[1],v.n[2]};x.rgbaA=own;x.rgbaB=0x58D0D0D0u;if(v.dark){x.rgbaA&=0xFF000000u;x.rgbaB&=0xFF000000u;x.rgbaSrc&=0xFF000000u;x.fUnbaked=0;}g.avtx.push_back(x);lo=glm::min(lo,x.pos);hi=glm::max(hi,x.pos);}
    g.aindex=m.tri;g.posCenter=(lo+hi)*.5f;g.sRadius=glm::length(hi-lo)*.5f;gs->aglob.clear();gs->aglob.push_back(std::move(g));gs->sRadius=glm::length(hi);OpenShareUpload(*gs);return gs;}
inline void emit(std::vector<SCENEGLOBSET>& out,const std::shared_ptr<GLOBSET>& cane,int slot,const looks::Style& s,const glm::mat4* belt,const glm::mat4* face){
    if(!cane||slot<0||slot>8)return;if(of_cane!=cane){of_cane=cane;made.clear();}
    for(int k=0;k<2;++k){const int which=k?s.mask:s.emblem;const glm::mat4* j=k?face:belt;if(which<=0||which>=(k?mask_count:emblem_count)||!j)continue;paint::Tint t=k?s.mask_tint:s.emblem_tint;if(!t.strength)t={250,196,40,255};
        if(made.size()>64)made.clear();auto& gs=made[{k*100+which,std::uint32_t(t.r)<<16|std::uint32_t(t.g)<<8|t.b}];if(!gs)gs=build(k?mask(which):emblem(which),t);if(!gs||!gs->aglob[0].pgl)continue;
        for(auto* c:{&t.r,&t.g,&t.b})*c=std::uint8_t(int(*c)*7/10);
        const int oid=0x7F400000+slot*2+k,style=9+slot*2+k;const glm::mat4 m=*j*glm::inverse(rest_of(k!=0));SCENEGLOBSET e;e.oid=oid;e.pglobset=gs;e.fTransform=true;e.amatGlob.assign(1,m);e.aamatBone.resize(1);e.afVisible.assign(1,1);e.fBounds=true;e.posBounds=glm::vec3(m*glm::vec4(gs->aglob[0].posCenter,1.f));e.sBoundsRadius=60.f;e.sMRD=100000.f;
        paint::Look l{};const auto parts=paint::parts(paint::Who::sly);for(std::size_t i=0;i<parts.size();++i)if(std::string_view(parts[i].key)=="gold")l[i]=t;CoopPaintStyle(style,paint::Who::sly,l);CoopPaintBind(oid,style);out.push_back(std::move(e));}
}
}
