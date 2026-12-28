// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "game_bridge.hpp"

#include <chrono>
#include <cmath>
#include <thread>
#include <vector>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>

namespace bridge = slycoop::bridge;
namespace state = slycoop::state;

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "Bridge check failed: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

struct MockGame {
    bridge::LocalSample local{};
    std::vector<bridge::Marker> drawn;

    static bool sample(void* user, bridge::LocalSample& out) {
        out = static_cast<MockGame*>(user)->local;
        return true;
    }
    static void draw(void* user, const bridge::Marker& marker) {
        static_cast<MockGame*>(user)->drawn.push_back(marker);
    }
    bridge::Callbacks hooks() { return {this, &sample, &draw}; }
    void render(bridge::PresenceRoom& room) {
        drawn.clear();
        room.render(hooks());
    }
};

void test_presence() {
    using namespace std::chrono_literals;
    bridge::PresenceRoom host, guest;
    require(host.open({bridge::Role::host, "SCOUT7", "127.0.0.1", 0, 100}),
            "presence host did not listen");
    require(host.port() != 0 && host.connected(), "host loopback port not assigned");
    require(guest.open({bridge::Role::guest, "SCOUT7", "127.0.0.1", host.port(), 100}),
            "presence guest could not start");

    MockGame host_game{{73, {3.0, 4.0, 5.0, 0.0, 36}}, {}};
    MockGame guest_game{{73, {-6.0, 7.0, 8.0, std::numbers::pi / 2.0, 87}}, {}};
    auto pump_until = [&](auto predicate, const char* message) {
        const auto deadline = bridge::PresenceRoom::Clock::now() + 4s;
        do {
            host.capture(host_game.hooks());
            guest.capture(guest_game.hooks()); // also pumps admission before connected() is true
            host_game.render(host);
            guest_game.render(guest);
            if (predicate()) return;
            std::this_thread::sleep_for(2ms);
        } while (bridge::PresenceRoom::Clock::now() < deadline);
        require(false, message);
    };
    const auto both_visible = [&] {
        return guest.connected() && host_game.drawn.size() == 1 && guest_game.drawn.size() == 1;
    };
    pump_until(both_visible, "local game callbacks did not exchange markers");
    require(host_game.drawn.front().peer == 1 && guest_game.drawn.front().peer == 0,
            "markers must contain the remote slot, never self");
    const auto& guest_on_host = host_game.drawn.front().pose;
    const auto& host_on_guest = guest_game.drawn.front().pose;
    require(std::abs(guest_on_host.x + 6.0) < 0.01 && std::abs(guest_on_host.y - 7.0) < 0.01 &&
            std::abs(guest_on_host.z - 8.0) < 0.01 && guest_on_host.animation == 87 &&
            std::abs(host_on_guest.x - 3.0) < 0.01 && host_on_guest.animation == 36,
            "remote positions and animation did not survive presence exchange");

    guest_game.local.world = 74;
    pump_until([&] { return host_game.drawn.empty() && guest_game.drawn.empty(); },
               "markers leaked into a different world");
    host_game.local.world = 74;
    pump_until(both_visible, "marker did not reappear after both entered the same world");
    guest.close();
    pump_until([&] { return host_game.drawn.empty() && !guest.connected(); },
               "departed guest left a stale marker");
    host.close();
    std::cout << "Mock game callbacks: same-world presence, self exclusion, world changes, disconnect passed.\n";
}

int main() {
    test_presence();
    const bridge::EnginePose engine{2.0, 3.0, 4.0, -std::numbers::pi / 2.0, 27};
    const auto sample = bridge::to_wire(engine, 100.0);
    require(sample.has_value(), "finite pose was rejected");
    require(sample->x_mm == 20 && sample->y_mm == 40 && sample->z_mm == -30,
            "game Z-up to wire Y-up axis and scale");
    require(sample->yaw == 49152 && sample->animation == 27, "turn wrapping or animation");
    const auto restored = bridge::from_wire(*sample, 100.0);
    require(restored.has_value(), "finite wire pose was rejected");
    require(std::abs(restored->x - engine.x) < 1e-10 &&
            std::abs(restored->y - engine.y) < 1e-10 &&
            std::abs(restored->z - engine.z) < 1e-10, "reversed axis mapping at original scale");
    require(std::abs(std::remainder(restored->yaw_radians - engine.yaw_radians,
                                    2.0 * std::numbers::pi)) < 1e-8 &&
            restored->animation == engine.animation, "roundtrip heading and animation");

    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    auto invalid = engine;
    invalid.x = nan;
    require(!bridge::to_wire(invalid), "NaN position accepted");
    invalid = engine;
    invalid.yaw_radians = inf;
    require(!bridge::to_wire(invalid), "infinite yaw accepted");
    invalid = engine;
    invalid.z = 1e100;
    require(!bridge::to_wire(invalid), "out-of-range millimetres accepted");
    for (double bad_scale : {0.0, -1.0, inf, nan}) {
        require(!bridge::to_wire(engine, bad_scale), "invalid encoder scale accepted");
        require(!bridge::from_wire(*sample, bad_scale), "invalid decoder scale accepted");
    }
    const auto another_scale = bridge::to_wire(engine, 1.0);
    require(another_scale && another_scale->x_mm == 2000 &&
            another_scale->y_mm == 4000 && another_scale->z_mm == -3000,
            "caller-supplied units per metre ignored");
    std::cout << "Coordinate conversion, scale, wrap, roundtrip and invalid input checks passed.\n";
}