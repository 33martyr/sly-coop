#include "session_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <map>
#include <utility>
#include <vector>

using namespace slycoop::bus05469;

namespace {

struct WireFrame {
    std::uint8_t dest{};
    std::uint8_t from_slot{};
    std::vector<std::uint8_t> bytes;
};

struct Harness {
    std::vector<WireFrame> to_host;
    std::vector<WireFrame> to_clients;
    std::array<bool, slots> host_dropped{};
    std::array<bool, slots> client_dropped{};
    Core host;
    std::array<Core*, slots> clients{};
    std::vector<std::unique_ptr<Core>> client_storage;

    explicit Harness(Config host_cfg, std::uint64_t session = 0x12345678ULL, std::uint32_t world = 2)
        : host(
              true,
              [this](std::uint8_t dest, std::span<const std::uint8_t> b) {
                  to_clients.push_back({dest, 0, {b.begin(), b.end()}});
                  return true;
              },
              [this](std::uint8_t slot, bool) {
                  if (slot < slots) host_dropped[slot] = true;
              }) {
        const bool ok = host.start_host(host_cfg, session, world, 0);
        assert(ok);
        client_storage.resize(slots);
        for (std::uint8_t i = 1; i < slots; ++i) {
            client_storage[i] = std::make_unique<Core>(
                false,
                [this, i](std::uint8_t dest, std::span<const std::uint8_t> b) {
                    assert(dest == 0);
                    to_host.push_back({0, i, {b.begin(), b.end()}});
                    return true;
                },
                [this, i](std::uint8_t, bool) { client_dropped[i] = true; });
            clients[i] = client_storage[i].get();
        }
    }

    void connect_client(std::uint8_t slot, Config cfg, std::uint64_t now) {
        host_dropped[slot] = false;
        client_dropped[slot] = false;
        assert(clients[slot]->configure(cfg));
        host.connected(slot, now);
        clients[slot]->connected(slot, now);
    }

    void pump(std::uint64_t now) {
        for (int guard = 0; guard < 16; ++guard) {
            if (to_host.empty() && to_clients.empty()) break;
            auto hq = std::exchange(to_host, {});
            for (const auto& f : hq) {
                host.ingest(f.from_slot, f.bytes, now);
            }
            auto cq = std::exchange(to_clients, {});
            for (const auto& f : cq) {
                if (f.dest > 0 && f.dest < slots && clients[f.dest]) {
                    clients[f.dest]->ingest(0, f.bytes, now);
                }
            }
        }
    }
};

constexpr std::uint64_t all_caps =
    native_roots | controls | world | mission | appearance | combat | minigame | chat;

void test_eight_slots_and_generation_reuse() {
    Config cfg{all_caps, native_roots | controls};
    Harness h(cfg);

    for (std::uint8_t s = 1; s < slots; ++s) {
        h.connect_client(s, cfg, 10);
    }
    h.pump(10);
    h.host.tick(10);
    h.pump(10);

    // All 8 slots (0..7) active.
    assert(h.host.ready());
    for (std::uint8_t s = 0; s < slots; ++s) {
        assert(bool(h.host.peers()[s]));
        assert(h.host.peers()[s].identity.slot == s);
        assert(h.host.peers()[s].identity.generation == 1);
    }
    for (std::uint8_t s = 1; s < slots; ++s) {
        assert(h.clients[s]->ready());
        assert(h.clients[s]->identity().slot == s);
        assert(h.clients[s]->identity().generation == 1);
    }

    // Slot 8 (>= slots) cannot be admitted.
    h.host.connected(8, 20);
    assert(h.host.stats().admissions == 7);

    // Release slot 3 and reconnect: generation must increment to 2.
    h.host.disconnected(3);
    h.clients[3]->disconnected(0);
    h.clients[3]->reset();
    assert(!h.host.peers()[3]);
    h.host.tick(30);
    h.pump(30);

    h.connect_client(3, cfg, 40);
    h.pump(40);
    h.host.tick(40);
    h.pump(40);
    assert(bool(h.host.peers()[3]));
    assert(h.host.peers()[3].identity.generation == 2);
    assert(h.clients[3]->identity().generation == 2);
    // Other clients observe new generation for slot 3.
    assert(h.clients[1]->peers()[3].identity.generation == 2);
}

void test_world_epoch_and_duplicate_rejection() {
    Config cfg{all_caps, native_roots | minigame};
    Harness h(cfg, 0xCAFEBABEULL, 2);
    h.connect_client(1, cfg, 0);
    h.connect_client(2, cfg, 0);
    h.pump(0);
    h.host.tick(0);
    h.pump(0);

    const std::vector<std::uint8_t> payload{1, 2, 3, 4};
    assert(h.clients[1]->send(Channel::mode, payload));
    // Capture the raw frame to replay later.
    assert(h.to_host.size() == 1);
    auto replayed = h.to_host[0];
    h.pump(10);
    auto got = h.host.take();
    assert(got.messages.size() == 1);
    assert(got.messages[0].channel == Channel::mode);
    assert(got.messages[0].data == payload);

    // Replay same sequence -> rejected as duplicate.
    h.host.ingest(replayed.from_slot, replayed.bytes, 15);
    assert(h.host.stats().duplicate == 1);
    assert(h.host.take().messages.empty());

    // Host reloads same map (world=2) -> world_epoch bumps from 1 to 2.
    assert(h.host.set_world(2));
    h.pump(20);
    assert(h.host.identity().world_epoch == 2);
    assert(h.clients[1]->identity().world_epoch == 2);
    assert(h.clients[2]->identity().world_epoch == 2);

    // Old epoch packet replayed -> rejected as stale.
    h.host.ingest(replayed.from_slot, replayed.bytes, 25);
    assert(h.host.stats().stale >= 1);

    // Host broadcast over Channel::mode reaches both capable guests.
    const std::vector<std::uint8_t> snap{9, 8, 7};
    assert(h.host.broadcast(Channel::mode, snap) == 2);
    h.pump(30);
    auto c1 = h.clients[1]->take();
    auto c2 = h.clients[2]->take();
    assert(c1.messages.size() == 1 && c1.messages[0].data == snap);
    assert(c2.messages.size() == 1 && c2.messages[0].data == snap);
}

void test_capability_and_version_rejection() {
    Config host_cfg{native_roots | controls | minigame, native_roots | minigame};
    Harness h(host_cfg);

    // Guest missing required minigame capability -> rejected.
    Config weak_cfg{native_roots | controls, native_roots};
    h.connect_client(1, weak_cfg, 0);
    h.pump(0);
    assert(h.host_dropped[1]);
    assert(h.host.stats().rejections == 1);
    assert(h.clients[1]->terminal());
    assert(!h.clients[1]->ready());

    // Guest sending mismatched wire build -> rejected.
    h.host.connected(2, 10);
    wire::Packet bad;
    bad.kind = wire::Kind::hello;
    bad.build = native_build + 1;
    bad.data = wire::hello(host_cfg);
    auto enc = wire::encode(bad);
    h.host.ingest(2, enc, 10);
    assert(h.host_dropped[2]);
    assert(h.host.stats().invalid >= 1);
    assert(h.host.stats().rejections == 2);
}

void test_one_way_loss_and_timeout() {
    Config cfg{native_roots | controls, native_roots};
    Harness h(cfg);
    h.connect_client(1, cfg, 0);
    h.pump(0);
    h.host.tick(0);
    h.pump(0);
    assert(h.host.peers()[1]);

    // Advance past heartbeat so ping is sent, drop all client->host frames (one-way loss).
    for (std::uint64_t t = heartbeat_ms; t <= deadline_ms + 500; t += heartbeat_ms) {
        h.host.tick(t);
        h.to_host.clear(); // simulate total client -> host loss
        auto cq = std::exchange(h.to_clients, {});
        for (const auto& f : cq) h.clients[f.dest]->ingest(0, f.bytes, t);
        h.to_host.clear();
    }
    assert(h.host_dropped[1]);
    assert(!h.host.peers()[1]);
    assert(h.host.stats().timeouts >= 1);
}

} // namespace

int main() {
    test_eight_slots_and_generation_reuse();
    test_world_epoch_and_duplicate_rejection();
    test_capability_and_version_rejection();
    test_one_way_loss_and_timeout();
    std::cout << "session_bus: all checks passed\n";
    return 0;
}
