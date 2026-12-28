// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "game_bridge.hpp"
#include <cmath>
#include <limits>
#include <numbers>
namespace slycoop::bridge {
namespace {
constexpr double tau=2.0*std::numbers::pi_v<double>;
std::optional<std::int32_t> mm(double native, double scale) noexcept {
    const double n = std::round(native * (1000.0 / scale));
    if (!std::isfinite(n) || n < (std::numeric_limits<std::int32_t>::min)()
                          || n > (std::numeric_limits<std::int32_t>::max)()) return {};
    return static_cast<std::int32_t>(n);
}
bool valid_scale(double d) noexcept { return std::isfinite(d) && d > 0.0; }
}
std::optional<state::Pose> to_wire(const EnginePose& p,double scale) noexcept {
    if (!valid_scale(scale) || !std::isfinite(p.yaw_radians)) return {};
    const auto x=mm(p.x,scale), y=mm(p.z,scale), z=mm(-p.y,scale);
    if(!x || !y || !z) return {};
    double angle=std::fmod(p.yaw_radians,tau); if(angle<0) angle+=tau;
    const auto turns=static_cast<std::uint32_t>(std::llround(angle*(65536.0/tau))) & 0xFFFFU;
    return state::Pose{*x,*y,*z,static_cast<std::uint16_t>(turns),p.animation};
}
std::optional<EnginePose> from_wire(const state::Pose& p,double scale) noexcept {
    if (!valid_scale(scale)) return {};
    const double unit=scale/1000.0;
    EnginePose r{static_cast<double>(p.x_mm)*unit,-static_cast<double>(p.z_mm)*unit,
                 static_cast<double>(p.y_mm)*unit,p.yaw*(tau/65536.0),p.animation};
    if (!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.z)) return {};
    return r;
}

}
