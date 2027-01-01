// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "engine.hpp"
#include "jobs.hpp"
#include "bodies.hpp"
// Both games: shared guards, missions, rescues, combat (and Sly 2's clues) over the room's one connection. Included once, by game.cpp, on the game thread.
#include "share-v05469/wire.hpp"
#include "share-v05469/hooks.hpp"
#include "rescue.hpp"
#include "fight.hpp"
#include "looks.hpp"
#include "loot.hpp"
#include "things.hpp"
#include "build.hpp"
#include "media.hpp"
#include "aura.hpp"
#include "chat.hpp"
#include "toss_wire.hpp"
#include "places.hpp"
#include "cops.hpp"
#include "save.hpp"
#include "dual.hpp"
#include "walk.hpp"
#include "lead_wire.hpp"
#include "platform.h"
#include "pccharacter.h"
#include "pcloader.h"
extern bool g_fCoopNoJobs;   // game/task3.cpp: free roam has no missions
extern bool g_fCoopGuests;   // pcloader.cpp
#define COOP_GUESTS 1   // Sly 3's table is ours (pcguard.cpp)
#include "session-runtime-v05469/runtime.hpp"
#include "sly.h"
#include "activate.h"
#include "actor.h"
#include "cm.h"
#include "damage.h"
#include "hud.h"
#include "joy.h"
#include "bsp.h"
#include "render.h"
#include "screenrt.h"
#include "skipcut.h"
#include "vtnative.h"
#include "aihit.h"
#include "aijobs.h"
#include "aipursuit.h"
#include "detect.h"
#include "guard.h"
#include "pocket.h"
#include "so.h"
#include "stepphys.h"
#include "savedata.h"
#include "task.h"
#include "transition.h"
#include "gl_backend.h"
#include "moviegl.h"
#include "vr.h"
#include "load_screen.hpp"
#include <cstdio>
#include <map>
#include <unordered_map>

bool OpenLeaveHouse(SW* sw,int who);   // po.cpp
extern bool g_fSpawnersPaused;   // spawner.cpp
namespace slycoop::share {
namespace mo=slycoop::motor05469;
class Runtime {
    struct Entry {
        LO* lo{};LO* proxy{};Gid gid;U16 rev{};U8 owner{};bool spawned{},dead{},engaged{};
        glm::vec3 pos{0.f},vel{0.f};float yaw{};U64 mask{};U64 rowAt{},changedAt{},missingAt{};
        int lent{-1};   // its runner, while a scene here needs it to act by itself
        KINDE* playing{};int pocket{};   // prizes gone, as its runner says
    };
    std::map<Gid,Entry> guards_;std::unordered_map<const LO*,Gid> byLo_;std::map<Gid,U64> retry_;
    std::array<U64,max_slots> heard_{};
    SW* sw_{};U32 serial_{},world_{},epoch_{};U64 session_{};U8 self_{};U32 gen_{};U16 nextSerial_{};
    U64 joinAt_{};
    looks::Style lookSent_{};U64 lookAt_{};bool looksRead_{};
    U64 guardsAt_{},cluesAt_{},tasksAt_{},logAt_{},traceAt_{},pullAt_{},outAt_{},followAt_{};U32 lastSerial_{};bool grouped_{},paused_{},compared_{};U64 matchedAt_{};
    std::optional<Clues> baseline_,sentClues_;
    std::unordered_map<I32,int> taskPrev_;std::unordered_map<I32,int> asked_;std::optional<Tasks> host_,sentTasks_;I32 hostJob_{-1};
    std::array<U8,max_slots> heroes_{};U8 sentHero_{};U64 heroAt_{};
    I32 own_{-1};bool keep_{};U64 keepAt_{},freeAt_{},switchAt_{};unsigned tries_{},steps_{};
    Rescue rescue_;std::array<Life,max_slots> lives_{};mo::Runtime* motor_{};Life sentLife_{};U64 lifeAt_{},lostRoomAt_{},restartAt_{},traceLife_{};
    bool restart_{},button_{};unsigned ashore_{},prevBtn_{},played_{};int near_{-1};U32 lifeSerial_{};
    int watch_{-1};float camYaw_{},camPitch_{-14.f},camDist_{};glm::vec3 camAt_{0.f};bool camOn_{};
    unsigned cTake_{},cMirror_{},cKo_{},cClue_{},cTask_{};
    static bool shared_class(const LO* p){   // ordinary guards and gunners; bosses and Carmelita have their own fights and scripts
        const int c=p->Cid();
#if COOP_SLY3
        return c==COOPCID(0x38)||c==COOPCID(0x3A);
#else
        return c>=0x38&&c<=0x3A;
#endif
    }
    static bool live(const LO* p){return p&&p->fInWorld&&!p->fRemoved&&FLoActive(p);}
    static float dist(const glm::vec3& a,const glm::vec3& b){return glm::length(a-b);}
    static std::optional<glm::vec3> peer_pos(mo::Runtime& m,U8 slot){
        const auto r=m.puppet_root(slot);if(!r)return {};const auto o=mo::rootsync::origin(r->pose);
        return glm::vec3(float(o.x),float(o.y),float(o.z));
    }
    void forget(Gid id){if(auto i=guards_.find(id);i!=guards_.end()){byLo_.erase(i->second.lo);guards_.erase(i);}}
    static JOBREACT* start_ai(GUARD* pg){
        ClearJobs(pg);pg->move=MOVEREF{nullptr,0,0,pg};SetGuardStateMask(pg,0);
        auto* job=static_cast<JOBREACT*>(PjobPush(pg,0x9C));if(job)job->Enter();return job;
    }
    void to_mirror(Entry& e){
        GUARD* pg=PguardFromLo(e.lo);if(!pg)return;
        SetGuardPursued(pg,nullptr);ClearJobs(pg);pg->move=MOVEREF{nullptr,0,0,pg};e.playing=nullptr;
    }
    void to_local(Entry& e,U64 now){
        GUARD* pg=PguardFromLo(e.lo);if(!pg)return;
        if(e.playing)StopKinde(e.playing);e.playing=nullptr;e.owner=self_;e.engaged=false;e.changedAt=now;e.missingAt=0;
        pg->posHome=glm::vec4(PosAi(e.lo),1.f);pg->radHome=RadGuardHeading(pg);
        if(e.spawned)pg->n1000=1;
        start_ai(pg);
    }
    void take(Entry& e,U64 now,const char* why){
        to_local(e,now);++e.rev;++cTake_;
        std::fprintf(stderr,"[Share] slot=%u takes guard %u:%u oid=%d rev=%u (%s)\n",self_,e.gid.slot,e.gid.serial,e.lo->oid,e.rev,why);
    }
    void release(Entry e,U64 now){   // a mirror whose owner no longer lists it
        const Gid id=e.gid;
        if(e.spawned){if(!e.dead)RemoveLo(sw_,e.lo);forget(id);}
        else if(e.dead)forget(id);
        else{forget(id);e.owner=self_;to_local(e,now);}   // an authored guard goes on here, under a new identity
    }
    Entry& add(LO* lo,LO* proxy,Gid id,U16 rev,U8 owner,bool spawned,U64 now){
        if(auto old=byLo_.find(lo);old!=byLo_.end())forget(Gid(old->second));
        Entry e;e.lo=lo;e.proxy=proxy;e.gid=id;e.rev=rev;e.owner=owner;e.spawned=spawned;e.changedAt=now;
        byLo_[lo]=id;return guards_[id]=e;
    }
    static LO* attached(SW* sw,LO* proxy){
        auto i=sw->mpproxy.find(proxy);if(i==sw->mpproxy.end()||i->second.iwe<0||i->second.airow.empty())return nullptr;
        const WE& we=sw->awe[std::size_t(i->second.iwe)];const int row=i->second.airow.front();
        return we.cloLoaded==1&&row>=0&&std::size_t(row)<we.aplo.size()&&std::size_t(row)<we.aploRowOwner.size()&&
            we.aploRowOwner[std::size_t(row)]==proxy?we.aplo[std::size_t(row)]:nullptr;
    }
    void receive_guard(const Guard& g,U8 from,const glm::vec3& me,U64 now){
        const glm::vec3 at(g.x,g.y,g.z);
        auto it=guards_.find(g.gid);
        if(it==guards_.end()){
            if((g.flags&knocked_out)||dist(at,me)>5000.f)return;
            if(auto r=retry_.find(g.gid);r!=retry_.end()&&now<r->second)return;
            LO* proxy=g.proxy?PloFindSwObjectByOid(sw_,g.proxy):nullptr;
            LO* lo=g.proxy?(proxy?attached(sw_,proxy):nullptr):PloFindSwObjectByOid(sw_,g.oid);
            if(lo&&(!lo->fInWorld||lo->oid!=g.oid))lo=nullptr;
            if(lo){   // the same authored guard already stands in this game
                GUARD* pg=PguardFromLo(lo);if(!pg||pg->f330||!shared_class(lo))return;
                if(auto mine=byLo_.find(lo);mine!=byLo_.end()&&guards_[mine->second].owner!=self_)return;
                if(keep_mine(pg->plo38C!=nullptr,self_,g.flags&engaged,from))return;
            }else{
                if(!proxy)return;
                if(g.flags&spawned){   // as the spawner does: the free copy starts where its proxy is put
                    if(ALO* a=dynamic_cast<ALO*>(proxy))SetAloPos(a,at);
                    else if(LOX* x=dynamic_cast<LOX*>(proxy))x->mat[3]=glm::vec4(at,1.f);
                }
                lo=PloAttachProxy(sw_,proxy,2);GUARD* pg=lo?PguardFromLo(lo):nullptr;
                if(!pg||lo->oid!=g.oid||!shared_class(lo)){retry_[g.gid]=now+1000;return;}
                if(FCidDerivedFrom(lo->Cid(),COOPCID(0x30))){auto* a=static_cast<ALO*>(lo);a->gFade=.01f;a->dgFade=2.f;}
                AddLo(sw_,lo);if(g.flags&spawned)pg->n1000=1;
            }
            Entry& e=add(lo,proxy,g.gid,g.rev,from,g.flags&spawned,now);to_mirror(e);++cMirror_;
            SetAloPos(static_cast<ALO*>(lo),at);SetGuardHeading(PguardFromLo(lo),g.yaw);e.pos=at;e.rowAt=now;
            std::fprintf(stderr,"[Share] slot=%u mirrors guard %u:%u oid=%d proxy=%d run by slot=%u\n",self_,g.gid.slot,g.gid.serial,g.oid,g.proxy,from);
            it=guards_.find(g.gid);
        }
        Entry& e=it->second;if(e.dead||e.lo->oid!=g.oid)return;
        GUARD* pg=PguardFromLo(e.lo);if(!pg)return;
        if(e.owner!=from){
            if(!beats({g.rev,from},{e.rev,e.owner}))return;
            const bool was=e.owner==self_;e.owner=from;e.changedAt=now;if(was)to_mirror(e);
        }
        e.rev=g.rev;e.missingAt=0;e.engaged=g.flags&engaged;
        const float dt=e.rowAt&&now>e.rowAt?float(now-e.rowAt)*.001f:0.f;
        e.vel=dt>.01f&&dt<.5f?(at-e.pos)/dt:glm::vec3(0.f);if(glm::length(e.vel)>2500.f)e.vel=glm::vec3(0.f);
        e.pos=at;e.yaw=g.yaw;e.mask=g.mask;e.rowAt=now;pg->n33C=g.hp;
        if(POCKET& p=PocketOf(e.lo);p.i<g.pocket){if(p.c<g.pocket)p.c=std::min<int>(g.pocket,int(std::size(p.ae)));p.i=std::min<int>(g.pocket,p.c);}   // each game draws its own number of prizes: the runner's counts
        e.pocket=std::max<int>(e.pocket,g.pocket);
        if(pg->nMode!=g.mode&&!(g.flags&knocked_out))SetGuardMode(pg,g.mode);
        if(g.flags&knocked_out){
            // The hit's own animation plays here. The loot stays with the game that knocked the guard out.
            if(e.playing)StopKinde(e.playing);
            e.playing=nullptr;e.dead=true;pg->f330=1;++cKo_;
            if(auto* react=start_ai(pg)){
                AIMSG m;m.k=11;m.hit.kind=1u<<g.ko_bit;m.hit.preceiver=e.lo;m.hit.pos=at;m.hit.vec=glm::vec3(g.ko_x,g.ko_y,0.f);react->React(m);
            }
            std::fprintf(stderr,"[Share] slot=%u sees guard %u:%u oid=%d knocked out by slot=%u\n",self_,g.gid.slot,g.gid.serial,g.oid,from);
        }
    }
    void send_guards(mo::Runtime& motor,const Header& h){
        std::vector<Guard> out;
        for(auto& [id,e]:guards_){
            if(e.owner!=self_||e.lent>=0||out.size()>=max_guards)continue;GUARD* pg=PguardFromLo(e.lo);if(!pg)continue;
            const auto p=PosLoWorld(e.lo);Guard g;g.gid=id;g.rev=e.rev;g.oid=e.lo->oid;g.proxy=e.proxy?e.proxy->oid:0;
            g.x=p.x;g.y=p.y;g.z=p.z;g.yaw=RadGuardHeading(pg);g.mask=pg->grfState;g.mode=std::int8_t(pg->nMode);
            g.hp=std::int16_t(std::clamp(pg->n33C,-32000,32000));g.pocket=U8(std::clamp(PocketOf(e.lo).i,0,8));
            g.flags=U8((pg->f330?knocked_out:0)|(pg->plo38C?engaged:0)|(e.spawned?spawned:0));
            if(pg->f330){
                if(!e.dead&&pg->n33C<=0)card::more(card::mine.guards);   // (one that drowns by itself is nobody's)
                e.dead=true;
                if(auto* hit=static_cast<JOBHIT*>(PjobFind(pg,0xA3))){g.ko_bit=U8(hit->hit.kind?std::countr_zero(hit->hit.kind):0);g.ko_x=hit->hit.vec.x;g.ko_y=hit->hit.vec.y;}
            }
            out.push_back(g);
        }
        (void)motor.share_send(encode(h,std::span<const Guard>(out)));
    }
    // A scene has guards of its own, and waits for what they do. Run by a friend's game they never do it here, so for as long
    // as a scene holds the controls every guard acts in this game, and what the friends say about them waits.
    bool acting_{};
    void scene_guards(U64 now){
        const bool on=FCutsceneActive()&&!(g_grfjoyt&2);if(on==acting_)return;acting_=on;unsigned n=0;
        for(auto& [id,e]:guards_){
            if(on){if(e.owner!=self_&&!e.dead&&live(e.lo)){const int was=e.owner;to_local(e,now);e.lent=was;++n;}}
            else if(e.lent>=0){GUARD* pg=live(e.lo)?PguardFromLo(e.lo):nullptr;if(pg&&!pg->f330){e.owner=U8(e.lent);e.changedAt=now;to_mirror(e);++n;}e.lent=-1;}
        }
        if(n)std::fprintf(stderr,"[Share] slot=%u: %u guards %s\n",self_,n,on?"act here for a scene":"back to their players");
    }
    void step_guards(mo::Runtime& motor,const slycoop::bus05469::SessionContext& c,const Header& h,U64 now){
        scene_guards(now);if(acting_){if(now-guardsAt_>=60){guardsAt_=now;send_guards(motor,h);}return;}
        const LO* player=PloPoCurrent(sw_);if(!player)return;const glm::vec3 me=PosLoWorld(player);
        for(auto i=guards_.begin();i!=guards_.end();){auto next=std::next(i);if(!live(i->second.lo))forget(Gid(i->first));i=next;}
        for(GUARD* pg:std::vector<GUARD*>(ApguardActive())){
            LO* lo=pg->palo;if(!live(lo)||!shared_class(lo)||byLo_.count(lo)||pg->f330)continue;
            LO* proxy=PproxyOfInstance(lo);if(!proxy&&(lo->ploCloneOf||lo->oidInstance>=0))continue;
            add(lo,proxy,{self_,++nextSerial_},1,self_,pg->n1000==1,now);
        }
        LO* mount=nullptr;
#if COOP_SLY3   // Sly on a guard's back steers it: his game runs it
        if(const SLY* p=PslyFromLo(const_cast<LO*>(player));p&&(p->jts==jts::Ride||p->jts==jts::RideOn))mount=p->ploOther;
#endif
        for(auto i=guards_.begin();i!=guards_.end();){
            auto next=std::next(i);Entry& e=i->second;
            if(e.owner!=self_&&!e.dead&&mount&&e.lo==mount)take(e,now,"ridden");
            else if(e.owner!=self_&&!e.dead&&e.rowAt&&PocketOf(e.lo).i>e.pocket){e.pocket=PocketOf(e.lo).i;take(e,now,"pickpocket");}   // else its prize could be taken twice
            else if(e.owner!=self_){
                const bool gone=!c.peers[e.owner]||now-heard_[e.owner]>3000;
                if(e.dead){if(gone||e.missingAt)forget(Gid(i->first));}
                else if(gone)take(e,now,"owner left");
                else if((e.missingAt&&now-e.missingAt>500)||dist(e.pos,me)>6500.f)release(e,now);
                else if(now-e.changedAt>1000){
                    const auto o=peer_pos(motor,e.owner);
                    // A guard whose player is down goes to whoever is still standing.
                    const bool down=lives_[e.owner].state!=Stand::up;
                    static const bool stay=std::getenv("S2COOP_TEST_NOTAKE")!=nullptr;   // tests: guards change hands only by touch
                    if(!stay&&!rescue_.lying()&&o&&(down?dist(PosLoWorld(e.lo),me)<2500.f:should_take(dist(PosLoWorld(e.lo),me),dist(PosLoWorld(e.lo),*o),e.engaged)))take(e,now,down?"player down":"nearer");
                }
            }
            i=next;
        }
        bool near=false,known=true;   // a player in a briefing has no position: keep the last answer
        for(U8 s=0;s<self_;++s)if(c.peers[s]){if(auto o=peer_pos(motor,s))near|=dist(*o,me)<(grouped_?4500.f:3500.f);else known=false;}
        if(near||known)grouped_=near;
        pause(grouped_);
        if(now-guardsAt_>=60){guardsAt_=now;send_guards(motor,h);}
    }
#if !COOP_SLY3   // Sly 3 has no clue bottles
    void step_clues(mo::Runtime& motor,const Header& h,U64 now){
        Clues have;if(!OpenShareClues(have.count,have.mask))return;
        if(!baseline_)baseline_=have;
        // The host's clues are the room's. A guest offers only what it collected since it joined.
        const Clues out{have.count,self_?have.mask&~baseline_->mask:have.mask};
        if(sentClues_&&*sentClues_==out&&now-cluesAt_<1000)return;
        if(motor.share_send(encode(h,out))){sentClues_=out;cluesAt_=now;}
    }
    void receive_clues(const Clues& got){
        Clues have;if(!OpenShareClues(have.count,have.mask)||have.count!=got.count)return;
        if(!baseline_)baseline_=have;
        if((got.mask&~have.mask)&&OpenShareApplyClues(got.mask)){++cClue_;std::fprintf(stderr,"[Share] slot=%u clues %08x -> %08x\n",self_,have.mask,have.mask|got.mask);}
    }
#endif
    // The character change of the safe house, as the port's own menu does it: the new one takes the old one's place.
    static constexpr int top_thief=COOP_SLY3?0x39:0x37;   // Sly 3 has the Guru, the Panda King and Penelope after Bentley
    static bool become(SW* sw,I32 oid){
        LO* cur=PloPoCurrent(sw);LO* next=PloFindSwObjectByOid(sw,oid);
        if(!cur||!next||next==cur||next->Cid()<COOPCID(0x35)||next->Cid()>top_thief||!FIsLoDerivedFrom(cur,COOPCID(0x34)))return false;
        if(next->fRemoved)AddLo(sw,next);
        TeleportActor(next,cur);RemoveLo(sw,cur);EnablePo(sw,next,1);
        if(void* f=PvNativeVt(next,88))reinterpret_cast<void(*)(LO*,int)>(f)(next,0);
        CutCm(&g_cm);return PloPoCurrent(sw)==next;
    }
    // The host's mission may be made for someone else. A guest plays it as the character they came as.
    // Who was still choosing has no thief of their own yet: the mission says who they are until it is over.
    bool anyone_{};int given_{};   // given: whom the mission made of this guest last (class)
    void keep_own(U64 now){if(self_&&own_>0&&!anyone_){keep_=true;keepAt_=now;tries_=0;}}
    // A scene of the mission is written for its own thief. With another one in their place it waits for ever and the
    // controls stay locked, so for that long a guest is who the host is; their own character comes back afterwards.
    U64 castAt_{};bool cast_{};
    U64 outOfHouse_{},seenAt_{};
    void lend(SW* sw,U64 now,bool soon=false){   // soon: the mission is about to begin here
        LO* cur=PloPoCurrent(sw);U8 code=heroes_[0];   // as heard in this map: who they were in the last one says nothing
        if(!code&&soon&&seenAt_&&now-seenAt_>2500)code=COOPCID(0x35);   // the host sits in a turret or a machine: no thief to go by
        // Still choosing in the safe house (Sly 2's 0x46) is no thief at all: the mission takes them along as the host's.
        const bool choosing=cur&&cur->Cid()==COOPCID(0x46);
        if(!self_||!cur||!code||(!soon&&jobs::job(sw)<=0)||(!choosing&&(cur->Cid()<COOPCID(0x35)||cur->Cid()>COOPCID(0x37))))return;
        int want=code>=COOPCID(0x35)&&code<=COOPCID(0x37)?int(code):COOPCID(0x35);
        if(!soon&&given_&&host_&&host_->task!=jobs::task(sw))want=given_;   // the host is somewhere else in the mission
        if(cur->Cid()==want)return;
        const auto& v=sw->mpcidaplo[want];if(v.empty()||!v.front())return;
        const I32 was=cur->oid,to=v.front()->oid;if(choosing)anyone_=true;else if(own_<=0)own_=was;
        bool ok;
        if(choosing){   // out of the safe house, to the host
            LO* me=v.front();if(!me->fInWorld)AddLo(sw,me);EnablePo(sw,me,1);ok=PloPoCurrent(sw)==me;
            if(ok&&motor_)if(auto o=peer_pos(*motor_,0))cops::put(me,*o+glm::vec3(60,60,20));
        }else ok=become(sw,to);
        keep_own(now);std::fprintf(stderr,"[Share] slot=%u is %d for a scene of the mission (was %d): %d\n",self_,to,was,int(ok));
    }
    // A scene that can not end any more: a friend closed the step while its people were still on their way here. Skipping it
    // runs through minutes of the game without an end, or the others have long gone on. This player then starts again
    // from where the room is, instead of standing without controls for ever.
    U64 fastAt_{},behindAt_{},curedAt_{};
    bool step_fast(U64 now){
        const bool on=FCutsceneActive()&&!(g_grfjoyt&2)&&!g_transition.fPending&&g_transition.wipes!=WIPES_Out;
        if(!on||!g_fSkipCutFast)fastAt_=0;else if(!fastAt_)fastAt_=now;
        return on;
    }
    void step_stuck(SW* sw,U64 now){
        const bool on=step_fast(now);
        bool behind=false;
        if(on&&self_&&host_){const I32 t=jobs::task(sw);behind=jobs::job(sw)<0?host_->job<0:host_->job!=jobs::job(sw)||std::any_of(host_->rows.begin(),host_->rows.end(),[&](const auto& r){return r.oid==t&&r.state>=2;});}
        if(!behind)behindAt_=0;else if(!behindAt_)behindAt_=now;
        if((!fastAt_||now-fastAt_<7000)&&(!behindAt_||now-behindAt_<45000))return;
        if(!OpenShareProgress()||(curedAt_&&now-curedAt_<30000))return;
        curedAt_=now;fastAt_=behindAt_=0;std::fprintf(stderr,"[Share] slot=%u: a scene does not end, starts again (job %d)\n",self_,jobs::job(sw));
        if(self_&&host_){matchedAt_=now;keep_own(now);match_host(0);}
        else if(!self_){if(jobs::job(sw)>0)jobs::again(sw);else RequestWorldWarp(sw,int(sw->filter));}
    }
    void step_cast(SW* sw,U64 now){
        if(!self_||!OpenShareProgress()||jobs::job(sw)<=0||!FCutsceneActive()||(g_grfjoyt&2)){castAt_=0;cast_=false;return;}
        if(!castAt_)castAt_=now;if(!cast_&&heroes_[0]){cast_=true;lend(sw,now);}
    }
    void step_hero(mo::Runtime& motor,SW* sw,const Header* h,U64 now){
        ++steps_;LO* cur=PloPoCurrent(sw);const int cid=cur?cur->Cid():0;const bool hero=cid>=COOPCID(0x35)&&cid<=top_thief;
        if(static const char* t=std::getenv("S2COOP_TESTEMOTE");t)for(const char* q=t;*q;){unsigned k=0,at=0;if(std::sscanf(q,"%u@%u",&k,&at)==2&&at==steps_)emote::play(int(k));while(*q&&*q!=';')++q;if(*q)++q;}   // tests
        if(emote::now){auto* who=dynamic_cast<ALO*>(cur);const glm::vec3 go=who?VelAloPos(who):glm::vec3(0);const int was=emote::now;emote::step(g_clock.dt,held_<0&&(!hero||!who||std::hypot(go.x,go.y)>40.f||std::fabs(go.z)>140.f));if(was&&!emote::now)std::fprintf(stderr,"[Emote] %s over\n",emote::names[was]);}
        if(static const char* test=std::getenv("S2COOP_BECOME");test&&hero)   // tests: "OID@STEP;..."
            for(const char* q=test;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr){int oid=0;unsigned at=0;
                if(std::sscanf(q,"%d@%u",&oid,&at)==2&&at==steps_){const bool ok=become(sw,oid);std::fprintf(stderr,"[Share] becomes %d: %d\n",oid,int(ok));return;}}
        if(hero&&!keep_)own_=cur->oid;
        const U8 code=cid==COOPCID(0x35)&&IdefPcCharPuppet()>=0&&IdefPcCharPuppet()<35?U8(0x61+IdefPcCharPuppet()):U8(cid);
        if(h&&hero&&(sentHero_!=code||now-heroAt_>=500)&&motor.share_send(encode_hero(*h,code))){sentHero_=code;heroAt_=now;}
        if(jobs::job(sw)<0){anyone_=false;given_=0;}
        if(!keep_)return;
        const bool free=hero&&NPoEnabled(cur)==1&&g_grfjoyLock==0&&g_gamepause.c78==0&&g_gamepause.c7C==0&&jobs::unpaused()&&quiet()&&g_transition.wipes==WIPES_Idle&&!FCutsceneActive()&&!FMenuShown();
        if(!free){freeAt_=0;return;}
        if(!freeAt_)freeAt_=now;
        if(cur->oid==own_){if(now-freeAt_>4000&&now-keepAt_>4000)keep_=false;return;}
        if(now-freeAt_<2500||now-switchAt_<1500)return;   // a step and the scene of the next one can lie a second apart
        if(tries_++>=12){keep_=false;return;}
        switchAt_=now;const int was=cur->oid;given_=cur->Cid();const bool ok=become(sw,own_);
        std::fprintf(stderr,"[Share] stays as %d in the host's mission (was given %d): %d\n",own_,was,int(ok));
    }
    static bool quiet(){return !g_transition.fPending&&g_transition.wipes!=WIPES_Out&&!jobs::busy();}
    // A scene of this player's own step is running. Closing that step under it can leave the scene, and its hold on the
    // controls, for ever; so what the friends did meanwhile waits for its end (not for ever: some calls just stay up).
    U64 sceneAt_{};
    bool scene(U64 now){if(!FCutsceneActive()||(g_grfjoyt&2)||(fastAt_&&now-fastAt_>7000)){   // a camera of the script's own in normal play (a boat, a ride) is no scene
        sceneAt_=0;return false;}if(!sceneAt_)sceneAt_=now;return now-sceneAt_<40000;}
    void step_tasks(mo::Runtime& motor,const Header& h,U64 now){
        if(!quiet())return;
        // While the stamp of a finished mission shows, a friend who was quicker must not close the step that leads out of it:
        // this game would wait for that step for ever.
        static const bool before=std::getenv("S2COOP_TESTOLDEND")!=nullptr;static const char* quick=std::getenv("S2COOP_TESTQUICK");   // tests: without this rule; a friend who is always quicker
        const bool stamp=jobs::ending(sw_),ending=stamp&&!before;
        if(quick&&stamp&&NTaskStateOid(std::atoi(quick),nullptr)==1){if(!self_)done_[std::atoi(quick)]={1,now};else if(host_)for(auto& r:host_->rows)if(r.oid==std::atoi(quick))r.state=3;}
        if(!self_&&!ending&&!scene(now))take_done(now);
        Tasks t;t.job=jobs::job(sw_);t.task=jobs::task(sw_);t.attempt=U16(serial_);
        jobs::each(sw_,[&](I32 oid,int state){if(t.rows.size()<max_tasks)t.rows.push_back({oid,std::int8_t(state)});});
        if(!self_){
            if((!sentTasks_||!(*sentTasks_==t)||now-tasksAt_>=1000)&&now-tasksAt_>=100&&motor.share_send(encode(h,t))){sentTasks_=t;tasksAt_=now;}
            return;
        }
        if(t.job>0){runLast_=jobs::last(sw_);runJob_=t.job;}   // finishing this one wins the mission
        // Steps this player finished, seen as they happen, go to the host. What the host asked for does not come back.
        own_steps(t.rows,[&](I32 oid){(void)motor.share_send(encode_done(h,{oid,2}));own_done_[oid]={0,now,now,runJob_,oid==runLast_};});
        // A step begun here first is begun by everybody.
        if(t.task!=begun_){begun_=t.task;
            if(t.task>0&&t.job>0&&host_&&t.task!=host_->task&&t.task!=begunFor_&&std::any_of(host_->rows.begin(),host_->rows.end(),[&](const auto& r){return r.oid==t.task&&r.state==1;})){
                begunAt_=now;std::fprintf(stderr,"[Share] slot=%u began task %d, the host is at %d\n",self_,t.task,host_->task);(void)motor.share_send(lead::encode(h,{0,t.job,t.task}));}
        }
        if(ending||scene(now)||!host_||now-pullAt_<50)return;pullAt_=now;
#if COOP_SLY3
        // The host's room decides. In free roam nothing is open there; a guest who chose free roam and comes into a room
        // with missions loads the host's progress once.
        const bool free=host_->job<0&&std::none_of(host_->rows.begin(),host_->rows.end(),[](const auto& r){return r.state==1;});
        if(!free)freeAt_3=0;else if(!freeAt_3)freeAt_3=now;
        if(g_fCoopNoJobs!=free&&(!free||now-freeAt_3>3000)){g_fCoopNoJobs=free;std::fprintf(stderr,"[Share] slot=%u: missions %s, as at the host's\n",self_,free?"off":"on");if(!free){compared_=true;matchedAt_=now;keep_own(now);match_host(0);return;}}
#endif
        std::unordered_map<I32,int> mine;for(const auto& r:t.rows)mine[r.oid]=r.state;
        // The host may have missed it in a loading screen, or have failed since and gone back: what a friend has done stays
        // done for the room, as long as it still is here.
        for(auto i=own_done_.begin();i!=own_done_.end();){
            auto& [oid,d]=*i;const auto m=mine.find(oid);const auto r=std::find_if(host_->rows.begin(),host_->rows.end(),[&](const auto& x){return x.oid==i->first;});
            if((t.job>0&&t.job!=d.job)||(t.job<0&&now-d.born>90000)||(m!=mine.end()&&m->second>=0&&m->second<2)){i=own_done_.erase(i);continue;}
            if(r!=host_->rows.end()){
                if(r->state>=2)d.times=0;
                else if((r->state==1||(d.last&&r->state==0))&&d.times<12&&now-d.at>2500){d.at=now;++d.times;(void)motor.share_send(encode_done(h,{oid,2}));}
            }
            ++i;
        }
        if(!compared_){
            // A player who joins from another point of the story starts from the host's, in one reload. Playing the
            // missing steps one after the other would run every briefing and job ending on the way.
            compared_=true;unsigned differ=0;
            for(const auto& r:host_->rows)if(auto m=mine.find(r.oid);m!=mine.end()&&!(m->second>=2&&ahead_of(r.oid)))differ+=(m->second>=2)!=(r.state>=2);
            if(differ>1&&(!matchedAt_||now-matchedAt_>30000)){matchedAt_=now;keep_own(now);match_host(differ);return;}
        }
        // The host's mission is over, but its end happened in a map this player was not in: here it would never close.
        const I32 end=t.job>0&&host_->job!=t.job?jobs::last(sw_):-1;
        const bool over=end>0&&std::any_of(host_->rows.begin(),host_->rows.end(),[&](const auto& r){return r.oid==end&&r.state>=2;});
        if(!over&&(end<=0||host_->job>0||busy_with(t.task)||jobs::any_open(sw_)))leftAt_=0;   // (or nobody has it any more and nothing is left to do in it here)
        else if(!leftAt_)leftAt_=now;
        else if(now-leftAt_>6000&&(!matchedAt_||now-matchedAt_>20000)){leftAt_=0;matchedAt_=now;keep_own(now);std::fprintf(stderr,"[Share] slot=%u: mission %d is over at the host's\n",self_,t.job);match_host(1);return;}
        for(const auto& r:host_->rows){
            auto m=mine.find(r.oid);if(m==mine.end())continue;const int step=next_step(m->second,r.state);if(step<0)continue;
            asked_[r.oid]=r.state;keep_own(now);(void)FRequestTaskStateOid(r.oid,step);const int after=NTaskStateOid(r.oid,nullptr);
            if(after!=m->second){++cTask_;std::fprintf(stderr,"[Share] slot=%u task %d: %d -> %d from the host\n",self_,r.oid,m->second,after);return;}   // one per step: its successors settle first
        }
        if(host_->task>0&&host_->task!=t.task&&now-begunAt_>=2500&&!(t.task!=begunFor_&&busy_with(t.task)))   // on a step they began themself: they stay on it
            if(auto m=mine.find(host_->task);m!=mine.end()&&m->second==1){
                // Out of the safe house first, and only then into the mission's opening.
                if(const LO* cur=PloPoCurrent(sw_);cur&&cur->Cid()==COOPCID(0x46)){if(now-outOfHouse_>3000){outOfHouse_=now;lend(sw_,now,true);}return;}
                if(now-outOfHouse_<900)return;
                lend(sw_,now);keep_own(now);begunFor_=host_->task;(void)FRequestTaskStateOid(host_->task,4);
                std::fprintf(stderr,"[Share] slot=%u starts task %d with the host\n",self_,host_->task);
            }
    }
    void match_host(unsigned differ){
        std::unordered_map<I32,int> want;for(const auto& r:host_->rows)want[r.oid]=r.state;
        jobs::take(sw_,want,host_->job,host_->task);
        std::fprintf(stderr,"[Share] slot=%u takes the host's progress: %u steps differed, job=%d\n",self_,differ,host_->job);
        const int here=int(world_)-1;if(door_&&int(door_->world)==here&&door_->step<=0&&now_-doorAt_<600000)enter(sw_,here,doorAt_);else RequestWorldWarp(sw_,here);
    }
    // A step a friend finished. It waits while the host sits in a loading screen or has not come to that step yet.
    U64 freeAt_3{};bool self_was_guest_{};I32 runLast_{-1},runJob_{-1};
    struct Own{int times;U64 at,born;I32 job;bool last;};std::unordered_map<I32,Own> own_done_;   // the running mission's steps this player finished
    bool ahead_of(I32 oid)const{return own_done_.contains(oid);}
    template<class Rows,class F> void own_steps(const Rows& rows,F tell){
        for(const auto& r:rows){
            auto old=taskPrev_.find(r.oid);
            if(old!=taskPrev_.end()&&(old->second==1||old->second==0)&&r.state>=2){   // some open and close in one moment
                auto a=asked_.find(r.oid);if(a==asked_.end()||a->second<r.state){++cTask_;std::fprintf(stderr,"[Share] slot=%u finished task %d\n",self_,r.oid);tell(r.oid);}
            }
            taskPrev_[r.oid]=r.state;
        }
    }
    // The host is in another map, but the mission goes on here: what is finished meanwhile is told when they are back together.
    void alone_steps(SW* sw,U64 now){
        if(!quiet()||!OpenShareProgress())return;if(jobs::job(sw)>0){runLast_=jobs::last(sw);runJob_=jobs::job(sw);}
        if(sw->serial!=aloneSerial_){aloneSerial_=sw->serial;taskPrev_.clear();}
        std::vector<Task> rows;jobs::each(sw,[&](I32 oid,int state){rows.push_back({oid,std::int8_t(state)});});
        own_steps(rows,[&](I32 oid){own_done_[oid]={0,now,now,runJob_,oid==runLast_};});
    }
    // The host leaves for another map: the guests hear by which door, and come in by the same one. The map's usual place
    // can lie right in a way out of a mission's map.
    void tell_door(mo::Runtime& motor,const Header& h,U64 now){
        const TRANSREQ* q=g_transition.fPending?&g_transition.req:g_transition.fWipeReq?&g_transition.reqWipe:nullptr;
        if(self_||!q||(q->flags&2)||!OpenShareProgress()){doorTold_=0;return;}
        if(doorTold_>=4||now-doorAt_<60)return;
        const int to=jobs::world_of(q->abChk);if(to<2||to>60||to+1==int(world_))return;
        const I32 with=jobs::queued();doorAt_=now;++doorTold_;(void)motor.share_send(lead::encode(h,{2,std::max(1,jobs::job(sw_)),with>0?with:0,U8(to),q->oidPoint,q->oidKey}));
    }
    U64 now_{};std::optional<lead::Ahead> door_;U64 doorAt_{};int doorTold_{};
    void enter(SW* sw,int to,U64 now){
        if(door_&&int(door_->world)==to&&now-doorAt_<120000&&to<int(AwrecWorlds().size())){
            if(door_->step>0){jobs::start_there(sw,to,door_->step);return;}
            RequestTransition(sw,AwrecWorlds()[std::size_t(to)].abRecord,door_->point,door_->key,0,778);return;
        }
        RequestWorldWarp(sw,to);
    }
    // A guest goes through the mission's way to another map: the host hears it while this map still stands, and comes along.
    void tell_way(mo::Runtime& motor,const Header& h,SW* sw,U64 now){
        const TRANSREQ* q=g_transition.fPending?&g_transition.req:g_transition.fWipeReq?&g_transition.reqWipe:nullptr;
        if(!self_||!q||(q->flags&2)||jobs::job(sw)<=0||!OpenShareProgress()){wayTold_=0;return;}
        if(wayTold_>=3||now-wayAt_<60)return;
        const int to=jobs::world_of(q->abChk);if(to<2||to+1==int(world_)||to==int(sw->filter)||jobs::step_in(sw,to)<0)return;
        wayAt_=now;if(motor.share_send(lead::encode(h,{1,jobs::job(sw),jobs::step_in(sw,to),U8(to),q->oidPoint,q->oidKey}))&&!wayTold_++)
            std::fprintf(stderr,"[Share] slot=%u goes on to world %d (step %d)\n",self_,to,jobs::step_in(sw,to));
        ledUntil_=now+45000;
    }
    static bool busy_with(I32 task){return task>0&&NTaskStateOid(task,nullptr)==1;}
    // The host's side of both.
    std::optional<lead::Ahead> way_;U64 wayFrom_{};
    void receive_ahead(const lead::Ahead& v,U64 now){if(v.kind==2){if(self_){door_=v;doorAt_=now;}return;}if(self_||!OpenShareProgress())return;if(v.kind){if(!way_)wayFrom_=now;way_=v;}else begin_=std::pair{v,now};}
    std::optional<std::pair<lead::Ahead,U64>> begin_;
    void come_along(SW* sw,U64 now){
        if(begin_){const auto& [v,at]=*begin_;
            if(now-at>40000||jobs::task(sw)==v.step)begin_.reset();
            else if(busy_with(jobs::task(sw)))begin_.reset();   // the mission has several ways open and the host is on one of them
            else if(quiet()&&!jobs::ending(sw)&&!scene(now)&&NTaskStateOid(v.step,nullptr)==1){std::fprintf(stderr,"[Share] host: begins task %d with a friend\n",v.step);(void)FRequestTaskStateOid(v.step,4);begin_.reset();}}
        if(!way_)return;
        const int to=way_->world;
        if(now-wayFrom_>60000||jobs::job(sw)!=way_->job||to==int(sw->filter)){way_.reset();return;}
        if(!quiet()||jobs::ending(sw)||scene(now)||now-wayFrom_<300||jobs::step_in(sw,to)<0||to>=int(AwrecWorlds().size()))return;   // steps still on their way close first
        std::fprintf(stderr,"[Share] host: goes on to world %d with a friend\n",to);
        RequestTransition(sw,AwrecWorlds()[std::size_t(to)].abRecord,way_->point,way_->key,0,778);way_.reset();
    }
    I32 begun_=-1,begunFor_=-1;U64 leftAt_{},begunAt_{},wayAt_{},ledUntil_{};int wayTold_{};U32 aloneSerial_{};
    struct Done{U8 from;U64 at;};std::unordered_map<I32,Done> done_;
    void receive_done(const Task& r,U8 from,U64 now){static int deaf=std::getenv("S2COOP_TESTDEAF")?std::atoi(std::getenv("S2COOP_TESTDEAF")):0;if(deaf>0){--deaf;std::fprintf(stderr,"[Share] test: missed that task %d was finished\n",r.oid);return;}if(!self_&&done_.size()<64)done_[r.oid]={from,now};}
    void take_done(U64 now){
        for(auto i=done_.begin();i!=done_.end();){const int is=NTaskStateOid(i->first,nullptr);
            if(is>=2||is<-1||now-i->second.at>120000){i=done_.erase(i);continue;}
            if(is==0&&i->first==jobs::last(sw_)&&now-i->second.at>5000){   // a friend has won the mission: everybody has
                std::fprintf(stderr,"[Share] host: slot=%u won the mission\n",i->second.from);done_.clear();jobs::win(sw_);return;}
            if(is!=1){++i;continue;}
            (void)FRequestTaskStateOid(i->first,2);++cTask_;
            std::fprintf(stderr,"[Share] host: task %d finished by slot=%u, now %d (after %llu ms)\n",i->first,i->second.from,NTaskStateOid(i->first,nullptr),static_cast<unsigned long long>(now-i->second.at));
            done_.erase(i);return;}   // one at a time: the next step opens first
    }
    // One game places the patrols of an area. Other modes use the same switch, so only undo our own.
    void pause(bool on){if(on&&!g_fSpawnersPaused)g_fSpawnersPaused=paused_=true;else if(!on&&paused_)g_fSpawnersPaused=paused_=false;}
    void unbind(bool world_gone){
        if(!world_gone&&sw_&&sw_==g_psw&&sw_->serial==serial_)for(auto& [id,e]:guards_)if(e.owner!=self_&&!e.dead&&live(e.lo))to_local(e,0);
        lastSeen_={};cops::reset();loot::active=false;loot::reset();things::active=false;things::reset();
        acting_=false;guards_.clear();byLo_.clear();retry_.clear();heard_={};heroes_={};sentHero_=0;lives_={};lifeAt_=0;near_=-1;baseline_.reset();sentClues_.reset();sentTasks_.reset();host_.reset();
        taskPrev_.clear();asked_.clear();done_.clear();compared_=false;begun_=begunFor_=-1;begin_.reset();grouped_=false;pause(false);sw_=nullptr;serial_=world_=0;
    }
    // A host playing a job can restart it or enter another map. Its guests go along.
    void follow(mo::Runtime& motor,SW* sw,U64 now){
        const auto* c=motor.context();
        // Without a mission too, when the host has gone to another map or was in another one when this player came in.
        // A guest who leaves the shared map by themself is left alone.
        const bool moved=c&&c->self&&(c->self.session!=session_||c->self.world_epoch!=epoch_)&&sw&&sw->filter+1!=int(c->world);
        if(!c||!c->self||!c->self.slot||!(hostJob_>0||moved)||!sw||!c->world||!quiet()||!OpenShareProgress()||!motor.guest_outside()||
            (sw->filter+1==int(c->world)&&sw->serial!=lastSerial_)){outAt_=0;return;}   // already reloaded: its briefing may still be up
        if(!outAt_){outAt_=now;return;}
        if(now-outAt_<1500||now<followAt_||(now<ledUntil_&&c->self.world_epoch==epoch_)||scene(now))return;   // the host is on the way here
        followAt_=now+8000;if(own_>0){keep_=true;keepAt_=now;tries_=0;}
        std::fprintf(stderr,"[Share] slot=%u follows the host to world=%u\n",c->self.slot,c->world);
        if(sw->filter+1==int(c->world)&&jobs::job(sw)>0)jobs::again(sw);
        else enter(sw,int(c->world)-1,now);
    }
    static I32 mission(SW* sw){return jobs::job(sw);}
    static ACTOR* actor(SW* sw){LO* p=PloPoCurrent(sw);return p&&p->Cid()>=COOPCID(0x35)&&p->Cid()<=top_thief?PactorFromLo(p):nullptr;}
    std::array<Friend,max_slots> friends(const slycoop::bus05469::SessionContext* c,U64 now){
        std::array<Friend,max_slots> f{};LO* p=sw_?PloPoCurrent(sw_):nullptr;if(!c||!p||!motor_)return f;const glm::vec3 me=PosLoWorld(p);
        for(U8 s=0;s<max_slots;++s)if(s!=self_&&c->peers[s]&&heard_[s]&&now-heard_[s]<5000){
            f[s].here=true;f[s].life=lives_[s];if(auto o=peer_pos(*motor_,s))f[s].distance=dist(*o,me);}
        return f;
    }
    static bool still(){return FCutsceneActive()||!quiet();}
    void send_restart(ACTOR* a,U64 now){   // again until the reload has begun: the engine ignores it during a wipe
        if(!restart_||!a||!quiet()||now-restartAt_<500)return;
        restartAt_=now;OpenRescueRestart(a);
    }
    void step_rescue(SW* sw,const slycoop::bus05469::SessionContext* c,const Header* h,U64 now){
        if(sw->serial!=lifeSerial_){lifeSerial_=sw->serial;rescue_.reset();restart_=false;ashore_=0;camOn_=false;watch_=-1;}   // a reload: everyone is up
        ACTOR* a=actor(sw);
        if(static const char* test=std::getenv("S2COOP_TESTFALL");test&&a)   // tests: "STEP;STEP"
            for(const char* q=test;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr)if(unsigned(std::atoi(q))==steps_)OpenRescueTestFall(a);
        if(!h){   // the room is between two maps, or gone
            near_=-1;if(!rescue_.lying())return;
            if(!lostRoomAt_)lostRoomAt_=now;
            if(now-lostRoomAt_>12000&&!restart_){std::fprintf(stderr,"[Rescue] slot=%u waited too long, own restart\n",self_);restart_=true;}
            send_restart(a,now);return;
        }
        lostRoomAt_=0;
        const auto f=friends(c,now);const I32 job=mission(sw);
        const bool can=a&&a->nSubDF4==-1&&NPoEnabled(a->palo)==1&&!g_grfjoyLock&&!FMenuShown()&&g_gamepause.c78==0&&jobs::unpaused();
        if(static const char* test=std::getenv("S2COOP_TESTFALL_PLAY");test&&can&&job>0&&++played_==unsigned(std::atoi(test)))OpenRescueTestFall(a);   // tests: frames of play in a mission
        const U32 dt=U32(std::clamp(g_clock.dt,0.f,.1f)*1000.f+.5f);
        const Life before=rescue_.me();
        if(rescue_.lying()&&(!a||(a->nSubDF4==-1))){rescue_.reset();std::fprintf(stderr,"[Rescue] slot=%u is up by the game itself\n",self_);}   // e.g. the mission changed the character
        const Act act=rescue_.tick(self_,dt,job,still(),can,button_,f);
        near_=can&&!still()?rescue_.candidate(f):-1;
        if(static const bool trace=std::getenv("S2COOP_RESCUE_TRACE")!=nullptr;trace&&now-traceLife_>=1000){traceLife_=now;
            std::fprintf(stderr,"[Rescue trace] slot=%u state=%u job=%d can=%d still=%d button=%d near=%d held=%u sub=%d enabled=%d lock=%x c78=%d c84=%d",self_,unsigned(rescue_.me().state),job,int(can),int(still()),int(button_),near_,rescue_.me().held,
                a?a->nSubDF4:-9,a?NPoEnabled(a->palo):-1,g_grfjoyLock,g_gamepause.c78,g_gamepause.c84);
            for(unsigned s=0;s<max_slots;++s)if(f[s].here){const auto o=peer_pos(*motor_,U8(s));std::fprintf(stderr," P%u:state=%u job=%d dist=%.0f z=%.0f",s+1,unsigned(f[s].life.state),f[s].life.job,f[s].distance,o?o->z:0.f);}
            std::fprintf(stderr," myz=%.0f\n",a?PosLoWorld(a->palo).z:0.f);}
        const Life& me=rescue_.me();
        if(me.target!=no_target&&me.held>=hold_ms&&before.held<hold_ms)std::fprintf(stderr,"[Rescue] slot=%u revives slot=%u\n",self_,me.target);
        if(me.state==Stand::out&&before.state==Stand::down)std::fprintf(stderr,"[Rescue] slot=%u nobody came, watching\n",self_);
        if(act==Act::get_up){
            if(a)OpenRescueGetUp(a);
            camOn_=false;restart_=false;std::fprintf(stderr,"[Rescue] slot=%u stands up, health %d job=%d\n",self_,a&&a->dmg.pcount?*a->dmg.pcount:-1,job);
        }else if(act==Act::restart&&!restart_){restart_=true;std::fprintf(stderr,"[Rescue] slot=%u everyone is down, the mission restarts\n",self_);}
        send_restart(a,now);
        const bool changed=me.state!=sentLife_.state||me.episode!=sentLife_.episode||me.target!=sentLife_.target||me.job!=sentLife_.job||(me.held>=hold_ms)!=(sentLife_.held>=hold_ms);
        const bool busy=me.state==Stand::down||me.target!=no_target;
        if((changed||now-lifeAt_>=(busy?100u:500u))&&motor_->share_send(encode(*h,me))){sentLife_=me;lifeAt_=now;}
        step_watch(f);
    }
    void step_watch(const std::array<Friend,max_slots>& f){
        const unsigned b=g_joyps2.grfbtn&~prevBtn_;prevBtn_=g_joyps2.grfbtn;
        if(rescue_.me().state!=Stand::out){watch_=-1;return;}
        const auto ok=[&](int i){return i>=0&&f[unsigned(i)].here&&f[unsigned(i)].life.state==Stand::up&&f[unsigned(i)].life.job==rescue_.me().job;};
        int dir=(b&(0x2000|8))?1:(b&(0x8000|4))?-1:0;   // right, R1 / left, L1
        if(!ok(watch_)){dir=1;camOn_=false;}
        if(dir)for(int k=1,i=std::max(watch_,0);k<=int(max_slots);++k){const int j=(i+dir*k+64)%int(max_slots);if(ok(j)){if(j!=watch_){watch_=j;camOn_=false;}break;}}
        if(!ok(watch_))watch_=-1;
    }
public:
    static float clear_way(const glm::vec3& a,const glm::vec3& b){   // how much of the way is free of walls
        const glm::vec3 mn=glm::min(a,b),mx=glm::max(a,b);std::vector<SOE*> hit;
        for(OXA* o:g_physw.apoxaActive){
            if(mx.x<o->posMin.x||o->posMax.x<mn.x||mx.y<o->posMin.y||o->posMax.y<mn.y||mx.z<o->posMin.z||o->posMax.z<mn.z)continue;
            for(SOE* e:o->apsoe){
                if(e->f48||!e->palo||hit.size()>=0x100||slycoop::body::is(e->palo))continue;const OXA* own=Poxa(e->palo);if(!own||(own->grf&4))continue;
                bool who=false;for(const LO* p=e->palo;p;p=p->paloParent)who|=FCidDerivedFrom(p->Cid(),COOPCID(0x33));
                if(!who)hit.push_back(e);
            }
        }
        LSG l;return !hit.empty()&&PsoeHitTestLineObjects(0,a,b,hit,&l)?std::clamp(l.t0,0.f,1.f):1.f;
    }
private:
    static glm::vec4 col(float r,float g,float b,float a=128.f){return {r,g,b,a};}
    // Panels lie just under the text's depth, or they would hide it.
    static constexpr float over=16765200.f,under=over/16777216.f-.0001f;
    static void panel(float x0,float y0,float x1,float y1,glm::vec4 c,float up=0.f){g_hud.FillScreenRect(x0,y0,x1,y1,c,under+up);}
    static void text(const std::string& s,float x,float y,float size,glm::vec4 c){   // centred on x
        const auto* font=PfontHud();if(!font)return;
        c.w=0.f;
        g_hud.DrawTextBox(*font,nullptr,s,x-520.f,(y-224.f)*1.1f,size,1.f,1.f,400.f,0.f,1,0,c,{1,1,1,1},{0,0,0,0},over,false);
    }
    static void bar(float x,float y,float w,float u,glm::vec4 c){
        panel(x-w/2-1.5f,y-1.5f,x+w/2+1.5f,y+6.5f,{6,10,18,118},.00002f);panel(x-w/2,y,x-w/2+w*std::clamp(u,0.f,1.f),y+5.f,c,.00004f);
    }
public:
    static inline Runtime* current{};
    // Before the game's step: Circle beside a downed friend is the rescue, not the game's own action.
    void pad(){
        fight::pad();
        button_=(g_joyps2.grfbtn&0x20)!=0&&(g_grfjoyt&2);
        if(near_>=0&&button_)SetJoyPs2BtnHandled(&g_joyps2,0x20);
        else if(carry_>=0||lift_>=0){static bool held=false;if(button_&&!held)tossed_=true;held=button_;if(button_)SetJoyPs2BtnHandled(&g_joyps2,0x20);}
        else if(media::near_>=0&&!build::open){static bool held=false;if(button_&&!held)media::asked=media::near_;held=button_;if(button_)SetJoyPs2BtnHandled(&g_joyps2,0x20);}   // the DJ table, a TV, the mirror
    }
    bool fallen(ACTOR* a){
        if(!enabled()||!motor_||!g_psw||a!=actor(g_psw)||restart_)return false;
        if(!rescue_.lying()){
            const auto* c=motor_->context();if(!sw_||sw_!=g_psw||!c||!c->self)return false;
            const auto f=friends(c,mo::bus::steady_ms());
            if(!rescue_.fall(self_,mission(g_psw),f)){
                std::fprintf(stderr,"[Rescue] slot=%u falls alone: job=%d",self_,mission(g_psw));
                for(unsigned s=0;s<max_slots;++s)if(f[s].here)std::fprintf(stderr," P%u:job=%d state=%u",s+1,f[s].life.job,unsigned(f[s].life.state));
                std::fprintf(stderr,"\n");return false;
            }
            ashore_=0;std::fprintf(stderr,"[Rescue] slot=%u is down in job=%d, 15 seconds\n",self_,rescue_.me().job);
        }
        const glm::vec3 at=PosLoWorld(a->palo);
        if(ashore_<3&&(OpenRescueLost(a)||clear_way(at,at-glm::vec3(0.f,0.f,250.f))>=1.f)){++ashore_;OpenRescueAshore(a);std::fprintf(stderr,"[Rescue] slot=%u moved to safe ground\n",self_);}
        return true;
    }
    // Watching a friend: around them by the right stick, nearer when a wall is in the way.
    clothes::Worn wornSent_{};U64 wornAt_{};
    bool dressOn_{};float dressTurn_{};
    // In the Customize page the camera stands in front of the player, who shows beside the menu.
    void camera(CAMERA& cam){
        if(looks::dressing&&g_psw&&!FMenuShown()&&!g_transition.fPending)if(LO* p=PloPoCurrent(g_psw)){
            const auto* a=dynamic_cast<ALO*>(p);const XF* root=a?things::root_of(a):nullptr;if(root){
                const glm::vec3 at=PosLoWorld(p)+glm::vec3(0,0,std::max(6.f,(float(looks::top)*10.f-75.f)*.5f));const float away=330.f*std::clamp((float(looks::top)*10.f+85.f)/160.f,1.f,2.2f);glm::vec3 f(root->matWorld[0]);f.z=0;const float l=glm::length(f);f=l>.01f?f/l:glm::vec3(1,0,0);
                // Straight ahead when there is room; else from the side that has it (a mirror, a wall).
                const auto turned=[&](float a){return glm::vec3(f.x*std::cos(a)-f.y*std::sin(a),f.x*std::sin(a)+f.y*std::cos(a),0);};
                if(!dressOn_){dressOn_=true;dressTurn_=0;float best=0;for(float a:{0.f,.45f,-.45f,.9f,-.9f,1.4f,-1.4f,2.2f,-2.2f}){const float k=std::min({clear_way(at,at+turned(a)*away),clear_way(at,at+turned(a+.3f)*away*.9f),clear_way(at,at+turned(a-.3f)*away*.9f)});if(k>best+.12f)best=k,dressTurn_=a;}}
                f=turned(dressTurn_);const float d=std::max(110.f,away*clear_way(at,at+f*away)-20.f);
                cam.fMat=false;cam.pos=at+f*d+glm::vec3(0,0,14);cam.yaw=glm::degrees(std::atan2(-f.y,-f.x))+16.f;cam.pitch=-3.f;cam.fovY=50.f;return;}}
        dressOn_=false;
        if(rescue_.me().state!=Stand::out||watch_<0||!motor_||still())return;
        const auto o=peer_pos(*motor_,U8(watch_));if(!o)return;
        const glm::vec3 at=*o+glm::vec3(0.f,0.f,90.f);const float dt=std::clamp(g_clock.dt,0.f,.1f);
        if(!camOn_){camOn_=true;camAt_=at;camDist_=0.f;camYaw_=cam.yaw;camPitch_=-14.f;}
        camAt_+=(at-camAt_)*std::min(1.f,dt*10.f);if(dist(camAt_,at)>1500.f)camAt_=at;
        camYaw_-=g_joyps2.x2*130.f*dt;camPitch_=std::clamp(camPitch_+g_joyps2.y2*80.f*dt,-70.f,35.f);
        const float y=glm::radians(camYaw_),p=glm::radians(camPitch_);
        const glm::vec3 d(std::cos(p)*std::cos(y),std::cos(p)*std::sin(y),std::sin(p));
        const float want=std::max(60.f,650.f*clear_way(camAt_,camAt_-d*650.f)-25.f);
        camDist_=camDist_<=0.f||want<camDist_?want:std::min(want,camDist_+400.f*dt);
        cam.fMat=false;cam.pos=camAt_-d*camDist_;cam.yaw=camYaw_;cam.pitch=camPitch_;cam.fovY=50.f;
    }
    void draw(const CAMERA& view,int width,int height){
        if(sw_==g_psw||buildSw_==g_psw)if(!FMenuShown()&&width>0&&height>0){bool lights=build::open;for(const auto& [id,b]:build::list)lights|=b.o.kind==build::Kind::light;if(lights&&g_display.uiScale.x>0&&g_display.uiScale.y>0){build::glow(view,[](const glm::vec3& a,const glm::vec3& b){return clear_way(a,b);});g_hud.Flush(width,height);}aura::draw(view,mo::bus::steady_ms(),[](const glm::vec3& a,const glm::vec3& b){return clear_way(a,b);});g_hud.Flush(width,height);build::text(width,height,mo::bus::steady_ms());if(!looks::dressing)media::text(width,height,mo::bus::steady_ms());}
        if(!sw_||sw_!=g_psw||!motor_||still()||FMenuShown()||width<1||height<1||g_display.uiScale.x<=0||g_display.uiScale.y<=0)return;
        if(card::show)draw_card(width,height);
        draw_toss(width,height);
        if(emote::list&&g_clock.tReal>emote::list_until)emote::list=false;
        if(emote::list){g_hud.Begin();panel(24.f,118.f,150.f,286.f,{12,16,30,100});text("EMOTES",87.f,124.f,12.f,col(255,200,60));for(int n=1;n<=emote::last;++n)text(std::to_string(n)+"  "+emote::names[n],87.f,126.f+15.f*float(n),11.f,n==emote::chosen?col(120,200,255):col(128,128,128));text("G: again",87.f,273.f,9.f,col(110,110,110));g_hud.Flush(width,height);}
        cops::draw(motor_->cnr_snapshot(),self_,view,width,height,mo::bus::steady_ms(),[](const glm::vec3& a,const glm::vec3& b){return clear_way(a,b);});
        const Life& me=rescue_.me();const auto* c=motor_->context();if(!c)return;
        const auto f=friends(c,mo::bus::steady_ms());bool any=me.state!=Stand::up;
        for(const auto& x:f)any|=x.here&&x.life.state!=Stand::up;
        if(!any)return;
        const auto red=col(255,46,40),white=col(128,128,128),green=col(90,235,110);char t[96];
        const auto shape=ProjectionForDisplay(glm::radians(view.fovY));CAMERA pic=view;pic.fovY=glm::degrees(shape.radFovY);
        const auto proj=pic.MatWorldToClip(shape.rAspect);
        g_hud.Begin();
        for(unsigned s=0;s<max_slots;++s){
            const Life& l=f[s].life;if(!f[s].here||l.state!=Stand::down||l.job!=mission(sw_))continue;
            const auto o=peer_pos(*motor_,U8(s));if(!o)continue;
            const auto q=proj*glm::vec4(*o+glm::vec3(0.f,0.f,120.f),1.f);
            float x=(q.x/std::max(std::fabs(q.w),1.f)-g_display.uiOffset.x)/g_display.uiScale.x,y=(q.y/std::max(std::fabs(q.w),1.f)-g_display.uiOffset.y)/g_display.uiScale.y;
            const bool front=q.w>0;if(!front){x=x<0?1.f:-1.f;y=-.2f;}   // behind: at the edge to turn to
            x=std::clamp(320.f*(1.f+x),60.f,580.f);y=std::clamp(224.f*(1.f-y),70.f,360.f);
            const int left=(l.left+999)/1000;const char* who=this->who(s);
            panel(x-42.f,y-40.f,x+42.f,y-4.f,{30,4,4,112});panel(x-42.f,y-40.f,x+42.f,y-37.5f,red);
            const glm::vec2 tip[]={{x-7.f,y-4.f},{x+7.f,y-4.f},{x,y+4.f}};g_hud.FillScreenTris(tip,3,red,under);
            std::snprintf(t,sizeof t,"REVIVE  %d",left);text(t,x,y-34.f,13.f,red);
            std::snprintf(t,sizeof t,"P%u  %s",s+1,who);text(t,x,y-20.f,11.f,white);
            float held=0;for(unsigned k=0;k<max_slots;++k)if(f[k].here&&f[k].life.target==s)held=std::max(held,float(f[k].life.held));
            if(me.target==s)held=std::max(held,float(me.held));
            if(held>0)bar(x,y+8.f,80.f,held/float(hold_ms),green);
        }
        if(near_>=0){
            if(me.held){std::snprintf(t,sizeof t,"REVIVING P%d",near_+1);text(t,320.f,322.f,15.f,green);bar(320.f,342.f,150.f,me.held/float(hold_ms),green);}
            else{std::snprintf(t,sizeof t,"HOLD CIRCLE TO REVIVE P%d",near_+1);text(t,320.f,326.f,15.f,white);}
        }
        if(me.state==Stand::down){
            panel(210.f,48.f,430.f,100.f,{30,4,4,104});panel(210.f,48.f,430.f,50.5f,red);
            std::snprintf(t,sizeof t,"YOU ARE DOWN  %d",(me.left+999)/1000);text(t,320.f,56.f,18.f,red);
            int by=-1;for(unsigned k=0;k<max_slots;++k)if(f[k].here&&f[k].life.target==self_&&f[k].life.target_episode==me.episode)by=int(k);
            if(by>=0){std::snprintf(t,sizeof t,"P%d IS REVIVING YOU",by+1);text(t,320.f,78.f,12.f,green);bar(320.f,92.f,150.f,f[unsigned(by)].life.held/float(hold_ms),green);}
            else text("A friend can still revive you",320.f,80.f,12.f,white);
        }else if(me.state==Stand::out){
            panel(190.f,48.f,450.f,96.f,{30,4,4,104});panel(190.f,48.f,450.f,50.5f,red);
            if(watch_>=0)std::snprintf(t,sizeof t,"OUT - WATCHING P%d",watch_+1);else std::snprintf(t,sizeof t,"OUT");
            text(t,320.f,56.f,17.f,red);text(watch_>=0?"L1 / R1: other player    right stick: look":"The mission restarts",320.f,78.f,11.f,white);
        }
        g_hud.Flush(width,height);
    }
    Runtime(){current=this;}
    ~Runtime(){save::finish();current=nullptr;pause(false);}
    Runtime(const Runtime&)=delete;Runtime& operator=(const Runtime&)=delete;
    int hero_of(unsigned slot)const{return slot<max_slots&&heroes_[slot]?heroes_[slot]:COOPCID(0x35);}
    bool mirrored(GUARD* pg){
        const auto i=byLo_.find(pg->palo);if(i==byLo_.end()||sw_!=g_psw)return false;
        Entry& e=guards_[i->second];if(e.owner==self_||e.dead)return false;
        const float dt=g_clock.dt;if(dt<=0.f)return true;
        const glm::vec3 now=PosLoWorld(e.lo);const float ahead=std::min(.15f,float(mo::bus::steady_ms()-e.rowAt)*.001f);
        const glm::vec3 want=e.pos+e.vel*ahead,err=want-now;STEPPHYS& s=St(pg);
        SetGuardHeading(pg,e.yaw);
        if(glm::length(glm::vec2(err))>250.f||std::fabs(err.z)>120.f){SetAloPos(pg->palo,want);SetAloVelocityTo(pg->palo,e.vel);s.vecVel=glm::vec3(0.f);}
        else{glm::vec3 v=e.vel+err*6.f;v.z=0.f;s.vecVel=-(glm::transpose(s.matHeading)*v);}   // the feet push the floor
        if(pg->grfState!=e.mask)SetGuardStateMask(pg,e.mask);
        KINDE* want_k=PkindeBest(pg,e.mask);
        if(want_k&&want_k->k!=0&&want_k->k!=1&&want_k->k!=3)want_k=e.playing;   // jumps are carried by the position alone
        if(want_k!=e.playing||(want_k&&FKindeDone(want_k))){
            if(e.playing)StopKinde(e.playing);
            e.playing=want_k;if(want_k)PlayKinde(want_k,pg,want_k->grf|1,0.f);
        }
        return true;
    }
    void hit(GUARD* pg,LO* sender){
        const auto i=byLo_.find(pg->palo);if(i==byLo_.end()||sw_!=g_psw)return;
        Entry& e=guards_[i->second];LO* me=PloPoCurrent(sw_);
        if(e.owner!=self_&&!e.dead&&me&&(FLoInParentChain(sender,me)||(sender&&FCidDerivedFrom(sender->Cid(),COOPCID(0x4F)))))take(e,mo::bus::steady_ms(),"hit");
    }
    // Sly 3's spawner takes back a guard this player has not looked at for 8 s. Not while a friend runs it or is near it.
    bool watched(const LO* lo)const{
        const auto i=byLo_.find(lo);if(i==byLo_.end()||sw_!=g_psw||!motor_)return false;
        const Entry& e=guards_.at(i->second);if(e.owner!=self_&&!e.dead)return true;
        const auto* c=motor_->context();if(!c)return false;const auto at=PosLoWorld(const_cast<LO*>(lo));
        // A hiccup in the connection must not cost a friend their guard: the last place we saw them counts for five seconds.
        const U64 now=mo::bus::steady_ms();
        for(U8 s=0;s<max_slots;++s)if(s!=self_&&c->peers[s]){if(const auto o=peer_pos(*motor_,s))lastSeen_[s]={*o,now};if(lastSeen_[s].second&&now-lastSeen_[s].second<5000&&dist(lastSeen_[s].first,at)<5000.f)return true;}
        return false;
    }
    mutable std::array<std::pair<glm::vec3,U64>,max_slots> lastSeen_{};
    void before_world(){build::reset(nullptr,true);buildSw_=nullptr;unbind(true);}   // before the engine destroys the old world
    // ---- Murray lifts Bentley ----
    int lift_{-1},carry_{-1};bool tossed_{};U64 carryAt_{},liftSent_{};U16 tossSerial_{};int held_{-1};U64 heldUntil_{},heldAt_{},deafUntil_{};std::array<U16,max_slots> tossSeen_{};
    void say_toss(mo::Runtime& motor,const Header& h,unsigned to,toss::What w,float yaw=0){if(!++tossSerial_)++tossSerial_;for(int n=w==toss::What::lift?1:3;n>0;--n)(void)motor.share_send(toss::encode(h,{U8(to),w,tossSerial_,yaw}));}
    void receive_toss(const toss::Toss& t,U8 from,U64 now){
        if(from==self_||from>=max_slots||t.serial==tossSeen_[from])return;if(t.what!=toss::What::lift)tossSeen_[from]=t.serial;LO* me=PloPoCurrent(sw_);STEP* st=me?PstepFromLo(me):nullptr;
        if(t.what==toss::What::down){if(carry_==int(from)){carry_=-1;std::fprintf(stderr,"[Toss] slot=%u jumps off\n",from);}return;}
        if(!st||me->Cid()!=COOPCID(0x37)||rescue_.lying()||still()||NPoEnabled(me)!=1||now<deafUntil_)return;
        const auto o=peer_pos(*motor_,from);if(!o||heroes_[from]!=COOPCID(0x36))return;
        if(t.what==toss::What::lift){if(held_<0&&dist(*o,PosLoWorld(me))>420.f)return;if(held_<0){held_=from;heldAt_=now;
#if !COOP_SLY3
                emote::play(emote::sit);
#endif
                std::fprintf(stderr,"[Toss] lifted by slot=%u\n",from);}if(held_==int(from))heldUntil_=now+700;return;}
        if(held_!=int(from))return;held_=-1;emote::stop();deafUntil_=now+900;const glm::vec3 v(std::cos(t.yaw)*1250.f,std::sin(t.yaw)*1250.f,1050.f);SetAloVelocityTo(st->palo,v);flyUntil_=now+450;fly_=v;landBy_=now+8000;stillAt_=0;ground_=*o;
        std::fprintf(stderr,"[Toss] thrown by slot=%u from %.0f %.0f %.0f\n",from,PosLoWorld(me).x,PosLoWorld(me).y,PosLoWorld(me).z);
    }
    U64 flyUntil_{},landBy_{},stillAt_{};glm::vec3 fly_{0.f},ground_{0.f},rest_{0.f};
    // A throw into pipes or a ceiling can wedge him in the air, where no button helps: back to where Murray stood.
    void step_landing(STEP* st,const glm::vec3& at,U64 now){
        if(!landBy_)return;if(now>landBy_||held_>=0){landBy_=0;return;}
        if(!stillAt_||dist(at,rest_)>4.f){rest_=at;stillAt_=now;return;}if(now-stillAt_<900)return;
        const bool floor=st->pxpFloor!=nullptr;std::fprintf(stderr,"[Toss] rests at %.0f %.0f %.0f floor=%d\n",at.x,at.y,at.z,int(floor));landBy_=0;
        if(!floor){cops::put(st->palo,ground_+glm::vec3(0,0,20));std::fprintf(stderr,"[Toss] was stuck in the air, back to the ground\n");}
    }
    void step_toss(mo::Runtime& motor,SW* sw,const Header& h,U64 now){
        LO* me=PloPoCurrent(sw);STEP* st=me?PstepFromLo(me):nullptr;const int cid=me?int(me->Cid()):0;const bool can=st&&NPoEnabled(me)==1&&!rescue_.lying()&&!still();
        if(static const char* t=std::getenv("S2COOP_TESTTOSS");t&&me)for(const char* q=t;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr){char what[12]{};unsigned at=0;   // tests: "beside@STEP;press@STEP"
            if(std::sscanf(q,"%11[a-z]@%u",what,&at)==2&&at==steps_){float x=0,y=0,z=0;if(what[0]=='w'&&std::getenv("S2COOP_TESTPUT")&&std::sscanf(std::getenv("S2COOP_TESTPUT"),"%f,%f,%f",&x,&y,&z)==3){ground_=PosLoWorld(me);cops::put(me,{x,y,z});landBy_=now+8000;stillAt_=0;if(const char* w=std::getenv("S2COOP_TESTYAW");w&&st){const float y_=float(std::atof(w));fly_={std::cos(y_)*1250.f,std::sin(y_)*1250.f,1050.f};SetAloVelocityTo(st->palo,fly_);flyUntil_=now+450;}}else if(what[0]=='b'){if(const auto o=peer_pos(motor,U8(self_?0:1)))cops::put(me,*o+glm::vec3(90,0,10));}else tossed_=true;}}
        // Bentley's side: on Murray's hands until thrown, let down, or off with a jump
        if(held_>=0){
            const auto o=peer_pos(motor,U8(held_));const bool off=(g_grfjoyt&2)&&(g_joyps2.grfbtn&0x40)&&now-heldAt_>400;
            if(!can||!o||now>heldUntil_||off){std::fprintf(stderr,"[Toss] free again\n");if(off){say_toss(motor,h,unsigned(held_),toss::What::down);deafUntil_=now+1500;if(st)SetAloVelocityTo(st->palo,glm::vec3(0,0,600));}held_=-1;emote::stop();}
            else{const float u=std::min(1.f,float(now-heldAt_)*.001f/.25f);const auto was=PosLoWorld(me),to=*o+glm::vec3(0,0,175.f);SetStepPos(st,was+(to-was)*std::max(.2f,u));SetAloVelocityTo(st->palo,glm::vec3(0));}
        }else if(now<flyUntil_&&can&&!st->pxpFloor){auto v=VelAloPos(st->palo);SetAloVelocityTo(st->palo,glm::vec3(fly_.x,fly_.y,v.z));}   // the first moment belongs to the throw, not to the stick
        // Murray's side
        lift_=-1;const bool strong=can&&cid==COOPCID(0x36);
        if(carry_>=0){
            const auto o=peer_pos(motor,U8(carry_));const bool lost=!o||!me||heroes_[unsigned(carry_)]!=COOPCID(0x37)||(now-carryAt_>900&&dist(*o,PosLoWorld(me))>420.f);
            if(!strong||lost){std::fprintf(stderr,"[Toss] lets slot=%d go\n",carry_);say_toss(motor,h,unsigned(carry_),toss::What::down);carry_=-1;}
            else if(tossed_&&now-carryAt_>350){const auto* r=things::root_of(static_cast<ALO*>(me));const auto x=r?glm::vec3(r->matWorld[0]):glm::vec3(1,0,0);std::fprintf(stderr,"[Toss] throws slot=%d\n",carry_);say_toss(motor,h,unsigned(carry_),toss::What::thrown,std::atan2(x.y,x.x));carry_=-1;carryAt_=now;}
            else if(now-liftSent_>=120){liftSent_=now;say_toss(motor,h,unsigned(carry_),toss::What::lift);}
        }else if(strong&&st->pxpFloor&&now-carryAt_>700){
            float best=170.f;for(unsigned s=0;s<max_slots;++s)if(s!=self_&&heroes_[s]==COOPCID(0x37)&&lives_[s].state==Stand::up)if(const auto o=peer_pos(motor,U8(s));o&&std::fabs(o->z-PosLoWorld(me).z)<120.f)if(const float d=dist(*o,PosLoWorld(me));d<best)best=d,lift_=int(s);
            if(lift_>=0&&tossed_){carry_=lift_;lift_=-1;carryAt_=now;liftSent_=0;std::fprintf(stderr,"[Toss] lifts slot=%d\n",carry_);}
        }
        if(st)step_landing(st,PosLoWorld(me),now);
        tossed_=false;emote::carrying=carry_>=0;
    }
    void draw_toss(int w,int h){
        const char* s=carry_>=0?"CIRCLE: THROW":lift_>=0?"CIRCLE: LIFT BENTLEY":held_>=0?"CROSS: JUMP OFF":nullptr;if(!s)return;
        g_hud.Begin();text(s,320.f,344.f,13.f,col(128,128,128));g_hud.Flush(w,h);
    }
    bool tipped_{};U64 cardAt_{};card::Card cardSent_{};U32 fell_{};
    void step_card(mo::Runtime& motor,const Header& h,U64 now){
        if(const Life& me=rescue_.me();me.state==Stand::down&&me.episode!=fell_){fell_=me.episode;card::more(card::mine.falls);}
        card::all[self_]=card::mine;
        if((card::mine!=cardSent_&&now-cardAt_>=500)||now-cardAt_>=4000)if(motor.share_send(card::encode(h,card::mine))){cardSent_=card::mine;cardAt_=now;}
        if(static const bool t=std::getenv("S2COOP_TESTCARD")!=nullptr;t){card::show=true;if(steps_%120==0)for(unsigned s=0;s<max_slots;++s)if(chat::room.here[s])std::fprintf(stderr,"[Card] self=%u slot=%u %s: guards=%u friends=%u falls=%u\n",self_,s,who(s),card::all[s].guards,card::beaten(s,chat::room.here),card::all[s].falls);}   // tests
    }
    const char* who(unsigned s)const{const int h=hero_of(s);if(COOP_SLY3&&h>=0x37&&h<=0x39)return h==0x37?"The Guru":h==0x38?"The Panda King":"Penelope";return h==COOPCID(0x36)?"Murray":h==COOPCID(0x37)?"Bentley":h>=0x65?"A guard":h>=0x61?"Carmelita":"Sly";}
    void draw_card(int width,int height){
        const auto& r=chat::room;int n=0;for(bool b:r.here)n+=b;const float y0=128.f,y1=y0+50.f+18.f*float(n);
        g_hud.Begin();panel(110.f,y0,530.f,y1,{10,14,30,112});panel(110.f,y0,530.f,y0+2.f,col(255,200,60));
        static constexpr float x[]={190.f,290.f,370.f,440.f,502.f};static constexpr const char* head[]={"PLAYER","PLAYS AS","GUARDS","FRIENDS","FALLS"};
        for(int i=0;i<5;++i)text(head[i],x[i],y0+12.f,10.f,col(255,200,60));
        float y=y0+34.f;for(unsigned s=0;s<max_slots;++s)if(r.here[s]){const auto c=s==self_?col(120,200,255):col(128,128,128);
            const std::string row[]={r.name(s),who(s),std::to_string(card::all[s].guards),std::to_string(card::beaten(s,r.here)),std::to_string(card::all[s].falls)};
            for(int i=0;i<5;++i)text(row[i],x[i],y,11.f,c);y+=18.f;}
        g_hud.Flush(width,height);
    }
    void step_chat(mo::Runtime& motor,const slycoop::bus05469::SessionContext& c,const Header& h,U64 now){
        auto& r=chat::room;std::array<bool,max_slots> here{};for(unsigned s=0;s<max_slots;++s)here[s]=bool(c.peers[s]);
        // A newcomer's name arrives a moment after them: wait for it, a second at most.
        if(here!=r.here){if(!joinAt_)joinAt_=now;bool named=true;for(unsigned s=0;s<max_slots;++s)named&=!here[s]||s==self_||!r.names[s].empty();for(unsigned s=0;s<max_slots;++s){if(here[s]&&!r.here[s])things::tell_at=now+2500,build::sync_at=now+2500;if(!here[s]){things::left(s);card::left(s);}}if(named||now-joinAt_>1500||!r.scoped){r.roster(here,self_,now);joinAt_=0;}}else joinAt_=0;
        if(r.mine.empty()){const char* n=std::getenv("S2COOP_NAME");r.mine=chat::clean(n?n:"",chat::max_name);if(r.mine.empty())r.mine="Player "+std::to_string(self_+1);}
        r.names[self_]=r.mine;
        // One tip for whoever has just joined
        if(self_&&r.scoped&&!tipped_&&joinAt_==0){tipped_=true;
            r.add(std::string("Tip: ")+tips::next(now/1000),now);}
        slycoop::guard::host_name=r.mine;slycoop::guard::host_game=COOP_SLY3?3:2;   // what the room list shows
        if(now-r.told>=2000&&motor.share_send(chat::encode(h,{chat::Kind::name,1,r.mine})))r.told=now;
        if(static const char* t=std::getenv("S2COOP_TESTSAY");t&&steps_==600)r.out.push_back(chat::clean(t,chat::max_line));   // tests
        if(static const char* t=std::getenv("S2COOP_TESTKICK");t){unsigned who=0,at=0;if(std::sscanf(t,"%u@%u",&who,&at)==2&&steps_==at)std::fprintf(stderr,"[Share] removes slot=%u: %d\n",who,int(motor.remove_player(who,true)));}   // tests
        for(const auto& s:r.out){if(!++r.serial)++r.serial;(void)motor.share_send(chat::encode(h,{chat::Kind::say,r.serial,s}));r.add(r.mine+": "+s,now,self_);}
        r.out.clear();
    }
    static looks::Who who_is(const LO* p){const int c=p?p->Cid():0;return c==COOPCID(0x35)?looks::Who::sly:c==COOPCID(0x36)?looks::Who::murray:c==COOPCID(0x37)?looks::Who::bentley:looks::Who::none;}
    // ---- F4: who to play as, where to go ----
    U64 peopleAt_{},houseAt_{};int wantOid_{},wantGuest_{};unsigned leaves_{},landed_{};U32 houseSerial_{},landSerial_{},toldSerial_{};U64 landUntil_{};unsigned steps_places_{};
    static bool roams(){return save::kind()!="missions";}
    void step_places(mo::Runtime& motor,SW* sw,bool in,U64 now){
        namespace pl=places;const LO* cur=PloPoCurrent(sw);const int cid=cur?int(cur->Cid()):0,job=jobs::job(sw),at=g_transition.iwrecCur;
        const bool calm=cur&&!g_transition.fPending&&!FCutsceneActive()&&!rescue_.lying(),thief=cid>=COOPCID(0x35)&&cid<=top_thief,police=cops::now_.round&&fight::chase;
        if(static const char* t=std::getenv("S2COOP_TESTPLACE");t){static unsigned n=0;++n;   // tests: "who:NAME@STEP;go:WORLD@STEP"
            for(const char* q=t;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr){char what[40]{};unsigned s=0;if(std::sscanf(q,"who:%39[^@]@%u",what,&s)==2&&s==n){pl::pick=-2;for(std::size_t i=0;i<pl::people.size();++i)if(pl::people[i].name.rfind(what,0)==0)pl::pick=int(i);std::fprintf(stderr,"[Place] test picks %s: %d\n",what,pl::pick);}
                else if(int w=0;std::sscanf(q,"go:%d@%u",&w,&s)==2&&s==n)for(std::size_t i=0;i<pl::lands.size();++i)if(pl::lands[i].world==w)pl::go=int(i);}}
        if(loading::since){std::fprintf(stderr,"[Load] took %u ms\n",unsigned(loading::clock()-loading::since));loading::since=0;}
        if(now>=peopleAt_||pl::pick>=0){peopleAt_=now+400;
            std::vector<pl::Who> v;const auto one=[&](const char* name,int c){for(LO* p:sw->mpcidaplo[c])if(auto* a=dynamic_cast<ALO*>(p);a&&a->pglobset&&!a->pglobset->aglob.empty()){v.push_back({name,p->oid,0,calm,p==cur&&looks::wanted==0});return;}v.push_back({std::string(name)+" (not in this map)",0,0,false,false});};
            one("Sly",COOPCID(0x35));one("Bentley",COOPCID(0x37));one("Murray",COOPCID(0x36));
#if COOP_SLY3
            one("The Guru",0x37);one("The Panda King",0x38);one("Penelope",0x39);
#endif
            if(looks::guests)for(const auto& g:looks::guest_list)if(g.name.rfind("Carmelita",0)==0)v.push_back({g.name,0,g.wanted,calm&&v[0].oid>0,looks::wanted==g.wanted});
            pl::people.swap(v);if(toldSerial_!=sw->serial&&calm){toldSerial_=sw->serial;std::string w;for(const auto& p:pl::people)if(p.oid>0)w+=" "+p.name+" "+std::to_string(p.oid)+",";std::fprintf(stderr,"[Place] map %d has%s\n",at,w.c_str());}pl::people_note=police?"Not during a round of Cops and Robbers":job>0&&!(in&&self_)?"Not during a mission: it was made for the one you are":"Friends see who you are";
            if(police||(job>0&&!(in&&self_)))for(auto& p:pl::people)p.can=false;
            if(pl::lands.empty()){if(COOP_SLY3)pl::lands.assign(std::begin(pl::sly3),std::end(pl::sly3));else pl::lands.assign(std::begin(pl::sly2),std::end(pl::sly2));}
            pl::here=at;pl::host=!in||!self_;pl::lands_note=!roams()?"Only in free roam: a mission game goes where its story goes":police?"Not during a round of Cops and Robbers":pl::host?"Everybody in the room comes along":"The host travels for the room: your wish goes to the chat";
        }
        {const CRef ref=RefGetProgress({"loot","ccoin"});clothes::coins=ref.m_tagk==TAGK_S32?ref.m_n:ref.m_tagk==TAGK_F32?int(ref.m_g):0;}
        if(static const char* t=std::getenv("S2COOP_TESTWEAR");t){static unsigned n=0;int s=0,i=0,give=-1;unsigned at=0;if(++n==1)looks::file.clear();   // tests: "SHELF,ITEM@STEP,COINS;..."
            for(const char* q=t;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr)if(std::sscanf(q,"%d,%d@%u,%d",&s,&i,&at,&give)>=3&&at==n){if(give>=0){CRef r;r.SetS32(give);FSetProgress({"loot","ccoin"},r);clothes::coins=give;}clothes::want_shelf=s;clothes::want_item=i;give=-1;}}
        if(clothes::want_shelf>=0){int pay=0;const int s=clothes::want_shelf,n=clothes::want_item;clothes::want_shelf=-1;
            if(clothes::choose(s,n,clothes::coins,pay)){if(pay){CRef r;r.SetS32(clothes::coins-pay);FSetProgress({"loot","ccoin"},r);clothes::coins-=pay;PsndStartSound(0x29);}looks::save();}
            std::fprintf(stderr,"[Shop] %s, %d coins left\n",clothes::said.c_str(),clothes::coins);}
        if(pl::pick>=0&&std::size_t(pl::pick)<pl::people.size()){const auto p=pl::people[std::size_t(pl::pick)];pl::pick=-1;if(p.can){wantOid_=p.guest?pl::people[0].oid:p.oid;wantGuest_=p.guest;looks::wanted=p.guest;looks::save();
                bool ok=cur->oid==wantOid_;if(!ok&&cid!=COOPCID(0x46)){ok=become(sw,wantOid_);if(ok){own_=wantOid_;keep_=false;}}std::fprintf(stderr,"[Place] plays as %s: %d\n",p.name.c_str(),int(ok));}}
        pl::pick=-1;
        if(pl::go>=0&&std::size_t(pl::go)<pl::lands.size()){const auto l=pl::lands[std::size_t(pl::go)];pl::go=-1;
            if(roams()&&!police&&calm&&l.world!=at&&l.world<int(AwrecWorlds().size())){
                if(pl::host){std::fprintf(stderr,"[Place] goes to world %d, %s\n",l.world,l.name);RequestWorldWarp(sw,l.world);}
                else chat::room.out.push_back(std::string("I would like to go to: ")+l.name);}}
        pl::go=-1;
        // Without its story a map can let its visitor in high up in the sky: down to the ground at once.
        if(sw->serial!=landSerial_){landSerial_=sw->serial;landUntil_=landed_++?now+15000:0;}
        if(now<landUntil_&&roams()&&calm&&thief){STEP* st=PstepFromLo(const_cast<LO*>(cur));const auto from=PosLoWorld(cur);
            if(st&&st->pxpFloor)landUntil_=0;   // (the ground itself can come a moment later than its visitor)
            else if(steps_places_++%6==0){const float deep=30000.f,k=clear_way(from+glm::vec3(0,0,40),from-glm::vec3(0,0,deep));
                if(k<1.f&&k*deep>500.f){const auto to=glm::vec3(from.x,from.y,from.z+40.f-k*(deep+40.f)+90.f);cops::put(const_cast<LO*>(cur),to);CutCm(&g_cm);std::fprintf(stderr,"[Place] from the sky to the ground: %.0f to %.0f\n",from.z,to.z);}}}
        // Free roam never waits in a safe house: its door may not be open yet as the story goes.
        if(sw->serial!=houseSerial_){houseSerial_=sw->serial;houseAt_=0;leaves_=0;}
        if(!roams()||cid!=COOPCID(0x46)||g_transition.fPending||FMenuShown()){houseAt_=0;return;}
        if(!houseAt_)houseAt_=now;if(now-houseAt_<(leaves_?6000u:1500u)||job>0)return;houseAt_=now;
        if(++leaves_==1){if(OpenLeaveHouse(sw,wantOid_>0?wantOid_:7))return;}
        // No way out of its own here: a thief of this map is put into it where the map has him.
        for(int c:{COOPCID(0x35),COOPCID(0x37),COOPCID(0x36)})for(LO* p:sw->mpcidaplo[c])if(PstepFromLo(p)){if(p->fRemoved||!p->fInWorld)AddLo(sw,p);EnablePo(sw,p,1);CutCm(&g_cm);const auto o=PosLoWorld(p);std::fprintf(stderr,"[House] no door: %d stands at %.0f %.0f %.0f: %d\n",p->oid,o.x,o.y,o.z,int(PloPoCurrent(sw)==p));return;}
    }
    // Carmelita, drawn over Sly by SafeHouse's own code; her model is read from her map once.
    void step_guest(SW* sw){
        static const char* test=std::getenv("S2COOP_TESTWHO");if(test){unsigned w=0,at=0;if(std::sscanf(test,"%u@%u",&w,&at)==2&&steps_==at)looks::wanted=int(w);}   // tests
        static const char* many=std::getenv("S2COOP_TESTCOLORS");if(many){unsigned n=0,at=0;   // tests: "60@300": somebody trying sixty colours, then black
            if(std::sscanf(many,"%u@%u",&n,&at)==2&&steps_>=at&&steps_<=at+n*3&&(steps_-at)%3==0&&looks::playing==looks::Who::sly){const unsigned k=(steps_-at)/3;const bool last=k==n;for(std::size_t i=0;i<4;++i)looks::set(i,last?looks::Tint{10,10,14,255}:looks::Tint{std::uint8_t(k*37),std::uint8_t(k*59),std::uint8_t(k*83),255});}}
        looks::guests=COOP_GUESTS;if(!sw||!looks::guests)return;
        g_fCoopGuests=looks::wanted>0||enabled();
        if(COOP_SLY3&&looks::wanted&&looks::wanted<5)looks::wanted=0;
        const int have=IdefPcCharPuppetWanted()>=0?IdefPcCharPuppetWanted():IdefPcCharPuppet(),want=looks::wanted-1;
        if(looks::guest_list.size()==1&&CPcCharDefs()==35){   // SafeHouse's table; the same model in a later episode is one character
            if(COOP_SLY3){looks::carmelita_at=4;looks::police=5;}else looks::guest_list.insert(looks::guest_list.end(),{{1,"Carmelita"},{2,"Carmelita (snow)"},{3,"Carmelita (dress)"}});
            for(int i=4;i<35;++i){const auto& d=PcCharDef(i);bool twice=false;for(int k=4;k<i;++k)twice|=PcCharDef(k).oid==d.oid&&PcCharDef(k).iwrec==d.iwrec;if(twice||!d.pchzName)continue;
                std::string n=d.pchzName;for(int k=4;k<35;++k)if(k!=i&&PcCharDef(k).pchzName&&n==PcCharDef(k).pchzName&&PcCharDef(k).iwrec!=d.iwrec){n+=" (episode "+std::to_string(d.iep)+")";break;}looks::guest_list.push_back({i+1,n});}
        }
        if(have==want||(have>2&&have!=guestAsked_)||sw!=g_psw||g_transition.fPending)return;
        const U64 now=mo::bus::steady_ms();if(now<guestAt_)return;guestAt_=now+1000;guestAsked_=want;RequestPcCharPuppet(sw,want);std::fprintf(stderr,"[Share] plays as %d\n",want);
    }
    U64 guestAt_{};int guestAsked_=-1;SW* buildSw_{};U32 buildSerial_{};bool buildIn_{};unsigned layoutAt_{};
    static unsigned tall(looks::Who w){return w==looks::Who::murray?(COOP_SLY3?14u:16u):w==looks::Who::bentley?(COOP_SLY3?15u:13u):w==looks::Who::sly?6u:9u;}
    void step_auras(mo::Runtime& motor,SW* sw,const LO* p,const slycoop::bus05469::SessionContext* c){
        static SW* in=nullptr;static U32 serial=0;if(in!=sw||serial!=sw->serial){aura::forget();in=sw;serial=sw->serial;}
        if(static const char* t=std::getenv("S2COOP_TESTAURA");t){static bool did=false;if(!did){did=true;int k=0;unsigned rgb=0;std::sscanf(t,"%d,%x",&k,&rgb);looks::file.clear();looks::aura=std::uint8_t(k);if(rgb)looks::aura_tint={std::uint8_t(rgb>>16),std::uint8_t(rgb>>8),std::uint8_t(rgb),255};}}   // tests
        const U64 now=mo::bus::steady_ms();const unsigned me=c&&c->self?c->self.slot:8u;
        if(p&&!g_transition.fPending){   // how far this character's head is above the middle
            looks::top=std::uint8_t(tall(looks::playing));
            if(static const bool t=std::getenv("S2COOP_SHARE_TRACE")!=nullptr;t){static unsigned n=0;if(++n%90==0){const auto at=PosLoWorld(const_cast<LO*>(p));std::vector<int> v;if(const auto* a=dynamic_cast<const ALO*>(p))for(const auto& x:a->axf)if(x)v.push_back(int(x->matWorld[3].z-at.z));std::sort(v.rbegin(),v.rend());if(v.size()>12)v.resize(12);std::fprintf(stderr,"[Tall] who=%u middle=%.0f joints",unsigned(looks::playing),at.z-(build::floor_at?build::floor_at(at):0));for(int q:v)std::fprintf(stderr," %d",q);std::fprintf(stderr,"\n");}}}
        for(unsigned s=0;s<aura::who.size();++s){
            if(s==me){if(p&&!g_transition.fPending)aura::put(s,PosLoWorld(const_cast<LO*>(p)),looks::aura,looks::aura_tint,float(looks::top)*10.f,now);else aura::gone(s);}
            else if(s<max_slots&&c&&c->peers[s]&&looks::friends[s].aura){if(const auto o=peer_pos(motor,U8(s)))aura::put(s,*o,looks::friends[s].aura,looks::friends[s].aura_tint,float(looks::friends[s].top)*10.f,now);else aura::gone(s);}
            else if(aura::who[s].here)aura::gone(s);}
    }
    // The builder works alone too. Joining somebody's room shows their things instead.
    void step_build(mo::Runtime& motor,SW* sw){
        if(!sw)return;if(sw!=buildSw_||sw->serial!=buildSerial_){build::reset(sw,true);buildSw_=sw;buildSerial_=sw->serial;layoutAt_=90;}
        const auto* c=motor.context();const bool in=enabled()&&c&&c->self&&motor.share_ready(sw);if(in&&!buildIn_&&c->self.slot)build::reset(sw,false);buildIn_=in;
        build::self=in?U8(c->self.slot):U8(0);build::world=g_transition.iwrecCur;const Header h{Type::clues,build::self,in?c->world:1u,in?c->self.world_epoch:1u};
        const glm::vec3 d(g_cm.mat[0]);const float l=std::hypot(d.x,d.y);
        if(static const char* t=std::getenv("S2COOP_TESTBUILD");t){static unsigned alone=0;++alone;build::test(t,in?steps_:alone);}
        build::floor_at=[](const glm::vec3& q){const auto a=q+glm::vec3(0,0,30.f);const float k=clear_way(a,a-glm::vec3(0,0,900.f));return k>=1.f?q.z-75.f:a.z-900.f*k;};
        build::ours=[](const LO* lo){if(!current)return true;const auto i=current->byLo_.find(lo);return i==current->byLo_.end()||current->guards_[i->second].owner==current->self_;};
        LO* p=PloPoCurrent(sw);build::step(in?&motor:nullptr,in?&h:nullptr,sw,p&&!g_transition.fPending?p:nullptr,l>.01f?glm::vec3(d.x/l,d.y/l,0):glm::vec3(1,0,0),mo::bus::steady_ms(),!build::self);
        step_places(motor,sw,in,mo::bus::steady_ms());
        step_auras(motor,sw,p,in?c:nullptr);
        if(layoutAt_&&p&&!g_transition.fPending&&!--layoutAt_&&build::list.empty()&&(in?!build::self:!motor.has_room()))build::bring(mo::bus::steady_ms(),false);
        media::step(in?&motor:nullptr,in?&h:nullptr,sw,p&&!g_transition.fPending?p:nullptr,mo::bus::steady_ms(),build::self,[c,in](U8 s){return in&&s<max_slots&&c->peers[s];});
    }
    void step(mo::Runtime& motor,SW* sw){
        save::step(sw);
        if(!looksRead_){looksRead_=true;looks::load(cane::userDirectory()/"coop-looks.ini");
            if(const char* t=std::getenv("S2COOP_TESTLOOK")){unsigned r=0,g=0,b=0;if(std::sscanf(t,"%u,%u,%u",&r,&g,&b)==3)for(auto& l:looks::mine)l.fill({std::uint8_t(r),std::uint8_t(g),std::uint8_t(b),255});looks::file.clear();}   // tests
        }
        if(sw)if(auto w=who_is(PloPoCurrent(sw));w!=looks::Who::none){
            if(const auto g=looks::who_of(IdefPcCharPuppet());w==looks::Who::sly&&g!=looks::Who::none)w=g;looks::playing=w;}
        if(static const char* t=std::getenv("S2COOP_TESTOUTFIT");t){static looks::Who done=looks::Who::none;if(looks::playing!=done&&looks::playing!=looks::Who::none){done=looks::playing;looks::file.clear();looks::wear_outfit(std::atoi(t));}}   // tests
        dual::way=&clear_way;dual::step(motor,sw);
        step_guest(sw);step_build(motor,sw);motor.roaming(sw&&jobs::job(sw)<0&&hostJob_<0);
        if(!enabled())return;
        const U64 now=mo::bus::steady_ms();const auto* c=motor.context();motor_=&motor;walk::frame(now);
        const bool ready=c&&motor.share_ready(sw);
        if(sw_&&(!motor.has_room()||!c||!c->self||sw!=sw_||sw->serial!=serial_||c->self.session!=session_||c->self.slot!=self_||
            c->self.generation!=gen_||c->self.world_epoch!=epoch_||c->world!=world_))unbind(sw!=sw_||!sw||sw->serial!=serial_);
        if(!motor.has_room()){hostJob_=-1;chat::room.reset();}
        if(!motor.has_room())own_done_.clear();
        if(self_&&sw&&sw==g_psw&&jobs::won(sw))ledUntil_=now+30000;   // this player's mission is over: the host's stamp takes its time too
        if(!ready&&sw&&sw==g_psw&&motor.guest_outside()&&self_was_guest_){(void)step_fast(now);alone_steps(sw,now);}
        if(!ready){if(walk::mode()&&sw&&sw==g_psw&&motor.has_room())walk::step(sw,motor.room_host()?0:1,1,false,quiet(),now);if(sw&&sw==g_psw&&c&&c->self&&c->self.slot)step_hero(motor,sw,nullptr,now);step_rescue(sw,c,nullptr,now);follow(motor,sw,now);return;}
        outAt_=0;now_=now;
        if(!sw_){seenAt_=now;sw_=sw;serial_=lastSerial_=sw->serial;world_=c->world;epoch_=c->self.world_epoch;session_=c->self.session;self_=c->self.slot;gen_=c->self.generation;self_was_guest_=self_!=0;ledUntil_=0;}
        const Header h{Type::clues,self_,world_,epoch_};
        const LO* player=PloPoCurrent(sw);const glm::vec3 me=player?PosLoWorld(player):glm::vec3(0.f);
        for(const auto& m:motor.take_share()){
            const auto g=header(m.data);if(!g||g->world!=world_||g->epoch!=epoch_||g->origin==self_)continue;
            if(self_?m.from.slot!=0:m.from.slot!=g->origin)continue;
            if(!c->peers[g->origin])continue;
            heard_[g->origin]=now;
            if(g->type==Type::clues){
#if !COOP_SLY3
                if(auto v=clues(m.data);v&&OpenShareProgress()&&(!self_||!g->origin))receive_clues(*v);
#endif
            }else if(g->type==Type::guards){
                const auto v=guards(m.data);if(!v)continue;
                if(!self_)(void)motor.share_relay(g->origin,m.data);
                for(auto& [id,e]:guards_)if(e.owner==g->origin&&!e.missingAt)
                    if(std::none_of(v->begin(),v->end(),[&](const Guard& x){return x.gid==id;}))e.missingAt=now;
                if(!acting_)for(const auto& x:*v)receive_guard(x,g->origin,me,now);
            }
            else if(g->type==Type::tasks){if(self_&&!g->origin)if(auto v=tasks(m.data)){hostJob_=v->job;host_=std::move(*v);}}
            else if(g->type==Type::hero){if(auto v=hero(m.data)){heroes_[g->origin]=*v;if(!self_)(void)motor.share_relay(g->origin,m.data);}}
            else if(g->type==Type::life){if(auto v=life(m.data)){lives_[g->origin]=*v;if(!self_)(void)motor.share_relay(g->origin,m.data);}}
            else if(g->type==Type::hit){if(auto v=fight::hit(m.data)){if(!self_&&v->target)(void)motor.share_relay(g->origin,m.data);if(!self_)cops::hit_seen(motor,g->origin,v->target);fight::receive(*v,g->origin,self_);}}
            else if(U8(g->type)==cops::arena_type){if(auto v=cops::arena(m.data);v&&!g->origin)cops::now_=*v;}
            else if(g->type==Type::look){if(auto v=looks::decode(m.data)){if(g->origin<looks::slots)looks::friends[g->origin]=*v;if(!self_)(void)motor.share_relay(g->origin,m.data);}}
            else if(U8(g->type)==loot::drop_type){if(auto v=loot::drops(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);loot::receive(*v,g->origin);}}
            else if(U8(g->type)==things::thrown_type){if(auto v=things::thrown(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);things::receive(*v,g->origin,now);}}
            else if(U8(g->type)==things::broke_type){if(auto v=things::broke(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);things::receive(*v);}}
            else if(U8(g->type)==build::put_type){if(auto v=build::put(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);build::receive(sw,*v);}}
            else if(U8(g->type)==build::drop_type){if(auto v=build::dropped(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);build::drop(sw,*v);}}
            else if(U8(g->type)==media::state_type){if(auto v=media::state(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);media::receive(*v,g->origin,self_,now);}}
            else if(U8(g->type)==media::sound_type){if(auto v=media::sound(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);media::receive(*v,g->origin);}}
            else if(U8(g->type)==things::burst_type){if(auto v=things::burst(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);things::receive(*v);}}
            else if(U8(g->type)==loot::picked_type){if(auto v=loot::picked(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);loot::receive(*v);}}
            else if(U8(g->type)==chat::type){if(auto v=chat::decode(m.data)){if(!self_)(void)motor.share_relay(g->origin,m.data);if(v->kind==chat::Kind::say)std::fprintf(stderr,"[Chat] slot=%u says %zu letters\n",g->origin,v->text.size());chat::room.receive(*v,g->origin,now);}}
            else if(U8(g->type)==toss::type){if(auto v=toss::decode(m.data)){if(!self_&&v->target)(void)motor.share_relay(g->origin,m.data);if(v->target==self_)receive_toss(*v,g->origin,now);}}
            else if(U8(g->type)==clothes::type){if(auto v=clothes::decode(m.data);v&&g->origin!=self_){if(clothes::friends[g->origin]!=*v)std::fprintf(stderr,"[Shop] slot=%u wears %d %d\n",g->origin,v->hat,v->glasses);clothes::friends[g->origin]=*v;if(!self_)(void)motor.share_relay(g->origin,m.data);}}
            else if(U8(g->type)==card::type){if(auto v=card::decode(m.data);v&&g->origin!=self_){card::all[g->origin]=*v;if(!self_)(void)motor.share_relay(g->origin,m.data);}}
            else if(U8(g->type)==lead::type){if(auto v=lead::ahead(m.data);v&&(v->kind!=2||!g->origin))receive_ahead(*v,now);}
            else if(g->type==Type::task_done){if(auto v=task_done(m.data);v&&OpenShareProgress())receive_done(*v,g->origin,now);}
        }
        if(const auto me=looks::own();lookSent_!=me||now-lookAt_>=3000)if(motor.share_send(looks::encode(h,me))){lookSent_=me;lookAt_=now;}
        if(clothes::mine!=wornSent_||now-wornAt_>=3000)if(motor.share_send(clothes::encode(h,clothes::mine))){wornSent_=clothes::mine;wornAt_=now;}
        step_chat(motor,*c,h,now);step_card(motor,h,now);
        loot::self=self_;loot::active=true;loot::send(motor,h);things::active=true;things::test(steps_,PloPoCurrent(sw));things::send(motor,h,player,now,!self_);
        fight::test_step();fight::aim([](const glm::vec3& a,const glm::vec3& b){return clear_way(a,b)>=1.f;});if(!self_)for(const auto& v:fight::waiting)cops::hit_seen(motor,0,v.target);fight::send(motor,h);cops::step(motor,h,sw,self_,now);
        if(static const char* t=std::getenv("S2COOP_TESTCNR");t)for(const char* q=t;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr){char what[16]{};unsigned at=0;   // tests: "cops@STEP;robbers@STEP;start@STEP"
            if(std::sscanf(q,"%15[a-z]@%u",what,&at)==2&&at==steps_){const std::string w=what;LO* p=PloPoCurrent(sw);const bool ok=w=="key"||w=="jail"?(p&&cops::now_.round?(cops::put(p,(w=="key"?cops::vec(cops::now_.key):cops::vec(cops::now_.jail)+glm::vec3(210,0,0))),true):false):w=="start"?motor.cnr_start_match():w=="stop"?(motor.cnr_stop_match(),true):motor.cnr_set_team(w=="cops"?cops::rules::Team::cops:cops::rules::Team::robbers);std::fprintf(stderr,"[Cops] test %s: %d\n",what,int(ok));}}
        step_cast(sw,now);step_stuck(sw,now);step_hero(motor,sw,&h,now);step_rescue(sw,c,&h,now);step_toss(motor,sw,h,now);step_guards(motor,*c,h,now);
#if !COOP_SLY3
        step_clues(motor,h,now);
#endif
        if(walk::mode()){unsigned n=0;for(U8 i=0;i<max_slots;++i)n+=i!=self_&&c->peers[i]&&heard_[i]&&now-heard_[i]<5000;walk::step(sw,self_,n,true,quiet(),now);}   // tests
        if(OpenShareProgress())step_tasks(motor,h,now);
        if(self_)tell_way(motor,h,sw,now);else if(OpenShareProgress()){tell_door(motor,h,now);come_along(sw,now);}
        if(now-logAt_>=2000){
            logAt_=now;unsigned own=0,mir=0;for(auto& [id,e]:guards_)++(e.owner==self_?own:mir);
            std::fprintf(stderr,"[Share] status slot=%u world=%u epoch=%u own=%u mirror=%u spawner_off=%d mirrored=%u taken=%u ko_seen=%u loot=%u/%u clue_updates=%u task_updates=%u job=%d task=%d as=%x life=%u\n",
                self_,world_,epoch_,own,mir,int(grouped_),cMirror_,cTake_,cKo_,loot::shown,loot::removed,cClue_,cTask_,jobs::job(sw),jobs::task(sw),player?unsigned(player->Cid()):0u,unsigned(rescue_.me().state));
        }
        if(static const bool open=std::getenv("S2COOP_OPENSTEPS")!=nullptr;open&&steps_%600==1){   // tests: which mission steps are open
            std::fprintf(stderr,"[Share] open steps:");unsigned all=0,done=0;jobs::each(sw,[&](I32 oid,int st){++all;done+=st>=2;if(st==1)std::fprintf(stderr," %d",oid);});std::fprintf(stderr," (%u done of %u)\n",done,all);
        }
        static const bool trace=std::getenv("S2COOP_SHARE_TRACE")!=nullptr;
        if(trace&&now-traceAt_>=200){
            traceAt_=now;for(auto& [id,e]:guards_){const auto p=PosLoWorld(e.lo);
                std::fprintf(stderr,"[Share] guard %u:%u ms=%llu oid=%d owner=%u rev=%u at %.0f %.0f %.0f mask=%llx hp=%d pocket=%d\n",id.slot,id.serial,static_cast<unsigned long long>(now),e.lo->oid,e.owner,e.rev,p.x,p.y,p.z,static_cast<unsigned long long>(PguardFromLo(e.lo)->grfState),PguardFromLo(e.lo)->n33C,PocketOf(e.lo).i);}
        }
    }
};
}
bool OpenShareMirror(GUARD* pg){auto* r=slycoop::share::Runtime::current;return r&&r->mirrored(pg);}
bool OpenShareWatched(const LO* lo){auto* r=slycoop::share::Runtime::current;return r&&r->watched(lo);}
void OpenShareGuardHit(GUARD* pg,LO* sender){if(auto* r=slycoop::share::Runtime::current)r->hit(pg,sender);}
int OpenSharePeerHero(unsigned slot){auto* r=slycoop::share::Runtime::current;return r?r->hero_of(slot):COOPCID(0x35);}
bool OpenShareFallen(ACTOR* pa){auto* r=slycoop::share::Runtime::current;return r&&r->fallen(pa);}
