// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The dual canes' poses, as in Jedebiah's Bandwidth of Thieves: the game's own swings and Jedebiah's clips; moves
// of the left hand are those of the right mirrored through Sly's middle plane. Between moves he moves as he always does.
#include "engine.hpp"
#include "dual_moves.hpp"
#include "emote_moves.hpp"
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
int OpenDualPoseKind(float* t,bool* left);   // sly.cpp: which clip (dual_moves.hpp), its time, played by the other hand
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
    if(rig.rest.size()<12)return false;
    for(const auto& [x,r]:rig.rest){
        rig.by.emplace(x->tag,x);const XF* best=x;
        if(std::fabs(r[3].y)>2.f){float d=6.f;best=nullptr;for(const auto& [o,q]:rig.rest){const float l=glm::length(glm::vec3(q[3].x-r[3].x,q[3].y+r[3].y,q[3].z-r[3].z));if(o!=x&&l<d){d=l;best=o;}}}
        if(best)rig.partner.emplace(x,best);
    }
    for(int t:{28,30,13})if(rig.by.count(T(t)))rig.leftarm.insert(rig.by[T(t)]);
    rig.owner=a;return true;
}
inline M4 mix(const M4& a,const M4& b,float w){
    if(w>=1.f)return b;if(w<=0.f)return a;const glm::mat3 ra(a),rb(b);const float sa=glm::length(ra[0]),sb=glm::length(rb[0]);
    glm::quat qa=glm::normalize(glm::quat_cast(ra/std::max(sa,1e-4f))),qb=glm::normalize(glm::quat_cast(rb/std::max(sb,1e-4f)));
    M4 m=glm::mat4_cast(glm::slerp(qa,qb,w));const float s=sa+(sb-sa)*w;for(int i=0;i<3;++i)m[i]*=s;m[3]=glm::vec4(glm::mix(glm::vec3(a[3]),glm::vec3(b[3]),w),1.f);return m;}
inline float ease(float u){u=std::clamp(u,0.f,1.f);return u*u*(3-2*u);}
using V3=glm::vec3;using R3=glm::mat3;using Pose=std::unordered_map<const XF*,M4>;
inline V3 rest_at(int tag){const auto q=rig.by.find(T(tag));return q==rig.by.end()?V3(0):V3(rig.rest[q->second][3]);}
// How a clip is laid on this Sly, worked out once: his bones turned to the clips' standing figure, and his size.
struct Fit{const ALO* owner=nullptr;const XF* root=nullptr;const XF* x[28]{};int up[28]{};R3 lay[28];float ankle=-60;bool ok=false;};
inline Fit fit;
inline bool lay(){
    if(fit.owner==rig.owner&&fit.root==rig.root)return fit.ok;
    fit=Fit{};fit.owner=rig.owner;fit.root=rig.root;for(int j=0;j<28;++j)if(joint[j]>=0)if(const auto q=rig.by.find(T(joint[j]));q!=rig.by.end())fit.x[j]=q->second;
    for(int j=0;j<28;++j){int p=parent[j];while(p>0&&!fit.x[p])p=parent[p];fit.up[j]=p;fit.lay[j]=p>=0?fit.lay[p]:R3(1.f);if(!fit.x[j])continue;
        int k=next[j];while(k>=0&&!fit.x[k])k=next[k];if(k<0)continue;const V3 to=V3(rig.rest[fit.x[k]][3])-V3(rig.rest[fit.x[j]][3]);if(glm::length(to)<3.f)continue;
        const V3 a=glm::normalize(to),b=glm::normalize(V3(out[j][0],out[j][1],out[j][2]));const float d=glm::dot(a,b);
        fit.lay[j]=d>.99999f?R3(1.f):d<-.99999f?R3(glm::rotate(M4(1.f),3.1415927f,V3(0,0,1))):R3(glm::rotate(M4(1.f),std::acos(d),glm::normalize(glm::cross(a,b))));}
    if(!fit.x[0]||!fit.x[16]||!fit.x[20]||!fit.x[7]||!fit.x[11])return false;
    fit.ankle=(rig.rest[fit.x[16]][3].z+rig.rest[fit.x[20]][3].z)*.5f;unit=std::max(10.f,(rig.rest[fit.x[0]][3].z-fit.ankle)/.89f);return fit.ok=true;}
// The whole figure in a clip; what has no joint of its own there (fingers, ears, tail) hangs on as it does now.
inline Pose figure(int move,float t,const Pose& now){
    const Figure f=at(move,t);R3 turn[28];V3 to[28];float low=1e9f;
    for(int j=0;j<28;++j){turn[j]=glm::mat3_cast(glm::quat(f.q[j].w,f.q[j].x,f.q[j].y,f.q[j].z))*fit.lay[j];if(!fit.x[j])continue;const int p=fit.up[j];
        to[j]=p<0||!fit.x[p]?V3(f.hips[0]*unit,f.hips[1]*unit,0):to[p]+turn[p]*(V3(rig.rest[fit.x[j]][3])-V3(rig.rest[fit.x[p]][3]));if(j==16||j==20)low=std::min(low,to[j].z);}
    const float lift=fit.ankle+std::max(0.f,f.hips[3]-.11f)*unit-low;Pose out_;
    for(int j=0;j<28;++j)if(fit.x[j]){M4 m(turn[j]*R3(rig.rest[fit.x[j]]));m[3]=glm::vec4(to[j]+V3(0,0,lift),1.f);out_[fit.x[j]]=m;}
    const Pose held=out_;for(const auto& [x,m]:now)if(!held.count(x)){const XF* p=x->pxfRef;for(int i=0;p&&i<64&&!held.count(p);++i)p=p->pxfRef;if(p&&held.count(p))if(const auto n=now.find(p);n!=now.end())out_[x]=held.at(p)*glm::inverse(n->second)*m;}
    return out_;}
// ---- Emotes: the figure from hands and feet, sized to whoever plays ----
inline V3 unit_of(const V3& v,const V3& or_){const float l=glm::length(v);return l>1e-4f?v/l:or_;}
// A frame with x along `along` and z as near `side` as it can be.
inline R3 frame(const V3& along,const V3& side){const V3 x=unit_of(along,{1,0,0});V3 z=side-x*glm::dot(side,x);if(glm::length(z)<1e-3f)z=std::fabs(x.z)<.9f?V3(0,0,1)-x*x.z:V3(1,0,0)-x*x.x;z=glm::normalize(z);return R3(x,glm::cross(z,x),z);}
// A character's joints by their numbers, the left side; the right side is its mirror image. 0: none (Sly 3's Bentley sits in his chair).
struct Body{int hips,belly,chest,head,upper,lower,hand,thigh,shin,foot,toe;};
inline Body body_of(int cid){
#if COOP_SLY3
    if(cid==COOPCID(0x36))return {5880,5887,5890,6004,588,589,590,5881,5882,41,5839};
    if(cid==COOPCID(0x37))return {0,0,0,46,52,54,37,0,0,0,0};
#else
    if(cid==COOPCID(0x36))return {7096,7103,7111,4293,512,513,514,7097,7098,17,7061};
    if(cid==COOPCID(0x37))return {11,0,7464,22,28,30,13,24,26,15,0};
#endif
    (void)cid;return {T(312),T(4249),T(4251),T(4260),T(28),T(30),T(13),T(24),T(26),T(19),T(21)};}
inline const XF* joint_(int tag,bool right=false){if(!tag)return nullptr;const auto q=rig.by.find(tag);if(q==rig.by.end())return nullptr;if(!right)return q->second;const auto p=rig.partner.find(q->second);return p==rig.partner.end()||p->second==q->second?nullptr:p->second;}
inline V3 rest_of(const XF* x){return V3(rig.rest.at(x)[3]);}
inline void put(Pose& p,const XF* x,const R3& r,const V3& to){M4 m(r*R3(rig.rest.at(x)));m[3]=glm::vec4(to,1.f);p[x]=m;}
// Two bones and an end, the middle joint leaning to `pole`; `to` comes back within reach.
inline void limb(Pose& p,const XF* a,const XF* b,const XF* end,const V3& from,V3& to,const V3& pole,const V3& rest_pole){
    const V3 ra=rest_of(a),rb=rest_of(b),re=rest_of(end);const float l1=glm::length(rb-ra),l2=glm::length(re-rb);const V3 d=to-from;const V3 u=unit_of(d,{1,0,0});const float n=std::clamp(glm::length(d),std::fabs(l1-l2)+2.f,(l1+l2)*.985f);to=from+u*n;
    const float along=(l1*l1-l2*l2+n*n)/(2*n),up=std::sqrt(std::max(0.f,l1*l1-along*along));V3 q=pole-u*glm::dot(pole,u);q=unit_of(q,{0,0,-1});const V3 mid=from+u*along+q*up;
    put(p,a,frame(mid-from,pole)*glm::transpose(frame(rb-ra,rest_pole)),from);put(p,b,frame(to-mid,pole)*glm::transpose(frame(re-rb,rest_pole)),mid);}
inline bool emote_figure(const emote::Shape& s,Pose& p,int cid){
    const Body b=body_of(cid);const XF *up[2]{joint_(b.upper),joint_(b.upper,true)},*lo[2]{joint_(b.lower),joint_(b.lower,true)},*ha[2]{joint_(b.hand),joint_(b.hand,true)};for(int i=0;i<2;++i)if(!up[i]||!lo[i]||!ha[i])return false;
    const XF *th[2]{joint_(b.thigh),joint_(b.thigh,true)},*sh[2]{joint_(b.shin),joint_(b.shin,true)},*fo[2]{joint_(b.foot),joint_(b.foot,true)},*to_[2]{joint_(b.toe),joint_(b.toe,true)};const bool legs=th[0]&&th[1]&&sh[0]&&sh[1]&&fo[0]&&fo[1];
    const float shoulder=(rest_of(up[0]).z+rest_of(up[1]).z)*.5f,foot=legs?(rest_of(fo[0]).z+rest_of(fo[1]).z)*.5f:shoulder-90.f,k=std::max(.2f,(shoulder-foot)/127.f),
        reach=(glm::length(rest_of(lo[0])-rest_of(up[0]))+glm::length(rest_of(ha[0])-rest_of(lo[0])))/50.f,wide=std::fabs(rest_of(up[0]).y)/20.f;   // broad shoulders, long arms
    const auto at=[&](const emote::Vec& v){return V3(v.x*k,v.y*k,foot+(v.z+70.f)*k);};const auto way=[](const emote::Vec& v){return V3(v.x,v.y,v.z);};const auto rad=[](float d){return glm::radians(d);};
    const V3 waist=at({-3,0,20}),shift=legs?V3(s.hip.x*k,s.hip.y*k,s.hip.z*k):V3(0);const float lean=legs?1.f:0.f;
    const auto bent=[&](float u){return glm::translate(M4(1.f),shift+waist)*glm::rotate(M4(1.f),rad(s.yaw*u*lean),V3(0,0,1))*glm::rotate(M4(1.f),rad(s.pitch*u*lean),V3(0,1,0))*glm::rotate(M4(1.f),rad(s.roll*u*lean),V3(1,0,0))*glm::translate(M4(1.f),-waist);};
    const auto about=[](const V3& c,float a,const V3& axis){return glm::translate(M4(1.f),c)*glm::rotate(M4(1.f),a,axis)*glm::translate(M4(1.f),-c);};
    const XF *hd=joint_(b.head),*ch=joint_(b.chest),*belly=joint_(b.belly),*pelvis=joint_(b.hips);const M4 low=bent(.2f),middle=bent(.6f),chest=bent(1.f),head=hd?chest*about(rest_of(hd),rad(s.head),V3(0,0,1))*about(rest_of(hd),rad(s.nod-s.pitch*.6f*lean),V3(0,1,0)):chest;
    for(const auto& [x,r]:rig.rest){if(hd&&under(x,hd))p.emplace(x,head*r);else if(ch&&under(x,ch))p.emplace(x,chest*r);else if(belly&&under(x,belly))p.emplace(x,middle*r);else if(pelvis&&under(x,pelvis))p.emplace(x,low*r);}
    if(legs)for(int i=0;i<2;++i){const V3 from(low*glm::vec4(rest_of(th[i]),1.f));V3 to=at(i?s.foot_r:s.foot_l);to.y*=std::max(1.f,std::fabs(rest_of(th[i]).y)/(14.f*k));limb(p,th[i],sh[i],fo[i],from,to,V3(1,i?-.25f:.25f,.1f),{1,0,0});put(p,fo[i],R3(1.f),to);if(to_[i])put(p,to_[i],R3(1.f),to+rest_of(to_[i])-rest_of(fo[i]));}
    const R3 c(chest);for(int i=0;i<2;++i){const float y=i?-1.f:1.f;const V3 from(chest*glm::vec4(rest_of(up[i]),1.f));
        // told from Sly's shoulder, so that longer arms and broader shoulders keep the gesture
        const auto& q=i?s.hand_r:s.hand_l;const V3 sly(q.x,q.y-20.f*y,q.z-57.f);V3 to=from+c*(sly*reach-V3(0,y*(wide*20.f-20.f*reach)*(q.y*y<20.f?std::clamp((20.f-q.y*y)/20.f,0.f,1.f):0.f),0));
        limb(p,up[i],lo[i],ha[i],from,to,c*V3(-.55f,.55f*y,-.62f),{-1,0,0});
        const R3 arm=R3(p[lo[i]])*glm::inverse(R3(rig.rest.at(lo[i])));const R3 turned=frame(c*way(i?s.way_r:s.way_l),arm*V3(0,0,1))*glm::transpose(frame({0,y,0},{0,0,1}));put(p,ha[i],turned,to);
        const M4 by=p[ha[i]]*glm::inverse(rig.rest.at(ha[i]));for(const auto& [x,r]:rig.rest)if(x!=ha[i]&&under(x,ha[i]))p[x]=by*r;}
    return true;}
inline M4 cane_now[2]{M4(1.f),M4(1.f)};inline bool own_canes=false;   // where the canes are held in this picture (right, left), for their trail
inline void back(){for(auto& [x,m]:kept)x->matWorld=m;kept.clear();}
inline void pose(){
    if(!kept.empty())back();own_canes=false;
    ALO* a=dynamic_cast<ALO*>(g_psw?PloPoCurrent(g_psw):nullptr);if(!a||(a->Cid()!=COOPCID(0x35)&&a->Cid()!=COOPCID(0x36)&&a->Cid()!=COOPCID(0x37)))return;
    const bool sly=a->Cid()==COOPCID(0x35);float t=0;bool left=false;int kind=sly?OpenDualPoseKind(&t,&left):-1;static float last=0;const float dt=std::clamp(g_clock.tReal-last,0.f,.1f);last=g_clock.tReal;const bool canes=kind>=0;if(!canes)kind=none;
    static emote::Shape shown;static float act=0;static bool arms=false;const int doing=emote::carrying?int(emote::hold):emote::now;if(doing)arms=emote::carrying,shown=emote::at(doing,emote::since);act=std::clamp(act+(doing?dt/.18f:-dt/.22f),0.f,1.f);if(!canes&&act<=0)return;
    static const bool show=std::getenv("S2COOP_DUALSHOW")!=nullptr;   // tests: the clips held still, one picture after the other
    if(show){static constexpr std::pair<int,float> all[]={{none,0},{torpedo_,.1f},{torpedo_,.2f},{torpedo_,.3f},{torpedo_,.4f},{torpedo_,.5f},{torpedo_,.6f},{blow_,.05f},{blow_,.1f},{blow_,.15f},{blow_,.2f},{blow_,.25f},{blow_,.35f},{turn_,.1f},{turn_,.2f},{turn_,.3f},{turn_,.4f},{turn_,.5f}};
        const int i=std::clamp(int((g_clock.tReal-3.f)/.2f),0,int(std::size(all))*2-1);kind=all[i%std::size(all)].first;t=all[i%std::size(all)].second;left=i>=int(std::size(all));}
    static int cur=none;static float at_=0,in=0,flip_=0;
    if(kind!=none){if(kind!=cur||t<at_)in*=.3f;cur=kind;at_=t;in=show?1.f:std::min(1.f,in+dt/blend_in);}else{at_+=dt;in=show?0.f:std::max(0.f,in-dt/blend_out);}
    flip_=show?float(left):std::clamp(flip_+(left?dt:-dt)/mirror_time,0.f,1.f);
    if(!learn(a)){static const ALO* told=nullptr;if(told!=a){told=a;std::fprintf(stderr,"[Emote] no skeleton for cid %d: joints %zu left arm %zu\n",a->Cid(),rig.rest.size(),rig.leftarm.size());}}
    if(static const bool say=std::getenv("S2COOP_TESTEMOTE")!=nullptr;say&&rig.rest.size()){static const ALO* told=nullptr;if(told!=a){told=a;std::fprintf(stderr,"[Rig] cid %d:",a->Cid());std::vector<std::pair<int,V3>> v;for(const auto& [x,r]:rig.rest)v.push_back({x->tag,V3(r[3])});std::sort(v.begin(),v.end(),[](const auto& x,const auto& y){return x.first<y.first;});for(const auto& [t2,q]:v)std::fprintf(stderr," %d(%.0f %.0f %.0f)",t2,q.x,q.y,q.z);std::fputc('\n',stderr);}}
    if(rig.owner!=a)return;const bool fits=canes&&lay();
    if((in>0&&fits)||flip_>0||act>0){
        const M4 g=rig.root->matWorld,inv=glm::inverse(g);Pose now,next;for(const auto& [x,r]:rig.rest)now.emplace(x,inv*x->matWorld);next=now;
        if(in>0&&fits)for(const auto& [x,m]:figure(cur,at_,now))if(const auto q=next.find(x);q!=next.end())q->second=mix(q->second,m,ease(in));
        if(flip_>0){M4 f(1.f);f[1][1]=-1.f;const Pose p=next;for(const auto& [x,r]:rig.rest)if(const auto q=rig.partner.find(x);q!=rig.partner.end())next[x]=mix(p.at(x),f*p.at(q->second)*glm::inverse(rig.rest[q->second])*f*r,ease(flip_));}
        if(act>0){Pose p;if(emote_figure(shown,p,a->Cid())){
            if(arms){   // the arms alone, on the chest as the game moves it
                const Body b=body_of(a->Cid());const XF *c=joint_(b.chest),*l=joint_(b.upper),*r=joint_(b.upper,true);Pose only;if(c&&l&&r&&now.count(c)&&p.count(c)){const M4 by=now.at(c)*glm::inverse(p.at(c));for(const auto& [x,m]:p)if(under(x,l)||under(x,r))only.emplace(x,by*m);}p.swap(only);}
            for(const auto& [x,m]:p)if(const auto q=next.find(x);q!=next.end())q->second=mix(q->second,m,ease(act));}}
        // Sly's joints, then whatever hangs from a moved joint, on him and on the things he wears
        std::unordered_set<const XF*> moved;
        const auto set=[&](XF* x,const M4& w){kept.emplace_back(x,x->matWorld);x->matWorld=w;moved.insert(x);};
        const auto part=[&](ALO* p){for(auto& w:p->axf){XF* x=w.get();if(!x)continue;if(p==a)if(const auto q=next.find(x);q!=next.end()){set(x,g*q->second);continue;}
            if(x->pxfRef&&moved.count(x->pxfRef))set(x,x->pxfRef->matWorld*x->mat);}};
        part(a);
        std::unordered_set<const ALO*> done{a};
        for(int round=0;round<3;++round)for(const auto& up:g_psw->aploAll){ALO* p=dynamic_cast<ALO*>(up.get());if(!p||!p->fInWorld||done.count(p)||!p->paloParent||!done.count(p->paloParent))continue;done.insert(p);part(p);}
    }
    if(!canes)return;
    // the canes as open-sly-presence/adapter.inc puts them in the hands
    for(const bool l_:{false,true}){const auto q=rig.by.find(T(l_?13:12));if(q==rig.by.end())return;const float k=cane_size,n=l_?-1.f:1.f;M4 l(1.f);l[0]={n*k,0,0,0};l[1]={0,k,0,0};l[2]={0,0,n*k,0};l[3]={n*-22.03f*k,-12.87f,l_?4.95f:-4.95f,1.f};cane_now[l_]=q->second->matWorld*l;}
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
void OpenEmoteKey(int n){
    using namespace slycoop::emote;if(!n){if(list)play(chosen);else{list=true;list_until=g_clock.tReal+6.f;}}else if(list&&n<=last)play(n);}
