// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original, engine-independent co-op model. No binary plugin ABI or original-mod packets.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace slycoop::state {
using PlayerId = std::uint8_t;
inline constexpr PlayerId host_id = 0, no_player = 255;
inline constexpr std::size_t max_players = 8, max_objects = 256;
inline constexpr std::uint16_t wire_version = 1, ticks_per_second = 30;
inline constexpr std::uint16_t down_duration = 15 * ticks_per_second, revive_duration = 3 * ticks_per_second;
inline constexpr std::int32_t pickup_radius_mm = 2500, revive_radius_mm = 2000;
inline constexpr std::size_t max_wire_bytes = 16 * 1024;

// Coordinates in millimetres. Yaw is an unsigned turn (65536 units = 360 degrees).
// Animation IDs are opaque and must be mapped by the game adapter, never asset pointers.
struct Pose {
    std::int32_t x_mm{}, y_mm{}, z_mm{};
    std::uint16_t yaw{}, animation{};
    bool operator==(const Pose&) const = default;
};
struct Controls {
    std::int8_t x{}, z{}; // -127 .. 127
    std::uint8_t buttons{}; // low 4 are adapter-assigned action bits
    bool operator==(const Controls&) const = default;
};
enum class Life : std::uint8_t { alive, downed, out };
enum class Phase : std::uint8_t { free_roam, active, succeeded, failed };
enum class ObjectKind : std::uint8_t { pickup=1, prop=2, guard=3 };
struct Player {
    bool connected{}, pose_ready{};
    std::uint32_t generation{}, last_sequence{}, pickups{};
    Pose pose{};
    Controls held{};
    std::uint8_t health{};
    Life life{Life::out};
    std::uint16_t down_ticks{}; // time remaining before becoming out
    PlayerId revive_target{no_player};
    std::uint16_t revive_ticks{}; // consecutive qualifying ticks, not cumulative between allies
    bool operator==(const Player&) const = default;
};
struct WorldObject {
    std::uint32_t id{};
    ObjectKind kind{ObjectKind::prop};
    Pose pose{};
    bool collected{}; // tombstone maintained for this world even across late joins
    std::uint8_t health{}; // guard only, 0..100
    bool operator==(const WorldObject&) const = default;
};
struct Snapshot {
    std::uint64_t revision{1}, tick{};
    std::uint32_t context{1}, world{}, mission{};
    Phase phase{Phase::free_roam};
    std::array<Player,max_players> players{};
    std::vector<WorldObject> objects; // strictly ascending non-zero IDs
    bool operator==(const Snapshot&) const = default;
};
enum class Action : std::uint8_t { input=1, collect=2, revive=3, stop_revive=4 };
struct Command {
    Action action{Action::input};
    std::uint32_t generation{}, sequence{}, context{};
    Controls controls{};
    std::uint32_t target{}; // world object ID for collect or player ID for revive
    static Command input(std::uint32_t g,std::uint32_t s,std::uint32_t c,Controls v) noexcept;
    static Command collect(std::uint32_t g,std::uint32_t s,std::uint32_t c,std::uint32_t object) noexcept;
    static Command revive(std::uint32_t g,std::uint32_t s,std::uint32_t c,PlayerId ally) noexcept;
    static Command stop_revive(std::uint32_t g,std::uint32_t s,std::uint32_t c) noexcept;
    bool operator==(const Command&) const = default;
};
enum class Result : std::uint8_t {
    applied, duplicate, wrong_sequence, wrong_context, wrong_generation,
    not_connected, invalid, unavailable, out_of_range, not_allowed
};

// Single simulation thread. Only apply() is for requests from the wire;
// all other mutators are trusted host/game-loop operations.
class HostState {
public:
    HostState();
    const Snapshot& snapshot() const noexcept { return s_; }
    bool join(PlayerId);                      // host 0 is present from construction
    bool leave(PlayerId);                     // disconnected slot may be reused with a new generation
    bool load_world(std::uint32_t world);      // new epoch, clears object list, invalidates poses
    bool set_pose(PlayerId,const Pose&);       // actual, engine-simulated transform
    bool place_object(std::uint32_t id,ObjectKind,const Pose&);
    bool set_guard_health(std::uint32_t id,std::uint8_t health);
    bool begin_mission(std::uint32_t mission);
    bool end_mission(bool success);
    bool damage(PlayerId,std::uint8_t amount);
    bool respawn(PlayerId,const Pose&);        // free-roam respawn from actual game only
    void tick();                              // exactly 1/30 s; renderer rate is irrelevant
    Result apply(PlayerId from,const Command&); // from = transport's assigned slot, never a packet field
private:
    Snapshot s_;
    void clear_target(PlayerId);
    void validate_holds();
    void check_wipe();
    bool can_revive(PlayerId,PlayerId) const noexcept;
};

bool valid_snapshot(const Snapshot&) noexcept;
// Canonical big-endian wire format; no raw C++ object serialization.
// Invalid local input encodes as empty; decoders reject unknown versions, trailing/invalid fields.
std::vector<std::uint8_t> encode_command(const Command&);
std::optional<Command> decode_command(std::span<const std::uint8_t>);
std::vector<std::uint8_t> encode_snapshot(const Snapshot&);
std::optional<Snapshot> decode_snapshot(std::span<const std::uint8_t>);

// One instance per authenticated host connection, reset on new session.
class Replica {
public:
    bool accept(Snapshot next);
    const std::optional<Snapshot>& latest() const noexcept { return latest_; }
    void reset() noexcept { latest_.reset(); }
private:
    std::optional<Snapshot> latest_;
};
} // namespace slycoop::state
