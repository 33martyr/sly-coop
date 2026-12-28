// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Complete local model skeleton catalog and exact joint-key gate for the visual-only pilot.
#include "../native-model-v05469/model_catalog.hpp"
#include "../session-runtime-v05469/skeleton_pose.hpp"
#include <map>
namespace slycoop::heroobs05469 {
namespace models=slycoop::model05469;
namespace sk=slycoop::skel05469;
using Key=std::pair<std::int32_t,std::uint16_t>;
using JointMap=std::map<Key,const XF*>;
inline std::optional<JointMap> model_joints(const models::ModelView& model) {
    JointMap out;std::unordered_set<const XF*> seen;bool error=false;
    auto visit=[&](const XF* xf,unsigned depth,auto&& self)->void {
        if(!xf||!xf->palo||!FBasicLive(xf->palo)||!models::under(xf->palo,model.ref.root))return;
        if(!seen.insert(xf).second)return;
        if(depth>=128||out.size()>=sk::max_joints){error=true;return;}
        const auto& records=xf->palo->axf;auto it=std::find_if(records.begin(),records.end(),[&](const auto& y){return y.get()==xf;});
        if(it==records.end()||std::size_t(it-records.begin())>0xFFFF){error=true;return;}
        Key key{xf->palo->oid,static_cast<std::uint16_t>(it-records.begin())};
        auto [at,ok]=out.emplace(key,xf);if(!ok&&at->second!=xf){error=true;return;}
        self(xf->pxfRef,depth+1,self);self(xf->pxfOrigin,depth+1,self);
    };
    for(const auto& part:model.parts){
        if(!part.local||!part.scene||!part.scene->pglobset)return {};
        for(const auto& x:part.local->axf)visit(x.get(),0,visit);
        for(const auto* x:part.scene->apxfOwner)visit(x,0,visit);
        if(part.bindings)for(std::size_t k=0;k<part.bindings->size()&&k<part.scene->pglobset->aglob.size();++k)for(const auto& b:(*part.bindings)[k])visit(b.pxfBone,0,visit);
    }
    if(error||out.empty())return {};return out;
}
inline bool exact_keys(const JointMap& actual,const sk::SkeletonFrame& frame){
    if(frame.joints.size()!=actual.size()||frame.joints.empty())return false;
    auto it=actual.begin();for(const auto& j:frame.joints){if(it==actual.end()||it->first!=Key{j.owner_oid,j.xf_index}||!sk::finite_joint(j))return false;++it;}return it==actual.end();
}
inline std::optional<sk::SkeletonFrame> capture(const models::ModelView& model,models::Root observed) {
    auto joints=model_joints(model);auto root=slycoop::puppet05469::detail::basis(observed);if(!joints||!root)return {};
    const auto inv=glm::inverse(*root);sk::SkeletonFrame frame;
    for(const auto& [key,xf]:*joints){
        const auto rel=inv*xf->matWorld;if(!slycoop::puppet05469::detail::finite4x4(rel))continue;   // parked far away: the receiver keeps its own
        sk::JointPose j;j.owner_oid=key.first;j.xf_index=key.second;
        j.lin={rel[0][0],rel[0][1],rel[0][2],rel[1][0],rel[1][1],rel[1][2],rel[2][0],rel[2][1],rel[2][2]};j.pos={rel[3][0],rel[3][1],rel[3][2]};
        if(!sk::finite_joint(j))continue;frame.joints.push_back(j);
    }
    if(frame.joints.empty())return {};
    return frame;
}
}
