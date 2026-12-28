// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
#include "esc_policy.hpp"
#include "../lifecycle-v05469/native_lifecycle.hpp"
#include "vr.h"
#include <chrono>
#include <cmath>

namespace slycoop::esc05469 {
namespace life=slycoop::life05469;
struct Callbacks{
    void* user{};
    // Query MUST resolve same verified live Runtime/Bus and registered peers.
    std::optional<Lease>(*query)(void*,std::uint32_t local_world,std::uint32_t local_serial) noexcept{};
    // Wall-time pump only: dispatch to bounded queues; do not mutate a native
    // actor/map, tick simulation or advance epochs from menu/film callbacks.
    void(*pump)(void*,PumpPoint) noexcept{};
    // Commit local-only menu/input intent. Must neutralize own mover/queue.
    bool(*local_menu)(void*,bool) noexcept{};
};
inline Callbacks callbacks{};
inline Policy policy{};
inline PumpGate pump_gate{};
inline bool pumping=false;
inline std::uint32_t last_serial=0;
inline std::optional<Lease> lease(SW* sw){
    if(!callbacks.query||!life::stock_readonly(sw)||life::changing(sw)||sw->filter>=sly3::CWORLD)return {};
    const auto world=static_cast<std::uint32_t>(sw->filter+1);
    auto l=callbacks.query(callbacks.user,world,sw->serial);
    return l&&bool(*l)&&l->world==world&&l->serial==sw->serial?l:std::nullopt;
}
inline bool bind(Callbacks c){
    // No implicit environment variable, listener, or fake admission.
    if(callbacks.query||!c.user||!c.query||!c.pump||!c.local_menu)return false;
    callbacks=c;policy.new_world();pump_gate.reset();last_serial=0;return true;
}
inline bool forced(SW* sw){
    auto h=life::local_hero(sw,true);
    if(h.gate!=life::HeroGate::ready||!h.player||!h.pad)return true;
    const auto* d=PpodataFromLo(h.player);return !d||d->grfbtnForced!=0;
}
inline bool safe_before(SW* sw){
    if(!lease(sw)||g_clock.af[0]!=1.f||life::scripted()||g_grfjoyLock!=0||!(g_grfjoyt&2U)||life::ui()||g_fDebugFreeCam||vr::FActive()||forced(sw))return false;
    for(unsigned i=1;i<9;++i)if(!std::isfinite(g_clock.af[i])||g_clock.af[i]<=0.f)return false;
    return true;
}
inline bool safe_root(SW* sw,bool exact_root){
    return exact_root&&g_clock.af[0]==1.f&&g_grfjoyLock==0&&(g_grfjoyt&2U)&&!g_fDebugFreeCam&&!vr::FActive()&&!forced(sw)&&life::permit_soft_pause(sw,true,true);
}
inline bool clear_verified_pad(SW* sw){
    if(!life::stock_readonly(sw)||life::changing(sw)||life::scripted())return false;
    auto h=life::local_hero(sw,true);if(h.gate!=life::HeroGate::ready||!h.pad||!h.player)return false;
    const auto* d=PpodataFromLo(h.player);if(!d||d->grfbtnForced)return false;
    ClearPadctl(h.pad);h.pad->uJoyDecay=h.pad->uJoyDecay2=0.f;h.pad->grfbtnPrev=0;return true;
}
inline bool physical_neutral(){
    auto neutral=[](float x){return std::isfinite(x)&&std::abs(x)<0.05f;};
    // Read held state BEFORE handled-button masking by native menus/actions.
    // The local physical pad returning to neutral is required; release events
    // injected by an overlay or its handled bit mask alone aren't sufficient.
    return !g_joyps2.grfbtn&&!g_joy.grfbtn
        &&neutral(g_joyps2.x)&&neutral(g_joyps2.y)&&neutral(g_joyps2.x2)&&neutral(g_joyps2.y2)
        &&neutral(g_joy.xLeft)&&neutral(g_joy.yLeft)&&neutral(g_joy.xRight)&&neutral(g_joy.yRight);
}
inline void apply_hard(Decision d) {
    // Restore only the menu's own ordinary stock factor. Never set another
    // factor to 1, undo a lock, or override photo/shop/cinematic factor 0.
    if(d.clock==ClockAction::restore_hard&&FMenuActive()&&g_clock.af[0]==1.f)SetClockFactor(&g_clock,0,0.f);
}
// Called ONLY in the public FOpenPauseMenu path, not generic PushPage.
inline void begin_root(SW* sw){
    if(!callbacks.query)return;
    policy.tag_root(lease(sw),safe_before(sw));
    if(std::getenv("S2COOP_ESC_TRACE")){unsigned f=0;for(unsigned i=0;i<9;++i)if(!(g_clock.af[i]>0.f))f|=1u<<i;const auto h=life::local_hero(sw,true);
        std::fprintf(stderr,"[Esc] lease=%d clock=%.2f factors_off=%x scripted=%d lock=%u mask=%u ui=%d vr=%d hero=%d forced=%d stock=%d disc=%s packages=%zu\n",int(bool(lease(sw))),g_clock.af[0],f,int(life::scripted()),
            unsigned(g_grfjoyLock),unsigned(g_grfjoyt),int(life::ui()),int(vr::FActive()),int(h.gate),int(forced(sw)),int(life::stock_readonly(sw)),g_disc.SzDisc(),g_disc.AidPackages().size());}
}
inline bool on_shown(SW* sw,bool exact_root){
    if(policy.phase()!=Phase::tagged)return false;
    auto d=policy.shown(lease(sw),safe_root(sw,exact_root));
    if(d.clock!=ClockAction::soft_open)return false; // original global hard pause
    // Before allowing gameplay clock, suppress local physical actor input and
    // have the admitted Runtime commit its local-only menu gate.
    if(!clear_verified_pad(sw)||!callbacks.local_menu(callbacks.user,true)){
        policy.hard();return false; // caller SetClockFactor(0) immediately
    }
    return true;
}
// Call before any actual hard page selection, card dialog, shop help, etc.
inline void before_hard_ui(){apply_hard(policy.hard());}
inline void on_closed(SW* sw){
    auto d=policy.closed(lease(sw));
    if(d.notify_close&&callbacks.local_menu)callbacks.local_menu(callbacks.user,false);
}
inline void on_new_world(SW* sw){
    on_closed(sw); // local release must be cleared even after lease/serial loss
    policy.new_world();last_serial=sw?sw->serial:0;
}
inline void inspect_root(SW* sw,bool exact_root){
    if(policy.soft())apply_hard(policy.check(lease(sw),safe_root(sw,exact_root)));
}
inline void before_step(SW* sw){
    if(!sw)return;
    if(last_serial&&last_serial!=sw->serial){on_new_world(sw);return;}
    last_serial=sw->serial;
    if(policy.soft()&&!FMenuActive())on_closed(sw);
    else if(policy.soft())inspect_root(sw,true); // actual private page tag also checked from menu.cpp
}
inline void after_local_pad(SW* sw){
    if(!policy.soft()&&!policy.release_pending())return;
    if(policy.soft()){
        if(!safe_root(sw,true)||!lease(sw)||!clear_verified_pad(sw)){before_hard_ui();return;}
        (void)policy.block_pad(false);return;
    }
    // A real hard menu owns its input, and native cutscenes/forced movement
    // must not be changed. Preserve release fence until normal hero returns.
    if(life::ui()||life::scripted()||life::changing(sw)||forced(sw))return;
    if(policy.block_pad(physical_neutral()))(void)clear_verified_pad(sw);
}
inline void pump(PumpPoint where){
    if(!callbacks.pump||pumping)return;
    const auto t=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if(t<0||!pump_gate.due(static_cast<std::uint64_t>(t)))return;
    pumping=true;callbacks.pump(callbacks.user,where);pumping=false;
}
inline void unbind(){
    // Must run in the same game thread BEFORE Runtime destruction. Auto frame
    // hooks cannot keep a dangling callback or accidentally stay live offline.
    before_hard_ui();on_closed(g_psw);callbacks={};pump_gate.reset();pumping=false;
}
}

