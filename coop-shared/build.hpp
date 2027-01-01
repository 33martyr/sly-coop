// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The object builder. End opens it. Any still object of this map can be put anywhere, in any size, solid for everyone;
// it can bounce players or carry them from pad 1 to 2 and 3 to 4; lights have a colour. The layout can be kept.
#include "engine.hpp"
#include "build_wire.hpp"
#include "build_keys.hpp"
#include "things.hpp"
#include "furniture.hpp"
#include "actor.h"
#include "guard.h"
#include "hud.h"
#include "platform.h"
#include "stepphys.h"
#include "so.h"
#include "step.h"
#include "view.h"
#include "xf.h"
#include <fstream>
#include <set>
void OpenShareLight(const void* id,const glm::vec3& at,const glm::vec3& rgb,float reach,bool on);   // lightsw.cpp
void OpenSpawnProxies(std::vector<LO*>& out);   // spawner.cpp
namespace slycoop::build {
namespace mo=slycoop::motor05469;
struct Keys{bool toggle{},prev{},next{},nearer{},further{},up{},down{},left{},right{},smaller{},bigger{},kind{},value{},colour{},place{},remove{},keep{},load{},clear{};};
inline Keys keys{};inline bool open=false;             // filled by the window code, read once a step
struct Body{Object o;ALO* solid{};bool lit{};};
inline std::map<Id,Body> list;inline std::vector<int> choices;inline int chosen=0;inline U16 serial=0;inline bool active=false;inline U8 self=0;
inline Object ghost{{0,1},Kind::object,0,{0,0,0},0,1,1,{255,190,90}};inline float away=260.f,high=0.f,turn=0.f;inline U64 carried=0,sync_at=0;inline std::string said;inline U64 said_at=0;
inline std::vector<Object> puts;inline std::vector<Id> drops;inline int world=0;
inline constexpr U8 colours[][3]={{255,255,255},{255,60,50},{255,160,40},{255,235,70},{70,230,90},{70,200,255},{70,90,255},{200,80,255},{255,110,200}};inline unsigned colour=0;
inline float (*floor_at)(const glm::vec3&)=nullptr;   // the ground below a point
// Guards: the map's own, as its spawners bring them out.
inline std::vector<LO*> wards,placed;inline int ward=0;inline bool (*ours)(const LO*)=nullptr;   // ours: this game runs that guard
inline constexpr std::size_t max_wards=12;
inline void say(std::string s,U64 now){said=std::move(s);said_at=now;}
inline const ALO* model(SW* sw,int oid){for(const auto& p:sw->aploAll)if(p&&p->oid==oid)if(auto* a=dynamic_cast<const ALO*>(p.get());a&&a->pglobset&&!a->pglobset->aglob.empty())return a;return nullptr;}
inline bool solid_shape(const SOE& e){return !e.f48&&!e.f50&&(e.f49?e.sRadius>0:!e.geomLocal.asurf.empty()&&!e.bsp.abspn.empty());}
// Everything in this map that is just a thing: no people, no bones, a sensible size. Solid ones come first.
inline void look_around(SW* sw){
    std::set<int> seen;std::vector<std::pair<int,int>> v;
    for(const auto& p:sw->aploAll){
        auto* a=dynamic_cast<ALO*>(p.get());if(!a||a->oid<=0||!a->pglobset||a->pglobset->aglob.empty()||a->pglobset->sRadius<15.f||a->pglobset->sRadius>900.f||seen.count(a->oid)||a->oid>=0xE0000)continue;
        bool still=true;for(const LO* q=a;q;q=q->paloParent)if(FCidDerivedFrom(q->Cid(),COOPCID(0x33))||FCidDerivedFrom(q->Cid(),COOPCID(0x38)))still=false;
        for(const auto& g:a->pglobset->aglob)still&=g.abone.empty()&&g.rtck==-1;if(!still)continue;
        const bool hard=std::any_of(a->asoe.begin(),a->asoe.end(),solid_shape);seen.insert(a->oid);v.push_back({hard?0:1,a->oid});}
    std::sort(v.begin(),v.end());choices.clear();for(const auto& [h,o]:v)choices.push_back(o);if(chosen>=int(choices.size()))chosen=0;
}
inline furniture::Piece piece(Kind k){return k==Kind::tv?furniture::Piece::tv:k==Kind::mirror?furniture::Piece::mirror:furniture::Piece::dj;}
inline glm::mat4 place(const Object& o,bool sized){glm::mat4 m(1);const float c=std::cos(o.yaw),s=std::sin(o.yaw),k=sized?o.size:1.f;m[0]=glm::vec4(c*k,s*k,0,0);m[1]=glm::vec4(-s*k,c*k,0,0);m[2]=glm::vec4(0,0,k,0);m[3]=glm::vec4(o.p[0],o.p[1],o.p[2],1);return m;}
inline void take_down(SW* sw,Body& b,bool world_gone){
    if(b.lit){OpenShareLight(&b,{0,0,0},{0,0,0},1,false);b.lit=false;}
    if(b.solid&&!world_gone){if(!b.solid->fRemoved)RemoveLo(sw,b.solid);SetLoSt(sw,b.solid,2);}b.solid=nullptr;   // the map owns it and frees it
}
inline void set_up(SW* sw,Body& b){
    const auto& o=b.o;if(o.kind==Kind::light||mark(o.kind))return;
    const bool ours=own_shape(o.kind);const ALO* from=ours?nullptr:model(sw,o.oid);const XF* root=from?things::root_of(from):nullptr;if(!ours&&(!root||std::none_of(from->asoe.begin(),from->asoe.end(),solid_shape)))return;
    static int next=0xE0000;int id=0;for(int n=0;n<400&&!id;++n){const int t=0xE0000+(next++&0xFFFF);bool used=false;for(const auto& p:sw->aploAll)used|=p&&(p->oid==t||p->oidInstance==t);if(!used)id=t;}if(!id)return;
    auto* a=dynamic_cast<ALO*>(PloNew(COOPCID(0x30),sw,nullptr,id,-1));if(!a)return;SetLoSt(sw,a,2);RemoveLo(sw,a);
    const auto record=[&](XF* parent,const glm::mat4& local,const glm::mat4& w){auto n=std::make_unique<XF>();n->palo=a;n->mode=0;n->state=0;n->mat=local;n->matWorld=w;n->pxfRef=parent;XF* x=n.get();a->axf.push_back(std::move(n));return x;};
    const glm::mat4 at=place(o,false),home=root?glm::inverse(root->matWorld):glm::mat4(1);XF* anchor=record(nullptr,at,at);a->apxfRef[0]=a->apxfRef[1]=a->apxfRef[2]=anchor;const auto balls=ours?furniture::balls(piece(o.kind)):std::vector<furniture::Ball>{};a->asoe.reserve(ours?balls.size():from->asoe.size());
    for(const auto& q:balls){glm::mat4 rel(1);rel[3]=glm::vec4(q.at*o.size,1);SOE n{};n.pxf=record(anchor,rel,at*rel);n.palo=a;n.f49=true;n.f48=n.f50=n.f51=false;n.sRadius=q.r*o.size;n.nStampWorld=-1;a->asoe.push_back(std::move(n));}
    if(from)for(const auto& e:from->asoe){
        if(!solid_shape(e)||a->asoe.size()>=24)continue;glm::mat4 rel=home*(e.pxf?e.pxf->matWorld:glm::mat4(1));rel[3]=glm::vec4(glm::vec3(rel[3])*o.size,1);
        SOE n{};n.pxf=record(anchor,rel,at*rel);n.palo=a;n.f49=e.f49;n.f48=n.f50=n.f51=false;n.sRadius=e.sRadius*o.size;n.geomLocal=e.geomLocal;n.bsp=e.bsp;
        for(auto& p:n.geomLocal.apos)p*=o.size;for(auto& f:n.geomLocal.asurf){f.gDot*=o.size;f.grfMark=0;}n.geomWorld=n.geomLocal;n.nStampWorld=-1;a->asoe.push_back(std::move(n));}
    InitAloPhys(a);SetAloXpBytes(a,0x03FFFFFFu,2);SetLoSt(sw,a,1);AddLo(sw,a);CopyAloSoeMatrices(a);for(auto& e:a->asoe)UpdateSoeWorld(&e);UpdateAloBounds(a);MarkAloDirty(a);b.solid=a;
}
inline void put_here(SW* sw,const Object& o){
    auto& b=list[o.id];take_down(sw,b,false);b.o=o;
    // Never close around the player: a thing they stand in waits until they are out (see step).
}
inline float reach(SW* sw,const Object& o){if(own_shape(o.kind))return (o.kind==Kind::dj?170.f:o.kind==Kind::tv?95.f:55.f)*o.size;const auto* a=o.kind>=Kind::light?nullptr:model(sw,o.oid);return a?a->pglobset->sRadius*o.size:40.f;}
inline std::filesystem::path file(){return cane::userDirectory()/("coop-layout-"+std::string(COOP_SLY3?"sly3":"sly2")+"-"+std::to_string(world)+".txt");}
inline void place_now(U64 now){
    if(list.size()>=max_objects){say("The builder is full (200 things).",now);return;}
    Object o=ghost;if(mark(o.kind)){static constexpr U8 ink[][3]={{255,70,90},{255,215,70},{80,130,255},{90,235,110}};for(int i=0;i<3;++i)o.rgb[i]=ink[unsigned(o.kind)-unsigned(Kind::jail)][i];o.size=1;if(o.kind<=Kind::key)for(const auto& [id,b]:list)if(b.o.kind==o.kind)drops.push_back(id);}   // one jail, one key
    if(!++serial)++serial;o.id={self,serial};puts.push_back(o);if(static const bool t=std::getenv("S2COOP_SHARE_TRACE")!=nullptr;t)std::fprintf(stderr,"[Build] places %u:%u kind=%u oid=%d size=%.2f\n",self,serial,unsigned(o.kind),o.oid,o.size);
}
// The layout kept for this map: by F7, and by itself when the map starts for the host or somebody alone.
inline void bring(U64 now,bool asked){std::ifstream f(file(),std::ios::binary);const std::string s((std::istreambuf_iterator<char>(f)),{});const auto v=load(s);if(!v){if(asked)say("No kept layout for this map.",now);}else{for(auto o:*v){if(list.size()+puts.size()>=max_objects)break;if(!++serial)++serial;o.id={self,serial};puts.push_back(o);}say("Layout loaded.",now);}}
inline bool standing(const LO* lo){for(GUARD* g:ApguardActive())if(g&&g->palo==lo)return lo->fInWorld&&!lo->fRemoved&&!g->f330;return false;}   // (never looks into one the map has freed)
inline void place_guard(SW* sw,U64 now){
    std::erase_if(placed,[](const LO* p){return !standing(p);});
    if(wards.empty()){say("This map has no guards to place.",now);return;}if(placed.size()>=max_wards){say("Twelve guards at once are enough.",now);return;}
    glm::vec3 at(ghost.p[0],ghost.p[1],ghost.p[2]);if(floor_at)at.z=floor_at(at+glm::vec3(0,0,60.f))+80.f;
    LO* lo=nullptr;GUARD* g=nullptr;for(std::size_t n=0;n<wards.size()&&!g;++n){   // the chosen kind; when the map has no more of it, the next
        LO* p=wards[(std::size_t(ward)+n)%wards.size()];if(ALO* a=dynamic_cast<ALO*>(p))SetAloPos(a,at);else if(LOX* x=dynamic_cast<LOX*>(p))x->mat[3]=glm::vec4(at,1.f);
        lo=PloAttachProxy(sw,p,2);g=lo?PguardFromLo(lo):nullptr;}
    if(!g){say("All the guards of this map are out. Knock one out first.",now);return;}
    g->n1000=1;if(ALO* a=dynamic_cast<ALO*>(lo)){a->gFade=.01f;a->dgFade=2.f;SetAloPos(a,at);}AddLo(sw,lo);SetGuardHeading(g,ghost.yaw);g->posHome=glm::vec4(at,1.f);g->radHome=ghost.yaw;
    placed.push_back(lo);std::fprintf(stderr,"[Build] guard %d placed at %.0f %.0f %.0f\n",lo->oid,at.x,at.y,at.z);say("A guard. Careful!",now);
}
inline bool remove_guard(SW* sw,const glm::vec3& p,U64 now){
    std::erase_if(placed,[](const LO* q){return !standing(q);});LO* best=nullptr;float d=1e9f;for(LO* q:placed)if(const float l=glm::length(PosLoWorld(q)-p);l<d)d=l,best=q;
    if(!best)return false;if(ours&&!ours(best)){say("A friend is busy with that guard.",now);return true;}
    std::erase(placed,best);std::fprintf(stderr,"[Build] guard %d taken away\n",best->oid);RemoveLo(sw,best);return true;
}
inline void read_keys(SW* sw,const glm::vec3& me,const glm::vec3& ahead,U64 now){
    const Keys k=keys;keys={};if(k.toggle){open=!open;if(open){look_around(sw);wards.clear();OpenSpawnProxies(wards);if(ward>=int(wards.size()))ward=0;say(choices.empty()?"This map has nothing to build with.":"",now);}}
    if(!open||choices.empty())return;
    if((k.prev||k.next)&&ghost.kind==guard_kind){if(!wards.empty())ward=(ward+(k.next?1:int(wards.size())-1))%int(wards.size());}
    else if(k.prev||k.next)chosen=(chosen+(k.next?1:int(choices.size())-1))%int(choices.size());
    if(k.nearer)away=std::max(0.f,away-30.f);if(k.further)away=std::min(1500.f,away+30.f);if(k.up)high=std::min(1200.f,high+20.f);if(k.down)high=std::max(-400.f,high-20.f);
    if(k.left)turn+=pi/12;if(k.right)turn-=pi/12;turn=std::remainder(turn,2*pi);
    if(k.smaller)ghost.size=std::max(min_size,ghost.size/1.15f);if(k.bigger)ghost.size=std::min(max_size,ghost.size*1.15f);if(std::fabs(ghost.size-1)<.04f)ghost.size=1;
    if(k.kind){ghost.kind=Kind((unsigned(ghost.kind)+1)%choices_of_kind);ghost.value=1;}
    if(k.value){if(ghost.kind==Kind::bounce){ghost.value*=2;if(ghost.value>max_bounce*1.01f)ghost.value=min_bounce;}else if(ghost.kind==Kind::teleporter)ghost.value=ghost.value>=4?1.f:ghost.value+1;}
    if(k.colour)colour=(colour+1)%unsigned(std::size(colours));for(int i=0;i<3;++i)ghost.rgb[i]=colours[colour][i];
    ghost.oid=ghost.kind>=Kind::light?0:choices[std::size_t(chosen)];ghost.yaw=std::remainder(std::atan2(ahead.y,ahead.x)+turn,2*pi);const auto p=me+glm::vec3(ahead.x,ahead.y,0)*away+glm::vec3(0,0,high);ghost.p[0]=p.x;ghost.p[1]=p.y;ghost.p[2]=own_shape(ghost.kind)?(floor_at?floor_at(p-glm::vec3(0,0,high)):me.z-75.f)+high:p.z;
    if(k.place){if(ghost.kind==guard_kind)place_guard(sw,now);else place_now(now);}
    if(k.remove&&ghost.kind==guard_kind){if(!remove_guard(sw,p,now))say("No guard of yours here.",now);}
    else if(k.remove){const Body* best=nullptr;float d=1e9f;for(const auto& [id,b]:list)if(const float q=glm::length(glm::vec3(b.o.p[0],b.o.p[1],b.o.p[2])-p);q<d)d=q,best=&b;if(best)drops.push_back(best->o.id);}
    if(k.clear){drops.push_back({0,0});std::erase_if(placed,[&](LO* q){if(!standing(q))return true;if(ours&&!ours(q))return false;RemoveLo(sw,q);return true;});}
    if(k.keep){std::map<Id,Object> all;for(const auto& [id,b]:list)all[id]=b.o;std::ofstream f(file(),std::ios::binary);f<<save(all);say(f?"Layout kept ("+std::to_string(all.size())+" things).":"The layout could not be written.",now);}
    if(k.load)bring(now,true);
}
// Tests: "key@STEP;...", the names of Keys.
inline void test(const char* t,unsigned step){
    static const std::map<std::string,bool Keys::*> names{{"open",&Keys::toggle},{"next",&Keys::next},{"prev",&Keys::prev},{"bigger",&Keys::bigger},{"smaller",&Keys::smaller},{"kind",&Keys::kind},{"value",&Keys::value},{"colour",&Keys::colour},{"place",&Keys::place},{"remove",&Keys::remove},{"keep",&Keys::keep},{"load",&Keys::load},{"clear",&Keys::clear},{"nearer",&Keys::nearer},{"further",&Keys::further},{"up",&Keys::up},{"down",&Keys::down},{"left",&Keys::left}};
    const std::string s=t;for(std::size_t i=0;i<s.size();){auto e=s.find(';',i);if(e==std::string::npos)e=s.size();const auto q=s.substr(i,e-i);i=e+1;const auto a=q.find('@');if(a==std::string::npos||unsigned(std::atoi(q.c_str()+a+1))!=step)continue;if(const auto n=names.find(q.substr(0,a));n!=names.end())keys.*(n->second)=true;}
}
// The marked places of one kind, in an order that is the same for everybody.
inline std::vector<glm::vec3> marked(Kind k){std::vector<glm::vec3> v;for(const auto& [id,b]:list)if(b.o.kind==k)v.push_back({b.o.p[0],b.o.p[1],b.o.p[2]});return v;}
inline void drop(SW* sw,Id id){if(!id.serial){for(auto& [i,b]:list)take_down(sw,b,false);list.clear();return;}if(auto i=list.find(id);i!=list.end()){take_down(sw,i->second,false);list.erase(i);}}
// Once a step. `motor` sends to the room; alone, the builder works just as well.
inline void step(mo::Runtime* motor,const Header* h,SW* sw,LO* player,const glm::vec3& ahead,U64 now,bool host){
    active=sw!=nullptr;if(!sw)return;const glm::vec3 me=player?PosLoWorld(player):glm::vec3(0);if(player)read_keys(sw,me,ahead,now);else keys={};
    for(const auto& o:puts)put_here(sw,o);for(const auto& d:drops)drop(sw,d);
    const auto tell=[&](const std::vector<Object>& v){for(const bool marks:{false,true}){std::vector<Object> q;for(std::size_t i=0;i<=v.size();++i){if(i<v.size()&&mark(v[i].kind)==marks)q.push_back(v[i]);if(!q.empty()&&(q.size()==max_put||i==v.size())){(void)motor->share_send(encode(*h,std::span<const Object>(q)));q.clear();}}}};
    if(motor&&h){tell(puts);for(const auto& d:drops)(void)motor->share_send(encode(*h,d));
        if(host&&sync_at&&now>=sync_at){sync_at=0;std::vector<Object> v;for(const auto& [id,b]:list)v.push_back(b.o);tell(v);}}
    if(static const bool t=std::getenv("S2COOP_SHARE_TRACE")!=nullptr;t){static unsigned n=0;if(++n%60==0&&(!list.empty()||open)){int hard=0,lit=0;for(auto& [i,b]:list)hard+=b.solid!=nullptr,lit+=b.lit;std::fprintf(stderr,"[Build] things=%zu solid=%d lit=%d open=%d choices=%zu me=(%.0f,%.0f,%.0f)\n",list.size(),hard,lit,int(open),choices.size(),me.x,me.y,me.z);}}
    puts.clear();drops.clear();if(!player)return;auto* pa=dynamic_cast<ALO*>(player);STEP* st=PstepFromLo(player);
    for(auto& [id,b]:list){
        if(mark(b.o.kind))continue;const glm::vec3 p(b.o.p[0],b.o.p[1],b.o.p[2]);
        if(b.o.kind==Kind::light){OpenShareLight(&b,p,glm::vec3(b.o.rgb[0],b.o.rgb[1],b.o.rgb[2])/255.f,700.f*b.o.size,true);b.lit=true;continue;}
        const float r=reach(sw,b.o);const auto off=me-p;const float flat=std::hypot(off.x,off.y);
        if(!b.solid&&glm::length(off)>r+70.f)set_up(sw,b);
        if(!pa||!st||b.o.kind==Kind::object||own_shape(b.o.kind)||flat>r+30.f||off.z<-40.f||off.z>r*2.2f+200.f||!st->pxpFloor)continue;
        // Standing on it: its own shape is what holds the player up.
        bool on=false;if(b.solid)for(int i=0;i<2;++i)on|=st->pxpFloor->axpd[i].psoe&&st->pxpFloor->axpd[i].psoe->palo==b.solid;else on=flat<r;
        if(!on)continue;
        if(b.o.kind==Kind::bounce){auto v=VelAloPos(pa);v.z=900.f*std::sqrt(b.o.value);SetAloVelocityTo(pa,v);}
        else if((b.o.value==1||b.o.value==3)&&now-carried>1200)for(auto& [i2,q]:list)if(q.o.kind==Kind::teleporter&&q.o.value==b.o.value+1){
            carried=now;SetStepPos(st,glm::vec3(q.o.p[0],q.o.p[1],q.o.p[2]+reach(sw,q.o)+90.f));SetAloVelocityTo(pa,glm::vec3(0));break;}
    }
}
inline void receive(SW* sw,const std::vector<Object>& v){for(const auto& o:v)if(list.size()<max_objects||list.count(o.id))put_here(sw,o);}
inline void picture(SW* sw,const Object& o,int oid,std::vector<SCENEGLOBSET>& out){
    if(o.kind==Kind::light||mark(o.kind))return;if(own_shape(o.kind)){furniture::picture(sw,piece(o.kind),place(o,true),oid,o.size,out);return;}const ALO* a=model(sw,o.oid);const XF* root=a?things::root_of(a):nullptr;if(!root||std::fabs(glm::determinant(root->matWorld))<1e-6f)return;
    out.push_back(things::entry(a,root,place(o,true),oid,o.size));
}
inline void draw(SW* sw,std::vector<SCENEGLOBSET>& out){if(!sw||!active)return;int n=0;for(const auto& [id,b]:list)picture(sw,b.o,0x7D000000+n++,out);if(open&&!choices.empty()&&ghost.kind!=guard_kind)picture(sw,ghost,0x7D00FFFF,out);}
// A soft glow where a light hangs, unless a wall is in the way.
template<class Clear> inline void glow(const CAMERA& view,Clear clear){
    if(list.empty()&&!open)return;const auto shape=ProjectionForDisplay(glm::radians(view.fovY));CAMERA cam=view;cam.fovY=glm::degrees(shape.radFovY);const auto m=cam.MatWorldToClip(shape.rAspect);bool begun=false;
    const auto one=[&](const Object& o){
        if(o.kind!=Kind::light&&!(open&&(mark(o.kind)||o.kind==guard_kind)))return;const glm::vec3 p(o.p[0],o.p[1],o.p[2]);const auto c=m*glm::vec4(p,1);if(!(c.w>10.f&&c.z>=0&&c.z<=c.w)||clear(view.pos,p)<.97f)return;
        const float x=320.f*(1.f+(c.x/c.w-g_display.uiOffset.x)/g_display.uiScale.x),y=224.f*(1.f-(c.y/c.w-g_display.uiOffset.y)/g_display.uiScale.y),r=std::clamp(26000.f*std::sqrt(o.size)/c.w,3.f,150.f);
        if(!begun){g_hud.Begin();begun=true;}constexpr int n=20;constexpr float ring[]={1.f,.72f,.5f,.32f,.18f},ink[]={5.f,8.f,14.f,24.f,60.f};
        for(int k=0;k<5;++k){std::vector<glm::vec2> t;for(int i=0;i<n;++i){const float a=2*pi*float(i)/n,b=2*pi*float(i+1)/n;t.push_back({x,y});t.push_back({x+r*ring[k]*std::cos(a),y+r*ring[k]*std::sin(a)});t.push_back({x+r*ring[k]*std::cos(b),y+r*ring[k]*std::sin(b)});}
            const float w=k==4?.6f:0.f;g_hud.FillScreenTris(t.data(),int(t.size()),glm::vec4(o.rgb[0]+(255-o.rgb[0])*w,o.rgb[1]+(255-o.rgb[1])*w,o.rgb[2]+(255-o.rgb[2])*w,ink[k]));}
    };
    for(const auto& [id,b]:list)one(b.o);if(open)one(ghost);
}
inline void text(int w,int h,U64 now){
    if(!open&&(said.empty()||now-said_at>4000))return;const auto* font=PfontHud();if(!font)return;constexpr float depth=16765000.f;g_hud.Begin();
    const auto line=[&](const std::string& t,float y,glm::vec4 c){g_hud.DrawTextBox(*font,nullptr,t,28.f-320.f,(y-224.f)*1.1f,12.f,1.f,1.f,0.f,0.f,0,0,c,glm::vec4(1.f),glm::vec4(0.f),depth+100.f,false);};
    const glm::vec4 ink(108,118,128,0),gold(128,100,30,0),soft(70,80,92,0);
    if(open){g_hud.FillScreenRect(20.f,292.f,340.f,424.f,glm::vec4(4,9,14,96),depth/16777216.f-.0001f);char t[120];
        if(ghost.kind>=Kind::dj)std::snprintf(t,sizeof t,"%s   size %.2f   (%zu placed)",kind_names[unsigned(ghost.kind)],ghost.size,list.size());else std::snprintf(t,sizeof t,"%s %d of %d   size %.2f   (%zu placed)",kind_names[unsigned(ghost.kind)],chosen+1,int(choices.size()),ghost.size,list.size());line(t,297.f,gold);
        std::string v=ghost.kind==guard_kind?(wards.empty()?std::string("This map has no guards to place"):"Kind "+std::to_string(ward+1)+" of "+std::to_string(wards.size())+", lives until knocked out"):ghost.kind==Kind::bounce?"Bounce height x"+std::to_string(ghost.value).substr(0,4):ghost.kind==Kind::teleporter?"Pad "+std::to_string(int(ghost.value))+(int(ghost.value)%2?" (leads to pad "+std::to_string(int(ghost.value)+1)+")":" (arrival)"):ghost.kind==Kind::dj?"Music for everybody: walk up, press Circle":ghost.kind==Kind::tv?"The game's films: walk up, press Circle":ghost.kind==Kind::mirror?"Change your look: walk up, press Circle":ghost.kind==Kind::light?"Colour "+std::to_string(colour+1)+" of "+std::to_string(std::size(colours)):"";line(v,312.f,ink);
        line("Left / Right: which   Up / Down: distance",330.f,ink);line("Page Up / Down: height   , . : turn   - = : size",345.f,ink);line("K: kind   V: strength or pad   C: colour",360.f,ink);line("Enter: place   Backspace: take away",375.f,ink);line("F6: keep layout   F7: load   F8: clear all   End: close",390.f,soft);}
    if(!said.empty()&&now-said_at<=4000)line(said,open?407.f:300.f,gold);g_hud.Flush(w,h);
}
inline void reset(SW* sw,bool world_gone){for(auto& [id,b]:list)take_down(sw,b,world_gone);list.clear();puts.clear();drops.clear();choices.clear();wards.clear();placed.clear();open=false;sync_at=0;}
}
bool OpenBuildOpen(){return slycoop::build::open;}
void OpenBuildKey(int key,bool down){
    using K=slycoop::build::Keys;static constexpr bool K::*order[]={&K::toggle,&K::prev,&K::next,&K::nearer,&K::further,&K::up,&K::down,&K::left,&K::right,&K::smaller,&K::bigger,&K::kind,&K::value,&K::colour,&K::place,&K::remove,&K::keep,&K::load,&K::clear};
    if(down&&key>=0&&key<int(std::size(order)))slycoop::build::keys.*order[key]=true;
}
