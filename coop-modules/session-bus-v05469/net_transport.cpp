// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "net_transport.hpp"
#include "coop-shared/net_guard.hpp"
#include "coop-shared/squeeze.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <string_view>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace slycoop::net {
namespace {
using Bytes = std::vector<std::uint8_t>;
using Clock = std::chrono::steady_clock;
constexpr std::size_t queue_limit = 128 * 1024;
constexpr std::size_t max_sockets = 16; // includes unauthenticated handshakes
constexpr auto handshake_limit = std::chrono::seconds(6);
constexpr std::size_t header = 8;
enum class Frame : std::uint8_t { hello = 1, welcome, reject, data, challenge, small };
enum class Action { next, stop, bad };

#ifdef _WIN32
using socket_t = SOCKET;
using socklen = int;
constexpr socket_t invalid_socket = INVALID_SOCKET;
int socket_error() { return WSAGetLastError(); }
bool blocked(int e) { return e == WSAEWOULDBLOCK; }
bool in_progress(int e) {
    return blocked(e) || e == WSAEINPROGRESS || e == WSAEALREADY;
}
bool interrupted(int e) { return e == WSAEINTR; }
void drop(socket_t s) { closesocket(s); }
bool sockets_ready() {
    struct Runtime {
        bool ok;
        Runtime() { WSADATA w{}; ok = WSAStartup(MAKEWORD(2, 2), &w) == 0; }
        ~Runtime() { if (ok) WSACleanup(); }
    };
    static Runtime runtime;
    return runtime.ok;
}
bool set_nonblocking(socket_t s) {
    u_long flag = 1;
    return ioctlsocket(s, FIONBIO, &flag) == 0;
}
int connect_ready(socket_t s) {
    fd_set w, e;
    FD_ZERO(&w); FD_ZERO(&e); FD_SET(s, &w); FD_SET(s, &e);
    timeval zero{};
    return ::select(0, nullptr, &w, &e, &zero);
}
#else
using socket_t = int;
using socklen = socklen_t;
constexpr socket_t invalid_socket = -1;
int socket_error() { return errno; }
bool blocked(int e) { return e == EAGAIN || e == EWOULDBLOCK; }
bool in_progress(int e) {
    return blocked(e) || e == EINPROGRESS || e == EALREADY;
}
bool interrupted(int e) { return e == EINTR; }
void drop(socket_t s) { ::close(s); }
bool sockets_ready() { return true; }
bool set_nonblocking(socket_t s) {
    int flags = fcntl(s, F_GETFL, 0), fdflags = fcntl(s, F_GETFD, 0);
    return flags >= 0 && fdflags >= 0 &&
           fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0 &&
           fcntl(s, F_SETFD, fdflags | FD_CLOEXEC) == 0;
}
int connect_ready(socket_t s) {
    pollfd p{s, POLLOUT, 0};
    return ::poll(&p, 1, 0);
}
#endif

// The OS owns the socket until this object is destroyed/reset.
struct Socket {
    socket_t v{invalid_socket};
    Socket() = default;
    explicit Socket(socket_t s) : v(s) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept : v(std::exchange(other.v, invalid_socket)) {}
    Socket& operator=(Socket&& other) noexcept {
        if (this != &other) { reset(); v = std::exchange(other.v, invalid_socket); }
        return *this;
    }
    ~Socket() { reset(); }
    explicit operator bool() const { return v != invalid_socket; }
    void reset() { if (*this) { drop(v); v = invalid_socket; } }
};

void option(socket_t s, int lvl, int name) {
    const int v = 1;
    (void)setsockopt(s, lvl, name, reinterpret_cast<const char*>(&v), sizeof(v));
}

void configure_peer(socket_t s) {
    option(s, IPPROTO_TCP, TCP_NODELAY);
    option(s, SOL_SOCKET, SO_KEEPALIVE);
#ifdef SO_NOSIGPIPE
    option(s, SOL_SOCKET, SO_NOSIGPIPE);
#endif
}

bool get_address(const std::string& ip, std::uint16_t port, sockaddr_in& addr) {
    addr = {}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
    return ip.find('\0') == std::string::npos
        && inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) == 1;
}

bool valid_code(std::string_view code) {
    if (code.size() < 4 || code.size() > 32) return false;
    return std::all_of(code.begin(), code.end(), [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9') || c == '-';
    });
}

std::string os_error(const char* operation, int err) {
    return std::string(operation) + " (socket error " + std::to_string(err) + ")";
}

// S2COOP_NET_TRACE: what the bytes are spent on, by the kind of message (its first four letters).
bool trace_sizes() { static const bool on = std::getenv("S2COOP_NET_TRACE") != nullptr; return on; }
void count_sizes(std::span<const std::uint8_t> b, std::size_t packed) {
    struct Sum { std::size_t n = 0, raw = 0, small = 0; };
    static std::map<std::string,Sum> sums;
    static auto told = Clock::now();
    std::string kind;
    for (std::size_t i = 4; i + 4 <= b.size() && i < 90 && kind.empty(); ++i)
        if (std::all_of(b.begin() + std::ptrdiff_t(i), b.begin() + std::ptrdiff_t(i + 3), [](unsigned char c) { return c >= 'A' && c <= 'Z'; }) &&
            ((b[i + 3] >= '0' && b[i + 3] <= '9') || (b[i + 3] >= 'A' && b[i + 3] <= 'Z')))
            kind.assign(b.begin() + std::ptrdiff_t(i), b.begin() + std::ptrdiff_t(i + 4));
    auto& s = sums[kind]; ++s.n; s.raw += b.size(); s.small += packed;
    const std::chrono::duration<double> t = Clock::now() - told;
    if (t.count() < 5) return;
    told = Clock::now();
    for (const auto& [k,v] : sums)
        std::fprintf(stderr, "[Net] %s %.0f a second, %zu -> %zu bytes each, %.1f kB/s\n", k.empty() ? "?" : k.c_str(), v.n / t.count(), v.raw / v.n, v.small / v.n, v.small / t.count() / 1000);
    sums.clear();
}

struct Peer {
    Socket sock;
    Bytes rx, tx;
    std::size_t sent = 0;
    Clock::time_point since = Clock::now();
    std::uint8_t slot = 0;
    std::uint32_t ip = 0;
    std::array<std::uint8_t,32> challenge{};
    bool closing = false;
    squeeze::Packer packer; squeeze::Unpacker unpacker; unsigned plain = 0;
    explicit Peer(Socket s) : sock(std::move(s)) {}
    std::size_t pending() const { return tx.size() - sent; }
    bool fits(std::size_t n) const {
        return n <= max_payload && pending() <= queue_limit - header - n;
    }
    bool queue(Frame kind, std::span<const std::uint8_t> data) {
        if (!fits(data.size())) return false;
        // The first messages go as they are: they tell an older version that it is one.
        Bytes packed;
        if (kind == Frame::data && ++plain > 24 && !(packed = packer.pack(data)).empty()) { kind = Frame::small; if (trace_sizes()) count_sizes(data, packed.size()); data = packed; }
        else if (trace_sizes()) count_sizes(data, data.size());
        if (sent && (sent >= 8192 || tx.size() + header + data.size() > queue_limit)) {
            tx.erase(tx.begin(), tx.begin() + static_cast<std::ptrdiff_t>(sent));
            sent = 0;
        }
        auto n = static_cast<std::uint32_t>(data.size());
        const std::uint8_t prefix[header] = {
            'S','C',1,static_cast<std::uint8_t>(kind),
            static_cast<std::uint8_t>(n >> 24),static_cast<std::uint8_t>(n >> 16),
            static_cast<std::uint8_t>(n >> 8),static_cast<std::uint8_t>(n)};
        tx.insert(tx.end(), std::begin(prefix), std::end(prefix));
        tx.insert(tx.end(), data.begin(), data.end());
        return true;
    }
};

// A fixed per-poll work budget keeps one busy peer from monopolizing a game frame.
bool flush(Peer& p) {
    std::size_t budget = 32 * 1024;
    for (unsigned calls = 0; calls < 16 && budget && p.pending(); ++calls) {
        const auto count = static_cast<int>(std::min(p.pending(), budget));
        int flags = 0;
#ifdef MSG_NOSIGNAL
        flags = MSG_NOSIGNAL;
#endif
        const auto n = ::send(p.sock.v,
            reinterpret_cast<const char*>(p.tx.data() + p.sent), count, flags);
        if (n > 0) { p.sent += static_cast<std::size_t>(n); budget -= static_cast<std::size_t>(n); }
        else if (n == 0) return false;
        else {
            const auto e = socket_error();
            if (blocked(e)) break;
            if (!interrupted(e)) return false;
        }
    }
    if (!p.pending()) { p.tx.clear(); p.sent = 0; }
    return true;
}

// Validates the wire frame before calling the application handler. Length is
// independent of CPU endianness and object layout. Fragmented frames are kept
// for the next poll; several small frames in one TCP segment remain separate.
template<class Callback>
bool receive(Peer& p, Callback&& cb) {
    std::array<std::uint8_t,4096> tmp{};
    std::size_t offset = 0, read_bytes = 0, frames = 0;
    bool ok = true, done = false;
    for (unsigned calls = 0; !done; ) {
        while (p.rx.size() - offset >= header) {
            const auto* h = p.rx.data() + offset;
            if (h[0] != 'S' || h[1] != 'C' || h[2] != 1 || h[3] < 1 || h[3] > 6)
                return false;
            const auto n = (std::uint32_t(h[4]) << 24) | (std::uint32_t(h[5]) << 16) |
                           (std::uint32_t(h[6]) << 8) | std::uint32_t(h[7]);
            if (n > max_payload) return false;
            if (p.rx.size() - offset - header < n) break;
            auto action = cb(static_cast<Frame>(h[3]),
                             std::span<const std::uint8_t>(h + header, n));
            offset += header + n;
            if (action == Action::bad) return false;
            if (action == Action::stop || ++frames >= 64) { done = true; break; }
        }
        if (done || calls >= 16 || read_bytes >= 32 * 1024) break;
        ++calls;
        const auto n = ::recv(p.sock.v, reinterpret_cast<char*>(tmp.data()),
                              static_cast<int>(tmp.size()), 0);
        if (n > 0) {
            p.rx.insert(p.rx.end(), tmp.begin(), tmp.begin() + n);
            read_bytes += static_cast<std::size_t>(n);
            if (p.rx.size() - offset > max_payload + header + tmp.size()) return false;
        } else if (n == 0) { ok = false; break; }
        else {
            const auto e = socket_error();
            if (blocked(e)) break;
            if (!interrupted(e)) { ok = false; break; }
        }
    }
    if (offset) p.rx.erase(p.rx.begin(), p.rx.begin() + static_cast<std::ptrdiff_t>(offset));
    return ok;
}

} // namespace

struct Host::Impl {
    Socket listener;
    std::string code, error;
    std::uint16_t port = 0;
    std::vector<Peer> peers;
    std::set<std::uint32_t> banned;
    struct Misses { unsigned n = 0; Clock::time_point last{}; };
    std::map<std::uint32_t,Misses> misses;   // wrong codes per address
    bool guessing(std::uint32_t ip) {
        const auto at = misses.find(ip);
        if (at == misses.end()) return false;
        if (Clock::now() - at->second.last > std::chrono::minutes(10)) { misses.erase(at); return false; }
        return at->second.n >= 10;
    }
    std::uint8_t first_free() const {
        for (std::uint8_t k = 1; k < max_players; ++k)
            if (std::none_of(peers.begin(), peers.end(),
                [k](const Peer& p){return p.slot == k;})) return k;
        return 0;
    }
};

Host::Host() : p_(std::make_unique<Impl>()) {}
Host::~Host() = default;
void Host::stop() {
    p_->peers.clear(); p_->listener.reset(); p_->code.clear(); p_->port = 0; p_->banned.clear(); p_->misses.clear();
}
std::uint16_t Host::port() const { return p_->port; }
const std::string& Host::last_error() const { return p_->error; }

bool Host::listen(std::string code, std::string address, std::uint16_t port) {
    stop(); p_->error.clear();
    sockaddr_in addr{};
    if (!valid_code(code)) { p_->error = "Room code must be 4-32 ASCII letters, digits or hyphens"; return false; }
    if (!sockets_ready()) { p_->error = "Socket runtime unavailable"; return false; }
    if (!get_address(address,port,addr)) { p_->error = "Expected a numeric IPv4 bind address"; return false; }
    Socket s(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!s || !set_nonblocking(s.v)) { p_->error = os_error("Cannot initialize listener",socket_error()); return false; }
#ifdef _WIN32
    option(s.v, SOL_SOCKET, SO_EXCLUSIVEADDRUSE);
#else
    option(s.v, SOL_SOCKET, SO_REUSEADDR);
#endif
    if (::bind(s.v, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(s.v, static_cast<int>(max_sockets)) != 0) {
        p_->error = os_error("Cannot bind/listen",socket_error()); return false;
    }
    socklen sz = sizeof(addr);
    if (::getsockname(s.v, reinterpret_cast<sockaddr*>(&addr), &sz) != 0) {
        p_->error = os_error("Cannot inspect bound port",socket_error()); return false;
    }
    p_->listener = std::move(s); p_->code = std::move(code); p_->port = ntohs(addr.sin_port);
    return true;
}

std::vector<Event> Host::poll() {
    std::vector<Event> events;
    if (!p_->listener) return events;
    for (unsigned i = 0; i < 8; ++i) {
        sockaddr_in from{}; socklen fromSize = sizeof(from);
        Socket s(::accept(p_->listener.v,reinterpret_cast<sockaddr*>(&from),&fromSize));
        if (!s) {
            const int e = socket_error();
            if (interrupted(e)) continue;
            if (!blocked(e)) p_->error = os_error("Accept failed",e);
            break;
        }
        if (p_->peers.size() >= max_sockets || !set_nonblocking(s.v)) continue;
        const std::uint32_t ip = ntohl(from.sin_addr.s_addr);
        if (p_->guessing(ip)) continue;
        configure_peer(s.v);
        auto& peer = p_->peers.emplace_back(std::move(s));
        peer.ip = ip;
        if (p_->banned.count(ip)) {
            const auto reason = static_cast<std::uint8_t>(RejectReason::banned);
            peer.closing = true; (void)peer.queue(Frame::reject,{&reason,1});
            continue;
        }
        try { std::random_device r; for (auto& b : peer.challenge) b = static_cast<std::uint8_t>(r()); }
        catch (...) { p_->peers.pop_back(); continue; }
        (void)peer.queue(Frame::challenge,peer.challenge);
    }
    for (auto it=p_->peers.begin(); it != p_->peers.end();) {
        auto& peer = *it;
        bool ok = (peer.slot || Clock::now() - peer.since <= handshake_limit) &&
                  (!peer.closing || Clock::now() - peer.since <= handshake_limit);
        if (ok && !peer.closing) {
            ok = receive(peer,[&](Frame type, std::span<const std::uint8_t> data) {
                if (!peer.slot) {
                    if (type != Frame::hello || data.size() > 32) return Action::bad;
                    const bool matches = guard::same(data,guard::proof(p_->code,peer.challenge));
                    if (!matches) {
                        if (p_->misses.size() > 512) p_->misses.clear();
                        auto& m = p_->misses[peer.ip]; ++m.n; m.last = Clock::now();
                    } else p_->misses.erase(peer.ip);
                    const auto slot = matches ? p_->first_free() : std::uint8_t{0};
                    if (!slot) {
                        auto reason = static_cast<std::uint8_t>(
                            matches ? RejectReason::full : RejectReason::wrong_room);
                        peer.closing = true;
                        (void)peer.queue(Frame::reject,{&reason,1});
                        return Action::stop;
                    }
                    if (!peer.queue(Frame::welcome,{&slot,1})) return Action::bad;
                    peer.slot = slot; events.push_back({Kind::joined,slot,{}});
                    return Action::next;
                }
                if (type == Frame::small) {
                    auto full = peer.unpacker.unpack(data);
                    if (!full) return Action::bad;
                    events.push_back({Kind::message,peer.slot,std::move(*full)});
                    return Action::next;
                }
                if (type != Frame::data) return Action::bad;
                events.push_back({Kind::message,peer.slot,Bytes(data.begin(),data.end())});
                return Action::next;
            });
        }
        if (ok) ok = flush(peer);
        if (!ok || (peer.closing && !peer.pending())) {
            if (peer.slot) events.push_back({Kind::left,peer.slot,{}});
            it = p_->peers.erase(it);
        } else ++it;
    }
    return events;
}
bool Host::send(std::uint8_t id, std::span<const std::uint8_t> b) {
    if (!id || id >= max_players) return false;
    for (auto& peer : p_->peers) if (peer.slot == id && !peer.closing)
        return peer.queue(Frame::data,b);
    return false;
}
bool Host::ban(std::uint8_t id) {
    if (!id || id >= max_players) return false;
    for (const auto& p : p_->peers) if (p.slot == id) { p_->banned.insert(p.ip); return true; }
    return false;
}
void Host::disconnect(std::uint8_t id, bool drain) {
    if (!id || id >= max_players) return;
    for (auto it=p_->peers.begin(); it!=p_->peers.end(); ++it) if (it->slot==id) {
        if (drain && it->pending()) { it->closing=true; it->since=Clock::now(); }
        else p_->peers.erase(it);
        return;
    }
}
bool Host::broadcast(std::span<const std::uint8_t> b) {
    if (!p_->listener || b.size() > max_payload) return false;
    // All-or-none queuing: an overloaded peer can't create a partial broadcast.
    for (const auto& peer : p_->peers)
        if (peer.slot && !peer.closing && !peer.fits(b.size())) return false;
    for (auto& peer : p_->peers)
        if (peer.slot && !peer.closing) (void)peer.queue(Frame::data,b);
    return true;
}

struct Client::Impl {
    enum class Phase { down, connecting, handshake, active };
    Phase phase = Phase::down;
    std::unique_ptr<Peer> conn;
    std::string code,error;
    void reset() { conn.reset(); code.clear(); phase = Phase::down; }
    bool greet() {
        phase = Phase::handshake;   // the host speaks first: its challenge
        return true;
    }
};

Client::Client() : p_(std::make_unique<Impl>()) {}
Client::~Client() = default;
void Client::close() { p_->reset(); }
bool Client::connected() const { return p_->phase == Impl::Phase::active; }
std::uint8_t Client::peer_id() const { return connected() ? p_->conn->slot : 0; }
const std::string& Client::last_error() const { return p_->error; }

bool Client::connect(std::string code, std::string address, std::uint16_t port) {
    close(); p_->error.clear();
    if (!valid_code(code)) { p_->error = "Invalid room code"; return false; }
    sockaddr_in addr{};
    if (!sockets_ready()) { p_->error = "Socket runtime unavailable"; return false; }
    if (!port || !get_address(address,port,addr)) { p_->error = "Expected IPv4 peer address and nonzero port"; return false; }
    Socket s(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));
    if (!s || !set_nonblocking(s.v)) { p_->error = os_error("Cannot initialize client",socket_error()); return false; }
    configure_peer(s.v);
    const int rc = ::connect(s.v,reinterpret_cast<sockaddr*>(&addr),sizeof(addr));
    if (rc != 0) {
        const int e = socket_error();
        if (!in_progress(e)) { p_->error = os_error("Cannot connect",e); return false; }
    }
    p_->conn = std::make_unique<Peer>(std::move(s));
    p_->code = std::move(code); p_->phase = Impl::Phase::connecting;
    if (rc == 0 && !p_->greet()) { close(); p_->error = "Cannot queue handshake"; return false; }
    return true;
}

std::vector<Event> Client::poll() {
    std::vector<Event> events;
    using Phase = Impl::Phase;
    if (p_->phase == Phase::down) return events;
    auto& conn = *p_->conn;
    auto failed = [&](std::string what) {
        p_->error = std::move(what); p_->reset();
        events.push_back({Kind::disconnected,0,{}});
    };
    if (p_->phase != Phase::active && Clock::now() - conn.since > handshake_limit) {
        failed("Timed out connecting to the room"); return events;
    }
    if (p_->phase == Phase::connecting) {
        int ready = connect_ready(conn.sock.v);
        if (ready == 0 || (ready < 0 && interrupted(socket_error()))) return events;
        if (ready < 0) { failed(os_error("Connect poll failed",socket_error())); return events; }
        int e = 0; socklen sz = sizeof(e);
        if (getsockopt(conn.sock.v,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&e),&sz) != 0)
            e = socket_error();
        if (e) { failed(os_error("Connection failed",e)); return events; }
        if (!p_->greet()) { failed("Cannot queue handshake"); return events; }
    }
    if (!flush(conn)) { failed("Socket write failed"); return events; }
    bool rejected = false;
    bool ok = receive(conn,[&](Frame type,std::span<const std::uint8_t> data) {
        if (p_->phase == Phase::handshake) {
            if (type == Frame::challenge && data.size() == 32 && !p_->code.empty()) {
                const auto answer = guard::proof(p_->code,data);
                p_->code.clear();
                return conn.queue(Frame::hello,answer) ? Action::next : Action::bad;
            }
            if (type == Frame::reject && data.size()==1 &&
                (data[0] == static_cast<std::uint8_t>(RejectReason::wrong_room) ||
                 data[0] == static_cast<std::uint8_t>(RejectReason::full) ||
                 data[0] == static_cast<std::uint8_t>(RejectReason::banned))) {
                events.push_back({Kind::rejected,0,Bytes(data.begin(),data.end())});
                p_->error = data[0] == static_cast<std::uint8_t>(RejectReason::full) ? "Room full" :
                    data[0] == static_cast<std::uint8_t>(RejectReason::banned) ? "Banned" : "Wrong room code";
                rejected = true; return Action::stop;
            }
            if (type != Frame::welcome || data.size()!=1 || data[0]==0 || data[0]>=max_players)
                return Action::bad;
            conn.slot = data[0]; p_->phase = Phase::active;
            events.push_back({Kind::joined,conn.slot,{}}); return Action::next;
        }
        if (type == Frame::small) {
            auto full = conn.unpacker.unpack(data);
            if (!full) return Action::bad;
            events.push_back({Kind::message,0,std::move(*full)});
            return Action::next;
        }
        if (type != Frame::data) return Action::bad;
        events.push_back({Kind::message,0,Bytes(data.begin(),data.end())});
        return Action::next;
    });
    if (ok && !rejected && !flush(conn)) ok = false;   // the answer goes out at once
    if (rejected) p_->reset();
    else if (!ok) failed("Peer closed or sent an invalid frame");
    return events;
}
bool Client::send(std::span<const std::uint8_t> b) {
    return connected() && p_->conn->queue(Frame::data,b);
}

struct Beacon::Impl { Socket sock; };
Beacon::Beacon() : p_(std::make_unique<Impl>()) {}
Beacon::~Beacon() = default;
void Beacon::close() { p_->sock.reset(); }
bool Beacon::open(const std::string& address, std::uint16_t port) {
    close(); sockaddr_in addr{};
    if (!sockets_ready() || !get_address(address,port,addr)) return false;
    Socket s(::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP));
    if (!s || !set_nonblocking(s.v) || ::bind(s.v,reinterpret_cast<sockaddr*>(&addr),sizeof(addr)) != 0) return false;
    p_->sock = std::move(s); return true;
}
void Beacon::poll(const std::vector<std::uint8_t>& answer) {
    if (!p_->sock) return;
    for (unsigned n = 0; n < 8; ++n) {
        std::array<char,64> b{}; sockaddr_in from{}; socklen size = sizeof(from);
        const auto got = ::recvfrom(p_->sock.v,b.data(),static_cast<int>(b.size()),0,reinterpret_cast<sockaddr*>(&from),&size);
        if (got < 0) { if (blocked(socket_error())) return; continue; }
        if (std::string_view(b.data(),static_cast<std::size_t>(got)) != guard::ask) continue;
        std::array<char,16> text{};
        if (!inet_ntop(AF_INET,&from.sin_addr,text.data(),text.size())) continue;
        const auto r = guard::reach(text.data());
        if (r != guard::Reach::this_pc && r != guard::Reach::home) continue;   // the home network only
        (void)::sendto(p_->sock.v,reinterpret_cast<const char*>(answer.data()),static_cast<int>(answer.size()),0,reinterpret_cast<sockaddr*>(&from),size);
    }
}
} // namespace slycoop::net
