// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original, opt-in, read-only engine presence bridge. Not the plugin ABI of any other mod.
#include "coop_state.hpp"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace slycoop::bridge {
struct EnginePose {
    double x{}, y{}, z{}, yaw_radians{}; // engine X/Y ground plane, Z up
    std::uint16_t animation{}; // scoped to one adapter; 0 means unreported
};
std::optional<state::Pose> to_wire(const EnginePose&, double units_per_metre = 100.0) noexcept;
std::optional<EnginePose> from_wire(const state::Pose&, double units_per_metre = 100.0) noexcept;

struct LocalSample { std::uint32_t world{}; EnginePose pose{}; };
struct Marker { state::PlayerId peer{}; EnginePose pose{}; };
enum class Role { host, guest };
struct Config {
    Role role{Role::host};
    std::string room; // must obey net_transport's room-code rules
    std::string address{"127.0.0.1"}; // bind for host, destination for guest
    std::uint16_t port{42642};
    double units_per_metre{100.0};
};

// Callbacks belong to the game thread, may be null, and must not block.
// Returning no sample hides us; markers do not modify any game actor.
struct Callbacks {
    void* user{};
    bool (*sample)(void* user, LocalSample& out){};
    void (*draw)(void* user, const Marker& marker){};
};

class PresenceRoom {
public:
    using Clock = std::chrono::steady_clock;
    PresenceRoom();
    ~PresenceRoom();
    PresenceRoom(const PresenceRoom&) = delete;
    PresenceRoom& operator=(const PresenceRoom&) = delete;
    bool open(const Config&);
    void close();
    // Call regularly on one game thread. No publishing is done during rendering.
    void update(std::optional<LocalSample>, Clock::time_point now = Clock::now());
    void capture(const Callbacks&, Clock::time_point now = Clock::now());
    // Returns a transient list for THIS world only; no assets or references cross the boundary.
    std::size_t markers(std::array<Marker, state::max_players>& out, Clock::time_point now = Clock::now()) const;
    void render(const Callbacks&, Clock::time_point now = Clock::now()) const;
    bool connected() const; // host listener or guest handshake completed
    std::uint16_t port() const; // bound port (host may request 0 for an ephemeral test port)
    const std::string& last_error() const;
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};
} // namespace slycoop::bridge
