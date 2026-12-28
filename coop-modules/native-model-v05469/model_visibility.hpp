// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Actual live sender's native per-part/per-group visibility, exact validated local topology.
// The receiver's inactive stock template is NOT an oracle for remote current visibility.
#include "model_catalog.hpp"
#include "../hero-observation-v05469/visibility_wire.hpp"
#include "activate.h"
namespace slycoop::model05469 {
namespace hv=slycoop::heroobs05469;
inline const SCENEGLOBSET* actual_scene_row(const SourcePart& p,const SCENE& scene,const std::vector<ALO*>& alos){
    const SCENEGLOBSET* row=nullptr;
    for(std::size_t k=0;k<scene.aglobset.size()&&k<alos.size();++k){const auto& e=scene.aglobset[k];
        if(alos[k]!=p.local||!e.pglobset||!p.scene||e.pglobset!=p.scene->pglobset||e.fForeground||e.irtgt!=-1||!e.fTransform)continue;
        if(row)return nullptr;row=&e;
    }return row;
}
inline const GLOB* group_geometry(const GLOBSET& mesh,std::size_t k){
    if(k>=mesh.aglob.size())return nullptr;const auto& g=mesh.aglob[k];
    const auto i=g.iglobTemplate>=0?std::size_t(g.iglobTemplate):k;return i<mesh.aglob.size()?&mesh.aglob[i]:nullptr;
}
inline bool actual_part_visible(const ALO* a,const SCENEGLOBSET& row){
    return a&&FBasicLive(a)&&a->fInWorld&&!a->fRemoved&&std::isfinite(row.gAlpha)&&row.gAlpha>0.001f&&
        FAloDrawn(g_psw,a)&&a->gFade>0.02f;   // the draw pass's own test: it runs after this capture and hides dormant effects
}
inline std::optional<std::vector<hv::PartVisibility>> capture_visibility(const ModelView& model,const SCENE& scene,const std::vector<ALO*>& alos){
    if(!model.ref.root||!FBasicLive(model.ref.root)||model.parts.empty()||model.parts.size()>48)return {};
    std::vector<hv::PartVisibility> out;out.reserve(model.parts.size());bool skin=false;
    for(const auto& part:model.parts){
        if(!part.local||!FBasicLive(part.local)||!part.scene||!part.scene->pglobset||part.local->oid<=0)return {};
        const auto n=part.scene->pglobset->aglob.size();if(!n||n>256)return {};
        hv::PartVisibility v;v.oid=part.local->oid;v.groups=static_cast<std::uint16_t>(n);v.bits.assign((n+7)/8,0);
        const auto* row=actual_scene_row(part,scene,alos);
        // Missing active row is ambiguous. Inactive/removal is actual legitimate zero visibility.
        if(!row){if(!model.ref.kept()&&part.local->fInWorld&&!part.local->fRemoved)return {};}   // a borrowed model: what is not in this scene is not shown
        else if(model.ref.kept()?std::isfinite(row->gAlpha)&&row->gAlpha>0.001f&&part.local->gFade>0.02f:actual_part_visible(part.local,*row)){
            if(row->afVisible.size()!=n)return {};
            const auto& mesh=*part.scene->pglobset;
            for(std::size_t k=0;k<n;++k){const auto& g=mesh.aglob[k];const auto* geom=group_geometry(mesh,k);
                if(!geom||!geom->pgl||!ordinary_group(g,*geom)||!row->afVisible[k]||!FAloGlobShown(part.local,g.n0,!(g.grfGroup&0x800)))continue;
                v.bits[k/8]|=std::uint8_t(1u<<(k%8));if(!geom->abone.empty()&&geom->meshk==MESHK_Strips)skin=true;
            }
        }
        out.push_back(std::move(v));
    }
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.oid<b.oid;});
    for(std::size_t n=1;n<out.size();++n)if(out[n-1].oid>=out[n].oid)return {};
    if(!skin)return {};return out;
}
inline bool apply_visibility(ModelView& local,std::span<const hv::PartVisibility> sender){
    if(sender.size()!=local.parts.size()||local.scenes.size()!=local.parts.size()||sender.empty())return false;
    // All topology validated before mutating any local owned temporary scene records.
    std::vector<std::vector<std::uint8_t>> values(local.parts.size());bool skin=false;
    std::vector<bool> used(sender.size());
    for(std::size_t i=0;i<local.parts.size();++i){const auto& part=local.parts[i];if(!part.local||!part.scene||!part.scene->pglobset)return false;
        const auto k=std::find_if(sender.begin(),sender.end(),[&](const auto& x){return x.oid==part.local->oid;});
        if(k==sender.end())return false;const auto idx=std::size_t(k-sender.begin());if(used[idx])return false;used[idx]=true;
        const auto& mesh=*part.scene->pglobset;const auto n=mesh.aglob.size();if(!n||n>256||k->groups!=n||k->bits.size()!=(n+7)/8)return false;
        if(n%8&&(k->bits.back()&std::uint8_t(0xFFu<<(n%8))))return false;
        auto& visible=values[i];visible.assign(n,0);
        for(std::size_t g=0;g<n;++g)if(k->shown(g)){
            const auto* geom=group_geometry(mesh,g);if(!geom||!geom->pgl||!ordinary_group(mesh.aglob[g],*geom))return false;
            visible[g]=1;skin|=!geom->abone.empty()&&geom->meshk==MESHK_Strips;
        }
    }
    if(!skin)return false;
    for(std::size_t i=0;i<values.size();++i)local.scenes[i].afVisible=std::move(values[i]);
    return true;
}
}
