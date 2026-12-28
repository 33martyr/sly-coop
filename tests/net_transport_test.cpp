// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Real loopback integration tests; no game, Internet host, or other service needed.
#include "net_transport.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace slycoop::net;

namespace {
using Bytes = std::vector<std::uint8_t>;
using Log = std::vector<Event>;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void append(Log& dst, Log src) {
    dst.insert(dst.end(), std::make_move_iterator(src.begin()), std::make_move_iterator(src.end()));
}
bool has(const Log& events, Kind kind, std::uint8_t peer, const Bytes& data = {}) {
    return std::any_of(events.begin(), events.end(), [&](const Event& e) {
        return e.kind == kind && e.peer == peer && e.data == data;
    });
}
struct Room {
    Host host;
    std::array<Client,8> clients;
    Log hlog;
    std::array<Log,8> logs;
    void tick() {
        append(hlog, host.poll());
        for (std::size_t i = 0; i < clients.size(); ++i) append(logs[i], clients[i].poll());
    }
    template <class F> void until(F goal, const char* message) {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        do {
            tick();
            if (goal()) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < limit);
        throw std::runtime_error(message);
    }
    void join(std::size_t i, const std::string& code = "DEMO-7") {
        logs[i].clear();
        require(clients[i].connect(code,"127.0.0.1",host.port()), "start join");
    }
};

void run() {
    Room r;
    require(!r.host.listen("x"), "reject short lobby code");
    require(!r.host.listen("DEMO-7","host.test"), "listen accepts numeric IPv4 only");
    require(r.host.listen("DEMO-7"), "listen on automatic loopback port");
    require(r.host.port() != 0, "bound port assigned by the OS");
    auto& a = r.clients[0];
    require(!a.connect("DEMO-7","127.0.0.1",0), "reject zero destination port");
    require(!a.send({}), "no messages before admission");

    r.join(7,"NOPE-7");
    r.until([&]{
        return has(r.logs[7],Kind::rejected,0,{static_cast<std::uint8_t>(RejectReason::wrong_room)});
    }, "wrong-room rejection not delivered");
    require(!r.clients[7].connected() && r.hlog.empty(), "bad room did not consume a player slot");

    r.join(0);
    r.until([&]{ return a.connected() && has(r.hlog,Kind::joined,a.peer_id()); }, "first guest admission");
    const auto id = a.peer_id();
    require(id > 0 && id < max_players && has(r.logs[0],Kind::joined,id), "same assigned id on both ends");
    require(!r.host.send(0,{}), "cannot send to host slot as guest");
    require(!r.host.send(max_players,{}), "cannot send out of range");

    Bytes large(max_payload);
    for (std::size_t i=0; i<large.size(); ++i) large[i] = static_cast<std::uint8_t>(i % 251);
    require(!a.send(Bytes(max_payload+1)) && !r.host.send(id,Bytes(max_payload+1)), "reject overlong payloads");
    require(a.send(large) && a.send({}) && a.send(Bytes{1,2}) && a.send(Bytes{0,255,1}), "queue four frames");
    r.until([&]{
        return has(r.hlog,Kind::message,id,Bytes{0,255,1});
    }, "client-to-host data delivery");
    std::vector<Bytes> payloads;
    for (const auto& e:r.hlog) if (e.kind == Kind::message && e.peer == id) payloads.push_back(e.data);
    require(payloads == std::vector<Bytes>{large,{},Bytes{1,2},Bytes{0,255,1}}, "exact frame bytes and order");
    require(r.host.send(id,large), "queue host reply");
    r.until([&]{return has(r.logs[0],Kind::message,0,large);}, "reply identified as host including 16KiB body");

    // Capacity and slot lifetime: the host occupies the eighth player slot.
    for (unsigned i=1; i<7; ++i) r.join(i);
    r.until([&]{
        return std::all_of(r.clients.begin(),r.clients.begin()+7,[](const Client& c){return c.connected();});
    }, "seven clients joined");
    std::set<std::uint8_t> slots;
    for (unsigned i=0;i<7;++i) slots.insert(r.clients[i].peer_id());
    require(slots == std::set<std::uint8_t>{1,2,3,4,5,6,7}, "seven distinct host-owned slot IDs");
    r.join(7);
    r.until([&]{return has(r.logs[7],Kind::rejected,0,{static_cast<std::uint8_t>(RejectReason::full)});},
            "eighth guest should be refused");
    require(!r.clients[7].connected(), "refused client is not active");

    const Bytes notice{0xa5,0,7};
    require(r.host.broadcast(notice), "queue message for all guests");
    r.until([&]{
        for (unsigned i=0;i<7;++i) if (!has(r.logs[i],Kind::message,0,notice)) return false;
        return true;
    }, "broadcast reached every admitted guest");
    require(!has(r.logs[7],Kind::message,0,notice), "refused client excluded");

    // A slow peer cannot grow the host queue without limit; failed broadcasts
    // are not partially enqueued for the other six peers.
    const Bytes pressure(max_payload,0x3c);
    unsigned queued = 0;
    while (queued < 128 && r.host.send(id,pressure)) ++queued;
    require(queued > 0 && queued < 128, "finite outgoing queue");
    require(!r.host.broadcast(pressure), "full peer makes broadcast fail atomically");
    r.until([&]{
        return std::count_if(r.logs[0].begin(),r.logs[0].end(),[&](const Event& e) {
            return e.kind==Kind::message && e.data==pressure;
        }) == queued;
    },"queued frames drain normally");
    for (unsigned i=1;i<7;++i)
        require(!has(r.logs[i],Kind::message,0,pressure),"failed broadcast has no other recipients");
    require(r.host.broadcast(pressure),"broadcast resumes after drain");
    r.until([&]{
        for (unsigned i=1;i<7;++i) if (!has(r.logs[i],Kind::message,0,pressure)) return false;
        return true;
    },"flow control recovers after drain");

    const auto released = r.clients[3].peer_id();
    r.clients[3].close();
    r.until([&]{return has(r.hlog,Kind::left,released);}, "closed guest slot removed");
    require(!r.host.send(released,notice), "not delivering to closed connection");
    r.join(7);
    r.until([&]{return r.clients[7].connected();}, "previously refused guest can retry");
    require(r.clients[7].peer_id()==released, "only free slot reused");
    require(r.clients[7].send(Bytes{0,7,0}),"send from reused slot");
    r.until([&]{return has(r.hlog,Kind::message,released,Bytes{0,7,0});}, "new socket identified by its slot");

    r.host.stop();
    require(r.host.port()==0 && !r.host.broadcast(notice),"stopped host rejects sends");
    r.until([&]{
        for (unsigned i=0;i<8;++i)
            if (i!=3 && (!has(r.logs[i],Kind::disconnected,0) || r.clients[i].connected())) return false;
        return true;
    }, "all connected clients observe host shutdown");
    require(r.host.listen("NEXT-ROOM"),"host object reusable after stop");
    r.join(0,"NEXT-ROOM");
    r.until([&]{return a.connected();},"client object reusable in a new room");
    require(a.peer_id()==1,"restarted room has fresh slots");
}
} // namespace

int main() {
    try { run(); std::cout << "net_transport_test: loopback, framing, capacity and reconnect OK\n"; return 0; }
    catch (const std::exception& e) {
        std::cerr << "net_transport_test: " << e.what() << '\n'; return 1;
    }
}
