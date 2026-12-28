// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "net_transport.hpp"
#include "coop_state.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

namespace net = slycoop::net;
namespace state = slycoop::state;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace {
unsigned parse_unsigned(const char* raw, unsigned low, unsigned high) {
    const std::string value(raw);
    if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos)
        throw std::invalid_argument("expected a whole non-negative number");
    const auto n = std::stoul(value);
    if (n < low || n > high) throw std::out_of_range("number outside permitted range");
    return static_cast<unsigned>(n);
}
void print_snapshot(const state::Snapshot& snapshot) {
    std::cout << "state revision=" << snapshot.revision << " tick=" << snapshot.tick
              << " world=" << snapshot.world;
    for (unsigned id = 0; id < net::max_players; ++id) {
        const auto& player = snapshot.players[id];
        if (player.connected) {
            std::cout << " p" << id << "=(" << player.pose.x_mm << ','
                      << player.pose.y_mm << ',' << player.pose.z_mm << ')'
                      << " hp=" << unsigned(player.health);
        }
    }
    std::cout << std::endl;
}
int host(const std::string& code, std::uint16_t port, unsigned seconds, const std::string& bind) {
    net::Host transport;
    if (!transport.listen(code, bind, port)) {
        std::cerr << "Listen failed: " << transport.last_error() << '\n'; return 1;
    }
    state::HostState world;
    world.load_world(1);
    world.set_pose(0, state::Pose{0,0,0,0,0});
    std::cout << "HOST " << bind << ':' << transport.port() << " room=" << code
              << " (standalone simulation; no game attached)" << std::endl;
    auto start = Clock::now(), next_tick = start, next_snapshot = start, next_print = start;
    while (Clock::now() - start < std::chrono::seconds(seconds)) {
        for (auto& ev : transport.poll()) {
            if (ev.kind == net::Kind::joined) {
                world.join(ev.peer);
                world.set_pose(ev.peer, state::Pose{static_cast<std::int32_t>(ev.peer)*1000,0,0,0,0});
                std::cout << "JOIN " << unsigned(ev.peer) << std::endl;
            } else if (ev.kind == net::Kind::left) {
                world.leave(ev.peer);
                std::cout << "LEAVE " << unsigned(ev.peer) << std::endl;
            } else if (ev.kind == net::Kind::message) {
                if (auto cmd=state::decode_command(ev.data)) {
                    const auto result = world.apply(ev.peer, *cmd);
                    if (result != state::Result::applied && result != state::Result::duplicate)
                        std::cerr << "Command rejected from peer " << unsigned(ev.peer) << '\n';
                }
            }
        }
        auto now=Clock::now();
        if (now >= next_tick) {
            // Deliberately small deterministic toy simulation. Real integration
            // supplies collision-validated transforms from the game adapter.
            for (std::uint8_t id=1; id<net::max_players; ++id) {
                const auto player=world.snapshot().players[id];
                if (!player.connected || !player.pose_ready || player.life!=state::Life::alive) continue;
                auto pose=player.pose;
                pose.x_mm=std::clamp(pose.x_mm + static_cast<std::int32_t>(player.held.x)*2, -100000,100000);
                pose.z_mm=std::clamp(pose.z_mm + static_cast<std::int32_t>(player.held.z)*2, -100000,100000);
                pose.animation=(player.held.x || player.held.z)?1:0;
                world.set_pose(id,pose);
            }
            world.tick(); next_tick+=std::chrono::microseconds(1000000 / state::ticks_per_second); if (now-next_tick>250ms) next_tick=now;
        }
        if (now >= next_snapshot) {
            const auto payload=state::encode_snapshot(world.snapshot());
            if (!payload.empty()) (void)transport.broadcast(payload);
            next_snapshot=now+100ms;
        }
        if (now>=next_print) {print_snapshot(world.snapshot());next_print=now+1s;}
        std::this_thread::sleep_for(5ms);
    }
    transport.stop(); return 0;
}
int guest(const std::string& code,const std::string& address,std::uint16_t port,unsigned seconds) {
    net::Client transport;
    if (!transport.connect(code,address,port)) {
        std::cerr << "Connect failed: " << transport.last_error() << '\n'; return 1;
    }
    auto start=Clock::now(), next_input=start, next_print=start;
    std::uint32_t sequence=0, generation=0, context=0;
    auto last_send=Clock::time_point::min();
    state::Replica replica;
    bool active=false, saw_state=false;
    while (Clock::now()-start<std::chrono::seconds(seconds)) {
        for (auto& ev: transport.poll()) {
            if (ev.kind==net::Kind::joined) { active=true; std::cout << "JOINED " << unsigned(ev.peer) << std::endl; }
            else if (ev.kind==net::Kind::rejected) { std::cerr << "Room rejected\n"; return 2; }
            else if (ev.kind==net::Kind::disconnected) { std::cerr << "Disconnected\n"; return saw_state?0:3; }
            else if (ev.kind==net::Kind::message) {
                if (auto sample=state::decode_snapshot(ev.data)) {
                    if (replica.accept(std::move(*sample))) saw_state=true;
                }
            }
        }
        auto now=Clock::now();
        const auto& latest=replica.latest();
        if (active && latest && now>=next_input) {
            const auto id=transport.peer_id();
            const auto& self=latest->players[id];
            if (self.connected && self.pose_ready) {
                // At most one outstanding input; sequence derived from the latest
                // authoritative acknowledgement so a rejected command can retry.
                if (generation!=self.generation || context!=latest->context) {
                    generation=self.generation; context=latest->context; sequence=self.last_sequence; last_send=Clock::time_point::min();
                }
                if (sequence<=self.last_sequence || last_send==Clock::time_point::min() || now-last_send>=1s) {
                    sequence=self.last_sequence+1;
                    const state::Controls controls{20,10,0};
                    const auto payload=state::encode_command(state::Command::input(self.generation,sequence,latest->context,controls));
                    if (!payload.empty() && transport.send(payload)) last_send=now;
                }
            }
            next_input=now+100ms;
        }
        if (latest && now>=next_print) {print_snapshot(*latest);next_print=now+1s;}
        std::this_thread::sleep_for(5ms);
    }
    transport.close(); return saw_state?0:4;
}
void help() {
    std::cout << "Standalone Co-op protocol demo (not a playable game mod)\n"
      << "  sly2-open-coop host ROOM [PORT=7777] [SECONDS=30] [BIND=127.0.0.1]\n"
      << "  sly2-open-coop join ROOM [IP=127.0.0.1] [PORT=7777] [SECONDS=10]\n";
}
}
int main(int argc,char** argv) {
    try {
        if(argc<3 || argc>6) {help();return argc==1?0:1;}
        const std::string mode(argv[1]), room(argv[2]);
        if(mode=="host") return host(room,static_cast<std::uint16_t>(argc>=4?parse_unsigned(argv[3],0,65535):7777), argc>=5?parse_unsigned(argv[4],1,3600):30,argc>=6?argv[5]:"127.0.0.1");
        if(mode=="join") return guest(room,argc>=4?argv[3]:"127.0.0.1",static_cast<std::uint16_t>(argc>=5?parse_unsigned(argv[4],1,65535):7777),argc>=6?parse_unsigned(argv[5],1,3600):10);
        help();return 1;
    } catch(const std::exception& e) {std::cerr << "Error: " << e.what() << '\n';return 1;}
}




