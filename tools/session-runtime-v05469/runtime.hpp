#pragma once
// Separate R10 SessionBus native runtime candidate. Loopback-only; no legacy presence/clue/mission transport.
#include "native.hpp"
#include "session.hpp"
#include "endpoint.hpp"
#include "game_bridge.hpp"
#include "joy.h"
#include "ai.h"
#include "menu.h"
#include "skipcut.h"
#include "actor.h"
#include "task.h"
#include "xfphys.h"
#include "savedata.h"
#include "reconcile.hpp"
#include "spawn_plan.hpp"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>

namespace slycoop::motor05469 {
class Runtime {
    using Clock=std::chrono::steady_clock;
    std::unique_ptr<AuthorityHost> host_;std::unique_ptr<AuthorityGuest> guest_;
    std::uint32_t serial_{},world_{};double credit_{};bool trace_{}, contacts_{}, reconcile_{}; RestServo servo_;unsigned corrections_{};
    ParkedSlots parked_{};SpawnPlanner spawnPlanner_{};JoinPlacement placement_{};bool waitingForPlay_{},spawnAlign_{},reportedPending_{},nativeRoots_{},rootTrace_{};
    mutable std::array<std::uint64_t,st::max_players> renderedRoots_{};
    mutable std::uint32_t renderedContext_{};
    PlayReadiness playGate_{};bool localMenu_{};unsigned lastGate_=UINT32_MAX,lastSkip_{};
    std::uint64_t receivedTick_=UINT64_MAX;Clock::time_point receivedAt_{},lastSkelSend_{};
    custom05469::Appearance localApp_{};
    std::array<bool,st::max_players> seen_{};std::array<unsigned,st::max_players> motionLog_{};unsigned ownLog_{};st::Controls priorInput_{}; unsigned priorRaw_{};
    static std::string_view env(const char* key){const auto* p=std::getenv(key);return p?std::string_view{p}:std::string_view{};}
    static unsigned parse_port(std::string_view v){unsigned a=0;if(v.empty())return 0;
        const auto [p,e]=std::from_chars(v.data(),v.data()+v.size(),a);
        return (e==std::errc{}&&p==v.data()+v.size()&&a<=65535)?a:0;
    }
    void invalidate(){if(host_&&serial_)host_->suspend();serial_=world_=0;credit_=0;seen_={};motionLog_={};ownLog_=0;servo_.reset();corrections_=0;spawnPlanner_.reset();reportedPending_=false;renderedRoots_={};renderedContext_=0;if(guest_)guest_->reset_capture();}
    static std::optional<st::Pose> local_pose(LO* live){
        if(!live)return {};auto* p=PstepFromLo(live);if(!p||!p->palo)return {};
        const auto v=v3(VelAloPos(p->palo));if(!finite(v))return {};
        const auto origin=v3(PosLoWorld(live));const auto yaw=RadStepHeading(p);
        const double h=std::hypot(v.x,v.y);
        const unsigned m=p->pxpFloor?(h<40?1u:(h<300?2u:3u)):(v.z>0?4u:5u);
        Body b;b.foot=origin;b.originHeight=0.;b.yaw=yaw;b.motion=m;return pose(b);
    }
    // A one-time guest-only placement is allowed in the isolated no-save Paris test profile. The target is
    // this connection's assigned host slot; independently validate the complete current-ground corridor before
    // invoking the game's normal step-position setter. Never move a host, another hero, or an active player.
    bool ensure_own_spawn(SW* sw,LO* po,const st::Snapshot& w,st::PlayerId me){
        if(!spawnAlign_)return true;
        if(!me||me>=st::max_players||w.world!=world_||!w.players[me].connected||
           (!nativeRoots_&&!w.players[me].pose_ready)||
           !placement_.key(serial_,w.players[me].generation,me,po->oid))return false;
        if(placement_.done())return true;
        auto* p=PslyFromLo(po);
        const auto a=local_spawn(sw,serial_);
        // The placement has already happened, no repeat: confirm after native physics sees the new position.
        if(placement_.attempted()){
            if(a&&placement_.confirm(w.context,a->foot)){
                if(trace_||rootTrace_)std::fprintf(stderr,"[Open motor] guest spawn verified slot=%u context=%u localFoot=(%.2f,%.2f,%.2f) canonicalOrigin=(%.2f,%.2f,%.2f)\n",
                    unsigned(me),w.context,a->foot.x,a->foot.y,a->foot.z,w.players[me].pose.x_mm*.1,-w.players[me].pose.z_mm*.1,w.players[me].pose.y_mm*.1);
                return true;
            }
            return false;
        }
        // A late guest may already be genuinely separated from the actual host's native position.
        // In that case preserve its real actor; do not drag it toward the approximate host-owned proxy.
        // This is a validated observation, NOT a new authoritative collision/body position or a teleport.
        if(nativeRoots_&&a&&g_fSavesReadOnly){
            const auto hostOrigin=decoded_foot(w.players[0],a->originHeight);
            bool distinct=hostOrigin&&separate(a->foot,*hostOrigin,spawn_separation-1.);
            for(st::PlayerId other=1;distinct&&other<st::max_players;other++)if(other!=me){
                if(auto actual=guest_->visual_root(other)){
                    const V at=rootsync::origin(actual->pose)-V{0,0,a->originHeight};
                    if(!separate(a->foot,at,spawn_separation-1.))distinct=false;
                }
            }
            if(distinct&&placement_.request(w.context,a->foot)&&placement_.confirm(w.context,a->foot)){
                if(rootTrace_)std::fprintf(stderr,"[Native roots] own start role=guest slot=%u context=%u already-distinct nativeFoot=(%.2f,%.2f,%.2f) no-relocation\n",
                    unsigned(me),w.context,a->foot.x,a->foot.y,a->foot.z);
                return true;
            }
        }
        // Never reposition outside the explicit read-only free-roam test, during input, scripts, or air movement.
        const bool noTask=!g_taskmgr.fBusy&&!sw->tasks.ptaskCur&&!(sw->tasks.pjobCur&&sw->tasks.pjobCur->fMission);
        const auto* d=NPoEnabled(po)==1?PpodataFromLo(po):nullptr;
        const V v=p&&p->palo?v3(VelAloPos(p->palo)):V{0,0,1e9};
        if(!g_fSavesReadOnly||g_transition.iwrecCur!=2||sw->filter!=2||!noTask||!p||p->state!=0||p->palo!=po||
           !a||!p->pxpFloor||!p->pxpFloor->axpd[1].paloRoot||!FAloStill(p->pxpFloor->axpd[1].paloRoot)||
           !d||!d->ppadctl||d->ppadctl->plo!=po||d->ppadctl->grfbtn||!std::isfinite(d->ppadctl->uJoy)||d->ppadctl->uJoy>.08f||
           !finite(v)||std::hypot(v.x,v.y)>24.||std::abs(v.z)>24.||!PxfPos(p->palo)||PxfPos(p->palo)->kind!=1){
            if((trace_||rootTrace_)&&!reportedPending_){std::fprintf(stderr,"[Open motor] guest spawn waiting for native idle grounded profile, slot=%u state=%d task=%d readOnly=%d\n",
                unsigned(me),p?p->state:-1,int(!noTask),int(g_fSavesReadOnly));reportedPending_=true;}
            return false;
        }
        NativeTerrain t(sw,serial_);
        const auto checked=validate_own_spawn(t,*a,w,me,world_);
        if(!checked){
            if((trace_||rootTrace_)&&!reportedPending_){std::fprintf(stderr,"[Open motor] guest spawn not yet safe slot=%u localFoot=(%.2f,%.2f,%.2f) targetOrigin=(%.2f,%.2f,%.2f)\n",
                unsigned(me),a->foot.x,a->foot.y,a->foot.z,w.players[me].pose.x_mm*.1,-w.players[me].pose.z_mm*.1,w.players[me].pose.y_mm*.1);reportedPending_=true;}
            return false;
        }
        if(!placement_.request(w.context,checked->foot))return false;
        const V destination=checked->foot+V{0,0,a->originHeight};
        if(trace_||rootTrace_)std::fprintf(stderr,"[Open motor] guest initial spawn approved slot=%u context=%u fromFoot=(%.2f,%.2f,%.2f) toFoot=(%.2f,%.2f,%.2f) distance=%.2f full-ground-route\n",
            unsigned(me),w.context,a->foot.x,a->foot.y,a->foot.z,checked->foot.x,checked->foot.y,checked->foot.z,planar_distance(a->foot,checked->foot));
        // A newly assigned native start. Never write the current-player slot, controller, camera, or collision data.
        if(planar_distance(a->foot,checked->foot)>2.||std::abs(a->foot.z-checked->foot.z)>2.){
            SetStepPos(p,{float(destination.x),float(destination.y),float(destination.z)});
        }
        return false;
    }
    void correct_rest(SW* sw,LO* po,const st::Snapshot& w,st::PlayerId me){
        // No write to the current-player slot, controllers, camera, contact list, transforms or saves.
        // On this guest only, request a small horizontal velocity via the engine so ordinary physics can still stop it.
        if(!reconcile_||!g_fSavesReadOnly||g_transition.iwrecCur!=2||sw->filter!=2||g_transition.fWipeReq||
           g_transition.wipes!=WIPES_Idle||g_grfjoyLock||!(g_grfjoyt&2u)||g_taskmgr.fBusy||sw->tasks.ptaskCur||
           (sw->tasks.pjobCur&&sw->tasks.pjobCur->fMission)||(w.world!=world_)||!me||me>=st::max_players){servo_.reset();return;}
        auto* p=PslyFromLo(po);const auto* d=NPoEnabled(po)==1?PpodataFromLo(po):nullptr;
        if(!p||p->state!=0||p->palo!=po||!p->pxpFloor||!p->pxpFloor->axpd[1].paloRoot||
           !FAloStill(p->pxpFloor->axpd[1].paloRoot)||!d||!d->ppadctl||d->ppadctl->plo!=po||
           d->ppadctl->grfbtn||!std::isfinite(d->ppadctl->uJoy)||d->ppadctl->uJoy>.08f||
           !PxfPos(p->palo)||PxfPos(p->palo)->kind!=1||!FXfModeVelocity(PxfPos(p->palo)->mode)){servo_.reset();return;}
        const auto a=local_spawn(sw,serial_);if(!a){servo_.reset();return;}
        NativeTerrain t(sw,serial_);const auto v=v3(VelAloPos(p->palo));
        const auto desired=servo_.desired(t,a->foot,a->originHeight,v,w,me,true);
        if(!desired)return;
        SetAloVelocityTo(p->palo,{float(desired->x),float(desired->y),float(desired->z)});
        const auto& wire=w.players[me].pose;const double residual=std::hypot(wire.x_mm*.1-a->foot.x,-wire.z_mm*.1-a->foot.y);
        if(trace_&&++corrections_%15==1)std::fprintf(stderr,"[Open motor] guest rest servo slot=%u tick=%llu error=%.2f velocity=(%.2f,%.2f) no warp\n",
            unsigned(me),static_cast<unsigned long long>(w.tick),residual,desired->x,desired->y);
    }
    bool guest_fresh() const{
        return guest_&&guest_->snapshot()&&receivedTick_!=UINT64_MAX&&Clock::now()-receivedAt_<std::chrono::milliseconds(750);
    }
public:
    using Contact=bool (*)(SW*,unsigned,unsigned,float,float,float,float);
    Runtime(){
        const auto configured=env("S2COOP_MOTOR_PORT");if(configured.empty())return;
        const auto role=env("S2COOP_ROLE"),room=env("S2COOP_ROOM"),ip=env("S2COOP_ADDRESS");
        const bool lan=env("S2COOP_MOTOR_LAN")=="1";
        const std::string dest=ip.empty()?"127.0.0.1":std::string(ip);
        unsigned p=parse_port(configured);const unsigned presence=parse_port(env("S2COOP_PORT"));
        unsigned clues=parse_port(env("S2COOP_WORLD_PORT"));
        if(!clues&&presence&&presence<65535)clues=presence+1;
        if(!p||p==(presence?presence:42642)||p==clues||p==parse_port(env("S2COOP_MPORT"))||!private_motor_endpoint(dest,lan)||room.empty()||
           (role!="host"&&role!="guest")){
            std::fprintf(stderr,"[Open motor] disabled: separate test port, room and loopback or explicitly opted-in private IP required.\n");return;
        }
        trace_=env("S2COOP_MOTOR_TRACE")=="1";contacts_=false; // No shared-world native contact capability yet.
        spawnAlign_=env("S2COOP_MOTOR_SPAWN_ALIGN")=="1";reconcile_=env("S2COOP_MOTOR_RECONCILE")=="1";nativeRoots_=true;rootTrace_=env("S2COOP_NATIVE_ROOT_TRACE")=="1";
        if(role=="host"){auto q=std::make_unique<AuthorityHost>();q->trace(trace_);q->native_roots(nativeRoots_,rootTrace_);if(q->listen(std::string(room),dest,static_cast<std::uint16_t>(p),lan))host_=std::move(q);}
        else {auto q=std::make_unique<AuthorityGuest>();q->trace(trace_);q->native_roots(nativeRoots_,rootTrace_);if(q->connect(std::string(room),dest,static_cast<std::uint16_t>(p),lan))guest_=std::move(q);}
        std::fprintf(stderr,"[Open motor] %s on %s:%u; single SessionBus; host simulates static-terrain Sly proxies, no native PO replacement.\n",
            enabled()?(host_?"host":"guest"):"could not open test session",dest.c_str(),p);
        if(nativeRoots_)std::fprintf(stderr,"[Native roots] session role=%s native observations enabled; visual only, canonical collision authority separate\n",host_?"host":"guest");
    }
    bool enabled() const{return bool(host_||guest_);}
    bool has_room() const { return bool(host_ || guest_); }
    bool room_host() const { return bool(host_); }
    bool room_ready() const { return host_ ? host_->ready() : (guest_ ? guest_->admitted() : false); }
    bool room_terminal() const { return guest_ ? guest_->terminal() : false; }
    std::optional<bus::RejectReason> room_rejection() const { return guest_ ? guest_->rejection() : std::nullopt; }
    const bus::SessionContext* room_context() const { return context(); }
    std::uint16_t room_port() const { return host_ ? host_->port() : 0; }
    template<class Intent> bool open_room(const Intent& i){
        if(has_room())return false;
        trace_=env("S2COOP_MOTOR_TRACE")=="1";contacts_=false;
        spawnAlign_=env("S2COOP_MOTOR_SPAWN_ALIGN")=="1";reconcile_=false;
        nativeRoots_=true;rootTrace_=env("S2COOP_NATIVE_ROOT_TRACE")=="1";
        if(i.task==decltype(i.task)::start_host){
            auto q=std::make_unique<AuthorityHost>();q->trace(trace_);q->native_roots(nativeRoots_,rootTrace_);
            if(q->listen(i.code,i.address,i.port,i.lan_opt_in)){(void)q->set_local_appearance(localApp_);host_=std::move(q);}
        }else if(i.task==decltype(i.task)::start_join){
            auto q=std::make_unique<AuthorityGuest>();q->trace(trace_);q->native_roots(nativeRoots_,rootTrace_);
            if(q->connect(i.code,i.address,i.port,i.lan_opt_in)){(void)q->set_local_appearance(localApp_);guest_=std::move(q);}
        }
        return has_room();
    }
    void close_room(){
        invalidate();parked_.clear();playGate_.reset();waitingForPlay_=false;localMenu_=false;receivedTick_=UINT64_MAX;
        if(host_){host_->stop();host_.reset();}
        if(guest_){guest_->close();guest_.reset();}
    }
    void publish_room_options(std::span<const std::uint8_t> bytes){ if(host_)host_->publish_lobby(bytes); }
    std::vector<bus::Message> room_messages(){ return guest_ ? guest_->take_lobby_messages() : std::vector<bus::Message>{}; }
    void set_local_appearance(const custom05469::Appearance& a){
        if(!default_custom_catalog().resolve(a))return;
        localApp_=a;
        if(host_)(void)host_->set_local_appearance(localApp_);
        else if(guest_)(void)guest_->set_local_appearance(localApp_);
    }
    const custom05469::Appearance& local_appearance()const noexcept{return localApp_;}
    std::optional<custom05469::Appearance> peer_appearance(st::PlayerId peer)const{
        return host_?host_->peer_appearance(peer):(guest_?guest_->peer_appearance(peer):std::nullopt);
    }
    bool cnr_set_team(cnr05469::Team t){
        if(host_)return host_->cnr_set_team(0,t);
        if(guest_)return guest_->cnr_request_team(t);
        return false;
    }
    bool cnr_start_match(){return host_?host_->cnr_start_match():false;}
    void cnr_stop_match(){if(host_)host_->cnr_stop_match();}
    cnr05469::Snapshot cnr_snapshot()const{
        static const cnr05469::Snapshot empty{};
        return host_?host_->cnr_snapshot():(guest_?guest_->cnr_snapshot():empty);
    }
    bool publish_local_skeleton(SW* sw, skel05469::SkeletonFrame frame){
        const auto now=Clock::now();
        if(now-lastSkelSend_<std::chrono::milliseconds(30))return false;
        if(!serial_||!world_||!live_world(sw,serial_)||!admitted())return false;
        const bool ok=host_?host_->publish_local_skeleton(world_,std::move(frame))
                           :(guest_?guest_->send_local_skeleton(world_,std::move(frame)):false);
        if(ok)lastSkelSend_=now;
        return ok;
    }
    std::optional<skel05469::SkeletonFrame> peer_skeleton(st::PlayerId peer)const{
        if(!visual_tick()||peer>=st::max_players)return std::nullopt;
        const auto own=render_self();if(!own||*own==peer)return std::nullopt;
        return host_?host_->peer_skeleton(peer):(guest_?guest_->peer_skeleton(peer):std::nullopt);
    }
    std::optional<st::PlayerId> render_self() const{
        if(host_)return st::host_id;
        if(guest_&&guest_fresh()){const auto id=guest_->peer();if(id>0&&id<st::max_players)return id;}
        return {};
    }
    const bus::SessionContext* context()const{return host_?&host_->context():guest_?&guest_->context():nullptr;}
    bool admitted()const{return host_?host_->admitted():guest_?guest_->admitted():false;}
    bool native_ready(std::uint32_t w,std::uint32_t serial)const{
        const auto* c=context();
        return admitted()&&serial&&serial==serial_&&w&&w==world_&&c&&c->world==w&&
            (host_||(guest_fresh()&&guest_->eligible(w)&&(!spawnAlign_||placement_.done())));
    }
    std::uint32_t local_serial()const{return serial_;}
    std::uint32_t local_world()const{return world_;}
    std::uint64_t host_tick()const{return host_&&serial_?host_->world().snapshot().tick:0;}
    std::uint64_t visual_tick()const{
        if(!serial_||!world_||!admitted())return 0;
        if(host_)return host_tick();
        return guest_fresh()&&guest_->snapshot()->world==world_?guest_->snapshot()->tick:0;
    }
    std::optional<rootsync::Root> puppet_root(st::PlayerId peer)const{
        if(!visual_tick()||peer>=st::max_players||(guest_&&spawnAlign_&&!placement_.done()))return {};
        const auto own=render_self();if(!own||*own==peer)return {};
        return host_?host_->visual_root(peer):guest_->visual_root(peer);
    }
    std::optional<Body> canonical_body(st::PlayerId peer)const{
        return host_&&serial_&&peer>0&&peer<st::max_players?host_->body(peer):std::nullopt;
    }
    // Window/menu integration only after the actual native root-pause token is
    // approved by the separate lifecycle hook. No arbitrary pause override.
    bool local_menu(bool open){
        if(!open){localMenu_=false;return guest_?guest_->local_menu(false):true;}
        if(!admitted()||!world_||!serial_)return false;
        if(guest_&&!guest_->local_menu(true))return false;
        localMenu_=true;return true;
    }
    // Safe native game-thread pump; does NOT touch game actor objects.
    void pump(){
        if(host_)host_->poll();
        if(guest_){
            guest_->poll();const auto& snap=guest_->snapshot();
            if(snap&&snap->tick!=receivedTick_){receivedTick_=snap->tick;receivedAt_=Clock::now();}
            if(!snap)receivedTick_=UINT64_MAX;
        }
    }
    // Once after UpdateSw on the simulation thread. Pass the native per-step dt, not wall/render time.
    void step(SW* sw,double nativeDt,Contact allowHostContact=nullptr){
        if(!enabled())return;
        pump();
        if(!sw||!live_world(sw,sw->serial)||!std::isfinite(nativeDt)||nativeDt>.5){
            if(guest_&&(!sw||!live_world(sw,sw->serial)))guest_->local_world(0,0);
            if(guest_&&world_)guest_->neutralize(world_);parked_.clear();playGate_.reset();waitingForPlay_=false;invalidate();return;
        }
        const auto wi=static_cast<std::uint32_t>(g_transition.iwrecCur)+1u;
        auto* po=local_sly(sw,sw->serial);if(!po||!wi){if(guest_&&world_)guest_->neutralize(world_);parked_.clear();playGate_.reset();waitingForPlay_=false;invalidate();return;}
        // The skip-hint scene classifier can still identify a dialogue/actor scene after the game releases its pad.
        // Only the engine's actual pause/control state proves normal play; do not unlock, skip or simulate during a real pause.
        // Require the current Sly's active PADCTL, all gameplay pad bits, no native pause/talk/menu/wipe or skip fast-forward,
        // and three consecutive ordinary simulation steps. A new capsule must still pass native grounded spawn validation.
        const int control=NPoEnabled(po);
        const auto* pd=control==1?PpodataFromLo(po):nullptr;
        const unsigned gate=(nativeDt>0.?0u:1u)|((g_grfjoyLock==0&&(g_grfjoyt&2u))?0u:2u)|
            ((pd&&pd->ppadctl&&pd->ppadctl->plo==po)?0u:4u)|
            ((!g_transition.fWipeReq&&g_transition.wipes==WIPES_Idle)?0u:8u)|
            ((g_gamepause.c78==0&&g_gamepause.c7C==0&&g_gamepause.c84==0)?0u:16u)|
            (((localMenu_||!FMenuShown())&&!g_fSkipCutFast)?0u:32u);
        const unsigned skip=FCutsceneActive()?1u:0u;
        if(trace_&&(gate!=lastGate_||skip!=lastSkip_)){
            std::fprintf(stderr,"[Open motor] play gate world=%u blockers=%u dt=%.4f lock=%u mask=%u control=%d wipe=%d request=%d pause=(%d,%d,%d) menu=%d cutscene-hint=%u\n",
                wi-1,gate,nativeDt,unsigned(g_grfjoyLock),unsigned(g_grfjoyt),control,int(g_transition.wipes),int(g_transition.fWipeReq),
                g_gamepause.c78,g_gamepause.c7C,g_gamepause.c84,int(FMenuShown()),skip);
            lastGate_=gate;lastSkip_=skip;
        }
        const bool canPlay=playGate_.observe(gate==0);
        if(!canPlay){
            if(guest_&&guest_fresh())guest_->neutralize(wi);
            if(!waitingForPlay_){
                parked_.park(sw->serial,v3(PosLoWorld(po)));
                if(host_&&serial_==sw->serial&&world_==wi){
                    const auto& w=host_->world().snapshot();
                    for(st::PlayerId id=1;id<st::max_players;++id)if(auto b=host_->body(id))parked_.keep(id,w.players[id].generation,*b);
                }
                if(trace_)std::fprintf(stderr,"[Open motor] waiting for normal game control world=%u lock=%u mask=%u\n",wi-1,unsigned(g_grfjoyLock),unsigned(g_grfjoyt));
                invalidate();waitingForPlay_=true;
            }
            return;
        }
        if(waitingForPlay_){
            const bool same=parked_.resume(sw->serial,v3(PosLoWorld(po)));waitingForPlay_=false;if(guest_)guest_->reset_capture();
            if(trace_)std::fprintf(stderr,"[Open motor] normal control restored world=%u same-area=%d\n",wi-1,int(same));
        }
        if(sw->serial!=serial_||wi!=world_){
            invalidate();serial_=sw->serial;world_=wi;
            if(host_&&!host_->begin(world_,serial_)){invalidate();return;}
            if(trace_)std::fprintf(stderr,"[Open motor] entered native world=%u serial=%u\n",wi-1,serial_);
        }
        if(guest_){
            guest_->local_world(wi,serial_);
            pump(); // immediately bind after confirmed actual local native scene readiness
            const auto& w=guest_->snapshot();
            const auto me=guest_->peer();
            const bool aligned=guest_fresh()&&w&&w->world==wi&&ensure_own_spawn(sw,po,*w,me);
            const bool eligible=aligned&&guest_->eligible(wi);
            const auto nativeCtrl=(!localMenu_&&(g_grfjoyt&2u))?sample_local_input(sw,serial_):st::Controls{};
            if(trace_){
                const unsigned raw=(std::abs(g_joy.xLeft)>.15?1u:0)|(std::abs(g_joy.yLeft)>.15?2u:0)|(g_joy.grfbtn?4u:0);
                if(raw!=priorRaw_||nativeCtrl!=priorInput_){
                    const auto* pd=NPoEnabled(po)==1?PpodataFromLo(po):nullptr;const auto* pc=pd?pd->ppadctl:nullptr;
                    std::fprintf(stderr,"[Open motor] pad raw=(%.2f,%.2f,%u) game=(%.2f,%.2f,%u) ctrl=(%d,%d,%u) enabled=%d mag=%.2f lock=%u mask=%u trusted-map=%d\n",
                        g_joy.xLeft,g_joy.yLeft,unsigned(g_joy.grfbtn),g_joyps2.x,g_joyps2.y,unsigned(g_joyps2.grfbtn),
                        int(nativeCtrl.x),int(nativeCtrl.z),unsigned(nativeCtrl.buttons),NPoEnabled(po),pc?pc->uJoy:0.,unsigned(g_grfjoyLock),unsigned(g_grfjoyt),int(eligible));
                    priorInput_=nativeCtrl;priorRaw_=raw;
                }
            }
            if(guest_fresh()&&w&&eligible)(void)guest_->observe(wi,nativeCtrl);
            else guest_->reset_capture();
        }
        credit_+=std::min(nativeDt,3.*dt);
        if(credit_+1.e-9<dt)return;
        auto lp=local_pose(po); if(!lp){invalidate();return;}
        auto a=host_?local_spawn(sw,serial_):std::nullopt;
        for(unsigned n=0;n<3&&credit_+1.e-9>=dt;++n){
            credit_=std::max(0.,credit_-dt);
            if(guest_){
                if(guest_fresh()&&(!spawnAlign_||placement_.done())){
                    if(nativeRoots_)(void)guest_->send_native(wi,*lp);
                    (void)guest_->flush(wi);const auto c=priorInput_;
                    correct_rest(sw,po,*guest_->snapshot(),guest_->peer());
                    if(trace_){
                        const auto me=guest_->peer();if(me&&me<st::max_players){const auto& p=guest_->snapshot()->players[me];
                            if(p.pose_ready&&(p.pose.animation!=ownLog_||guest_->snapshot()->tick%60==0)){
                                std::fprintf(stderr,"[Open motor] guest slot=%u tick=%llu ack=%u pose=(%d,%d,%d) cmd=(%d,%d,%u) action=%04x\n",
                                    unsigned(me),static_cast<unsigned long long>(guest_->snapshot()->tick),p.last_sequence,p.pose.x_mm,p.pose.y_mm,p.pose.z_mm,int(c.x),int(c.z),unsigned(c.buttons),unsigned(p.pose.animation));
                            }ownLog_=p.pose_ready?p.pose.animation:0;
                        }
                    }
                }
                continue;
            }
            NativeTerrain terrain(sw,serial_);
            auto place=[&](st::PlayerId id)->std::optional<Anchor>{
                if(!a)return {};
                const auto& state=host_->world().snapshot();
                // Recheck all current occupied slots before each spawn, including slots spawned earlier this tick.
                std::array<V,2*st::max_players> occupied{};std::size_t count=0;occupied[count++]=a->foot;
                for(st::PlayerId other=1;other<st::max_players;other++)if(other!=id){
                    if(auto b=host_->body(other))occupied[count++]=b->foot;
                    if(nativeRoots_){if(auto actual=host_->visual_root(other))occupied[count++]=rootsync::origin(actual->pose)-V{0,0,a->originHeight};}
                }
                const std::span<const V> used{occupied.data(),count};
                if(auto saved=parked_.take(id,state.players[id].generation);saved&&separated_from_all(saved->foot,used)){
                    if(auto safe=grounded_route(terrain,*a,saved->foot);safe&&separated_from_all(safe->foot,used))return safe;
                }
                if((state.tick%2u)!=(id%2u))return {};
                auto seed=spawnPlanner_.next(id,state.players[id].generation,terrain,*a,used);
                if(seed&&(trace_||rootTrace_))std::fprintf(stderr,"[Open motor] host distinct spawn slot=%u hostFoot=(%.2f,%.2f,%.2f) guestFoot=(%.2f,%.2f,%.2f) distance=%.2f full-ground-route\n",
                    unsigned(id),a->foot.x,a->foot.y,a->foot.z,seed->foot.x,seed->foot.y,seed->foot.z,planar_distance(a->foot,seed->foot));
                return seed; // No fallback overlapping the native host, even if there is no safe candidate yet.
            };
            (void)host_->fixed_step(terrain,place,lp);
            const auto& w=host_->world().snapshot();
            for(st::PlayerId i=1;i<st::max_players;++i){
                auto b=host_->body(i);
                if(trace_&&(seen_[i]!=bool(b)||(b&&b->motion!=motionLog_[i])||(w.tick%60==0&&w.players[i].connected))){
                    if(b){const auto& p=w.players[i];std::fprintf(stderr,"[Open motor] host slot=%u tick=%llu ack=%u foot=(%.1f,%.1f,%.1f) grounded=%d motion=%u\n",
                       unsigned(i),static_cast<unsigned long long>(w.tick),p.last_sequence,b->foot.x,b->foot.y,b->foot.z,int(b->grounded),b->motion);}
                    else {
                        std::fprintf(stderr,"[Open motor] host slot=%u no trusted body; spawn=%d (grounded, upright Sly required)\n",unsigned(i),int(bool(a)));
                        const auto f=host_->fault(i);const auto& cp=w.players[i];
                        std::fprintf(stderr,"[Open motor] fault=%u tick=%llu ack=%u held=(%d,%d,%u) from=(%.2f,%.2f,%.2f) delta=(%.2f,%.2f,%.2f) valid=%d embedded=%d ht=%.5f n=(%.2f,%.2f,%.2f) reason=%u owner=%d tag=%d\n",
                            unsigned(f.why),static_cast<unsigned long long>(w.tick),cp.last_sequence,int(cp.held.x),int(cp.held.z),unsigned(cp.held.buttons),
                            f.from.x,f.from.y,f.from.z,f.delta.x,f.delta.y,f.delta.z,int(f.hit.valid),int(f.hit.embedded),f.hit.t,f.hit.normal.x,f.hit.normal.y,f.hit.normal.z,f.hit.reason,f.hit.owner,f.hit.tag);
                        if(a&&w.tick%60==0){
                            auto floor=terrain.cast(a->foot+V{0,0,2},{0,0,-50},Shape{});
                            std::fprintf(stderr,"[Open motor] seed=(%.2f,%.2f,%.2f)+%.2f floor valid=%d hit=%d embedded=%d t=%.3f nz=%.3f\n",
                                a->foot.x,a->foot.y,a->foot.z,a->originHeight,int(floor.valid),int(floor.hit),int(floor.embedded),floor.t,floor.normal.z);
                        }
                    }
                }
                seen_[i]=bool(b);motionLog_[i]=b?b->motion:0;
                bool contactAgreement=!nativeRoots_;
                if(nativeRoots_&&b){
                    const auto actual=host_->visual_root(i);
                    // The claim is never a contact centre. Canonical simulated body remains the only source;
                    // a stale/mismatched native observation WITHDRAWS eligibility rather than moving the capsule.
                    contactAgreement=actual&&actual->pose.animation<=0xA013&&
                        norm(rootsync::origin(actual->pose)-(b->foot+V{0,0,b->originHeight}))<=35.;
                }
                if(b&&contacts_&&allowHostContact&&b->grounded&&contactAgreement){
                    // An inscribed contact sphere; never enlarge to reach a distant object.
                    (void)allowHostContact(sw,serial_,i,float(b->foot.x),float(b->foot.y),float(b->foot.z+b->shape.height*.5),float(b->shape.radius));
                }
            }
        }
    }
    // Rendering input only. Identity belongs to THIS authority socket. Do not mix with presence peer IDs.
    // Includes the native host on a guest; never renders that guest's own native player twice.
    std::size_t peers(SW* sw,std::array<bridge::Marker,st::max_players>& out) const{
        if(!serial_||!live_world(sw,serial_)||!local_sly(sw,serial_)||
           static_cast<std::uint32_t>(g_transition.iwrecCur)+1u!=world_) return 0;
        const auto* s=host_?&host_->world().snapshot():(guest_fresh()?&*guest_->snapshot():nullptr);
        if(!s||s->world!=world_||(guest_&&spawnAlign_&&!placement_.done()))return 0;
        const auto self=render_self();if(!self)return 0;
        std::size_t count=0;
        if(renderedContext_!=s->context){renderedContext_=s->context;renderedRoots_={};}
        for(st::PlayerId i=0;i<st::max_players;++i){
            if(i==*self||!s->players[i].connected||s->players[i].life!=st::Life::alive)continue;
            if(nativeRoots_){
                const auto actual=host_?host_->visual_root(i):guest_->visual_root(i);
                if(!actual)continue; // a stale native actor is unknown, never substitute the independent proxy
                if(auto p=bridge::from_wire(actual->pose)){
                    out[count++]={i,*p};
                    if(rootTrace_&&renderedRoots_[i]!=actual->sample){
                        std::fprintf(stderr,"[Native roots] view role=%s self=%u peer=%u world=%u context=%u gen=%u sample=%llu pose=(%d,%d,%d)\n",
                            host_?"host":"guest",unsigned(*self),unsigned(i),s->world,s->context,actual->generation,
                            static_cast<unsigned long long>(actual->sample),actual->pose.x_mm,actual->pose.y_mm,actual->pose.z_mm);
                        renderedRoots_[i]=actual->sample;
                    }
                }
            }else if(s->players[i].pose_ready&&(!host_||host_->body(i))){
                if(auto p=bridge::from_wire(s->players[i].pose))out[count++]={i,*p};
            }
        }return count;
    }
};
}
