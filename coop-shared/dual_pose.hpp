// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Sly 2's dual canes: the poses. Moves of the left hand are the game's own moves mirrored through Sly's middle plane.
#include "engine.hpp"
#include "dual_moves.hpp"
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
int OpenDualPoseKind(float* t);   // sly.cpp
namespace slycoop::dual {
// Sly has the same skeleton and the same hands in both games; only their numbers differ. Written here with Sly 2's.
constexpr int T(int n){
#if COOP_SLY3
    if(n>=12&&n<=31)return n+24;
    switch(n){case 239:return 270;case 312:return 345;case 4249:return 7829;case 4251:return 7834;case 4260:return 7839;   // tail, hips, belly, chest, head
        case 3905:return 7708;case 4131:return 7714;case 4133:return 7716;case 4127:return 7710;case 4129:return 7712;case 4116:return 7701;   // the left hand: open, fist, others
        case 316:return 349;case 317:return 350;}   // the cane: staff, hook
#endif
    return n;}
using M4=glm::mat4;
// One skeleton: its joints at rest (standing, arms out), each one's partner on the other side.
struct Rig{
    ALO* owner=nullptr;const XF* root=nullptr;std::unordered_map<const XF*,M4> rest;std::unordered_map<const XF*,const XF*> partner;std::unordered_map<int,const XF*> by;
    std::unordered_set<const XF*> leftarm;
};
inline Rig rig;inline std::vector<std::pair<XF*,M4>> kept;
inline std::vector<ALO*> parts;   // Sly and everything he wears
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
    for(int t:{28,30,13})if(rig.by.count(T(t)))rig.leftarm.insert(rig.by[T(t)]);
    rig.owner=a;return rig.leftarm.size()==3;
}
inline M4 mix(const M4& a,const M4& b,float w){
    if(w>=1.f)return b;if(w<=0.f)return a;const glm::mat3 ra(a),rb(b);const float sa=glm::length(ra[0]),sb=glm::length(rb[0]);
    glm::quat qa=glm::normalize(glm::quat_cast(ra/std::max(sa,1e-4f))),qb=glm::normalize(glm::quat_cast(rb/std::max(sb,1e-4f)));
    M4 m=glm::mat4_cast(glm::slerp(qa,qb,w));const float s=sa+(sb-sa)*w;for(int i=0;i<3;++i)m[i]*=s;m[3]=glm::vec4(glm::mix(glm::vec3(a[3]),glm::vec3(b[3]),w),1.f);return m;}
inline M4 turn(const glm::vec3& at,float rad,const glm::vec3& axis){return glm::translate(M4(1.f),at)*glm::rotate(M4(1.f),rad,axis)*glm::translate(M4(1.f),-at);}
// Flying flat with both canes ahead, turning like a screw. From the joints at rest, so both sides match.
inline std::unordered_map<const XF*,M4> torpedo(float t){
    std::unordered_map<const XF*,M4> out;const auto at=[&](int tag){return glm::vec3(rig.rest[rig.by[T(tag)]][3]);};
    const M4 left=turn(at(28),glm::radians(78.f),{1,0,0}),right=turn(at(29),glm::radians(-78.f),{1,0,0});
    const M4 tail=rig.by.count(T(239))?turn(at(239),glm::radians(-80.f),{0,1,0}):M4(1.f),head=rig.by.count(T(4260))?turn(at(4260),glm::radians(-65.f),{0,1,0}):M4(1.f);
    const glm::vec3 mid(0,0,22.f);const float roll=6.2831853f*2.f*std::clamp(t/.6f,0.f,1.f);
    const M4 body=glm::translate(M4(1.f),glm::vec3(0,0,38.f))*turn(mid,roll,{1,0,0})*turn(mid,glm::radians(90.f),{0,1,0});
    const XF* tl=rig.by.count(T(239))?rig.by[T(239)]:nullptr,*hd=rig.by.count(T(4260))?rig.by[T(4260)]:nullptr;
    for(const auto& [x,r]:rig.rest){M4 m=r;const int tag=x->tag;
        if(tag==T(28)||tag==T(30)||tag==T(13))m=left*r;else if(tag==T(29)||tag==T(31)||tag==T(12))m=right*r;else if(tl&&under(x,tl))m=tail*r;else if(hd&&under(x,hd))m=head*r;
        out.emplace(x,body*m);}
    return out;
}
using V3=glm::vec3;using R3=glm::mat3;
inline V3 v3(const Vec& v){return {v.x,v.y,v.z};}
inline V3 unit(const V3& v,const V3& or_){const float l=glm::length(v);return l>1e-4f?v/l:or_;}
// A frame with x along `along` and z as near `side` as it can be.
inline R3 frame(const V3& along,const V3& side){const V3 x=unit(along,{1,0,0});V3 z=side-x*glm::dot(side,x);if(glm::length(z)<1e-3f)z=std::fabs(x.z)<.9f?V3(0,0,1)-x*x.z:V3(1,0,0)-x*x.x;z=glm::normalize(z);return R3(x,glm::cross(z,x),z);}
inline V3 rest_at(int tag){const auto q=rig.by.find(T(tag));return q==rig.by.end()?V3(0):V3(rig.rest[q->second][3]);}
using Pose=std::unordered_map<const XF*,M4>;
inline void put(Pose& out,int tag,const R3& r,const V3& to){const auto q=rig.by.find(T(tag));if(q==rig.by.end())return;const M4& rest=rig.rest[q->second];M4 m(r*R3(rest));m[3]=glm::vec4(to,1.f);out[q->second]=m;}
// Two bones and an end: from `from` to `to`, the middle joint leaning to `pole`. Returns the middle joint.
inline V3 limb(Pose& out,int a,int b,int end,const V3& from,V3 to,const V3& pole,const V3& rest_pole){
    const V3 ra=rest_at(a),rb=rest_at(b),re=rest_at(end);const float l1=glm::length(rb-ra),l2=glm::length(re-rb);V3 d=to-from;float n=glm::length(d);const V3 u=unit(d,{1,0,0});n=std::clamp(n,std::fabs(l1-l2)+2.f,(l1+l2)*.985f);to=from+u*n;
    const float along=(l1*l1-l2*l2+n*n)/(2*n),up=std::sqrt(std::max(0.f,l1*l1-along*along));V3 p=pole-u*glm::dot(pole,u);p=unit(p,{0,0,-1});const V3 mid=from+u*along+p*up;
    put(out,a,frame(mid-from,pole)*glm::transpose(frame(rb-ra,rest_pole)),from);put(out,b,frame(to-mid,pole)*glm::transpose(frame(re-rb,rest_pole)),mid);return mid;}
inline V3 reach(const V3& from,V3 to,int a,int b,int end){const float l=(glm::length(rest_at(b)-rest_at(a))+glm::length(rest_at(end)-rest_at(b)))*.985f;const V3 d=to-from;const float n=glm::length(d);return n>l?from+d*(l/n):to;}
// Both arms, on a chest that `chest` moves from its place at rest.
inline void arms(Pose& out,const Shape& s,const M4& chest,const M4* aim=nullptr){   // aim: the frame the hands are told in, when it is not the chest's
    const R3 c(aim?*aim:chest);const auto in=[&](const V3& v){return V3(chest*glm::vec4(v,1.f));};const auto at=[&](const V3& v){return V3((aim?*aim:chest)*glm::vec4(v,1.f));};
    for(const bool left:{false,true}){const int a=left?28:29,b=left?30:31,h=left?13:12;const float y=left?1.f:-1.f;
        const V3 from=in(rest_at(a)),to=reach(from,at(v3(left?s.hand_l:s.hand_r)),a,b,h),mid=limb(out,a,b,h,from,to,c*V3(-.55f,.55f*y,-.62f),{-1,0,0});
        const V3 cane=c*unit(v3(left?s.cane_l:s.cane_r),{1,0,0});
        put(out,h,frame(cane,to-mid)*glm::transpose(frame({left?-1.f:1.f,0,0},{0,y,0})),to);}
}
inline Pose figure(const Shape& s){
    Pose out;const auto rad=[](float d){return glm::radians(d);};const V3 waist(-3,0,20);
    const M4 spin=glm::rotate(M4(1.f),rad(s.spin),V3(0,0,1)),hip=glm::translate(M4(1.f),v3(s.hip));
    const auto bent=[&](float k){return spin*hip*glm::translate(M4(1.f),waist)*glm::rotate(M4(1.f),rad(s.yaw*k),V3(0,0,1))*glm::rotate(M4(1.f),rad(s.pitch*k),V3(0,1,0))*glm::rotate(M4(1.f),rad(s.roll*k),V3(1,0,0))*glm::translate(M4(1.f),-waist);};
    const M4 low=bent(.25f),middle=bent(.6f),chest=bent(1.f),head=chest*turn(rest_at(4260),rad(s.head),V3(0,0,1))*turn(rest_at(4260),rad(-s.pitch*.75f),V3(0,1,0));
    const auto top=[&](int tag){const auto q=rig.by.find(T(tag));return q==rig.by.end()?nullptr:q->second;};const XF *hd=top(4260),*ch=top(4251),*pelvis=top(312),*belly=top(4249);
    for(const auto& [x,r]:rig.rest){if(hd&&under(x,hd))out.emplace(x,head*r);else if(ch&&under(x,ch))out.emplace(x,chest*r);else if(belly&&under(x,belly))out.emplace(x,middle*r);else if(pelvis&&under(x,pelvis))out.emplace(x,low*r);}
    for(const bool left:{false,true}){const int a=left?24:25,b=left?26:27,f=left?19:18,toe=left?21:20;const V3 from(low*glm::vec4(rest_at(a),1.f)),to=reach(from,V3(spin*glm::vec4(v3(left?s.foot_l:s.foot_r),1.f)),a,b,f);
        (void)limb(out,a,b,f,from,to,R3(spin)*V3(1,left?.25f:-.25f,.1f),{1,0,0});put(out,f,R3(spin),to);put(out,toe,R3(spin),to+R3(spin)*(rest_at(toe)-rest_at(f)));}
    arms(out,s,chest);return out;
}
inline M4 cane_now[2]{M4(1.f),M4(1.f)};inline bool own_canes=false;   // where the canes are held in this pose (right, left), for their trail
inline void back(){for(auto& [x,m]:kept)x->matWorld=m;kept.clear();}
inline void pose(){
    if(!kept.empty())back();own_canes=false;
    ALO* a=dynamic_cast<ALO*>(g_psw?PloPoCurrent(g_psw):nullptr);if(!a||a->Cid()!=COOPCID(0x35))return;
    float t=0;int kind=OpenDualPoseKind(&t);static float last=0;const float dt=std::clamp(g_clock.tReal-last,0.f,.1f);last=g_clock.tReal;
    static const bool show=std::getenv("S2COOP_DUALSHOW")!=nullptr;   // tests: every move held still, one after the other
    if(show){static const std::pair<int,float> all[]={{idle,0},{run,0},{guard,0},{slash_right,0},{slash_right,.07f},{slash_right,.12f},{slash_right,.2f},{slash_left,.12f},{cross,0},{cross,.14f},{cross,.22f},{slam,0},{slam,.09f},{slam,.17f},{slam,.28f},{rise,0},{rise,.09f},{rise,.17f},{rise,.28f},{whirl,.08f},{whirl,.2f},{whirl,.3f},{torpedo_,.3f}};
        const int i=std::clamp(int((g_clock.tReal-3.f)/.2f),0,int(std::size(all))-1);kind=all[i].first;t=all[i].second;}
    static Shape cur=ready,from=ready;static int was=none;static float u=1,body=0,only=0;
    if(kind!=was){from=cur;u=0;was=kind;}u=show?1.f:std::min(1.f,u+dt/.055f);
    const auto go=[&](float& v,bool on,float in,float out){v=show?float(on):std::clamp(v+(on?dt/in:-dt/out),0.f,1.f);};
    go(body,kind!=none&&whole(kind),.05f,.14f);go(only,kind==idle||kind==run||kind==guard||kind>=leap,.14f,.08f);
    const float dive=kind==torpedo_?std::min({1.f,t/.10f,std::max(0.f,(.72f-t)/.12f)}):0.f;
    static bool rolls=false;if(kind==tumble)rolls=true;else if(rolls&&u>=1.f)rolls=false;if(body<=0&&only<=0&&dive<=0&&!rolls)return;if(!learn(a))return;
    if(kind!=none&&kind!=torpedo_&&kind!=tumble)cur=between(from,shape(kind,t,g_clock.tReal),ease(u));
    const M4 g=rig.root->matWorld,inv=glm::inverse(g);Pose now,next;for(const auto& [x,r]:rig.rest)now.emplace(x,inv*x->matWorld);next=now;
    const auto blend=[&](const Pose& to,float w){for(const auto& [x,m]:to)if(const auto q=next.find(x);q!=next.end())q->second=mix(q->second,m,w);};
    if(only>0&&rig.by.count(T(4251))){const XF* chest=rig.by[T(4251)];Pose p;const M4 held=now[chest]*glm::inverse(rig.rest[chest]);const V3 mid=(rest_at(28)+rest_at(29))*.5f,to(held*glm::vec4(mid,1.f));
        static float tight=0;tight=std::clamp(tight+(kind==tuck?dt:-dt)/.08f,0.f,1.f);M4 aim=mix(held,M4(1.f),.72f*(1.f-tight));aim[3]=glm::vec4(to-R3(aim)*mid,1.f);arms(p,cur,held,&aim);   // Sly crouches: the hands stay before and beside him
        blend(p,ease(only));}
    if(body>0)blend(figure(cur),ease(body));
    static float over=0;go(over,kind==tumble,.05f,.10f);
    if(over>0){static float at=0;if(kind==tumble)at=t;Pose p=figure(curled);const M4 m=turn({0,0,-24},glm::radians(360.f*ease(std::clamp(at/.42f,0.f,1.f))),{0,1,0});for(auto& [x,j]:p)j=m*j;blend(p,ease(over));}
    if(dive>0)blend(torpedo(t),dive);
    // Sly's joints, then whatever hangs from a moved joint, on him and on the things he wears
    std::unordered_set<const XF*> moved;
    const auto set=[&](XF* x,const M4& w){kept.emplace_back(x,x->matWorld);x->matWorld=w;moved.insert(x);};
    const auto part=[&](ALO* p){for(auto& w:p->axf){XF* x=w.get();if(!x)continue;if(p==a)if(const auto q=next.find(x);q!=next.end()){set(x,g*q->second);continue;}
        if(x->pxfRef&&moved.count(x->pxfRef))set(x,x->pxfRef->matWorld*x->mat);}};
    part(a);
    std::unordered_set<const ALO*> done{a};
    for(int round=0;round<3;++round)for(const auto& up:g_psw->aploAll){ALO* p=dynamic_cast<ALO*>(up.get());if(!p||!p->fInWorld||done.count(p)||!p->paloParent||!done.count(p->paloParent))continue;done.insert(p);part(p);}
    // the canes as open-sly-presence/adapter.inc puts them in the hands
    for(const bool left:{false,true}){const auto q=rig.by.find(T(left?13:12));if(q==rig.by.end())return;const float k=.62f,n=left?-1.f:1.f;M4 l(1.f);l[0]={n*k,0,0,0};l[1]={0,k,0,0};l[2]={0,0,n*k,0};l[3]={n*-22.03f*k,-12.87f,left?4.95f:-4.95f,1.f};cane_now[left]=g*next[q->second]*l;}
    own_canes=true;
}
// The left hand closes round its cane: the model has a fist for it (group 4131) beside the open hand (3905).
inline void grip(ALO* a,bool on){
    static ALO* mine=nullptr;static bool ours=false;if(mine!=a){mine=a;ours=false;}if(!a)return;const auto seen=[&](int n){return FAloGlobShown(a,T(n),n==3905);};
    const bool other=seen(4133)||seen(4127)||seen(4129)||seen(4116);
    if(on&&!other){if(seen(3905)||!seen(4131)){ShowAloGlobs(a,T(3905),false);ShowAloGlobs(a,T(4131),true);ours=true;}}
    else if(ours){ShowAloGlobs(a,T(4131),false);if(!other)ShowAloGlobs(a,T(3905),true);ours=false;}
}
// tests: every piece of Sly's body that hangs on a hand
inline void hands(ALO* a){
    const auto* b=PaabindOfAlo(a);if(!b||!a->pglobset)return;for(std::size_t i=0;i<a->pglobset->aglob.size();++i){const auto& g=a->pglobset->aglob[i];int l=0,r=0,o=0;if(i<b->size())for(const auto& x:(*b)[i]){const int t=x.pxfBone?x.pxfBone->tag:-1;(t==13?l:t==12?r:o)++;}
        l+=g.oidOwner==29;r+=g.oidOwner==36;   // a group names its joint by place in the list
        if(l||r)std::fprintf(stderr,"[Hand] group %zu n0 %d left %d right %d other %d shown %d loaded %d at %.0f %.0f %.0f r %.0f points %zu kind %d rp %d\n",i,g.n0,l,r,o,int(FAloGlobShown(a,g.n0,!(g.grfGroup&0x800))),int(!(g.grfGroup&0x800)),g.posCenter.x,g.posCenter.y,g.posCenter.z,g.sRadius,g.avtx.size(),int(g.meshk),int(g.rp&31));}
}
inline void dump(ALO* a){
    if(a&&a->pglobset&&std::getenv("S2COOP_BODYDUMP"))for(std::size_t i=0;i<a->pglobset->aglob.size();++i){const auto& g=a->pglobset->aglob[i];if(g.meshk!=MESHK_Strips||!FAloGlobShown(a,g.n0,!(g.grfGroup&0x800)))continue;
        std::fprintf(stderr,"[Body] group %zu n0 %d owner %d tag %d bones %zu points %zu subs %zu lit %d mesh %d\n",i,g.n0,g.oidOwner,g.oidOwner>=0&&g.oidOwner<int(a->axf.size())?a->axf[std::size_t(g.oidOwner)]->tag:-1,g.abone.size(),g.avtx.size(),g.asubglob.size(),int(FGlobLit(g)),int(g.grfMesh));
        for(const auto& v:g.avtx)std::fprintf(stderr,"[BV] %zu %.1f %.1f %.1f %.2f %.2f %08x %08x %08x %d\n",i,v.pos.x,v.pos.y,v.pos.z,v.uv.x,v.uv.y,v.rgbaA,v.rgbaB,v.rgbaSrc,int(v.fUnbaked));}
    if(a)hands(a);
    if(a&&a->pglobset)for(std::size_t i=0;i<a->pglobset->aglob.size();++i){const auto& g=a->pglobset->aglob[i];if(g.oidOwner!=29&&g.oidOwner!=36)continue;
        for(const auto& v:g.avtx)std::fprintf(stderr,"[Vtx] %zu %.1f %.1f %.1f\n",i,v.pos.x,v.pos.y,v.pos.z);}
    if(!a||a->axf.empty())return;const glm::mat4 inv=glm::inverse(a->axf[0]->matWorld);const auto* b=PaabindOfAlo(a);std::unordered_map<const XF*,std::pair<glm::mat4,int>> rest;
    if(b)for(std::size_t i=0;i<b->size();++i)for(const auto& x:(*b)[i])if(x.pxfBone)rest.emplace(x.pxfBone,std::pair{glm::inverse(x.matBind),a->pglobset->aglob[i].oidOwner});
    std::fprintf(stderr,"[Pose] axf=%zu bones=%zu\n",a->axf.size(),rest.size());
    for(std::size_t i=0;i<a->axf.size();++i){const XF* x=a->axf[i].get();int par=-1;for(std::size_t j=0;j<a->axf.size();++j)if(a->axf[j].get()==x->pxfRef)par=int(j);
        const glm::mat4 w=inv*x->matWorld;const auto it=rest.find(x);std::fprintf(stderr,"[Pose] %zu par %d tag %d kind %d now %.0f %.0f %.0f",i,par,x->tag,x->kind,w[3].x,w[3].y,w[3].z);
        if(it!=rest.end()){const auto& r=it->second.first;std::fprintf(stderr," rest %.1f %.1f %.1f x %.2f %.2f %.2f y %.2f %.2f %.2f own %d",r[3].x,r[3].y,r[3].z,r[0].x,r[0].y,r[0].z,r[1].x,r[1].y,r[1].z,it->second.second);}std::fputc('\n',stderr);}
}
}
bool OpenDualLeft();   // sly.cpp: the last blow was the left hand's
// trail.cpp: the trail follows the cane as it is shown, not as the game's own swing would move it
bool OpenDualTrailMat(ALO* p,glm::mat4* m){
    if(!slycoop::dual::own_canes)return false;ALO* cane=nullptr;const LO* me=g_psw?PloPoCurrent(g_psw):nullptr;bool mine=false;for(LO* q=p;q;q=q->paloParent){if(q->oid==slycoop::dual::T(316))cane=dynamic_cast<ALO*>(q);mine|=q==me;}
    if(!mine||!cane||!cane->apxfRef[2])return false;*m=slycoop::dual::cane_now[OpenDualLeft()]*glm::inverse(cane->apxfRef[2]->matWorld)**m;return true;
}
glm::mat4 OpenDualTrail(const ALO*){return glm::mat4(1.f);}
void OpenDualPose(){slycoop::dual::pose();}
void OpenDualPoseBack(){slycoop::dual::back();}
