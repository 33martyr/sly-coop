#include "menu.hpp"
#include "../session-bus-v05469/session_bus.hpp"

#include <array>
#include <cassert>
#include <iostream>

using namespace slycoop::lobby05469;
namespace bus = slycoop::bus05469;
namespace cust = slycoop::custom05469;

int main() {
    // 1. Room code and IPv4/LAN opt-in validation.
    assert(room_code_valid("PARIS-01"));
    assert(!room_code_valid("AB")); // too short
    assert(!room_code_valid("BAD CODE!")); // invalid chars
    assert(endpoint_valid("127.0.0.1", false));
    assert(!endpoint_valid("192.168.1.10", false)); // LAN without opt-in rejected
    assert(endpoint_valid("192.168.1.10", true));
    assert(endpoint_valid("10.0.0.5", true));
    assert(!endpoint_valid("8.8.8.8", true)); // public IP rejected even with LAN opt-in
    assert(!endpoint_valid("example.com", true)); // DNS rejected

    // 2. Interoperability between SessionBus::SessionContext and lobby05469::context_from.
    bus::SessionContext bctx{};
    bctx.world = 2;
    bctx.self = {0x9999ULL, 0, 1, 1};
    const U64 full_caps = cap::native_roots | cap::controls | cap::native_clone |
                          cap::solid_contact | cap::world | cap::combat |
                          cap::minigame | cap::native_hero | cap::appearance | cap::chat;
    bctx.peers[0] = {bctx.self, full_caps};
    bctx.peers[1] = {{0x9999ULL, 1, 1, 1}, full_caps};

    Context ctx = context_from(bctx);
    assert(valid_context(ctx));

    Menu host_menu;
    auto start = host_menu.request_start(Role::host, "PARIS-CNR", "127.0.0.1", 42942, false);
    assert(start.has_value());
    assert(host_menu.state() == State::creating);
    assert(host_menu.admitted(start->ticket, ctx, 1, true));
    assert(host_menu.state() == State::hosting);
    assert(host_menu.count() == 2);

    // Capability-gated features allowed for 2 fully-capable peers.
    assert(host_menu.feature(Feature::role_mode) == Gate::allowed);
    assert(host_menu.feature(Feature::pvp) == Gate::allowed);
    assert(host_menu.feature(Feature::hero) == Gate::allowed);
    assert(host_menu.feature(Feature::chat) == Gate::allowed);

    // Host proposes Cops & Robbers (role_mode) and applies authoritative options.
    auto req = host_menu.propose(Option::role_mode, true);
    assert(req.has_value());
    Options opts{ctx.peers[0].identity, ctx.world, 1, option_bit(Option::role_mode) | option_bit(Option::pvp)};
    assert(host_menu.apply_options(opts));
    assert(host_menu.enabled(Option::role_mode));
    assert(host_menu.enabled(Option::pvp));

    // Guest cannot toggle host options.
    Context gctx = ctx;
    gctx.self = gctx.peers[1].identity;
    Menu guest_menu;
    auto gstart = guest_menu.request_start(Role::guest, "PARIS-CNR", "127.0.0.1", 42942, false);
    assert(gstart.has_value());
    assert(guest_menu.admitted(gstart->ticket, gctx, 1, true));
    assert(guest_menu.option_gate(Option::role_mode) == Gate::host_only);
    assert(!guest_menu.propose(Option::role_mode, true).has_value());
    assert(guest_menu.apply_options(opts));
    assert(guest_menu.enabled(Option::role_mode));

    // Character catalog negotiation.
    static constexpr std::array<cust::CharacterSpec, 2> specs{{
        {cust::Character::sly, 1, cust::all_parts, cust::all_items},
        {cust::Character::bentley, 2, cust::all_parts, cust::all_items},
    }};
    cust::Catalog catalog(specs);
    static constexpr std::array<cust::Character, 2> shared_chars{{cust::Character::sly, cust::Character::bentley}};
    assert(host_menu.confirm_catalog(ctx.peers[0].identity, 1, shared_chars, catalog));
    assert(host_menu.hero_choice(cust::Character::bentley, catalog) == Gate::allowed);
    assert(host_menu.hero_choice(cust::Character::murray, catalog) == Gate::no_common_selection);

    // Dropping down to 1 player disables role_mode & pvp (need_two_players).
    Context solo = ctx;
    solo.peers[1] = {};
    assert(host_menu.observe(solo, 2));
    assert(host_menu.feature(Feature::role_mode) == Gate::need_two_players);
    assert(host_menu.feature(Feature::pvp) == Gate::need_two_players);
    assert(!host_menu.enabled(Option::role_mode));

    // Clean stop flow.
    auto stop = host_menu.request_stop();
    assert(stop.has_value());
    assert(host_menu.stopped(stop->ticket));
    assert(host_menu.state() == State::offline);

    // Version mismatch rejection.
    auto bad = host_menu.request_start(Role::guest, "PARIS-CNR", "127.0.0.1", 42942, false);
    assert(bad.has_value());
    assert(!host_menu.admitted(bad->ticket, gctx, 1, false));
    assert(host_menu.state() == State::failed);
    assert(host_menu.failure() == Failure::version_mismatch);

    std::cout << "lobby_menu: all checks passed\n";
    return 0;
}
