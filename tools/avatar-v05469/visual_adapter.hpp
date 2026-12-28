#pragma once
// Experimental render-only same-hero teammate. No native actor, animation, physics or save writes.
#include "skin.hpp"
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
    bool enabled_=[] {
        const auto* v=std::getenv("S2COOP_AVATAR");
        return v && std::string_view(v)=="1";
    }();
    static bool is_part_of(const ALO* part, const LO* root) {
        // Only existing scene entries under the player's tree. Accessory/gear is allowed;
        // never include another actor, a projectile or a physics object's unrelated attached tree.
        if (!part || part->fRemoved) return false;
        if (part==root) return true;
        if (part->Cid()!=0x30 && part->Cid()!=0x31 && part->Cid()!=0x32) return false;
        for (const LO* p=part->paloParent; p; p=p->paloParent) {
            if (p==root) return true;
            if (p->Cid()!=0x30 && p->Cid()!=0x31 && p->Cid()!=0x32) return false;
        }
        return false;
    }
    void reset(std::uint32_t serial, const LO* observer, Hero hero) {
        for (auto& motion : library_) motion.clear();
        entries_.clear();
        serial_=serial; observer_=observer; hero_=hero;
        last_capture_={}; last_peer_=-1; was_visible_=false;
        last_report_={};
    }
    void hide() {
        entries_.clear();
        if (was_visible_) std::fprintf(stderr,"[Avatar stage] hidden (no valid matching-world pose)\n");
        was_visible_=false; last_peer_=-1;
    }
public:
    void update(SW* world, const SCENE& scene, const std::vector<ALO*>& alos,
                const slycoop::bridge::PresenceRoom* room) {
        if (!enabled_) return;
        entries_.clear();
        if (!room || !world || g_transition.fPending) { reset(0,nullptr,Hero::sly); return; }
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
                auto& q=library_[static_cast<unsigned>(action->motion)-1];
                if (q.size()>=per_motion) q.pop_front();
                q.push_back(std::move(captured)); last_capture_=now;
            }
        }
        std::array<slycoop::bridge::Marker,slycoop::state::max_players> markers{};
        const auto n=room->markers(markers,now);
        for (std::size_t i=0;i<n;++i) {
            const auto& m=markers[i];
            const auto motion=read_action(m.pose.animation);
            if (!motion || motion->hero!=hero_ || !std::isfinite(m.pose.x) || !std::isfinite(m.pose.y) ||
                !std::isfinite(m.pose.z) || !std::isfinite(m.pose.yaw_radians)) continue;
            const Root target{{float(m.pose.x),float(m.pose.y),float(m.pose.z)},float(m.pose.yaw_radians)};
            if (glm::length(target.origin-PosLoWorld(player))>100000.f) continue;
            // Each accepted action has its own playback phase; never invoke network-selected engine clips.
            // If no matching locally observed pose, use the idle cache or a single safe observed frame.
            if (last_peer_!=m.peer || last_motion_!=motion->motion) {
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
            for (const auto& part : chosen) if (auto item=part.second.place(part.first,target))
                entries_.push_back(std::move(*item));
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
