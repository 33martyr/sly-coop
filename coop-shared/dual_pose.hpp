// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Sly 2's dual canes: the poses. Moves of the left hand are the game's own moves mirrored through Sly's middle plane.
#include "engine.hpp"
#include "bone.h"
#include "lo.h"
#include "po.h"
#include "clock.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#if !COOP_SLY3
int OpenDualPoseKind(float* t,bool* run);   // sly.cpp
namespace slycoop::dual {
using M4=glm::mat4;
// One skeleton: its joints at rest (standing, arms out), each one's partner on the other side.
struct Rig{
    ALO* owner=nullptr;const XF* root=nullptr;std::unordered_map<const XF*,M4> rest;std::unordered_map<const XF*,const XF*> partner;std::unordered_map<int,const XF*> by;
    std::unordered_set<const XF*> leftarm;
};
inline Rig rig;inline std::vector<std::pair<XF*,M4>> kept;
inline std::vector<ALO*> parts;   // Sly and everything he wears
inline float mirror=0,carry=0;    // how far into each pose
inline bool under(const XF* x,const XF* top){for(unsigned i=0;x&&i<128;++i,x=x->pxfRef)if(x==top)return true;return false;}
inline bool learn(ALO* a){
    if(rig.owner==a&&rig.root&&!a->axf.empty()&&a->axf.size()>2&&a->axf[2].get()==rig.root)return true;
    rig=Rig{};if(!a||a->axf.size()<3||!a->pglobset)return false;const auto* b=PaabindOfAlo(a);if(!b)return false;rig.root=a->axf[2].get();
    for(const auto& g:*b)for(const auto& x:g)if(x.pxfBone&&x.pxfBone!=rig.root)rig.rest.emplace(x.pxfBone,glm::inverse(x.matBind));
    if(rig.rest.size()<20)return false;
    for(const auto& [x,r]:rig.rest){
        rig.by.emplace(x->tag,x);const XF* best=x;
        if(std::fabs(r[3].y)>2.f){float d=6.f;best=nullptr;for(const auto& [o,q]:rig.rest){const float l=glm::length(glm::vec3(q[3].x-r[3].x,q[3].y+r[3].y,q[3].z-r[3].z));if(o!=x&&l<d){d=l;best=o;}}}
        if(best)rig.partner.emplace(x,best);
    }
    for(int t:{28,30,13})if(rig.by.count(t))rig.leftarm.insert(rig.by[t]);
    rig.owner=a;return rig.leftarm.size()==3;
}
inline M4 mix(const M4& a,const M4& b,float w){
    if(w>=1.f)return b;if(w<=0.f)return a;const glm::mat3 ra(a),rb(b);const float sa=glm::length(ra[0]),sb=glm::length(rb[0]);
    glm::quat qa=glm::normalize(glm::quat_cast(ra/std::max(sa,1e-4f))),qb=glm::normalize(glm::quat_cast(rb/std::max(sb,1e-4f)));
    M4 m=glm::mat4_cast(glm::slerp(qa,qb,w));const float s=sa+(sb-sa)*w;for(int i=0;i<3;++i)m[i]*=s;m[3]=glm::vec4(glm::mix(glm::vec3(a[3]),glm::vec3(b[3]),w),1.f);return m;}
inline M4 turn(const glm::vec3& at,float rad,const glm::vec3& axis){return glm::translate(M4(1.f),at)*glm::rotate(M4(1.f),rad,axis)*glm::translate(M4(1.f),-at);}
// Flying flat with both canes ahead, turning like a screw. From the joints at rest, so both sides match.
inline std::unordered_map<const XF*,M4> torpedo(float t){
    std::unordered_map<const XF*,M4> out;const auto at=[&](int tag){return glm::vec3(rig.rest[rig.by[tag]][3]);};
    const M4 left=turn(at(28),glm::radians(78.f),{1,0,0}),right=turn(at(29),glm::radians(-78.f),{1,0,0});
    const M4 tail=rig.by.count(239)?turn(at(239),glm::radians(-80.f),{0,1,0}):M4(1.f),head=rig.by.count(4260)?turn(at(4260),glm::radians(-65.f),{0,1,0}):M4(1.f);
    const glm::vec3 mid(0,0,22.f);const float roll=6.2831853f*2.f*std::clamp(t/.6f,0.f,1.f);
    const M4 body=glm::translate(M4(1.f),glm::vec3(0,0,38.f))*turn(mid,roll,{1,0,0})*turn(mid,glm::radians(90.f),{0,1,0});
    const XF* tl=rig.by.count(239)?rig.by[239]:nullptr,*hd=rig.by.count(4260)?rig.by[4260]:nullptr;
    for(const auto& [x,r]:rig.rest){M4 m=r;const int tag=x->tag;
        if(tag==28||tag==30||tag==13)m=left*r;else if(tag==29||tag==31||tag==12)m=right*r;else if(tl&&under(x,tl))m=tail*r;else if(hd&&under(x,hd))m=head*r;
        out.emplace(x,body*m);}
    return out;
}
inline void back(){for(auto& [x,m]:kept)x->matWorld=m;kept.clear();}
inline void pose(){
    if(!kept.empty())back();
    ALO* a=dynamic_cast<ALO*>(g_psw?PloPoCurrent(g_psw):nullptr);if(!a||a->Cid()!=0x35)return;
    float t=0;bool run=false;const int kind=OpenDualPoseKind(&t,&run);
    static float last=0;const float dt=std::clamp(g_clock.tReal-last,0.f,.1f);last=g_clock.tReal;
    const auto go=[&](float& v,bool on,float s){v=std::clamp(v+(on?dt:-dt)/s,0.f,1.f);};
    go(mirror,kind==1,.05f);go(carry,run,.12f);const float dive=kind==2?std::min({1.f,t/.10f,std::max(0.f,(.72f-t)/.12f)}):0.f;
    if(mirror<=0&&carry<=0&&dive<=0)return;if(!learn(a))return;
    const M4 g=rig.root->matWorld,inv=glm::inverse(g);M4 flip(1.f);flip[1][1]=-1.f;
    std::unordered_map<const XF*,M4> now,full,next;for(const auto& [x,r]:rig.rest)now.emplace(x,inv*x->matWorld);
    for(const auto& [x,r]:rig.rest){const auto q=rig.partner.find(x);full.emplace(x,q==rig.partner.end()?now[x]:flip*now[q->second]*glm::inverse(rig.rest[q->second])*flip*r);}
    for(const auto& [x,m]:now)next.emplace(x,mirror>0?mix(m,full[x],mirror):m);
    if(carry>0&&rig.by.count(4251)){const XF* chest=rig.by[4251];const M4 to=now[chest]*glm::inverse(full[chest]);for(const XF* x:rig.leftarm)next[x]=mix(next[x],to*full[x],carry);}
    if(dive>0){const auto d=torpedo(t);for(auto& [x,m]:next)if(const auto q=d.find(x);q!=d.end())m=mix(m,q->second,dive);}
    // Sly's joints, then whatever hangs from a moved joint, on him and on the things he wears
    std::unordered_set<const XF*> moved;
    const auto set=[&](XF* x,const M4& w){kept.emplace_back(x,x->matWorld);x->matWorld=w;moved.insert(x);};
    const auto part=[&](ALO* p){for(auto& u:p->axf){XF* x=u.get();if(!x)continue;if(p==a)if(const auto q=next.find(x);q!=next.end()){set(x,g*q->second);continue;}
        if(x->pxfRef&&moved.count(x->pxfRef))set(x,x->pxfRef->matWorld*x->mat);}};
    part(a);
    std::unordered_set<const ALO*> done{a};
    for(int round=0;round<3;++round)for(const auto& up:g_psw->aploAll){ALO* p=dynamic_cast<ALO*>(up.get());if(!p||!p->fInWorld||done.count(p)||!p->paloParent||!done.count(p->paloParent))continue;done.insert(p);part(p);}
}
inline void dump(ALO* a){
    if(!a||a->axf.empty())return;const glm::mat4 inv=glm::inverse(a->axf[0]->matWorld);const auto* b=PaabindOfAlo(a);std::unordered_map<const XF*,std::pair<glm::mat4,int>> rest;
    if(b)for(std::size_t i=0;i<b->size();++i)for(const auto& x:(*b)[i])if(x.pxfBone)rest.emplace(x.pxfBone,std::pair{glm::inverse(x.matBind),a->pglobset->aglob[i].oidOwner});
    std::fprintf(stderr,"[Pose] axf=%zu bones=%zu\n",a->axf.size(),rest.size());
    for(std::size_t i=0;i<a->axf.size();++i){const XF* x=a->axf[i].get();int par=-1;for(std::size_t j=0;j<a->axf.size();++j)if(a->axf[j].get()==x->pxfRef)par=int(j);
        const glm::mat4 w=inv*x->matWorld;const auto it=rest.find(x);std::fprintf(stderr,"[Pose] %zu par %d tag %d kind %d now %.0f %.0f %.0f",i,par,x->tag,x->kind,w[3].x,w[3].y,w[3].z);
        if(it!=rest.end()){const auto& r=it->second.first;std::fprintf(stderr," rest %.1f %.1f %.1f x %.2f %.2f %.2f y %.2f %.2f %.2f own %d",r[3].x,r[3].y,r[3].z,r[0].x,r[0].y,r[0].z,r[1].x,r[1].y,r[1].z,it->second.second);}std::fputc('\n',stderr);}
}
}
bool OpenDualLeft();   // sly.cpp
glm::mat4 OpenDualTrail(const ALO* p){
    const LO* me=g_psw?PloPoCurrent(g_psw):nullptr;bool mine=false;for(const LO* q=p;q;q=q->paloParent)mine|=q==me;
    if(!me||!mine||!OpenDualLeft()||!slycoop::dual::rig.root||slycoop::dual::rig.owner!=me)return glm::mat4(1.f);
    const glm::mat4 g=slycoop::dual::rig.root->matWorld;glm::mat4 flip(1.f);flip[1][1]=-1.f;return g*flip*glm::inverse(g);
}
void OpenDualPose(){slycoop::dual::pose();}
void OpenDualPoseBack(){slycoop::dual::back();}
#endif
