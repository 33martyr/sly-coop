// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Sly 3 co-op, first step: two to eight games in one room, each player's body shown in the others' games.
// game.cpp owns one Room and calls it from the main loop. Without S2COOP_ROLE it does nothing.
// Guards, missions, rescues and combat: coop-shared/share_runtime.hpp, one source for both games.
#include "open-sly-combined/config.hpp"
#include "session-runtime-v05469/runtime.hpp"
#include "esc-native-v05469/esc_native_hooks.hpp"
#include "esc-native-v05469/r10_binding.hpp"
#include "native-room-ui-v05469/native.hpp"
#include "native-room-ui-v05469/room_controller.hpp"
#include "native-room-ui-v05469/room_ui_hooks.hpp"
// Sly 2's outfit colours and second cane know its textures by name; Sly 3 has others, so these do nothing for now.
void CoopPaintClear();
inline void OpenAvatarClearCustom(){CoopPaintClear();}
inline void OpenAvatarHideOid(int){}
inline void OpenAvatarSetSlotTints(int,const uint32_t*){}
inline void OpenAvatarBindOidSlot(int,int,int){}
inline int OpenAvatarClassifyLocalSurface(const std::vector<uint8_t>&,int,int){return 0;}
#include "coop-shared/share_runtime.hpp"
#include "open-sly-presence/adapter.inc"
bool g_fSavesReadOnly=false;   // this run writes no saves (the Venice free roam start does not)
extern bool g_fCoopLaterOnTop;   // hud.cpp
namespace coop3 {
struct LaterOnTop{LaterOnTop(){g_fCoopLaterOnTop=true;}~LaterOnTop(){g_fCoopLaterOnTop=false;}};
inline slycoop::motor05469::Runtime* s_motor=nullptr;
class Room {
    slycoop::motor05469::Runtime motor{true};
    slycoop::esc05469::R10Binding<slycoop::motor05469::Runtime> esc{motor};
    slycoop::roomui05469::NativeRoomUi ui{slycoop::roomui05469::EndpointPolicy{true,28}};
    slycoop::roomui05469::RoomController control;
    slycoop::roomui05469::hooks::ScopedBind bound{&ui};
    open_sly_presence::Session people{&motor};
    slycoop::share::Runtime share;
    std::uint64_t said_{};
    std::uint32_t epoch_{},serial_{};std::uint64_t out_{},next_{};
    // The host went to another map: the guests go along. A guest who leaves by themself is left alone.
    void follow(SW* sw){
        const auto now=slycoop::bus05469::steady_ms();const auto* c=motor.context();
        if(!c||!c->self||!c->self.slot||!sw||!c->world){out_=0;return;}
        if(motor.native_ready(c->world,sw->serial)){epoch_=c->self.world_epoch;serial_=sw->serial;out_=0;return;}
        if(!motor.guest_outside()||!epoch_||c->self.world_epoch==epoch_||g_transition.fPending||g_transition.wipes==WIPES_Out||g_taskmgr.fBusy||
           !OpenShareProgress()||(sw->filter+1==int(c->world)&&sw->serial!=serial_)){out_=0;return;}
        if(!out_){out_=now;return;}
        if(now-out_<1500||now<next_)return;
        next_=now+8000;std::fprintf(stderr,"[Room] slot=%u follows the host to world=%u\n",unsigned(c->self.slot),c->world);
        RequestWorldWarp(sw,int(c->world)-1);
    }
    void say(SW* sw){
        const auto now=slycoop::bus05469::steady_ms();const auto* c=motor.context();if(!c||now-said_<1000)return;
        said_=now;std::array<slycoop::bridge::Marker,slycoop::state::max_players> m{};const auto n=motor.peers(sw,m);
        const auto* me=slycoop::motor05469::local_player(sw,sw?sw->serial:0);const auto p=me?PosLoWorld(const_cast<LO*>(static_cast<const LO*>(me))):glm::vec3(0);
        std::fprintf(stderr,"[Room] slot=%u in=%d world=%u cid=%d at=(%.0f,%.0f,%.0f) menu=%d clock=%.0f t=%.2f friends=%zu",unsigned(c->self.slot),int(motor.admitted()),c->world,me?me->Cid():-1,p.x,p.y,p.z,int(FMenuShown()),g_clock.af[0],g_clock.t,n);
        for(std::size_t i=0;i<n;++i)std::fprintf(stderr," %u=(%.0f,%.0f,%.0f)",unsigned(m[i].peer),m[i].pose.x,m[i].pose.y,m[i].pose.z);
        std::fprintf(stderr,"\n");
    }
public:
    explicit Room(bool no_saves){
        g_fSavesReadOnly=no_saves;esc.activate();s_motor=&motor;
        using open_sly_combined::env;const auto role=env("S2COOP_ROLE");
        if(role!="host"&&role!="guest")return;
        const auto a=env("S2COOP_ADDRESS");const auto to=a.empty()?std::string_view{"127.0.0.1"}:a;
        const auto as=role=="host"?slycoop::lobby05469::Role::host:slycoop::lobby05469::Role::guest;
        if(auto i=ui.panel().configured_start(as,env("S2COOP_ROOM"),to,open_sly_combined::port(env("S2COOP_MOTOR_PORT")),env("S2COOP_MOTOR_LAN")=="1"))
            (void)control.start(ui.panel(),motor,*i,slycoop::bus05469::steady_ms());
        else std::fprintf(stderr,"[Room UI] configured room request refused\n");
    }
    ~Room(){s_motor=nullptr;}
    void frame(SW* sw){motor.pump();control.tick(ui.panel(),motor,slycoop::bus05469::steady_ms());people.puppetPrune(sw);
        {static const bool off=std::getenv("S2COOP_TEST_PVP_OFF")!=nullptr;slycoop::body::name_tags=!ui.panel().model().room()||ui.panel().model().enabled(slycoop::lobby05469::Option::name_tags);slycoop::fight::pvp=!off&&ui.panel().model().enabled(slycoop::lobby05469::Option::pvp);}}
    void before_step(SW* sw){motor.pump();slycoop::esc05469::before_step(sw);}
    void before_world(SW* old){share.before_world();people.puppetRetireWorld(old);}   // before the engine destroys the old world
    void paused(){slycoop::esc05469::pump(slycoop::esc05469::PumpPoint::debug_return);}
    void after_step(SW* sw){
        people.step(sw);motor.step(sw,g_clock.dt);share.step(motor,sw);people.puppetPrune(sw);follow(sw);say(sw);
        slycoop::esc05469::pump(slycoop::esc05469::PumpPoint::after_step);
    }
    void bodies(SW* sw,const SCENE& scene,const std::vector<ALO*>& alos){people.captureAvatars(sw,scene,alos);}
    void scene(const SCENE& s,const CAMERA& c,const RENDEROPTS& o){people.renderAvatars(s,c,o,true);}
    void labels(const CAMERA& c,int w,int h){if(FMenuShown())return;LaterOnTop q;people.draw(c,w,h);share.draw(c,w,h);}
    void pad(){share.pad();}                 // before the game reads this step's buttons
    void camera(CAMERA& c){share.camera(c);}  // watching a friend
    void window(int w,int h,bool on){LaterOnTop q;static const bool test=open_sly_combined::env("S2COOP_TESTPANEL")=="1";if(test)ui.panel().show(true);ui.draw(w,h,on);}
};
}
