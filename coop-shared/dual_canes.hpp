// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The two canes as Bandwidth of Thieves shows them (credits go to Jedebiah): the pair of short canes Sly holds in
// one of Sly 2's own worlds, read from the player's disc. Until they are there, and in Sly 3, the cane he has is drawn smaller.
#include "engine.hpp"
#include "dual_moves.hpp"
#include "scene.h"
#include "glob.h"
#include <memory>
#include <vector>
#if !COOP_SLY3
#include "scenesw.h"
#include "pcloader.h"
#include "light.h"
#include "render.h"
#include <chrono>
#include <glm/gtc/matrix_transform.hpp>
void OpenShareUpload(GLOBSET& gs);   // render.cpp
namespace slycoop::dual {
struct Pair{std::shared_ptr<GLOBSET> gs;SCENEGLOBSET base;std::vector<int> side;std::vector<glm::mat4> hold;bool failed=false;std::uint64_t lit=0;int tries=0;};
inline Pair pair_;
inline bool pair_ready(){
    constexpr int world=0x20;auto& p=pair_;if(p.gs)return true;if(p.failed)return false;
    const auto k=PckwsKeptWorld(world);if(k==PCKWS_None){RequestPcKeptWorld(world);return false;}if(k==PCKWS_Failed){p.failed=true;std::fprintf(stderr,"[Dual] the short canes' world did not load\n");return false;}if(k!=PCKWS_Ready)return false;
    auto* a=dynamic_cast<ALO*>(PloKeptFind(world,7,0x35));if(!a||!a->pglobset||a->axf.size()<=36){p.failed=true;return false;}
    auto gs=std::make_shared<GLOBSET>(*a->pglobset);for(auto& g:gs->aglob){g.pgl=nullptr;g.pvtxLitKey=nullptr;for(auto& s:g.asubglob)s.pgpu=nullptr;}
    const std::size_t n=gs->aglob.size();SCENEGLOBSET e;e.pglobset=gs;PlaceSceneEntry(a,e);if(e.amatGlob.size()!=n)e.amatGlob.resize(n,glm::mat4(1.f));if(e.aamatBone.size()!=n)e.aamatBone.resize(n);
    p.side.assign(n,0);p.hold.assign(n,glm::mat4(1.f));const glm::mat4 root=glm::inverse(a->axf[2]->matWorld);int found=0;
    for(std::size_t i=0;i<n;++i){const auto& g=gs->aglob[i];if(g.n0!=0x1014&&g.n0!=0x1030)continue;
        const auto& from=g.avtx.empty()&&g.iglobTemplate>=0&&g.iglobTemplate<int(n)?gs->aglob[std::size_t(g.iglobTemplate)]:g;const glm::mat4 m=e.aamatBone[i].empty()?e.amatGlob[i]:e.aamatBone[i][0];
        glm::vec3 mid(0);for(const auto& v:from.avtx)mid+=glm::vec3(m*glm::vec4(v.pos,1.f));
        if(from.avtx.empty())continue;   // its outline: below
        const bool left=(root*glm::vec4(mid/float(from.avtx.size()),1.f)).y>0;
        p.side[i]=left?1:2;p.hold[i]=glm::inverse(a->axf[left?29:36]->matWorld);++found;
        if(left){   // the left one turned half round its own length, so that both hooks look the same way
            const glm::mat4 h=p.hold[i]*m;glm::vec3 c(0);for(const auto& v:from.avtx)c+=glm::vec3(h*glm::vec4(v.pos,1.f));c/=float(from.avtx.size());
            glm::mat3 s(0.f);for(const auto& v:from.avtx){const glm::vec3 d=glm::vec3(h*glm::vec4(v.pos,1.f))-c;s+=glm::outerProduct(d,d);}
            glm::vec3 along(.3f,.5f,.8f);for(int k2=0;k2<64;++k2)along=glm::normalize(s*along);const glm::vec3 at=c-along*glm::dot(along,c);
            p.hold[i]=glm::translate(glm::mat4(1.f),at)*glm::rotate(glm::mat4(1.f),3.1415927f,along)*glm::translate(glm::mat4(1.f),-at)*p.hold[i];}
        std::fprintf(stderr,"[Dual] short cane: group %zu n0 %d %s owner %d kind %d points %zu bones %zu\n",i,g.n0,left?"left":"right",g.oidOwner,int(g.meshk),from.avtx.size(),e.aamatBone[i].size());}
    // the outline goes with its cane
    for(std::size_t i=0;i<n;++i){const auto& g=gs->aglob[i];if(p.side[i]||g.meshk!=MESHK_CelBorder)continue;for(std::size_t k2=0;k2<n;++k2)if(p.side[k2]&&gs->aglob[k2].n0==g.n0&&gs->aglob[k2].meshk==MESHK_Strips){p.side[i]=p.side[k2];p.hold[i]=p.hold[k2];break;}}
    if(!found){p.failed=true;std::fprintf(stderr,"[Dual] no short canes on that Sly\n");return false;}
    p.base=std::move(e);p.gs=std::move(gs);return true;}
// Both canes in these hands, as one more thing in the scene. False: not there yet.
inline bool canes(std::vector<SCENEGLOBSET>& out,const glm::mat4& right,const glm::mat4& left,int oid){
    if(!pair_ready())return false;auto& p=pair_;SCENEGLOBSET e;const std::size_t n=p.gs->aglob.size();e.oid=oid;e.pglobset=p.gs;e.fTransform=true;e.amatGlob=p.base.amatGlob;e.aamatBone=p.base.aamatBone;e.afVisible.assign(n,0);
    for(std::size_t i=0;i<n;++i)if(p.side[i]){const glm::mat4 m=(p.side[i]==1?left:right)*p.hold[i];e.amatGlob[i]=m*e.amatGlob[i];for(auto& b:e.aamatBone[i])b=m*b;e.afVisible[i]=1;}
    e.fBounds=true;e.posBounds=(glm::vec3(right[3])+glm::vec3(left[3]))*.5f;e.sBoundsRadius=220.f;e.sMRD=100000.f;
    const auto now=std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    if(!p.lit||now-p.lit>=1000){p.lit=now;SCENE s;s.aglobset.push_back(e);ApplyLighting(s,WorldLights());OpenShareUpload(*p.gs);for(const auto& g:p.gs->aglob)if(g.pgl&&!g.avtx.empty()&&g.meshk==MESHK_Strips)UpdateGlobColorsGpu(g);}
    out.push_back(std::move(e));return true;}
}
#else
namespace slycoop::dual {inline bool canes(std::vector<SCENEGLOBSET>&,const glm::mat4&,const glm::mat4&,int){return false;}}
#endif
