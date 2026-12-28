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
inline constexpr std::size_t joint_bytes = 36;
inline constexpr std::size_t max_joints = 220; // 24 + 220 * 36 = 7944 <= bus::max_data (8192)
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
    out.reserve(header_bytes + sorted.size() * joint_bytes);
    out.push_back('B');
    out.push_back('S');
    out.push_back('P');
    out.push_back('1');
    out.push_back(f.slot);
    out.push_back(0); // flags
    detail::put_le<std::uint16_t>(out, static_cast<std::uint16_t>(sorted.size()));
    detail::put_le<std::uint32_t>(out, f.generation);
    detail::put_le<std::uint64_t>(out, f.sample);
    detail::put_le<std::uint32_t>(out, f.world);

    for (const auto& j : sorted) {
        if (!finite_joint(j)) return {};
        detail::put_le<std::int32_t>(out, j.owner_oid);
        detail::put_le<std::uint16_t>(out, j.xf_index);
        for (float v : j.lin) {
            const std::uint16_t h = float_to_f16(v);
            if (!std::isfinite(f16_to_float(h))) return {};
            detail::put_le<std::uint16_t>(out, h);
        }
        for (float v : j.pos) {
            detail::put_le<std::uint32_t>(out, std::bit_cast<std::uint32_t>(v));
        }
    }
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
    if (flags != 0 || slot >= max_slots || !frame.generation || !frame.world || !frame.sample ||
        count == 0 || count > max_joints || bytes.size() != static_cast<std::size_t>(count) * joint_bytes) {
        return std::nullopt;
    }
    frame.slot = slot;
    frame.joints.reserve(count);

    for (std::uint16_t i = 0; i < count; ++i) {
        JointPose j;
        if (!detail::get_le(bytes, j.owner_oid) || !detail::get_le(bytes, j.xf_index)) return std::nullopt;
        for (float& v : j.lin) {
            std::uint16_t h{};
            if (!detail::get_le(bytes, h)) return std::nullopt;
            v = f16_to_float(h);
        }
        for (float& v : j.pos) {
            std::uint32_t u{};
            if (!detail::get_le(bytes, u)) return std::nullopt;
            v = std::bit_cast<float>(u);
        }
        if (!finite_joint(j)) return std::nullopt;
        frame.joints.push_back(j);
    }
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
