// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Independent real-time skeleton transform packet ("BSP1") for SessionBus Channel::pose.
// Transfers each player's own root-relative XF::matWorld transforms so remote NativePuppet
// rigs mirror the sender's actual engine animation without guessing a local ASEG clip.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace slycoop::skel05469 {

inline constexpr std::size_t header_bytes = 24;
// One joint: its number, then a turn + size (10 bytes) or, where that is not enough, the full 3x3 (18), then its
// place (9). Joints of one object share the object's number. Sly 3's heroes have far more joints than Sly 2's.
inline constexpr std::size_t max_joints = 600;
inline constexpr std::size_t max_bytes = 8192 - 22;   // bus::max_data less the rig header (appearance_identity.hpp)
inline constexpr std::uint8_t max_slots = 8;
inline constexpr float max_lin_abs = 16.0f;
inline constexpr float max_pos_abs = 5000.0f;

struct JointPose {
    std::int32_t owner_oid{};
    std::uint16_t xf_index{};
    // Column-major 3x3 linear basis (m[0].xyz, m[1].xyz, m[2].xyz) relative to basis(local_root).
    std::array<float, 9> lin{};
    // Translation m[3].xyz relative to basis(local_root).
    std::array<float, 3> pos{};

    bool operator==(const JointPose&) const = default;
};

struct SkeletonFrame {
    std::uint8_t slot{255};
    std::uint32_t generation{};
    std::uint32_t world{};
    std::uint64_t sample{};
    std::vector<JointPose> joints;
};

inline bool is_magic(std::span<const std::uint8_t> b) noexcept {
    return b.size() >= 4 && b[0] == 'B' && b[1] == 'S' && b[2] == 'P' && b[3] == '1';
}

inline std::uint16_t float_to_f16(float value) noexcept {
    if (!std::isfinite(value)) return 0x7E00u; // quiet NaN
    const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
    const std::uint32_t sign = (bits >> 16) & 0x8000u;
    const std::int32_t exp = static_cast<std::int32_t>((bits >> 23) & 0xFFu) - 127 + 15;
    std::uint32_t mant = bits & 0x7FFFFFu;

    if (exp >= 31) {
        // Clamp large finite values to max finite half (65504.0f) so decoding stays finite.
        return static_cast<std::uint16_t>(sign | 0x7BFFu);
    }
    if (exp <= 0) {
        if (exp < -10) return static_cast<std::uint16_t>(sign);
        mant |= 0x800000u;
        const int shift = 14 - exp;
        const std::uint32_t half = mant >> shift;
        const std::uint32_t rem = mant & ((1u << shift) - 1u);
        const std::uint32_t halfway = 1u << (shift - 1);
        const std::uint32_t rounded = (rem > halfway || (rem == halfway && (half & 1u))) ? (half + 1u) : half;
        return static_cast<std::uint16_t>(sign | rounded);
    }
    const std::uint32_t rounded_mant = (mant + 0x1000u);
    if (rounded_mant & 0x800000u) {
        if (exp + 1 >= 31) return static_cast<std::uint16_t>(sign | 0x7BFFu);
        return static_cast<std::uint16_t>(sign | (static_cast<std::uint32_t>(exp + 1) << 10));
    }
    return static_cast<std::uint16_t>(sign | (static_cast<std::uint32_t>(exp) << 10) | (rounded_mant >> 13));
}

inline float f16_to_float(std::uint16_t h) noexcept {
    const std::uint32_t sign = static_cast<std::uint32_t>(h & 0x8000u) << 16;
    const std::uint32_t exp = (h >> 10) & 0x1Fu;
    std::uint32_t mant = h & 0x3FFu;
    std::uint32_t out = 0;

    if (exp == 0) {
        if (mant == 0) {
            out = sign;
        } else {
            int e = -1;
            do {
                ++e;
                mant <<= 1;
            } while ((mant & 0x400u) == 0);
            mant &= 0x3FFu;
            const std::uint32_t fexp = static_cast<std::uint32_t>(127 - 15 - e) << 23;
            out = sign | fexp | (mant << 13);
        }
    } else if (exp == 31) {
        out = sign | 0x7F800000u | (mant << 13);
    } else {
        out = sign | ((exp - 15 + 127) << 23) | (mant << 13);
    }
    return std::bit_cast<float>(out);
}

namespace detail {
template <class T>
inline void put_le(std::vector<std::uint8_t>& out, T v) {
    using U = std::make_unsigned_t<T>;
    const auto u = static_cast<U>(v);
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        out.push_back(static_cast<std::uint8_t>(u >> (8u * i)));
    }
}

template <class T>
inline bool get_le(std::span<const std::uint8_t>& in, T& v) noexcept {
    if (in.size() < sizeof(T)) return false;
    using U = std::make_unsigned_t<T>;
    U u = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        u |= static_cast<U>(static_cast<U>(in[i]) << (8u * i));
    }
    v = static_cast<T>(u);
    in = in.subspan(sizeof(T));
    return true;
}

inline bool joint_less(const JointPose& a, const JointPose& b) noexcept {
    return a.owner_oid != b.owner_oid ? a.owner_oid < b.owner_oid : a.xf_index < b.xf_index;
}

inline std::array<float, 9> matrix(const float q[4], float s) noexcept {   // q = x y z w; columns
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    return {s * (1 - 2 * (y * y + z * z)), s * 2 * (x * y + z * w), s * 2 * (x * z - y * w),
            s * 2 * (x * y - z * w), s * (1 - 2 * (x * x + z * z)), s * 2 * (y * z + x * w),
            s * 2 * (x * z + y * w), s * 2 * (y * z - x * w), s * (1 - 2 * (x * x + y * y))};
}
// The turn and size of a matrix; false when it is mirrored, slanted or stretched on one side.
inline bool turn(const std::array<float, 9>& m, float q[4], float& s) noexcept {
    s = std::sqrt((m[0] * m[0] + m[1] * m[1] + m[2] * m[2] + m[3] * m[3] + m[4] * m[4] + m[5] * m[5] + m[6] * m[6] + m[7] * m[7] + m[8] * m[8]) / 3);
    if (!(s > 1e-3f)) return false;
    float r[9];
    for (int i = 0; i < 9; ++i) r[i] = m[std::size_t(i)] / s;
    const float t = r[0] + r[4] + r[8];
    if (t > 0) { q[3] = 1 + t; q[0] = r[5] - r[7]; q[1] = r[6] - r[2]; q[2] = r[1] - r[3]; }
    else if (r[0] > r[4] && r[0] > r[8]) { q[3] = r[5] - r[7]; q[0] = 1 + r[0] - r[4] - r[8]; q[1] = r[1] + r[3]; q[2] = r[6] + r[2]; }
    else if (r[4] > r[8]) { q[3] = r[6] - r[2]; q[0] = r[1] + r[3]; q[1] = 1 + r[4] - r[0] - r[8]; q[2] = r[5] + r[7]; }
    else { q[3] = r[1] - r[3]; q[0] = r[6] + r[2]; q[1] = r[5] + r[7]; q[2] = 1 + r[8] - r[0] - r[4]; }
    const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(l > 1e-4f)) return false;
    for (int i = 0; i < 4; ++i) q[i] /= l;
    const auto back = matrix(q, s);
    for (std::size_t i = 0; i < 9; ++i) if (!(std::fabs(back[i] - m[i]) <= 0.003f * std::max(1.0f, s))) return false;
    return true;
}
} // namespace detail

inline bool finite_joint(const JointPose& j) noexcept {
    for (float v : j.lin) if (!std::isfinite(v) || std::fabs(v) > max_lin_abs) return false;
    for (float v : j.pos) if (!std::isfinite(v) || std::fabs(v) > max_pos_abs) return false;
    return true;
}

inline std::vector<std::uint8_t> encode(const SkeletonFrame& f) {
    if (f.slot >= max_slots || !f.generation || !f.world || !f.sample ||
        f.joints.empty() || f.joints.size() > max_joints) {
        return {};
    }
    std::vector<JointPose> sorted = f.joints;
    std::sort(sorted.begin(), sorted.end(), detail::joint_less);
    for (std::size_t i = 1; i < sorted.size(); ++i) {
        if (sorted[i - 1].owner_oid == sorted[i].owner_oid &&
            sorted[i - 1].xf_index == sorted[i].xf_index) {
            return {}; // reject duplicate joint keys
        }
    }

    std::vector<std::uint8_t> out;
    out.reserve(header_bytes + sorted.size() * 24);
    out.push_back('B');
    out.push_back('S');
    out.push_back('P');
    out.push_back('1');
    out.push_back(f.slot);
    out.push_back(1); // flags: packed joints
    detail::put_le<std::uint16_t>(out, static_cast<std::uint16_t>(sorted.size()));
    detail::put_le<std::uint32_t>(out, f.generation);
    detail::put_le<std::uint64_t>(out, f.sample);
    detail::put_le<std::uint32_t>(out, f.world);

    for (std::size_t i = 0; i < sorted.size(); ++i) {
        const auto& j = sorted[i];
        if (!finite_joint(j) || j.xf_index >= 0x8000) return {};
        if (!i || sorted[i - 1].owner_oid != j.owner_oid) {
            std::size_t n = i;
            while (n < sorted.size() && sorted[n].owner_oid == j.owner_oid) ++n;
            detail::put_le<std::int32_t>(out, j.owner_oid);
            detail::put_le<std::uint16_t>(out, static_cast<std::uint16_t>(n - i));
        }
        float q[4], s = 1;
        const bool simple = detail::turn(j.lin, q, s);
        detail::put_le<std::uint16_t>(out, static_cast<std::uint16_t>(j.xf_index | (simple ? 0 : 0x8000)));
        if (simple) {
            for (float v : q) detail::put_le<std::int16_t>(out, static_cast<std::int16_t>(std::lround(v * 2047.0f) * 16));
            detail::put_le<std::uint16_t>(out, float_to_f16(std::round(s * 512.0f) / 512.0f));
        } else for (float v : j.lin) detail::put_le<std::uint16_t>(out, float_to_f16(v));
        for (float v : j.pos) {   // 24 bits, 1/512 of a unit
            const auto n = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(v * 32.0f) * 16));
            for (int k = 0; k < 3; ++k) out.push_back(static_cast<std::uint8_t>(n >> (8 * k)));
        }
    }
    if (out.size() > max_bytes) return {};
    return out;
}

inline std::optional<SkeletonFrame> decode(std::span<const std::uint8_t> bytes) {
    if (!is_magic(bytes) || bytes.size() < header_bytes) return std::nullopt;
    bytes = bytes.subspan(4);

    std::uint8_t slot{}, flags{};
    std::uint16_t count{};
    SkeletonFrame frame;
    if (!detail::get_le(bytes, slot) || !detail::get_le(bytes, flags) ||
        !detail::get_le(bytes, count) || !detail::get_le(bytes, frame.generation) ||
        !detail::get_le(bytes, frame.sample) || !detail::get_le(bytes, frame.world)) {
        return std::nullopt;
    }
    if (flags != 1 || slot >= max_slots || !frame.generation || !frame.world || !frame.sample ||
        count == 0 || count > max_joints) {
        return std::nullopt;
    }
    frame.slot = slot;
    frame.joints.reserve(count);

    std::int32_t owner = 0;
    std::uint16_t left = 0;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (!left && (!detail::get_le(bytes, owner) || !detail::get_le(bytes, left) || !left)) return std::nullopt;
        --left;
        JointPose j;
        j.owner_oid = owner;
        if (!detail::get_le(bytes, j.xf_index)) return std::nullopt;
        const bool simple = !(j.xf_index & 0x8000);
        j.xf_index &= 0x7FFF;
        if (simple) {
            float q[4], l = 0;
            for (float& v : q) {
                std::int16_t n{};
                if (!detail::get_le(bytes, n)) return std::nullopt;
                v = static_cast<float>(n) / 32767.0f;
                l += v * v;
            }
            std::uint16_t h{};
            if (!detail::get_le(bytes, h) || !(l > 0.9f && l < 1.1f)) return std::nullopt;
            l = std::sqrt(l);
            for (float& v : q) v /= l;
            j.lin = detail::matrix(q, f16_to_float(h));
        } else for (float& v : j.lin) {
            std::uint16_t h{};
            if (!detail::get_le(bytes, h)) return std::nullopt;
            v = f16_to_float(h);
        }
        for (float& v : j.pos) {
            if (bytes.size() < 3) return std::nullopt;
            const std::uint32_t n = std::uint32_t(bytes[0]) << 8 | std::uint32_t(bytes[1]) << 16 | std::uint32_t(bytes[2]) << 24;
            bytes = bytes.subspan(3);
            v = static_cast<float>(static_cast<std::int32_t>(n) >> 8) / 512.0f;
        }
        if (!finite_joint(j)) return std::nullopt;
        frame.joints.push_back(j);
    }
    if (left) return std::nullopt;
    if (!bytes.empty()) return std::nullopt;
    std::sort(frame.joints.begin(), frame.joints.end(), detail::joint_less);
    for (std::size_t i = 1; i < frame.joints.size(); ++i) {
        if (frame.joints[i - 1].owner_oid == frame.joints[i].owner_oid &&
            frame.joints[i - 1].xf_index == frame.joints[i].xf_index) {
            return std::nullopt; // reject duplicate joint keys
        }
    }
    return frame;
}

inline const JointPose* find_joint(const SkeletonFrame& f, std::int32_t owner_oid, std::uint16_t xf_index) noexcept {
    JointPose key;
    key.owner_oid = owner_oid;
    key.xf_index = xf_index;
    const auto it = std::lower_bound(f.joints.begin(), f.joints.end(), key, detail::joint_less);
    if (it == f.joints.end() || it->owner_oid != owner_oid || it->xf_index != xf_index) return nullptr;
    return &*it;
}

} // namespace slycoop::skel05469
