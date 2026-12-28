// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Local model source, no game asset fetch; clone consumes native records/skin references read-only.
#include "model_reference.hpp"
#include "../native-puppet-v05469/native_puppet.hpp"
#include "xf.h"
#include "bone.h"
#include "scene.h"
#include <set>

void OpenShareUpload(GLOBSET& gs);   // render.cpp
namespace slycoop::model05469 {
namespace pup=slycoop::puppet05469;
using pup::SourcePart;
using pup::Root;
struct Fingerprint {
    std::uint64_t value=14695981039346656037ull;
    void add(std::uint32_t x){for(unsigned n=0;n<4;++n){value^=std::uint8_t(x>>(n*8));value*=1099511628211ull;}}
};
inline bool under(const LO* x,const LO* root){for(unsigned n=0;x&&n<128;++n,x=x->paloParent)if(x==root)return true;return false;}
inline bool hidden_part(const ALO* a,const Reference& ref,const PCCHARDEF* def) {
    for(auto* q=static_cast<const LO*>(a);q&&q!=ref.root;q=q->paloParent) {
        if(q->fRemoveAtStart)return true;
        if(def&&def->aoidHide)for(auto* n=def->aoidHide;*n!=-1;++n)if(q->oid==*n)return true;
    }
    return false;
}
// Mixed stock avatar is a visible character model, not the source's dormant FX templates.
// Native render.cpp: 3/4 opaque character strips, 5/6 blended strips; 1 additive,
// 7/8 shadows, 11/13 projected volumes, 22+ foreground. Keep ordinary meshes/cel borders
// and legitimate blended material. Never copy camera-facing effect cards/screen meshes.
inline bool ordinary_group(const GLOB& group,const GLOB& geometry) {
    // Native -1 is no billboard; 0/1/2 are billboard render modes.
    if(group.rtck!=-1)return false;
    const int kind=group.rp&31;
    if(geometry.meshk==MESHK_CelBorder)return kind<22&&kind!=11&&kind!=13;
    if(geometry.meshk!=MESHK_Strips)return false;
    return kind==0||kind==2||kind==3||kind==4||kind==5||kind==6||kind==9||kind==10; // native non-additive world/opaque/blended strips; sender mask remains required
}
inline bool hidden_group(const GLOB& g,const PCCHARDEF* def){
    if(def&&def->an0Hide)for(auto* n=def->an0Hide;*n!=-1;++n)if(g.n0==*n)return true;
    return (g.grfGroup&0x800)!=0;
}
inline bool add_record(Fingerprint& f,const XF* x,const ALO* root){
    if(!x||!x->palo||!under(x->palo,root)||!FBasicLive(x->palo))return false;
    auto& a=x->palo->axf;auto it=std::find_if(a.begin(),a.end(),[&](const auto& y){return y.get()==x;});
    if(it==a.end())return false;
    f.add(std::uint32_t(x->palo->oid));f.add(std::uint32_t(it-a.begin()));return true;
}
struct ModelView {
    Reference ref;
    Root basis;
    std::uint64_t layout{}; // actual local loaded topology, independent of pointer values and native SW epoch
    std::vector<SCENEGLOBSET> scenes;
    std::vector<SourcePart> parts;
    ModelView()=default;ModelView(const ModelView&)=delete;ModelView& operator=(const ModelView&)=delete;
    ModelView(ModelView&&)=default;ModelView& operator=(ModelView&&)=default;
};
struct CatalogProof {
    const char* reason="model unavailable";
    int oid=-1,cid=-1;
    std::size_t parts{},scene_geometry{},raw_geometry{},gpu_groups{},skin_groups{};
    std::uint64_t layout{};
};
// Native scene construction may own a lit GLOBSET copy. Resolve the real loaded scene entry
// by exact ALO pointer and verify it has the same local geometry topology as that ALO.
inline bool same_geometry(const GLOBSET& a,const GLOBSET& b){
    if(a.aglob.size()!=b.aglob.size())return false;
    for(std::size_t i=0;i<a.aglob.size();++i){const auto& x=a.aglob[i];const auto& y=b.aglob[i];
        if(x.n0!=y.n0||x.oidOwner!=y.oidOwner||x.meshk!=y.meshk||x.iglobTemplate!=y.iglobTemplate||x.abone.size()!=y.abone.size()||x.avtx.size()!=y.avtx.size()||x.aindex.size()!=y.aindex.size())return false;
    }return true;
}
inline std::shared_ptr<GLOBSET> rendered_geometry(ALO* a,const SCENE* scene,const std::vector<ALO*>* alos,bool& from_scene){
    from_scene=false;if(!a||!a->pglobset)return {};
    std::shared_ptr<GLOBSET> found;
    if(scene&&alos)for(std::size_t i=0;i<scene->aglobset.size()&&i<alos->size();++i){
        const auto& row=scene->aglobset[i];if((*alos)[i]!=a||!row.pglobset||row.fForeground||row.irtgt!=-1||!row.fTransform)continue;
        if(!same_geometry(*a->pglobset,*row.pglobset))return {}; // never substitute a different actual mesh
        if(found&&found!=row.pglobset)return {}; // ambiguous extra scene geometry
        found=row.pglobset;
    }
    if(found){from_scene=true;return found;}
    return a->pglobset; // only actual raw GPU-ready group can later be staged
}
inline std::optional<ModelView> capture(SW* sw,ca::Character c,const SCENE* native_scene=nullptr,const std::vector<ALO*>* alos=nullptr,CatalogProof* proof=nullptr) {
    CatalogProof localProof;auto& pr=proof?*proof:localProof;pr={};
    auto ref=resolve(sw,c);if(!ref)return {};pr.oid=ref->template_oid;pr.cid=ref->template_cid;pr.reason="source anchor";
    // Native local tango swaps Sly's active geometry. Do not pass off a swapped mesh as stock Sly.
    if(c==ca::Character::sly&&ref->root==PloPoCurrent(sw)&&IdefPcCharSlyOutfit()>=0)return {};
    const auto* def=ref->kept()?model_def(c):nullptr;
    const XF* rootxf=PxfObj(ref->root);if(!rootxf&&!ref->root->axf.empty())rootxf=ref->root->axf[0].get();
    pr.reason="root";if(!rootxf||!pup::detail::finite4x4(rootxf->matWorld))return {};
    const auto& m=rootxf->matWorld;const float yaw=std::atan2(m[0][1],m[0][0]);
    const Root basis{glm::vec3(m[3]),yaw};pr.reason="basis";if(!pup::detail::basis(basis))return {};
    pr.reason="part";
    std::vector<ALO*> objects;
    for(const auto& item:ref->world->aploAll) {
        auto* a=dynamic_cast<ALO*>(item.get());
        if(!a||!FBasicLive(a)||!under(a,ref->root)||!a->pglobset||a->pglobset->aglob.empty()||hidden_part(a,*ref,def))continue;
        // Mesh-bearing neutral part or exact model root; exclude unrelated actors/effects/scripts.
        if(a!=ref->root&&a->Cid()!=S3CID(0x30)&&a->Cid()!=S3CID(0x31)&&a->Cid()!=S3CID(0x32))continue;
        if(a->pglobset->aglob.size()>512){pr.reason="too many groups";pr.oid=a->oid;return {};}
        if(objects.size()>=48){pr.reason="too many parts";return {};}
        objects.push_back(a);
    }
    std::sort(objects.begin(),objects.end(),[](auto* a,auto* b){return a->oid<b->oid;});
    // Copies that share one number cannot be told apart on the other side: leave them all out (never the body itself).
    for(std::size_t n=0;n<objects.size();){std::size_t e=n+1;while(e<objects.size()&&objects[e]->oid==objects[n]->oid)++e;
        if(e-n<2){n=e;continue;}
        for(std::size_t k=n;k<e;++k)if(objects[k]==ref->root){pr.reason="body number twice";return {};}
        objects.erase(objects.begin()+std::ptrdiff_t(n),objects.begin()+std::ptrdiff_t(e));}
    ModelView out;out.ref=*ref;out.basis=basis;out.scenes.reserve(objects.size());out.parts.reserve(objects.size());
    Fingerprint key;key.add(std::uint32_t(c));key.add(std::uint32_t(objects.size()));bool any_skin=false;std::size_t totalBones=0;
    pr.parts=objects.size();pr.reason="source mesh or skin";
    for(auto* a:objects) {
        key.add(std::uint32_t(a->oid));key.add(std::uint32_t(a->Cid()));key.add(std::uint32_t(a->axf.size()));
        for(const auto& xf:a->axf){if(!xf||!add_record(key,xf.get(),ref->root))return {};key.add(std::uint32_t(xf->kind));key.add(xf->tag);}
        const auto* binds=ref->kept()?PaabindKept(a):PaabindOfAlo(a);
        bool fromScene=false;auto geomset=rendered_geometry(a,native_scene,alos,fromScene);if(!geomset){pr.reason="ambiguous scene geometry";return {};}
        if(ref->kept())OpenShareUpload(*geomset);   // this game may never have shown it
        if(fromScene)++pr.scene_geometry;else ++pr.raw_geometry;
        SCENEGLOBSET scene;scene.pglobset=std::move(geomset);scene.oid=a->oid;scene.fTransform=true;const auto& mesh=*scene.pglobset;
        const std::size_t n=mesh.aglob.size();scene.amatGlob.resize(n,glm::mat4(1));scene.afVisible.resize(n);scene.aamatBone.resize(n);scene.apxfOwner.resize(n);scene.fOwners=true;key.add(std::uint32_t(n));
        for(std::size_t k=0;k<n;++k){const auto& g=mesh.aglob[k];const auto bidx=g.iglobTemplate>=0&&g.abone.empty()?std::size_t(g.iglobTemplate):k;if(bidx>=n)return {};const auto& geom=mesh.aglob[bidx];
            key.add(std::uint32_t(g.n0));key.add(std::uint32_t(geom.meshk));key.add(std::uint32_t(geom.abone.size()));
            const XF* owner=g.oidOwner>=0?PxfFindAlo(a,g.oidOwner):nullptr;if(!owner&&!a->axf.empty())owner=a->axf[0].get();scene.apxfOwner[k]=owner;
            if(!add_record(key,owner,ref->root)){key.add(0xFFFFFFFFu);continue;}
            scene.amatGlob[k]=owner->matWorld*(g.fMatrix?g.dmat:glm::mat4(1));
            if(!pup::detail::finite4x4(scene.amatGlob[k]))return {};
            // Never mutate/upload a shared/absent geometry object here; only use GPU-ready local mesh.
            const bool drawable=ordinary_group(g,geom)&&!hidden_group(g,def)&&geom.pgl;
            if(drawable)++pr.gpu_groups;
            if(!geom.abone.empty()){
                if(!binds||bidx>=binds->size()||(*binds)[bidx].empty()||(*binds)[bidx].size()>256)return {};
                const auto& group=(*binds)[bidx];totalBones+=group.size();if(totalBones>8192)return {};
                for(const auto& b:group)if(!add_record(key,b.pxfBone,ref->root)||!pup::detail::finite4x4(b.matBind))return {};
                if(!FGlobBoneMatricesOf(binds,int(bidx),&scene.aamatBone[k])||scene.aamatBone[k].size()!=group.size())return {};
                any_skin|=drawable;if(drawable)++pr.skin_groups;
            }
            any_skin|=drawable&&ref->kept();   // the flying guard is all rigid pieces
            scene.afVisible[k]=drawable?1:0;
        }
        out.scenes.push_back(std::move(scene));out.parts.push_back({a,&out.scenes.back(),binds});
    }
    if(!any_skin||out.parts.empty()||!key.value)return {};
    out.layout=key.value;pr.layout=out.layout;pr.reason="ready";return out;
}
}
