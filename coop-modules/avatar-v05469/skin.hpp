// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original, opt-in renderer staging for v0.5.469. This header registers no engine hooks.
#include "motion.hpp"
#include "scene.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace slycoop::avatar05469 {
struct Root { glm::vec3 origin; float yaw; }; // Z up; translation and heading ONLY
struct RigKey { std::uint32_t world_serial; Hero hero; std::uint16_t part; };
constexpr bool operator==(RigKey a, RigKey b) {
    return a.world_serial == b.world_serial && a.hero == b.hero && a.part == b.part;
}
namespace detail {
inline bool finite3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline bool finite4x4(const glm::mat4& m) {
    for (int c=0;c<4;++c) for (int r=0;r<4;++r)
        if (!std::isfinite(m[c][r])) return false;
    return true;
}
inline std::optional<glm::mat4> basis(Root r) {
    if (!finite3(r.origin) || !std::isfinite(r.yaw)) return {};
    glm::mat4 m(1.0f);
    const float c=std::cos(r.yaw), s=std::sin(r.yaw);
    m[0]=glm::vec4(c,s,0,0); m[1]=glm::vec4(-s,c,0,0); m[3]=glm::vec4(r.origin,1);
    return m;
}
} // namespace detail

// Holds only resolved root-relative matrices and visibility, not ALO/XF/GPU pointers.
// A weak, local geometry identity deliberately expires on unload. Never serialize this class.
class SkinFrame {
    RigKey key_{};
    std::weak_ptr<GLOBSET> geometry_;
    std::vector<glm::mat4> groups_;
    std::vector<std::vector<glm::mat4>> palettes_;
    std::vector<std::uint8_t> visible_;
    bool has_bounds_=false, has_light_=false;
    glm::vec3 local_center_{}, local_light_{};
    float radius_=0, mrd_=0;
public:
    // src is ONE evaluated native hero part for the requested LOCAL motion/phase. Use its pre-cull
    // group visibility, not afVisible after the camera-selection pass. No global scene registration.
    static std::optional<SkinFrame> capture(RigKey key, Root at, const SCENEGLOBSET& src) {
        constexpr std::size_t max_groups=512, max_bones_per_group=256, max_total_bones=8192;
        const auto world=detail::basis(at);
        const auto count=src.amatGlob.size();
        if (!world || !src.pglobset || !src.fTransform || count==0 || count>max_groups ||
            src.pglobset->aglob.size()!=count || src.afVisible.size()!=count ||
            src.aamatBone.size()>count || src.irtgt!=-1 || src.fForeground) return {};
        if ((src.fBounds && (!detail::finite3(src.posBounds) || !std::isfinite(src.sBoundsRadius) ||
             src.sBoundsRadius<0 || !std::isfinite(src.sMRD) || src.sMRD<0)) ||
            (src.fPosLight && !detail::finite3(src.posLight))) return {};
        const auto inverse=glm::inverse(*world);
        if (!detail::finite4x4(inverse)) return {};
        SkinFrame dst;
        dst.key_=key; dst.geometry_=src.pglobset; dst.visible_=src.afVisible;
        dst.groups_.reserve(count); dst.palettes_.resize(count);
        dst.has_bounds_=src.fBounds; dst.has_light_=src.fPosLight;
        if (dst.has_bounds_) {
            dst.local_center_=glm::vec3(inverse*glm::vec4(src.posBounds,1));
            if (!detail::finite3(dst.local_center_)) return {};
            dst.radius_=src.sBoundsRadius; dst.mrd_=src.sMRD;
        }
        if (dst.has_light_) {
            dst.local_light_=glm::vec3(inverse*glm::vec4(src.posLight,1));
            if (!detail::finite3(dst.local_light_)) return {};
        }
        std::size_t total=0;
        for (std::size_t i=0;i<count;++i) {
            glm::mat4 group=inverse*src.amatGlob[i];
            if (!detail::finite4x4(group)) return {};
            dst.groups_.push_back(group);
            if (i>=src.aamatBone.size()) continue;
            const auto& palette=src.aamatBone[i];
            if (palette.size()>max_bones_per_group || palette.size()>max_total_bones-total) return {};
            total+=palette.size();
            dst.palettes_[i].reserve(palette.size());
            for (const auto& m : palette) {
                const glm::mat4 bone=inverse*m;
                if (!detail::finite4x4(bone)) return {};
                dst.palettes_[i].push_back(bone);
            }
        }
        return dst;
    }
    // Returns a new independent native scene entry, not a shallow copy of the template/its caches.
    // Repeated evaluation must update a separately owned render entry, not append every frame.
    std::optional<SCENEGLOBSET> place(RigKey wanted, Root at) const {
        auto mesh=geometry_.lock();
        const auto world=detail::basis(at);
        if (!(key_==wanted) || !mesh || !world || mesh->aglob.size()!=groups_.size()) return {};
        SCENEGLOBSET out;
        out.pglobset=std::move(mesh); out.fTransform=true;
        out.amatGlob.reserve(groups_.size()); out.aamatBone.resize(groups_.size()); out.afVisible=visible_;
        for (std::size_t i=0;i<groups_.size();++i) {
            const auto group=*world*groups_[i];
            if (!detail::finite4x4(group)) return {};
            out.amatGlob.push_back(group);
            out.aamatBone[i].reserve(palettes_[i].size());
            for (const auto& m : palettes_[i]) {
                const auto bone=*world*m;
                if (!detail::finite4x4(bone)) return {};
                out.aamatBone[i].push_back(bone);
            }
        }
        if (has_bounds_) {
            out.fBounds=true; out.posBounds=glm::vec3(*world*glm::vec4(local_center_,1));
            out.sBoundsRadius=radius_; out.sMRD=mrd_;
            if (!detail::finite3(out.posBounds)) return {};
        }
        if (has_light_) {
            out.fPosLight=true; out.posLight=glm::vec3(*world*glm::vec4(local_light_,1));
            if (!detail::finite3(out.posLight)) return {};
        }
        return out;
    }
};
} // namespace slycoop::avatar05469
