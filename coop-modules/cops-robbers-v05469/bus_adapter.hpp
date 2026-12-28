// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original Cops & Robbers adapter over the unified slycoop::bus05469::Core.
// Host owns the authoritative Game state; guests only send team requests and
// mirror strictly monotonic, host-signed snapshots over Channel::mode.
#include "rules.hpp"
#include "../session-bus-v05469/session_bus.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace slycoop::cnr05469::bus {

namespace b = slycoop::bus05469;

inline constexpr std::uint8_t wire_version = 1;
enum class MsgKind : std::uint8_t { snapshot = 1, team_request = 2 };

inline bool valid_phase(Phase p) noexcept {
    return static_cast<unsigned>(p) <= static_cast<unsigned>(Phase::aborted);
}
inline bool valid_reason(Reason r) noexcept {
    return static_cast<unsigned>(r) <= static_cast<unsigned>(Reason::round_exhausted);
}
inline bool valid_rules_or_empty(const Rules& r) noexcept {
    if (r == Rules{}) return true;
    return r.valid();
}

inline void write_header(b::Bytes& out, MsgKind kind) {
    out.push_back('C');
    out.push_back('N');
    out.push_back('R');
    out.push_back('1');
    b::wire::put(out, wire_version);
    b::wire::put(out, static_cast<std::uint8_t>(kind));
}

inline std::optional<MsgKind> read_header(std::span<const std::uint8_t>& in) noexcept {
    if (in.size() < 6 || in[0] != 'C' || in[1] != 'N' || in[2] != 'R' || in[3] != '1') {
        return std::nullopt;
    }
    in = in.subspan(4);
    std::uint8_t ver = 0, k = 0;
    if (!b::wire::get(in, ver) || !b::wire::get(in, k) || ver != wire_version) {
        return std::nullopt;
    }
    if (k != static_cast<std::uint8_t>(MsgKind::snapshot) &&
        k != static_cast<std::uint8_t>(MsgKind::team_request)) {
        return std::nullopt;
    }
    return static_cast<MsgKind>(k);
}

inline b::Bytes encode_team_request(Team desired) {
    if (!valid_team(desired)) return {};
    b::Bytes out;
    out.reserve(7);
    write_header(out, MsgKind::team_request);
    b::wire::put(out, static_cast<std::uint8_t>(desired));
    return out;
}

inline std::optional<Team> decode_team_request(std::span<const std::uint8_t> in) noexcept {
    auto kind = read_header(in);
    if (!kind || *kind != MsgKind::team_request) return std::nullopt;
    std::uint8_t raw = 0;
    if (!b::wire::get(in, raw) || !in.empty()) return std::nullopt;
    auto t = static_cast<Team>(raw);
    if (!valid_team(t)) return std::nullopt;
    return t;
}

inline b::Bytes encode_snapshot(const Snapshot& s) {
    if (!valid_rules_or_empty(s.rules) || !valid_phase(s.phase) || !valid_reason(s.reason) ||
        !valid_team(s.round_winner) || !valid_team(s.match_winner) || s.revision == 0) {
        return {};
    }
    if (s.key_owner && (s.key_owner->slot >= max_players || s.key_owner->generation == 0)) {
        return {};
    }
    b::Bytes out;
    out.reserve(256);
    write_header(out, MsgKind::snapshot);

    // Rules
    b::wire::put(out, s.rules.cops_capacity);
    b::wire::put(out, s.rules.robbers_capacity);
    b::wire::put(out, s.rules.points_to_win);
    b::wire::put(out, s.rules.hits_to_jail);
    b::wire::put(out, s.rules.round_ticks);
    b::wire::put(out, s.rules.release_delay_ticks);
    b::wire::put(out, s.rules.hit_protection_ticks);
    b::wire::put(out, s.rules.rescue_protection_ticks);
    b::wire::put(out, static_cast<std::uint8_t>(s.rules.timeout_winner));

    // Header state
    b::wire::put(out, static_cast<std::uint8_t>(s.phase));
    b::wire::put(out, static_cast<std::uint8_t>(s.reason));
    b::wire::put(out, static_cast<std::uint8_t>(s.round_winner));
    b::wire::put(out, static_cast<std::uint8_t>(s.match_winner));
    b::wire::put(out, s.context);
    b::wire::put(out, s.round_id);
    b::wire::put(out, s.round_left);
    b::wire::put(out, s.countdown_left);
    b::wire::put(out, s.revision);
    b::wire::put(out, s.cops_score);
    b::wire::put(out, s.robbers_score);

    // Members
    for (const auto& m : s.members) {
        b::wire::put(out, static_cast<std::uint8_t>(m.connected ? 1 : 0));
        b::wire::put(out, m.generation);
        b::wire::put(out, m.last_event);
        b::wire::put(out, static_cast<std::uint8_t>(m.team));
        b::wire::put(out, static_cast<std::uint8_t>(m.jailed ? 1 : 0));
        b::wire::put(out, m.hits);
        b::wire::put(out, m.protection_ticks);
    }

    // Optional key owner
    if (s.key_owner) {
        b::wire::put(out, std::uint8_t{1});
        b::wire::put(out, s.key_owner->slot);
        b::wire::put(out, s.key_owner->generation);
    } else {
        b::wire::put(out, std::uint8_t{0});
    }
    return out;
}

inline std::optional<Snapshot> decode_snapshot(std::span<const std::uint8_t> in) noexcept {
    auto kind = read_header(in);
    if (!kind || *kind != MsgKind::snapshot) return std::nullopt;
    Snapshot s{};
    std::uint8_t tw = 0, ph = 0, rs = 0, rw = 0, mw = 0;
    if (!b::wire::get(in, s.rules.cops_capacity) ||
        !b::wire::get(in, s.rules.robbers_capacity) ||
        !b::wire::get(in, s.rules.points_to_win) ||
        !b::wire::get(in, s.rules.hits_to_jail) ||
        !b::wire::get(in, s.rules.round_ticks) ||
        !b::wire::get(in, s.rules.release_delay_ticks) ||
        !b::wire::get(in, s.rules.hit_protection_ticks) ||
        !b::wire::get(in, s.rules.rescue_protection_ticks) ||
        !b::wire::get(in, tw) ||
        !b::wire::get(in, ph) ||
        !b::wire::get(in, rs) ||
        !b::wire::get(in, rw) ||
        !b::wire::get(in, mw) ||
        !b::wire::get(in, s.context) ||
        !b::wire::get(in, s.round_id) ||
        !b::wire::get(in, s.round_left) ||
        !b::wire::get(in, s.countdown_left) ||
        !b::wire::get(in, s.revision) ||
        !b::wire::get(in, s.cops_score) ||
        !b::wire::get(in, s.robbers_score)) {
        return std::nullopt;
    }
    s.rules.timeout_winner = static_cast<Team>(tw);
    s.phase = static_cast<Phase>(ph);
    s.reason = static_cast<Reason>(rs);
    s.round_winner = static_cast<Team>(rw);
    s.match_winner = static_cast<Team>(mw);
    if (!valid_rules_or_empty(s.rules) || !valid_phase(s.phase) || !valid_reason(s.reason) ||
        !valid_team(s.round_winner) || !valid_team(s.match_winner) || s.revision == 0) {
        return std::nullopt;
    }
    for (auto& m : s.members) {
        std::uint8_t conn = 0, tm = 0, jail = 0;
        if (!b::wire::get(in, conn) ||
            !b::wire::get(in, m.generation) ||
            !b::wire::get(in, m.last_event) ||
            !b::wire::get(in, tm) ||
            !b::wire::get(in, jail) ||
            !b::wire::get(in, m.hits) ||
            !b::wire::get(in, m.protection_ticks) ||
            conn > 1 || jail > 1) {
            return std::nullopt;
        }
        m.connected = conn != 0;
        m.team = static_cast<Team>(tm);
        m.jailed = jail != 0;
        if (!valid_team(m.team) || (m.connected && m.generation == 0)) {
            return std::nullopt;
        }
    }
    std::uint8_t has_key = 0;
    if (!b::wire::get(in, has_key) || has_key > 1) return std::nullopt;
    if (has_key) {
        Peer owner{};
        if (!b::wire::get(in, owner.slot) || !b::wire::get(in, owner.generation) ||
            owner.slot >= max_players || owner.generation == 0) {
            return std::nullopt;
        }
        const auto& om = s.members[owner.slot];
        if (!om.connected || om.generation != owner.generation || om.team != Team::robbers || om.jailed) {
            return std::nullopt;
        }
        s.key_owner = owner;
    }
    if (!in.empty()) return std::nullopt;
    return s;
}

class HostAdapter {
    Game game_{};
    U64 last_broadcast_rev_{};
    U64 session_{};
    U32 world_epoch_{};
    U32 world_{};
    std::array<U32, max_players> known_gen_{};
    std::array<bool, max_players> known_active_{};

public:
    Game& game() noexcept { return game_; }
    const Game& game() const noexcept { return game_; }
    const Snapshot& snapshot() const noexcept { return game_.snapshot(); }

    void sync_roster(const b::Core& core) noexcept {
        if (!core.ready() || core.identity().slot != host_peer) return;
        const auto& ctx = core.context();
        if (session_ != ctx.self.session) {
            session_ = ctx.self.session;
            world_epoch_ = ctx.self.world_epoch;
            world_ = ctx.world;
            game_ = Game{};
            last_broadcast_rev_ = 0;
            known_gen_ = {};
            known_active_ = {};
        } else if (world_epoch_ != ctx.self.world_epoch || world_ != ctx.world) {
            world_epoch_ = ctx.self.world_epoch;
            world_ = ctx.world;
            // Cancel any in-progress round if the arena reloaded or changed.
            if (game_.snapshot().phase == Phase::countdown ||
                game_.snapshot().phase == Phase::active ||
                game_.snapshot().phase == Phase::intermission) {
                game_.cancel(Reason::arena_lost);
            }
        }

        // First process leaves so slots transitioning generations leave cleanly before joining.
        for (unsigned i = 0; i < max_players; ++i) {
            const auto& peer = ctx.peers[i];
            const bool active = bool(peer) && b::supports(peer.capabilities, b::Channel::mode);
            const U32 gen = peer.identity.generation;
            if (known_active_[i] && (!active || gen != known_gen_[i])) {
                game_.leave({static_cast<U8>(i), known_gen_[i]});
                known_active_[i] = false;
            }
        }
        // Then process joins in ascending slot order.
        for (unsigned i = 0; i < max_players; ++i) {
            const auto& peer = ctx.peers[i];
            const bool active = bool(peer) && b::supports(peer.capabilities, b::Channel::mode);
            const U32 gen = peer.identity.generation;
            if (active && (!known_active_[i] || gen != known_gen_[i])) {
                if (game_.join({static_cast<U8>(i), gen})) {
                    known_active_[i] = true;
                    known_gen_[i] = gen;
                }
            }
        }
    }

    bool handle_message(const b::Core& core, const b::Message& msg, bool role_ready) noexcept {
        if (!core.ready() || core.identity().slot != host_peer) return false;
        if (msg.channel != b::Channel::mode || msg.world != core.context().world) return false;
        if (msg.from.slot == host_peer || msg.from.slot >= max_players) return false;
        const auto& peer = core.peers()[msg.from.slot];
        if (!peer || peer.identity != msg.from || !b::supports(peer.capabilities, b::Channel::mode)) {
            return false;
        }
        // Guests may only request a team; snapshots or spoofed messages are rejected.
        auto req = decode_team_request(msg.data);
        if (!req) return false;
        return game_.choose_team({msg.from.slot, msg.from.generation}, *req, role_ready);
    }

    unsigned broadcast_if_dirty(b::Core& core) {
        if (!core.ready() || core.identity().slot != host_peer) return 0;
        const auto& snap = game_.snapshot();
        if (snap.revision == last_broadcast_rev_) return 0;
        auto payload = encode_snapshot(snap);
        if (payload.empty()) return 0;
        const unsigned sent = core.broadcast(b::Channel::mode, payload);
        last_broadcast_rev_ = snap.revision;
        return sent;
    }

    unsigned broadcast_now(b::Core& core) {
        if (!core.ready() || core.identity().slot != host_peer) return 0;
        const auto& snap = game_.snapshot();
        auto payload = encode_snapshot(snap);
        if (payload.empty()) return 0;
        last_broadcast_rev_ = snap.revision;
        return core.broadcast(b::Channel::mode, payload);
    }
};

class GuestMirror {
    Snapshot latest_{};
    bool has_snapshot_{};
    b::Identity host_id_{};

public:
    bool has_snapshot() const noexcept { return has_snapshot_; }
    const Snapshot& snapshot() const noexcept { return latest_; }

    void reset() noexcept {
        latest_ = Snapshot{};
        has_snapshot_ = false;
        host_id_ = {};
    }

    bool ingest(const b::Core& core, const b::Message& msg) noexcept {
        if (!core.ready() || core.identity().slot == host_peer) return false;
        if (msg.channel != b::Channel::mode || msg.world != core.context().world) return false;
        const auto& host_peer_info = core.peers()[host_peer];
        if (!host_peer_info || msg.from != host_peer_info.identity) return false;
        if (!b::supports(core.peers()[core.identity().slot].capabilities, b::Channel::mode)) {
            return false;
        }
        auto snap = decode_snapshot(msg.data);
        if (!snap) return false;
        if (host_id_ != host_peer_info.identity) {
            if (host_id_.session != host_peer_info.identity.session ||
                host_id_.generation != host_peer_info.identity.generation) {
                has_snapshot_ = false;
            }
            host_id_ = host_peer_info.identity;
        }
        if (has_snapshot_ && snap->revision <= latest_.revision) {
            return false;
        }
        latest_ = *snap;
        has_snapshot_ = true;
        return true;
    }

    bool request_team(b::Core& core, Team desired) {
        if (!core.ready() || core.identity().slot == host_peer) return false;
        auto payload = encode_team_request(desired);
        if (payload.empty()) return false;
        return core.send(b::Channel::mode, payload);
    }
};

} // namespace slycoop::cnr05469::bus
