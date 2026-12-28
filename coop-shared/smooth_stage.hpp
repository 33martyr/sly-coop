// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The shown place and pose of each friend's body (smooth.hpp), for whoever they play.
#include "smooth.hpp"
#include "native-puppet-v05469/puppet_stage.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <glm/glm.hpp>
#include <vector>
namespace slycoop::smooth {
using Frame=slycoop::skel05469::SkeletonFrame;
inline std::array<Friend<Frame>,8> friends_{};
inline Frame between(const Frame& a,const Frame& b,float u){
    if(&a==&b||u<=0)return a;if(u>=1)return b;Frame o=b;if(a.joints.size()!=b.joints.size())return u<.5f?a:b;
    for(std::size_t i=0;i<o.joints.size();++i){const auto& p=a.joints[i];const auto& q=b.joints[i];auto& j=o.joints[i];if(p.owner_oid!=q.owner_oid||p.xf_index!=q.xf_index)return u<.5f?a:b;
        for(std::size_t k=0;k<3;++k)j.pos[k]=p.pos[k]+(q.pos[k]-p.pos[k])*u;
        for(std::size_t c=0;c<9;c+=3){const glm::vec3 x(p.lin[c],p.lin[c+1],p.lin[c+2]),y(q.lin[c],q.lin[c+1],q.lin[c+2]);glm::vec3 m=glm::mix(x,y,u);const float want=glm::mix(glm::length(x),glm::length(y),u),is=glm::length(m);
            if(is>1e-5f)m*=want/is;j.lin[c]=m.x;j.lin[c+1]=m.y;j.lin[c+2]=m.z;}}
    return o;
}
inline void show(std::vector<slycoop::puppet05469::VisualSample>& samples){
    const double now=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();std::array<bool,8> here{};
    for(auto& v:samples){const unsigned i=v.source.slot;if(i>=8||!v.sample)continue;here[i]=true;auto& f=friends_[i];
        const std::uint64_t key=(std::uint64_t(v.source.generation)<<24)^(std::uint64_t(v.source.world_epoch)<<8)^(v.appearance?1u+unsigned(v.appearance->appearance.character):0u)^(std::uint64_t(1)<<63);
        const Place raw{{v.root.origin.x,v.root.origin.y,v.root.origin.z},v.root.yaw};f.take(key,v.sample,now,raw);if(v.skeleton)f.pose.add(v.skeleton->sample,now,*v.skeleton);
        const double t=f.when(now);const Place *a,*b;float u;if(!f.place.around(t,a,b,u))continue;const Place p=between(*a,*b,u);
        static std::uint64_t pictures=0;v.shown=++pictures;
        v.root.origin={p.at[0],p.at[1],p.at[2]};v.root.yaw=p.yaw;for(std::size_t k=0;k<3;++k)lag[i][k]=p.at[k]-raw.at[k];
        const Frame *x,*y;if(v.skeleton&&f.pose.around(t,x,y,u)){const auto sample=v.skeleton->sample;Frame s=between(*x,*y,u);s.sample=sample;v.skeleton=std::move(s);}
        if(static const bool tr=std::getenv("S2COOP_SMOOTH_TRACE")!=nullptr;tr)std::fprintf(stderr,"[Smooth] %u %.1f raw %.1f %.1f shown %.1f %.1f late %.0f\n",i,now,raw.at[0],raw.at[1],p.at[0],p.at[1],f.delay);}
    for(unsigned i=0;i<8;++i)if(!here[i]){if(friends_[i].place.any)friends_[i].clear();lag[i]={};}
}
}
