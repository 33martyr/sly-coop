// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Original, opt-in adapter for the tagged SafeHouse v0.5.469 Sly 2 engine.
// Wire identifiers are OUR format, never object IDs, offsets, pointers or animation script IDs.
#include <cmath>
#include <cstdint>
#include <optional>
#include "lo.h"
#include "so.h"
#include "step.h"

namespace slycoop::avatar05469 {
enum class Hero : std::uint8_t { sly = 1, murray = 2, bentley = 3 };
enum class Motion : std::uint8_t { idle = 1, walk = 2, run = 3, rise = 4, fall = 5 };
struct Action { Hero hero; Motion motion; };
inline std::optional<Hero> hero_from_class(int cid) {
    switch (cid) {
    case S3CID(0x35): case sly3::CID_GURU: case sly3::CID_PANDA_KING: case sly3::CID_PENELOPE: return Hero::sly;
    case S3CID(0x36): return Hero::murray;
    case S3CID(0x37): return Hero::bentley;
    default: return {};
    }
}
inline std::uint16_t wire_action(Action a) {
    const auto h = static_cast<unsigned>(a.hero), m = static_cast<unsigned>(a.motion);
    if (h < 1 || h > 3 || m < 1 || m > 5) return 0;
    return static_cast<std::uint16_t>(0xA000u | (h << 4u) | m);
}
inline std::optional<Action> read_action(std::uint16_t code) {
    // All non-schema bits must match. Old adapters send 0: keep the waypoint fallback.
    if ((code & 0xFFC8u) != 0xA000u) return {};
    const auto h = (code >> 4u) & 3u, m = code & 7u;
    if (h == 0 || m < 1 || m > 5) return {};
    return Action{static_cast<Hero>(h), static_cast<Motion>(m)};
}
inline std::optional<Motion> choose_motion(bool floor, float vx, float vy, float vz) {
    if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz)) return {};
    if (!floor) return vz > 0.0f ? Motion::rise : Motion::fall;
    // Game units per second; classification, never physics or motion authority.
    const double v = std::hypot(static_cast<double>(vx), static_cast<double>(vy));
    return v < 40.0 ? Motion::idle : (v < 300.0 ? Motion::walk : Motion::run);
}
struct Observation { float yaw; std::uint16_t animation; };
// Observe the current locally controlled actor after a completed simulation step only.
inline std::optional<Observation> observe_local(LO* live) {
    if (!live || !live->fInWorld || live->fRemoved) return {};
    const auto hero = hero_from_class(live->Cid());
    if (!hero) return {};
    STEP* step = PstepFromLo(live);
    if (!step || !step->palo) return {};
    const float yaw = RadStepHeading(step);
    const auto v = VelAloPos(step->palo);
    const auto m = choose_motion(step->pxpFloor != nullptr, v.x, v.y, v.z);
    if (!m || !std::isfinite(yaw)) return {};
    return Observation{yaw, wire_action({*hero, *m})};
}
} // namespace slycoop::avatar05469
