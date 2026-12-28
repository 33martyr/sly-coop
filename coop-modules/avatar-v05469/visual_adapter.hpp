// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Experimental render-only same-hero teammate. No native actor, animation, physics or save writes.
#include "skin.hpp"
#include "native_clip.hpp"
#include "placement_audit.hpp"
#include "game_bridge.hpp"
#include <array>
#include <chrono>
#include <cstdlib>
#include <string_view>
#include <cstdio>
#include <deque>
#include <algorithm>
#include <vector>

// Binds an owned staging list for the synchronous normal rendering call only.
void OpenAvatarSetEntries(const std::vector<SCENEGLOBSET>* entries);

namespace slycoop::avatar05469 {
class VisualStage {
    using Clock = std::chrono::steady_clock;
    using Part = std::pair<RigKey, SkinFrame>;
    using Frame = std::vector<Part>;
    constexpr static std::size_t per_motion=12, max_parts=32;
    std::array<std::deque<Frame>, 5> library_{};
    std::vector<SCENEGLOBSET> entries_;
    std::uint32_t serial_=0;
    const LO* observer_=nullptr; // compared, never dereferenced outside capture; paired with epoch
    Hero hero_=Hero::sly;
    Clock::time_point last_capture_{}, last_report_{};
    int last_peer_=-1;
    Motion last_motion_=Motion::idle;
    Clock::time_point phase_{};
    bool was_visible_=false;
    Clock::time_point last_clip_report_{},last_audit_report_{};
    bool audit_enabled_=[] {
        const auto* v=std::getenv("S2COOP_AVATAR_AUDIT");
        return v && std::string_view(v)=="1";
    }();
    bool probe_done_=false;
    bool probe_enabled_=[] {
        const auto* v=std::getenv("S2COOP_CLIP_PROBE");
        return v && std::string_view(v)=="1";
    }();
    bool native_clip_=[] {
        const auto* v=std::getenv("S2COOP_NATIVE_CLIP");
        return v && std::string_view(v)=="1";
    }();
    bool enabled_=[] {
        const auto* v=std::getenv("S2COOP_AVATAR");
        return v && std::string_view(v)=="1";
    }();
    static bool is_part_of(const ALO* part, const LO* root) {
        // Only existing scene entries under the player's tree. Accessory/gear is allowed;
        // never include another actor, a projectile or a physics object's unrelated attached tree.
        if (!part || part->fRemoved) return false;
        if (part==root) return true;
        if (part->Cid()!=S3CID(0x30) && part->Cid()!=S3CID(0x31) && part->Cid()!=S3CID(0x32)) return false;
        for (const LO* p=part->paloParent; p; p=p->paloParent) {
            if (p==root) return true;
            if (p->Cid()!=S3CID(0x30) && p->Cid()!=S3CID(0x31) && p->Cid()!=S3CID(0x32)) return false;
        }
        return false;
    }
    void reset(std::uint32_t serial, const LO* observer, Hero hero) {
        for (auto& motion : library_) motion.clear();
        entries_.clear();
        serial_=serial; observer_=observer; hero_=hero;
        last_capture_={}; last_peer_=-1; was_visible_=false;
        last_report_={};last_clip_report_={};last_audit_report_={};probe_done_=false;
    }
    void hide() {
        entries_.clear();
        if (was_visible_) std::fprintf(stderr,"[Avatar stage] hidden (no valid matching-world pose)\n");
        was_visible_=false; last_peer_=-1;
    }
public:
    void update(SW* world, const SCENE& scene, const std::vector<ALO*>& alos,
                const std::array<slycoop::bridge::Marker,slycoop::state::max_players>& markers, std::size_t n,unsigned self=255u) {
        if (!enabled_) return;
        entries_.clear();
        if (!world || g_transition.fPending || n>markers.size() ||
            (native_clip_ && (g_transition.fWipeReq || g_transition.wipes!=WIPES_Idle))) {
            reset(0,nullptr,Hero::sly); return;
        }
        LO* player=PloPoCurrent(world);
        auto sample=observe_local(player);
        auto action=sample ? read_action(sample->animation) : std::nullopt;
        if (!action || action->hero!=Hero::sly) { // this stage supports Sly only
            reset(world->serial,nullptr,Hero::sly); return;
        }
        if (serial_!=world->serial || observer_!=player || hero_!=action->hero)
            reset(world->serial,player,action->hero);
        const auto now=Clock::now();
        if (now-last_capture_>=std::chrono::milliseconds(80)) {
            const Root origin{PosLoWorld(player),sample->yaw};
            Frame captured;
            bool skinned=false;
            for (std::size_t i=0;i<scene.aglobset.size() && i<alos.size() && i<=65535 && captured.size()<max_parts;++i) {
                if (!is_part_of(alos[i],player)) continue;
                const auto& src=scene.aglobset[i];
                if (std::none_of(src.afVisible.begin(),src.afVisible.end(),[](auto n){return n!=0;})) continue;
                const RigKey key{serial_,hero_,static_cast<std::uint16_t>(i)};
                if (auto part=SkinFrame::capture(key,origin,src)) {
                    for (const auto& pal : src.aamatBone) if (!pal.empty()) skinned=true;
                    captured.emplace_back(key,std::move(*part));
                }
            }
            if (skinned && !captured.empty()) {
                // Optional LOCAL diagnostic only: evaluate falling/rising palettes and discard them.
                // This does not inject inputs, move a peer, change the normal visual or serve gameplay.
                if (probe_enabled_ && !probe_done_) {
                    probe_done_=true;
                    for (Motion m : {Motion::rise,Motion::fall}) for (double t : {0.0,0.2,0.4}) {
                        NativeClipFrame probe(player,origin,origin,m,t,true);
                        for (const auto& part:captured) if (auto item=part.second.place(part.first,origin)) {
                            const auto k=part.first.part;
                            if (k<alos.size() && k<scene.aglobset.size() &&
                                is_part_of(alos[k],player) && scene.aglobset[k].pglobset==item->pglobset)
                                probe.apply(alos[k],scene.aglobset[k],*item);
                        }
                        probe.log("Avatar clip probe");
                    }
                }
                auto& q=library_[static_cast<unsigned>(action->motion)-1];
                if (q.size()>=per_motion) q.pop_front();
                q.push_back(std::move(captured)); last_capture_=now;
            }
        }
        std::array<bool,slycoop::state::max_players> seen_slots{};
        for (std::size_t i=0;i<n;++i) {
            const auto& m=markers[i];
            const unsigned id=unsigned(m.peer);
            if(id>=seen_slots.size() || id==self || seen_slots[id]) continue;
            seen_slots[id]=true;
            const auto motion=read_action(m.pose.animation);
            if (!motion || motion->hero!=hero_ || !std::isfinite(m.pose.x) || !std::isfinite(m.pose.y) ||
                !std::isfinite(m.pose.z) || !std::isfinite(m.pose.yaw_radians)) continue;
            const Root target{{float(m.pose.x),float(m.pose.y),float(m.pose.z)},float(m.pose.yaw_radians)};
            if (glm::length(target.origin-PosLoWorld(player))>100000.f) continue;
            // Each accepted action has its own playback phase; never invoke network-selected engine clips.
            // If no matching locally observed pose, use the idle cache or a single safe observed frame.
            const bool new_motion=last_peer_!=m.peer || last_motion_!=motion->motion;
            if (new_motion) {
                last_peer_=m.peer; last_motion_=motion->motion; phase_=now;
            }
            auto* q=&library_[static_cast<unsigned>(motion->motion)-1];
            const bool exact=!q->empty();
            if (q->empty()) q=&library_[0];
            if (q->empty()) {
                auto f=std::find_if(library_.begin(),library_.end(),[](const auto& a){return !a.empty();});
                if (f==library_.end()) continue;
                q=&*f;
            }
            const auto ticks=std::chrono::duration_cast<std::chrono::milliseconds>(now-phase_).count()/80;
            const std::size_t j=exact ? static_cast<std::size_t>(ticks)%q->size():0;
            const Frame& chosen=(*q)[j];
            const Root local{PosLoWorld(player),sample->yaw};
            const double age=std::chrono::duration<double>(now-phase_).count();
            const bool report_audit=audit_enabled_ && (new_motion || now-last_audit_report_>=std::chrono::milliseconds(500));
            // Same yaw and phase; change ONLY the origin. A correctly relocated palette must
            // differ from the reference by exactly target-local translation, for every matrix.
            const Root reference{local.origin,target.yaw};
            PlacementAudit audit;
            std::optional<NativeClipFrame> clip, audit_clip;
            if (native_clip_) {
                clip.emplace(player,local,target,motion->motion,age,new_motion || now-last_clip_report_>=std::chrono::milliseconds(250));
                if(report_audit) audit_clip.emplace(player,local,reference,motion->motion,age,false);
            }
            for (const auto& part : chosen) if (auto item=part.second.place(part.first,target)) {
                const auto k=part.first.part;
                // A cached scene index must still refer to the current local rig, not a recycled
                // scene slot or a removed model. Re-capture on the next sample if it does not.
                if (k>=alos.size() || k>=scene.aglobset.size() || !is_part_of(alos[k],player) ||
                    scene.aglobset[k].pglobset!=item->pglobset) continue;
                if (clip) clip->apply(alos[k],scene.aglobset[k],*item);
                if(report_audit) {
                    if(auto comparison=part.second.place(part.first,reference)) {
                        if(audit_clip) audit_clip->apply(alos[k],scene.aglobset[k],*comparison);
                        audit.compare(*item,*comparison,target.origin-local.origin);
                    } else ++audit.mismatches;
                }
                entries_.push_back(std::move(*item));
            }
            if(report_audit) {
                const auto d=target.origin-local.origin;
                const auto* role=std::getenv("S2COOP_ROLE");
                std::fprintf(stderr,"[Avatar position audit] role=%s self=%u peer=%u world=%u local=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f) delta=(%.2f,%.2f,%.2f) planar=%.2f groups=%zu matrices=%zu bones=%zu maxError=%.6f mismatch=%zu action=%u\n",
                  role?role:"?",self,id,serial_,local.origin.x,local.origin.y,local.origin.z,
                  target.origin.x,target.origin.y,target.origin.z,d.x,d.y,d.z,std::hypot(d.x,d.y),entries_.size(),
                  audit.rigid,audit.bones,audit.max_error,audit.mismatches,unsigned(motion->motion));
                last_audit_report_=now;
            }
            if (clip && (new_motion || now-last_clip_report_>=std::chrono::milliseconds(250))) {
                clip->log();last_clip_report_=now;
            }
            if (entries_.empty()) continue;
            if (!was_visible_ || now-last_report_>=std::chrono::seconds(2)) {
                std::size_t palettes=0;
                for (const auto& part : entries_) for (const auto& pal:part.aamatBone) palettes+=!pal.empty();
                std::fprintf(stderr,"[Avatar stage] peer=%u world=%u parts=%zu palettes=%zu target=(%.1f,%.1f,%.1f) yaw=%.2f action=%u observed_frames=%zu\n",
                             unsigned(m.peer),serial_,entries_.size(),palettes,target.origin.x,target.origin.y,target.origin.z,
                             target.yaw,unsigned(motion->motion),exact?q->size():0);
                last_report_=now;
            }
            was_visible_=true;
            return; // deliberately single remote avatar in this first experiment
        }
        hide();
    }
    class ScopedDraw {
    public:
        explicit ScopedDraw(const VisualStage& s) { OpenAvatarSetEntries(s.entries_.empty()?nullptr:&s.entries_); }
        ~ScopedDraw(){OpenAvatarSetEntries(nullptr);}
        ScopedDraw(const ScopedDraw&)=delete;
        ScopedDraw& operator=(const ScopedDraw&)=delete;
    };
};
} // namespace slycoop::avatar05469
