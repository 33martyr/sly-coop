// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original authority for party/job lifecycle; no engine pointers, sockets, save writes,
// or remotely executable commands. Wire-facing use is through the existing SessionBus.
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <algorithm>
#include <span>
#include <vector>

namespace slycoop::life05469 {
using U32=std::uint32_t;using U64=std::uint64_t;
inline constexpr unsigned slots=8,no_slot=255,down_ticks=450,hold_ticks=90,hold_lease=15;
enum class Stage:std::uint8_t {lobby,free_roam,job,completed,abandoned,restarting};
enum class Life:std::uint8_t {waiting,alive,down,spectating};
enum Pause:std::uint8_t {running=0,transition=1,cutscene=2,hard_ui=4};
struct Scope{U64 session{};U32 world{},world_epoch{};bool operator==(const Scope&)const=default;};
struct Identity{U64 session{};std::uint8_t slot=255;U32 generation{},world_epoch{};};
template<class BusIdentity> Identity from_bus(const BusIdentity& b){return {b.session,b.slot,b.generation,b.world_epoch};}
inline bool valid(Scope s){return s.session&&s.world&&s.world_epoch;}
struct Spot{std::int32_t x{},y{},z{};bool operator==(const Spot&)const=default;};
inline bool near(Spot a,Spot b){
    auto d=[](std::int32_t p,std::int32_t q){return std::int64_t(p)-std::int64_t(q);};
    auto x=d(a.x,b.x),y=d(a.y,b.y),z=d(a.z,b.z);constexpr std::int64_t r=2000;
    if(x < -r||x > r||y < -r||y > r||z < -r||z > r)return false;
    return x*x+y*y+z*z<=r*r;
}
struct Member{
    U32 generation{};bool connected{},pose_ready{},local_menu{};
    Life life{Life::waiting};std::uint8_t health{};Spot pose{};
    std::uint16_t down_left{};std::uint8_t helper_target=no_slot;
    U32 target_generation{};std::uint16_t held_ticks{};U64 last_input{},last_hold_tick{},revive_ticket{};
};
struct View{
    Scope scope{};U64 revision{},clock_ticks{};U32 mission_epoch{};
    Stage stage{Stage::lobby};std::uint8_t paused=transition;
    U32 episode{},job{},task{},checkpoint{},checkpoint_point{},checkpoint_key{};
    std::array<Member,slots> members{};
};
struct NativeFrame{
    U32 serial{},world{},episode{},job{},task{},checkpoint{},checkpoint_point{},checkpoint_key{};
    bool transition_busy{},cutscene_busy{},hard_pause{},local_menu{},hero_ready{},started{},complete{},abandon{},restart_confirmed{};
    // complete/abandon are trusted native job outcome events, not inferred from a missing pointer.
};
enum class LoadNotice {none,waiting,new_load,inconsistent};
// Engine-local load observer: reports a confirmed serial change, never selects bus epochs.
class NativeLoadObserver{
    U32 loaded_serial_{},loaded_world_{},candidate_serial_{},candidate_world_{};unsigned steady_{};
public:
    LoadNotice observe(const NativeFrame& n){
        if(!n.serial||!n.world||n.transition_busy){steady_=0;return LoadNotice::waiting;}
        if(loaded_serial_&&(n.serial<loaded_serial_||(n.serial==loaded_serial_&&n.world!=loaded_world_)))return LoadNotice::inconsistent;
        if(n.serial==loaded_serial_&&n.world==loaded_world_)return LoadNotice::none;
        if(n.serial!=candidate_serial_||n.world!=candidate_world_){candidate_serial_=n.serial;candidate_world_=n.world;steady_=1;return LoadNotice::waiting;}
        if(steady_++!=1)return LoadNotice::waiting;
        loaded_serial_=n.serial;loaded_world_=n.world;return LoadNotice::new_load;
    }
    U32 serial()const{return loaded_serial_;}
    U32 world()const{return loaded_world_;}
};
// A menu/control lock must not synthesize a press on release. Block while UI
// owns input and until one physically neutral frame AFTER it closes.
class ReleaseFence{
    bool pending_{};
public:
    bool allow(bool input_owned_by_ui,bool physical_neutral){
        if(input_owned_by_ui){pending_=true;return false;}
        if(pending_){if(physical_neutral)pending_=false;return false;}
        return true;
    }
    void require_release(){pending_=true;}
    void new_world(){pending_=false;}
};
struct HoldIntent {U32 mission_epoch{};std::uint8_t target=no_slot;U32 target_gen{};bool down{};};
struct RestartRequest{Scope scope{};U32 mission_epoch{},serial{},job{},checkpoint{},checkpoint_point{},checkpoint_key{};U64 token{};};
struct ReviveRequest{Scope scope{};U32 mission_epoch{},slot{},generation{};U64 token{};};
enum class Result{ok,blocked,stale,out_of_range,invalid};

class Authority {
    View s_{}; U32 serial_{};U64 token_=0;bool armed_=false,exhausted_=false;
    std::optional<RestartRequest> restart_;
    bool restart_taken_=false;
    void change(){if(s_.revision<UINT64_MAX)++s_.revision;else exhausted_=true;}
    bool next_mission(){if(s_.mission_epoch==UINT32_MAX){exhausted_=true;return false;}++s_.mission_epoch;for(auto& p:s_.members)p.last_input=0;return true;}
    void clear_hold(Member& p){p.helper_target=no_slot;p.target_generation=0;p.held_ticks=0;p.last_hold_tick=0;}
    void clear_holds(){for(auto& p:s_.members)clear_hold(p);}
    void clear_target(unsigned target){for(auto& p:s_.members)if(p.helper_target==target)clear_hold(p);}
    void reset_spawn(Member& p){p.pose_ready=false;p.pose={};p.life=Life::waiting;p.health=0;p.down_left=0;p.revive_ticket=0;p.local_menu=false;clear_hold(p);}
    void invalidate_poses(){for(auto& p:s_.members){p.pose_ready=false;p.pose={};p.revive_ticket=0;clear_hold(p);}}
    bool same(Identity i)const{return !exhausted_&&valid(s_.scope)&&i.session==s_.scope.session&&i.world_epoch==s_.scope.world_epoch&&i.slot<slots&&i.generation&&s_.members[i.slot].connected&&s_.members[i.slot].generation==i.generation;}
    bool playable()const{return !exhausted_&&valid(s_.scope)&&s_.paused==running&&(s_.stage==Stage::free_roam||s_.stage==Stage::job||s_.stage==Stage::completed||s_.stage==Stage::abandoned);}
    bool eligible(unsigned a,unsigned b)const{
        if(a>=slots||b>=slots||a==b||s_.stage!=Stage::job)return false;
        const auto& p=s_.members[a];const auto& q=s_.members[b];
        return p.connected&&q.connected&&p.life==Life::alive&&q.life==Life::down&&p.pose_ready&&q.pose_ready&&!p.local_menu&&!q.revive_ticket&&near(p.pose,q.pose);
    }
    void check_wipe(){
        if(s_.stage!=Stage::job||!armed_||s_.paused!=running)return;
        if(std::any_of(s_.members.begin(),s_.members.end(),[](const Member& p){return p.connected&&p.life==Life::alive;}))return;
        if(!next_mission()||token_==UINT64_MAX){exhausted_=true;return;}
        s_.stage=Stage::restarting;clear_holds();invalidate_poses();
        restart_=RestartRequest{s_.scope,s_.mission_epoch,serial_,s_.job,s_.checkpoint,s_.checkpoint_point,s_.checkpoint_key,++token_};
        restart_taken_=false;change();
    }
    bool transition_job(U32 job,U32 task,U32 chk,Stage stage){
        if(!next_mission())return false;
        s_.job=job;s_.task=task;s_.checkpoint=chk;s_.stage=stage;armed_=false;
        // A new/ended job is a native checkpoint boundary: await actual safe spawn.
        for(auto& p:s_.members)if(p.connected)reset_spawn(p);
        restart_.reset();restart_taken_=false;change();return true;
    }
public:
    const View& view()const{return s_;}
    bool exhausted()const{return exhausted_;}
    // Called after SessionBus host publishes a confirmed actual map load/reload. Local
    // serial is never used as a peer ID. On a normal door retain life, discard old poses.
    bool bind_world(Scope scope,const NativeFrame& n){
        if(exhausted_||!valid(scope)||n.transition_busy||n.world!=scope.world||!n.serial)return false;
        if(valid(s_.scope)){
            if(scope.session!=s_.scope.session||scope.world_epoch<s_.scope.world_epoch)return false;
            if(scope.world_epoch==s_.scope.world_epoch)return scope==s_.scope&&n.serial==serial_;
            if(n.serial==serial_)return false; // no independent epoch bump for menu/task
        }
        const bool keep_job=s_.stage==Stage::job&&s_.job&&s_.job==n.job;
        const bool resuming_restart=s_.stage==Stage::restarting&&restart_&&restart_taken_;
        s_.scope=scope;serial_=n.serial;s_.episode=n.episode;for(auto& p:s_.members)p.last_input=0;
        s_.paused=(n.cutscene_busy?cutscene:0)|(n.hard_pause?hard_ui:0);
        invalidate_poses();
        if(resuming_restart){
            s_.checkpoint_point=n.checkpoint_point;s_.checkpoint_key=n.checkpoint_key;
            if(!n.job||n.job!=restart_->job){exhausted_=true;return false;}
            return transition_job(n.job,n.task,n.checkpoint,Stage::job);
        }
        if(s_.stage==Stage::restarting){exhausted_=true;return false;} // unexpected external transition
        if(keep_job&&n.restart_confirmed){s_.checkpoint_point=n.checkpoint_point;s_.checkpoint_key=n.checkpoint_key;return transition_job(n.job,n.task,n.checkpoint,Stage::job);}
        if(keep_job){s_.task=n.task;if(s_.checkpoint!=n.checkpoint||s_.checkpoint_point!=n.checkpoint_point||s_.checkpoint_key!=n.checkpoint_key){if(!next_mission())return false;s_.checkpoint=n.checkpoint;}s_.checkpoint_point=n.checkpoint_point;s_.checkpoint_key=n.checkpoint_key;for(auto& p:s_.members)if(p.life==Life::down){p.life=Life::spectating;p.down_left=0;}change();return true;}
        if(!valid(scope))return false;
        s_.checkpoint_point=n.checkpoint_point;s_.checkpoint_key=n.checkpoint_key;return transition_job(n.job,n.task,n.checkpoint,n.job?Stage::job:Stage::free_roam);
    }
    // Native observation for CURRENT verified world only. Missing job while a
    // load/wipe is in flight never marks success. A changed objective is revision,
    // a changed checkpoint/job/outcome is mission epoch; world epoch stays stable.
    bool observe(const NativeFrame& n){
        if(exhausted_||!valid(s_.scope))return false;
        if(n.serial!=serial_||n.world!=s_.scope.world||n.episode!=s_.episode||n.transition_busy){set_pause(transition);return false;}
        set_pause((n.cutscene_busy?cutscene:0)|(n.hard_pause?hard_ui:0));
        s_.episode=n.episode;
        if(s_.stage==Stage::restarting)return true; // await a verified native restart acknowledgement
        if(n.complete&&s_.stage==Stage::job&&n.job==s_.job)return transition_job(s_.job,n.task,n.checkpoint,Stage::completed);
        if(n.abandon&&s_.stage==Stage::job&&n.job==s_.job)return transition_job(s_.job,n.task,n.checkpoint,Stage::abandoned);
        if(s_.stage==Stage::job&&!n.job){
            // A job pointer disappearing is not success. Unknown ending blocks
            // progression pending authoritative native outcome/transition.
            set_pause(transition);return false;
        }
        if(n.job&&(s_.job!=n.job||(n.started&&s_.stage!=Stage::job))){s_.checkpoint_point=n.checkpoint_point;s_.checkpoint_key=n.checkpoint_key;return transition_job(n.job,n.task,n.checkpoint,Stage::job);}
        if((s_.stage==Stage::completed||s_.stage==Stage::abandoned)&&!n.job)return transition_job(0,0,n.checkpoint,Stage::free_roam);
        if(s_.stage==Stage::job){
            if(n.checkpoint!=s_.checkpoint||n.checkpoint_point!=s_.checkpoint_point||n.checkpoint_key!=s_.checkpoint_key){if(!next_mission())return false;s_.checkpoint=n.checkpoint;s_.checkpoint_point=n.checkpoint_point;s_.checkpoint_key=n.checkpoint_key;clear_holds();for(auto& p:s_.members)p.revive_ticket=0;change();}
            if(n.task!=s_.task){s_.task=n.task;change();}
        }
        check_wipe();return !exhausted_;
    }
    void set_pause(std::uint8_t flags){
        if(flags&~std::uint8_t(transition|cutscene|hard_ui))flags=transition;
        if(s_.paused==flags)return;
        s_.paused=flags;clear_holds();if(flags)for(auto& p:s_.members)p.revive_ticket=0;change(); // fresh physical hold required after any cutscene/freeze
    }
    // Admission/disconnect from SessionBus lifecycle ONLY. An admitted late
    // guest is waiting for safe host-side spawn, not a way to cancel a wipe.
    bool join(Identity i){
        if(exhausted_||!valid(s_.scope)||i.slot>=slots||!i.generation||i.session!=s_.scope.session||i.world_epoch!=s_.scope.world_epoch)return false;
        auto& p=s_.members[i.slot];if(p.connected||i.generation<=p.generation)return false;
        p=Member{};p.generation=i.generation;p.connected=true;change();return true;
    }
    bool leave(Identity i){
        if(!same(i))return false;
        auto& p=s_.members[i.slot];p=Member{};p.generation=i.generation;clear_target(i.slot);change();check_wipe();return true;
    }
    bool local_menu(Identity i,bool open){
        if(!same(i))return false;
        auto& p=s_.members[i.slot];if(p.local_menu!=open){p.local_menu=open;clear_hold(p);change();}return true;
    }
    // Trusted engine/motor spawn. Existing downed/spectator cannot respawn at a
    // door or by resending input; only actual checkpoint or free-roam reset.
    bool spawn(Identity i,Spot pos,unsigned native_health=100){
        if(!same(i)||!playable())return false;
        if(!native_health||native_health>100)return false;
        auto& p=s_.members[i.slot];if(p.life!=Life::waiting&&p.life!=Life::alive)return false;
        if(p.life==Life::waiting){p.health=static_cast<std::uint8_t>(native_health);p.life=Life::alive;}
        p.pose=pos;p.pose_ready=true;armed_|=s_.stage==Stage::job;change();return true;
    }
    bool pose(Identity i,Spot p){
        if(!same(i)||!playable())return false;
        auto& x=s_.members[i.slot];
        if(x.life!=Life::alive||!x.pose_ready)return false;
        x.pose=p;change();return true;
    }
    bool can_drive(Identity i)const{return same(i)&&playable()&&s_.members[i.slot].life==Life::alive&&s_.members[i.slot].pose_ready&&!s_.members[i.slot].local_menu;}
    bool can_simulate_body(Identity i)const{return same(i)&&playable()&&s_.members[i.slot].life==Life::alive&&s_.members[i.slot].pose_ready;}
    // Trusted HOST physics/damage result only, never a request from a guest.
    bool damage(Identity i,unsigned amount){
        if(!same(i)||!playable()||!amount||amount>100)return false;
        auto& p=s_.members[i.slot];if(p.life!=Life::alive||!p.pose_ready)return false;
        if(amount<p.health){p.health=static_cast<std::uint8_t>(p.health-amount);clear_hold(p);change();return true;}
        p.health=0;clear_hold(p);p.local_menu=false;p.revive_ticket=0;
        if(s_.stage==Stage::job){p.life=Life::down;p.down_left=down_ticks;}
        else{p.life=Life::spectating;p.down_left=0;}
        clear_target(i.slot);change();check_wipe();return true;
    }
    // Only the native engine confirms respawn after free-roam death.
    bool free_respawn(Identity i,Spot pose){
        if(!same(i)||!playable()||s_.stage==Stage::job||s_.members[i.slot].life!=Life::spectating)return false;
        reset_spawn(s_.members[i.slot]);return spawn(i,pose);
    }
    Result menu_intent(Identity sender,U32 world,U64 sequence,U32 mission_epoch,bool open){
        if(!same(sender)||world!=s_.scope.world||mission_epoch!=s_.mission_epoch||!sequence)return Result::stale;
        auto& p=s_.members[sender.slot];if(sequence<=p.last_input)return Result::stale;
        p.last_input=sequence;local_menu(sender,open);change();return Result::ok;
    }
    Result intent(Identity sender,U32 world,U64 sequence,const HoldIntent& r){
        if(!same(sender)||world!=s_.scope.world||r.mission_epoch!=s_.mission_epoch||!sequence)return Result::stale;
        auto& p=s_.members[sender.slot];if(sequence<=p.last_input)return Result::stale;p.last_input=sequence;
        if(!r.down){if(r.target!=no_slot||r.target_gen)return Result::invalid;clear_hold(p);change();return Result::ok;}
        if(!playable()||!can_drive(sender)||r.target==sender.slot||r.target>=slots)return Result::blocked;
        if(s_.members[r.target].generation!=r.target_gen||!r.target_gen)return Result::stale;
        if(!eligible(sender.slot,r.target)){clear_hold(p);change();return Result::out_of_range;}
        if(p.helper_target!=r.target||p.target_generation!=r.target_gen){clear_hold(p);p.helper_target=r.target;p.target_generation=r.target_gen;}
        p.last_hold_tick=s_.clock_ticks;change();return Result::ok;
    }
    // Exactly one host simulation tick (30 Hz), not renderer/UI/network clock.
    // No advancement while loading, cutscene or an actual authoritative hard pause.
    void tick(){
        if(!playable()||s_.stage!=Stage::job)return;
        if(s_.clock_ticks==UINT64_MAX){exhausted_=true;return;}
        ++s_.clock_ticks;
        for(unsigned a=0;a<slots;++a){
            auto& p=s_.members[a];if(p.helper_target==no_slot)continue;unsigned b=p.helper_target;
            if(!eligible(a,b)||p.target_generation!=s_.members[b].generation||s_.clock_ticks-p.last_hold_tick>hold_lease){clear_hold(p);continue;}
            if(++p.held_ticks>=hold_ticks){
                if(token_==UINT64_MAX){exhausted_=true;return;}
                auto& q=s_.members[b];q.revive_ticket=++token_;clear_target(b);
            }
        }
        for(unsigned i=0;i<slots;++i){auto& p=s_.members[i];if(p.life!=Life::down)continue;
            if(!p.down_left||--p.down_left==0){p.life=Life::spectating;p.revive_ticket=0;clear_target(i);}
        }
        check_wipe();change();
    }
    std::optional<ReviveRequest> revive(unsigned slot)const{
        if(!playable()||slot>=slots)return {};
        const auto& p=s_.members[slot];if(!p.connected||p.life!=Life::down||!p.revive_ticket)return {};
        return ReviveRequest{s_.scope,s_.mission_epoch,slot,p.generation,p.revive_ticket};
    }
    // Host-only acknowledgement AFTER the engine actually restored the correct
    // instance. A 3s hold requests revival; it does not pretend the actor revived.
    bool confirm_revive(const ReviveRequest& r,Spot actual,unsigned native_health=50){
        if(!playable()||r.scope!=s_.scope||r.mission_epoch!=s_.mission_epoch||r.slot>=slots||!native_health||native_health>100)return false;
        auto& p=s_.members[r.slot];if(!r.token||p.revive_ticket!=r.token||p.generation!=r.generation||!p.connected||p.life!=Life::down)return false;
        p.life=Life::alive;p.health=static_cast<std::uint8_t>(native_health);p.down_left=0;p.revive_ticket=0;p.pose_ready=true;p.pose=actual;clear_target(r.slot);armed_=true;change();return true;
    }
    std::optional<RestartRequest> take_restart(const NativeFrame& n){
        if(exhausted_||!restart_||restart_taken_||s_.stage!=Stage::restarting||s_.paused!=running||n.transition_busy||n.cutscene_busy||n.hard_pause||n.local_menu
           ||n.serial!=restart_->serial||n.world!=restart_->scope.world||n.job!=restart_->job||n.checkpoint!=restart_->checkpoint||n.checkpoint_point!=restart_->checkpoint_point||n.checkpoint_key!=restart_->checkpoint_key)return {};
        restart_taken_=true;return restart_;
    }
    // Only allowed for a host-native checkpoint event that did not reload SW.
    // A real reload instead comes through bind_world() with the next bus epoch.
    bool confirm_same_world_restart(const RestartRequest& t,const NativeFrame& n){
        if(exhausted_||!restart_||!restart_taken_||t.token!=restart_->token||t.scope!=restart_->scope||
           t.mission_epoch!=restart_->mission_epoch||!n.restart_confirmed||n.transition_busy||n.serial!=serial_||n.world!=s_.scope.world||n.job!=s_.job)return false;
        return transition_job(n.job,n.task,n.checkpoint,Stage::job);
    }
};
} // namespace slycoop::life05469
