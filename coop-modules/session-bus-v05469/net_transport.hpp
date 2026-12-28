// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// An independent TCP transport for trusted test networks. Not compatible with
// Bandwidth of Thieves or Epic Online Services. No game data travels here
// unless the application explicitly serializes it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace slycoop::net {

inline constexpr std::size_t max_payload = 16 * 1024;
inline constexpr std::uint8_t max_players = 8; // host (0) + 7 guests (1..7)
enum class Kind { joined, left, message, rejected, disconnected };
enum class RejectReason : std::uint8_t { wrong_room = 1, full = 2, banned = 3 };

struct Event {
    Kind kind{};
    std::uint8_t peer{}; // actual connection identity; 0 means the host
    std::vector<std::uint8_t> data;
};

// These are non-blocking, single-thread APIs. Run poll() regularly on the
// owning thread. send()/broadcast() enqueue: success is NOT a delivery ACK.
// Use numeric IPv4 addresses. The room code never travels: the host sends random
// bytes, the guest answers with a digest of both (coop-shared/net_guard.hpp), and an
// address that keeps guessing is refused. What is said in the room is not encrypted.
class Host {
public:
    Host();
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;
    bool listen(std::string code, std::string address = "127.0.0.1",
                std::uint16_t port = 0);
    std::uint16_t port() const;
    std::vector<Event> poll(); // joined/left for guests, message with sender id
    bool send(std::uint8_t id, std::span<const std::uint8_t> bytes);
    bool broadcast(std::span<const std::uint8_t> bytes);
    void disconnect(std::uint8_t id, bool drain = false);
    bool ban(std::uint8_t id); // the address of this player may not come back until stop()
    void stop();
    const std::string& last_error() const;
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

// Answers "any rooms here?" on the home network with what `answer` returns.
class Beacon {
public:
    Beacon();
    ~Beacon();
    Beacon(const Beacon&) = delete;
    Beacon& operator=(const Beacon&) = delete;
    bool open(const std::string& address, std::uint16_t port);
    void close();
    void poll(const std::vector<std::uint8_t>& answer);
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

class Client {
public:
    Client();
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    bool connect(std::string code, std::string address, std::uint16_t port);
    // joined.peer is our assigned id. message.peer is 0. For rejected,
    // data[0] is a RejectReason. A rejected handshake never emits joined.
    std::vector<Event> poll();
    bool send(std::span<const std::uint8_t> bytes);
    bool connected() const;
    std::uint8_t peer_id() const; // 0 until the host acknowledges the room
    const std::string& last_error() const;
    void close();
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

} // namespace slycoop::net
