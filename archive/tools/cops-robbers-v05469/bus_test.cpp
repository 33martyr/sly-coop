#include "bus_adapter.hpp"

#include <array>
#include <cassert>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

namespace b = slycoop::bus05469;
namespace cnr = slycoop::cnr05469;
namespace cb = slycoop::cnr05469::bus;

namespace {

struct WireFrame {
    std::uint8_t dest{};
    std::uint8_t from_slot{};
    b::Bytes bytes;
};

struct MultiPeerPump {
    std::vector<WireFrame> to_host;
    std::vector<WireFrame> to_clients;
    b::Core host;
    std::array<std::unique_ptr<b::Core>, 4> guests;
    cb::HostAdapter host_adapter;
    std::array<cb::GuestMirror, 4> guest_mirrors;
    std::uint64_t now = 0;

    MultiPeerPump()
        : host(
              true,
              [this](std::uint8_t dest, std::span<const std::uint8_t> data) {
                  to_clients.push_back({dest, 0, {data.begin(), data.end()}});
                  return true;
              },
              [](std::uint8_t, bool) {}) {
        const b::Config cfg{b::native_roots | b::controls | b::minigame,
                            b::native_roots | b::minigame};
        assert(host.start_host(cfg, 0xC0952026ULL, 2, now));
        for (std::uint8_t i = 1; i <= 3; ++i) {
            guests[i] = std::make_unique<b::Core>(
                false,
                [this, i](std::uint8_t dest, std::span<const std::uint8_t> data) {
                    assert(dest == 0);
                    to_host.push_back({0, i, {data.begin(), data.end()}});
                    return true;
                },
                [](std::uint8_t, bool) {});
            assert(guests[i]->configure(cfg));
            host.connected(i, now);
            guests[i]->connected(i, now);
        }
        pump();
        host.tick(now);
        pump();
        host_adapter.sync_roster(host);
    }

    void pump() {
        for (int guard = 0; guard < 32; ++guard) {
            if (to_host.empty() && to_clients.empty()) break;
            auto hq = std::exchange(to_host, {});
            for (const auto& f : hq) {
                host.ingest(f.from_slot, f.bytes, now);
            }
            auto cq = std::exchange(to_clients, {});
            for (const auto& f : cq) {
                if (f.dest >= 1 && f.dest <= 3) {
                    guests[f.dest]->ingest(0, f.bytes, now);
                }
            }
        }
        // Drain host inbox into host_adapter
        auto hres = host.take();
        for (const auto& msg : hres.messages) {
            host_adapter.handle_message(host, msg, true);
        }
        // Broadcast updated snapshot if dirty
        if (host_adapter.broadcast_if_dirty(host) > 0) {
            auto cq = std::exchange(to_clients, {});
            for (const auto& f : cq) {
                if (f.dest >= 1 && f.dest <= 3) {
                    guests[f.dest]->ingest(0, f.bytes, now);
                }
            }
        }
        // Drain guest inboxes into guest_mirrors
        for (std::uint8_t i = 1; i <= 3; ++i) {
            auto gres = guests[i]->take();
            for (const auto& msg : gres.messages) {
                guest_mirrors[i].ingest(*guests[i], msg);
            }
        }
    }

    void assert_all_synced() const {
        const auto& hs = host_adapter.snapshot();
        for (std::uint8_t i = 1; i <= 3; ++i) {
            assert(guest_mirrors[i].has_snapshot());
            const auto& gs = guest_mirrors[i].snapshot();
            assert(gs.revision == hs.revision);
            assert(gs.phase == hs.phase);
            assert(gs.cops_score == hs.cops_score);
            assert(gs.robbers_score == hs.robbers_score);
            assert(gs.round_id == hs.round_id);
            assert(gs.key_owner == hs.key_owner);
        }
    }
};

} // namespace

int main() {
    MultiPeerPump net;

    // Configure 2v2 Cops & Robbers match (first to 1 point wins, 1 hit to jail, 2-tick countdown).
    cnr::Rules rules{};
    rules.cops_capacity = 2;
    rules.robbers_capacity = 2;
    rules.points_to_win = 1;
    rules.hits_to_jail = 1;
    rules.round_ticks = 900;
    rules.release_delay_ticks = 2;
    rules.hit_protection_ticks = 10;
    rules.rescue_protection_ticks = 10;
    rules.timeout_winner = cnr::Team::robbers;

    assert(net.host_adapter.game().configure(rules));
    // Host (slot 0) chooses cops; guests 1..3 request teams over Channel::mode.
    assert(net.host_adapter.game().choose_team({0, 1}, cnr::Team::cops, true));
    assert(net.guest_mirrors[1].request_team(*net.guests[1], cnr::Team::cops));
    assert(net.guest_mirrors[2].request_team(*net.guests[2], cnr::Team::robbers));
    assert(net.guest_mirrors[3].request_team(*net.guests[3], cnr::Team::robbers));
    net.pump();
    net.assert_all_synced();

    // Start round 1 (arena context = 100) -> countdown -> active.
    assert(net.host_adapter.game().start_match(100));
    net.pump();
    assert(net.host_adapter.snapshot().phase == cnr::Phase::countdown);
    net.assert_all_synced();

    assert(net.host_adapter.game().tick());
    assert(net.host_adapter.game().tick());
    net.pump();
    assert(net.host_adapter.snapshot().phase == cnr::Phase::active);
    net.assert_all_synced();

    // Spoofed snapshot sent by guest 2 must be rejected by host adapter.
    auto fake_snap = cb::encode_snapshot(net.host_adapter.snapshot());
    assert(!fake_snap.empty());
    assert(net.guests[2]->send(b::Channel::mode, fake_snap));
    const auto rev_before = net.host_adapter.snapshot().revision;
    net.pump();
    assert(net.host_adapter.snapshot().revision == rev_before);

    // Cop (slot 0) captures robber (slot 2).
    assert(net.host_adapter.game().observed_hit({{0, 1}, 100, 1, 1}, {2, 1}, true, false) == cnr::Result::captured);
    net.pump();
    assert(net.guest_mirrors[2].snapshot().members[2].jailed);
    net.assert_all_synced();

    // Free robber (slot 3) picks up key and rescues robber (slot 2).
    assert(net.host_adapter.game().observed_key_pickup({{3, 1}, 100, 1, 1}, true) == cnr::Result::accepted);
    net.pump();
    assert(net.guest_mirrors[3].snapshot().key_owner == (cnr::Peer{3, 1}));
    net.assert_all_synced();

    assert(net.host_adapter.game().observed_rescue({{3, 1}, 100, 1, 2}, true) == cnr::Result::released);
    net.pump();
    assert(!net.guest_mirrors[2].snapshot().members[2].jailed);
    assert(!net.guest_mirrors[3].snapshot().key_owner.has_value());
    net.assert_all_synced();

    // Stale snapshot rejected by guest mirror.
    b::Message stale_msg{net.host.identity(), 2, b::Channel::mode, 999, fake_snap};
    assert(!net.guest_mirrors[1].ingest(*net.guests[1], stale_msg));

    // Cops jail both robbers (after rescue protection expires) -> cops win round & match!
    for (int t = 0; t < 10; ++t) {
        assert(net.host_adapter.game().tick());
    }
    assert(net.host_adapter.game().observed_hit({{0, 1}, 100, 1, 2}, {2, 1}, true, false) == cnr::Result::captured);
    assert(net.host_adapter.game().observed_hit({{1, 1}, 100, 1, 1}, {3, 1}, true, false) == cnr::Result::scored);
    net.pump();
    assert(net.host_adapter.snapshot().phase == cnr::Phase::finished);
    assert(net.host_adapter.snapshot().match_winner == cnr::Team::cops);
    assert(net.host_adapter.snapshot().cops_score == 1);
    net.assert_all_synced();

    // World epoch change while a new match is active cancels it safely (arena_lost).
    assert(net.host_adapter.game().return_to_lobby());
    assert(net.host_adapter.game().start_match(101));
    assert(net.host_adapter.snapshot().phase == cnr::Phase::countdown);
    assert(net.host.set_world(3));
    net.pump();
    net.host_adapter.sync_roster(net.host);
    net.pump();
    assert(net.host_adapter.snapshot().phase == cnr::Phase::aborted);
    assert(net.host_adapter.snapshot().reason == cnr::Reason::arena_lost);
    net.assert_all_synced();

    std::cout << "cnr_bus_integration: all checks passed\n";
    return 0;
}
