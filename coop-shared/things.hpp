// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// What a friend throws and blows up is shown here; the thrower's own game does the hitting. What somebody breaks
// breaks in every game, without a second set of coins (loot.hpp brings those).
#include "engine.hpp"
#include "things_wire.hpp"
#include "emitter.h"
#include "breakable.h"
#include "projectile.h"
#include "activate.h"
#include "alo.h"
#include "sw.h"
#include <string>
#include "scene.h"
#include "session-runtime-v05469/runtime.hpp"
#include <glm/gtc/quaternion.hpp>
#include <map>
void OpenShareThrownBy(const LO* who,std::vector<LO*>& out);                       // projectile.cpp
void OpenShareUpload(GLOBSET& gs);                                                 // render.cpp
bool OpenShareBreak(int oid,const glm::vec3& at,int now,bool again);               // breakable.cpp
namespace slycoop::things {
namespace mo=slycoop::motor05469;
struct Seen{Thrown last;glm::vec3 pos{0},vel{0};U64 at{},first{};};
struct Friend{std::map<U16,Seen> list;U64 at{};};
inline std::array<Friend,max_slots> friends{};
inline std::map<const LO*,U16> serials;inline U16 serial=0;inline bool active=false,theirs=false,told_none=true;inline U64 sent=0,tell_at=0;
inline std::vector<Broke> fresh;inline std::map<std::tuple<int,int,int,int>,Broke> broken;inline std::vector<Burst> bursts;
inline unsigned c_thrown=0,c_broke=0,c_burst=0;
inline std::tuple<int,int,int,int> key(const Broke& b){return {b.oid,int(std::lround(b.p[0]/40)),int(std::lround(b.p[1]/40)),int(std::lround(b.p[2]/40))};}
inline bool traced(){static const bool on=std::getenv("S2COOP_SHARE_TRACE")!=nullptr;return on;}
inline void on_broke(const LO* p,int now,bool again){
    if(!active||theirs||!p||p->oid<=0||now<0||now>64)return;const auto at=PosLoWorld(const_cast<LO*>(p));Broke b{p->oid,U8(now),again,{at.x,at.y,at.z}};
    if(fresh.size()<max_broke)fresh.push_back(b);if(!again)broken[key(b)]=b;if(traced())std::fprintf(stderr,"[Share] breaks %d now=%d again=%d\n",p->oid,now,int(again));
}
inline void on_burst(const LO* effect,const glm::vec3& at,float density,float radius){
    if(!active||theirs||!effect||effect->oid<=0||bursts.size()>=8)return;bursts.push_back({effect->oid,{at.x,at.y,at.z},density,radius});
}
inline const XF* root_of(const ALO* a){const XF* x=PxfObj(const_cast<ALO*>(a));if(!x&&!a->axf.empty())x=a->axf[0].get();return x;}
inline void send(mo::Runtime& motor,const Header& h,const LO* me,U64 now,bool host){
    if(!fresh.empty()&&motor.share_send(encode(h,std::span<const Broke>(fresh))))fresh.clear();
    for(const auto& b:bursts)(void)motor.share_send(encode(h,b));bursts.clear();
    if(host&&tell_at&&now>=tell_at){   // somebody new: what is broken already
        tell_at=0;std::vector<Broke> v;for(const auto& [k,b]:broken){v.push_back(b);if(v.size()==max_broke){(void)motor.share_send(encode(h,std::span<const Broke>(v)));v.clear();}}
        if(!v.empty())(void)motor.share_send(encode(h,std::span<const Broke>(v)));
    }
    if(!me||now-sent<45)return;
    std::vector<LO*> own;OpenShareThrownBy(me,own);std::map<const LO*,U16> still;std::vector<Thrown> v;
    for(LO* p:own){
        auto* a=dynamic_cast<ALO*>(p);const XF* root=a?root_of(a):nullptr;if(!root||v.size()>=max_thrown)continue;
        const auto old=serials.find(p);U16 n=old!=serials.end()?old->second:U16(0);if(!n){if(!++serial)++serial;n=serial;}still[p]=n;
        const auto& m=root->matWorld;const float s=glm::length(glm::vec3(m[0]));if(!(s>.01f&&s<100.f))continue;
        const auto q=glm::normalize(glm::quat_cast(glm::mat3(glm::vec3(m[0])/s,glm::vec3(m[1])/glm::length(glm::vec3(m[1])),glm::vec3(m[2])/glm::length(glm::vec3(m[2])))));
        if(!std::isfinite(q.x+q.y+q.z+q.w))continue;v.push_back({n,p->oid,{m[3].x,m[3].y,m[3].z},{q.x,q.y,q.z,q.w},s});
    }
    serials=std::move(still);if(v.empty()&&told_none)return;
    if(motor.share_send(encode(h,std::span<const Thrown>(v)))){told_none=v.empty();sent=now;if(!v.empty())++c_thrown;}
}
inline void receive(const std::vector<Thrown>& v,unsigned from,U64 now){
    if(from>=max_slots)return;auto& f=friends[from];std::map<U16,Seen> next;
    for(const auto& t:v){const glm::vec3 p(t.p[0],t.p[1],t.p[2]);Seen s;s.last=t;s.pos=p;s.at=s.first=now;
        if(const auto i=f.list.find(t.serial);i!=f.list.end()){const float dt=float(now-i->second.at)/1000.f;if(dt>.01f&&dt<.3f)s.vel=(p-glm::vec3(i->second.last.p[0],i->second.last.p[1],i->second.last.p[2]))/dt;s.first=i->second.first;}
        else if(traced())std::fprintf(stderr,"[Share] sees slot=%u throw %d\n",from,t.oid);
        next[t.serial]=s;}
    f.list=std::move(next);f.at=now;
}
inline void receive(const std::vector<Broke>& v){
    theirs=true;for(const auto& b:v){const bool ok=OpenShareBreak(b.oid,{b.p[0],b.p[1],b.p[2]},b.now,b.again);if(!b.again)broken[key(b)]=b;if(ok)++c_broke;if(traced())std::fprintf(stderr,"[Share] friend broke %d now=%d: %d\n",b.oid,int(b.now),int(ok));}theirs=false;
}
inline void receive(const Burst& b){
    const LO* me=PloPoCurrent(g_psw);if(!me||glm::length(PosLoWorld(const_cast<LO*>(me))-glm::vec3(b.p[0],b.p[1],b.p[2]))>9000.f)return;
    for(const auto& o:g_psw->aploAll)if(o&&o->oid==b.oid){
        BURSTPARAMS p;p.grf=0x48;p.matFrame=glm::mat4(1);p.matFrame[3]=glm::vec4(b.p[0],b.p[1],b.p[2],1);p.g8=b.density;p.gC=b.radius;theirs=true;ExplodeLo(o.get(),&p);theirs=false;++c_burst;
        if(traced())std::fprintf(stderr,"[Share] sees explosion %d\n",b.oid);return;}
}
// Tests: "break@STEP;throw@STEP": the nearest crate breaks, a thrown thing of this world flies from the player.
inline void test(unsigned step,LO* me){
    static const char* t=std::getenv("S2COOP_TESTTHINGS");if(!t||!me||!g_psw)return;const std::string at="@"+std::to_string(step)+";",s=std::string(t)+";";const auto i=s.find(at);if(i==std::string::npos)return;
    const auto here=PosLoWorld(me);const bool brk=i>=5&&s.compare(i-5,5,"break")==0;LO* best=nullptr;float d=1e9f;
    for(const auto& o:g_psw->aploAll)if(o){
        if(brk){if(!o->fInWorld||!FBreakableIntact(o.get()))continue;}
        else if(!FIsLoDerivedFrom(o.get(),COOPCID(0x4F))||o->fInWorld)continue;
        else if(auto* a=dynamic_cast<ALO*>(o.get());!a||!a->pglobset||a->pglobset->aglob.empty()||a->pglobset->sRadius<8.f||a->pglobset->sRadius>150.f)continue;
        if(const float q=glm::length(PosLoWorld(o.get())-here);q<d){d=q;best=o.get();}}
    if(!best){std::fprintf(stderr,"[Share] test: nothing to %s here\n",brk?"break":"throw");return;}
    if(brk){std::fprintf(stderr,"[Share] test breaks %d: %d\n",best->oid,int(OpenShareBreak(best->oid,PosLoWorld(best),1,false)));return;}
    auto* a=dynamic_cast<ALO*>(best);AddLo(g_psw,best);SetProjectileLauncher(a,me);SetAloPos(a,here+glm::vec3(0,0,160));SetAloVelocityTo(a,glm::vec3(60,60,500));ExpireProjectileIn(a,1.2f);std::fprintf(stderr,"[Share] test throws %d in=%d\n",best->oid,int(best->fInWorld));
}
// One object's mesh somewhere else, as an extra picture: `m` is where its root goes (with its size).
inline SCENEGLOBSET entry(const ALO* a,const XF* root,const glm::mat4& m,int oid,float size){
    const auto& gs=a->pglobset;OpenShareUpload(*gs);const glm::mat4 home=glm::inverse(root->matWorld);SCENEGLOBSET e;e.oid=oid;e.pglobset=gs;e.fTransform=true;const auto g=gs->aglob.size();e.amatGlob.resize(g);e.aamatBone.resize(g);e.afVisible.resize(g);
    e.fBounds=true;e.posBounds=glm::vec3(m[3]);e.sBoundsRadius=std::max(100.f,gs->sRadius*size*1.5f);e.sMRD=100000.f;
    for(std::size_t i=0;i<g;++i){const auto& x=gs->aglob[i];const auto j=x.iglobTemplate>=0&&std::size_t(x.iglobTemplate)<g?std::size_t(x.iglobTemplate):i;const XF* own=x.oidOwner>=0?PxfFindAlo(const_cast<ALO*>(a),x.oidOwner):nullptr;
        e.amatGlob[i]=m*(own?home*own->matWorld:glm::mat4(1))*(x.fMatrix?x.dmat:glm::mat4(1));e.afVisible[i]=(x.grfGroup&0x800)==0&&gs->aglob[j].pgl&&gs->aglob[j].abone.empty();}
    return e;
}
// The friend's things as extra pictures: a mesh this world already has, at the place they said.
inline void draw(SW* sw,U64 now,std::vector<SCENEGLOBSET>& out){
    if(!sw||!active)return;
    for(unsigned s=0;s<max_slots;++s){auto& f=friends[s];if(f.list.empty()||now-f.at>400)continue;int k=0;
        for(const auto& [n,t]:f.list){
            const ALO* a=nullptr;for(const auto& o:sw->aploAll)if(o&&o->oid==t.last.oid)if(auto* q=dynamic_cast<const ALO*>(o.get());q&&q->pglobset&&!q->pglobset->aglob.empty()){a=q;break;}
            const XF* root=a?root_of(a):nullptr;if(!root||std::fabs(glm::determinant(root->matWorld))<1e-6f)continue;const glm::mat4 home=glm::inverse(root->matWorld);const auto& gs=a->pglobset;OpenShareUpload(*gs);const glm::vec3 p=t.pos+t.vel*std::min(float(now-t.at)/1000.f,.12f);
            glm::mat4 m=glm::mat4_cast(glm::quat(t.last.q[3],t.last.q[0],t.last.q[1],t.last.q[2]));for(int c=0;c<3;++c)m[c]*=t.last.s;m[3]=glm::vec4(p,1);
            SCENEGLOBSET e;e.oid=0x7E000000+int(s)*16+k++;e.pglobset=gs;e.fTransform=true;const auto g=gs->aglob.size();e.amatGlob.resize(g);e.aamatBone.resize(g);e.afVisible.resize(g);
            e.fBounds=true;e.posBounds=p;e.sBoundsRadius=std::max(100.f,gs->sRadius*t.last.s);e.sMRD=100000.f;
            for(std::size_t i=0;i<g;++i){const auto& x=gs->aglob[i];const auto j=x.iglobTemplate>=0&&std::size_t(x.iglobTemplate)<g?std::size_t(x.iglobTemplate):i;const XF* own=x.oidOwner>=0?PxfFindAlo(const_cast<ALO*>(a),x.oidOwner):nullptr;e.amatGlob[i]=m*(own?home*own->matWorld:glm::mat4(1))*(x.fMatrix?x.dmat:glm::mat4(1));e.afVisible[i]=(x.grfGroup&0x800)==0&&gs->aglob[j].pgl&&gs->aglob[j].abone.empty();}
            if(traced()){static std::map<U16,int> said;if(said[n]++==3){unsigned vis=0,gpu=0,skin=0;for(std::size_t i=0;i<g;++i){vis+=e.afVisible[i];gpu+=gs->aglob[i].pgl!=nullptr;skin+=!gs->aglob[i].abone.empty();}
                std::fprintf(stderr,"[Share] draws throw %d: groups=%zu shown=%u gpu=%u skin=%u radius=%.0f size=%.2f at=(%.0f,%.0f,%.0f)\n",t.last.oid,g,vis,gpu,skin,gs->sRadius,t.last.s,p.x,p.y,p.z);}}
            out.push_back(std::move(e));}
    }
}
inline void left(unsigned s){if(s<max_slots)friends[s]={};}
inline void reset(){friends={};serials.clear();fresh.clear();broken.clear();bursts.clear();told_none=true;tell_at=0;}
}
void OpenShareBroke(const LO* p,int now,bool again){slycoop::things::on_broke(p,now,again);}
void OpenShareBurst(const LO* effect,const glm::vec3& at,float density,float radius){slycoop::things::on_burst(effect,at,density,radius);}
