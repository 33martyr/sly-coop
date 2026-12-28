// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
#include "../share-v05469/hooks.hpp"
#include "lifecycle.hpp"
#include "ai.h"
#include "actor.h"
#include "clock.h"
#include "damage.h"
#include "debugmenu.h"
#include "disc.h"
#include "frontend.h"
#include "joy.h"
#include "menu.h"
#include "pccharacter.h"
#include "pcrc.h"
#include "po.h"
#include "savedata.h"
#include "shop.h"
#include "skipcut.h"
#include "sw.h"
#include "transition.h"
#include <cmath>
#include <string_view>

namespace slycoop::life05469 {
enum class HeroGate {ready,not_current_world,transition,script_lock,ui_lock,no_player,not_native_hero,not_live,not_controlled,alternate_controller,fatal};
struct LocalHero{HeroGate gate{HeroGate::not_current_world};LO* player{};PADCTL* pad{};unsigned health{};};
inline bool stock_readonly(SW* sw){return sw&&sw==g_psw&&sw->serial&&OpenShareProgress()&&g_disc.FIsOpen()&&std::string_view(g_disc.SzDisc())=="Europe v1.00 (SCES-53409)"&&g_disc.AidPackages().empty()&&!g_disc.FCustomTasks();}
inline bool changing(SW* sw){return !sw||sw!=g_psw||!sw->serial||sw->filter<2||sw->filter!=g_transition.iwrecCur||g_transition.fPending||g_transition.fWipeReq||g_transition.wipes!=WIPES_Idle||g_fMoviePlaying||FMoviesQueued()||FTitleShown();}
inline bool scripted(){return FCutsceneActive()||FSkipCutFastForward()||g_gamepause.c78>0||g_gamepause.c7C>0||(g_grfjoyLock&0x0eU)!=0;}
inline bool ui(){return FMenuShown()||FCardMessageActive()||FDebugMenuOpen()||FGadgetMenuShown()||FJobHelpShown()||FShopShown();}
inline LocalHero local_hero(SW* sw,bool ignore_local_ui=false){
    LocalHero out;if(!stock_readonly(sw))return out;
    if(changing(sw)){out.gate=HeroGate::transition;return out;}
    if(scripted()){out.gate=HeroGate::script_lock;return out;}
    if(!ignore_local_ui&&ui()){out.gate=HeroGate::ui_lock;return out;}
    LO* p=PloPoCurrent(sw);if(!p){out.gate=HeroGate::no_player;return out;}
    // PloPoCurrent can become a safe-house object, hacked ship or scripted
    // actor. Do not equate any current pointer with a controllable host Sly.
    if(!((p->Cid()==S3CID(0x35)&&p->oid==24)||(p->Cid()==S3CID(0x37)&&p->oid==25)||(p->Cid()==S3CID(0x36)&&p->oid==26))){out.gate=HeroGate::not_native_hero;return out;}
    const auto& names=AploOfOid(sw,p->oid);
    if(std::find(names.begin(),names.end(),p)==names.end()||p->fRemoved||!p->fInWorld){out.gate=HeroGate::not_live;return out;}
    if(FPcRcActive()||FPcRcPending()||FPcCharPending()||IdefPcCharPuppet()>=0){out.gate=HeroGate::alternate_controller;return out;}
    if(NPoEnabled(p)!=1){out.gate=HeroGate::not_controlled;return out;}
    const auto* d=PpodataFromLo(p);
    if(!d||!d->ppadctl||d->ppadctl->plo!=p||d->ppadctl->nControl!=1){out.gate=HeroGate::not_controlled;return out;}
    ACTOR* a=PactorFromLo(p);if(!a){out.gate=HeroGate::not_native_hero;return out;}
    const auto max=DmgCapacityOf(a);const auto* now=DmgCounterOf(a);
    if(max<=0||!now){out.gate=HeroGate::not_controlled;return out;}
    out.health=static_cast<unsigned>(std::clamp<long long>(100LL*std::clamp(*now,0,max)/max,0,100));
    out.player=p;out.pad=d->ppadctl;
    if(*now<=0||NDamageStatus(a)==2){out.gate=HeroGate::fatal;return out;}
    if(!out.health)out.health=1;
    out.gate=HeroGate::ready;return out;
}
inline U32 native_id(int id){return id>0?static_cast<U32>(id):0;}
inline U32 point_id(int id){return id>=0?static_cast<U32>(id)+1:0;}
struct OutcomeTap {
    bool started{},completed{},abandoned{},restart_confirmed{};U32 job{};
};
// root_pause_page must be a TRUSTED local token from the game's actual
// FOpenPauseMenu/root wheel code, not inferred from arbitrary FMenuShown().
// This decides policy only; never changes the native clock factor.
inline bool permit_soft_pause(SW* sw,bool online_participant,bool root_pause_page){
    if(!online_participant||!root_pause_page||!stock_readonly(sw)||changing(sw)||scripted()||FCardMessageActive()||FDebugMenuOpen()||FGadgetMenuShown()||FJobHelpShown()||FShopShown()||!FMenuActive())return false;
    // Do not override other native clock factors, cutscene locks or scripted
    // movement. Soft pause affects only the actual normal pause menu's factor 0.
    for(unsigned i=1;i<9;++i)if(!std::isfinite(g_clock.af[i])||g_clock.af[i]<=0.f)return false;
    return local_hero(sw,true).gate==HeroGate::ready;
}
inline NativeFrame sample(SW* sw,bool online_participant,bool root_pause_page,OutcomeTap outcome={}){
    NativeFrame n{};if(!stock_readonly(sw))return n;
    n.serial=sw->serial;n.world=sw->filter>=2?static_cast<U32>(sw->filter+1):0;n.episode=native_id(IepisodeCur());
    n.transition_busy=changing(sw);n.cutscene_busy=scripted()||g_fMoviePlaying;
    n.local_menu=ui();
    const bool soft=permit_soft_pause(sw,online_participant,root_pause_page);
    bool clock_block=false;for(unsigned i=soft?1U:0U;i<9;++i)if(!std::isfinite(g_clock.af[i])||g_clock.af[i]<=0.f)clock_block=true;
    n.hard_pause=(n.local_menu&&!soft)||clock_block;
    n.hero_ready=local_hero(sw).gate==HeroGate::ready;
    n.job=sw->tasks.pjobCur?native_id(sw->tasks.pjobCur->oid):0;
    n.task=sw->tasks.ptaskCur?native_id(sw->tasks.ptaskCur->oid):0;
    n.checkpoint=sw->tasks.ptaskChk?native_id(sw->tasks.ptaskChk->oid):0;
    n.checkpoint_point=point_id(g_transition.oidPointCur);n.checkpoint_key=point_id(g_transition.oidKeyCur);
    // Outcome taps come from typed host source events. A last-task state or
    // disappearing pointer alone does not establish a native completion.
    if(outcome.job&&(n.job==outcome.job||(!n.job&&(outcome.completed||outcome.abandoned)))){
        if(!n.job)n.job=outcome.job;
        n.started=outcome.started;n.complete=outcome.completed;n.abandon=outcome.abandoned;n.restart_confirmed=outcome.restart_confirmed;
    }
    return n;
}
// Explicit integration seam, called AFTER the local real pad is updated and
// BEFORE its actor moves. Never clears a remote pad, scripts, film/UI input
// globally, or a paused/dead/non-hero actor. Do not invoke for a hard menu.
inline bool neutralize_local_soft_menu(SW* sw,bool online_participant,bool root_pause_page){
    if(!permit_soft_pause(sw,online_participant,root_pause_page))return false;
    auto h=local_hero(sw,true);if(h.gate!=HeroGate::ready||!h.pad)return false;const auto* d=PpodataFromLo(h.player);if(!d||d->grfbtnForced)return false;
    ClearPadctl(h.pad); // native API forgets actual pressed history
    h.pad->uJoyDecay=h.pad->uJoyDecay2=0.f;
    h.pad->grfbtnPrev=0;
    return true;
}
// For an opted-in soft menu lifecycle, use one fence per local pad/controller.
// Call after UpdatePadctl and before actor movement, also across menu close.
// Remote input queues have their own context/release handling in the mover.
inline bool filter_local_pad_after_ui(SW* sw,bool online_participant,bool root_pause_page,ReleaseFence& fence){
    if(!online_participant||!stock_readonly(sw))return false;
    const bool soft=permit_soft_pause(sw,online_participant,root_pause_page);
    auto h=local_hero(sw,true);
    if(h.gate!=HeroGate::ready||!h.pad){if(ui()||scripted()||changing(sw))fence.require_release();return false;}
    if(ui()&&!soft){fence.require_release();return false;} // native hard menu, don't manipulate its pad
    const auto* d=PpodataFromLo(h.player);if(!d||d->grfbtnForced){fence.require_release();return false;}
    const bool neutral=!h.pad->grfbtn&&std::abs(h.pad->uJoy)<0.05f&&std::abs(h.pad->uJoy2)<0.05f;
    if(fence.allow(soft,neutral))return false;
    ClearPadctl(h.pad);h.pad->uJoyDecay=h.pad->uJoyDecay2=0.f;h.pad->grfbtnPrev=0;return true;
}
// Only after host-native down/revive and restart hooks are proven. In shipped
// tests this flag is FALSE: never suppress normal fatal events to pass a test.
inline bool request_native_checkpoint(Authority& authority,SW* sw,bool tested_native_lifecycle){
    if(!tested_native_lifecycle||!stock_readonly(sw)||changing(sw)||scripted()||ui())return false;
    JOB* j=sw->tasks.pjobCur;
    if(!j||j->fMission||!j->ptaskFirst)return false;
    const auto n=sample(sw,true,false);
    auto r=authority.take_restart(n);if(!r)return false;
    // Exactly the host's currently loaded job, not a received OID. Result is
    // initiated only; actual world reload/checkpoint confirmed later.
    RestartJobAtCheckpoint(sw,j);
    return true;
}
}

