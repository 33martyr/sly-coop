#include "registry.hpp"

#include <cassert>
#include <iostream>

using namespace opensly::sharedworld;

namespace {

struct FakeValidator final : NativeValidator {
    U64 next_stamp = 1;
    bool allow = true;
    CommitStatus commit_status = CommitStatus::applied;
    int validate_calls = 0;
    int commit_calls = 0;
    std::optional<U64> forced_stamp;

    std::optional<NativeProof> validate(const Request& q, Peer actor, const Record&) noexcept override {
        ++validate_calls;
        if (!allow) return std::nullopt;
        const U64 st = forced_stamp ? *forced_stamp : next_stamp++;
        return NativeProof{q.context, actor, q.target, q.action, st};
    }

    NativeCommit commit(const NativeProof& p, const Record& before) noexcept override {
        ++commit_calls;
        if (commit_status != CommitStatus::applied) {
            return {commit_status, before};
        }
        Record after = before;
        switch (p.action) {
        case Intent::collect:
            after.stock = 0;
            after.life = Life::consumed;
            break;
        case Intent::steal:
            after.stock = static_cast<U16>(before.stock - 1);
            after.life = after.stock ? Life::present : Life::consumed;
            break;
        case Intent::hit:
            after.hp = before.hp > 20 ? static_cast<U16>(before.hp - 20) : U16{0};
            if (after.hp == 0) after.life = Life::despawned;
            break;
        case Intent::interact:
            after.mode = static_cast<std::int16_t>(before.mode == 0 ? 1 : 0);
            after.state_mask ^= 1ull;
            break;
        }
        return {CommitStatus::applied, after};
    }
};

} // namespace

int main() {
    HostRegistry reg;
    const Context ctx{0x55AAULL, 1, 2};
    assert(reg.start(ctx, 1));
    assert(reg.set_peer({1, 1}, true));
    assert(reg.set_peer({2, 1}, true));
    // Reusing lower or equal generation after disconnect must fail.
    assert(reg.set_peer({1, 1}, false));
    assert(!reg.set_peer({1, 1}, true));
    assert(reg.set_peer({1, 2}, true));

    auto pickup = reg.spawn(100, Kind::pickup, Life::present, 1);
    auto pocket = reg.spawn(200, Kind::pocket, Life::present, 2);
    auto guard = reg.spawn(300, Kind::guard, Life::present, 0, 50, 50);
    auto mech = reg.spawn(400, Kind::mechanism, Life::present, 0, 0, 0, 0, 0);
    assert(pickup && pocket && guard && mech);
    assert(reg.ai_owner(*guard, {0, 1}));
    assert(!reg.ai_owner(*guard, {1, 2}));
    assert(reg.snapshot().valid());

    FakeValidator v;
    // Guest 1 collects pickup once.
    Request collect_req{ctx, *pickup, Intent::collect};
    assert(reg.request({1, 2}, 1, collect_req, v) == Result::applied);
    assert(reg.find(*pickup)->life == Life::consumed);
    assert(reg.find(*pickup)->stock == 0);
    // Guest 2 racing the same pickup sees unavailable (once-only).
    assert(reg.request({2, 1}, 1, collect_req, v) == Result::unavailable);
    // Replayed sequence number from guest 1 rejected.
    assert(reg.request({1, 2}, 1, collect_req, v) == Result::duplicate);
    // Stale context rejected.
    Request bad_ctx{{0x55AAULL, 99, 2}, *pocket, Intent::steal};
    assert(reg.request({1, 2}, 2, bad_ctx, v) == Result::wrong_context);
    // Host slot cannot use guest request().
    assert(reg.request({0, 1}, 1, {ctx, *pocket, Intent::steal}, v) == Result::wrong_peer);

    // Pocket steal decrements stock twice then consumes.
    Request steal_req{ctx, *pocket, Intent::steal};
    assert(reg.request({1, 2}, 2, steal_req, v) == Result::applied);
    assert(reg.find(*pocket)->stock == 1);
    assert(reg.find(*pocket)->life == Life::present);
    assert(reg.local_contact({0, 1}, steal_req, v) == Result::applied);
    assert(reg.find(*pocket)->stock == 0);
    assert(reg.find(*pocket)->life == Life::consumed);

    // Guard hit reduces HP and despawns on 0.
    Request hit_req{ctx, *guard, Intent::hit};
    assert(reg.request({2, 1}, 2, hit_req, v) == Result::applied);
    assert(reg.find(*guard)->hp == 30);
    assert(reg.request({2, 1}, 3, hit_req, v) == Result::applied);
    assert(reg.find(*guard)->hp == 10);
    assert(reg.request({2, 1}, 4, hit_req, v) == Result::applied);
    assert(reg.find(*guard)->hp == 0);
    assert(reg.find(*guard)->life == Life::despawned);

    // Mechanism toggle.
    Request mech_req{ctx, *mech, Intent::interact};
    assert(reg.request({1, 2}, 3, mech_req, v) == Result::applied);
    assert(reg.find(*mech)->mode == 1);
    assert(reg.find(*mech)->state_mask == 1);

    // Uncertain commit blocks further mutations until host observe().
    auto mech2 = reg.spawn(401, Kind::mechanism, Life::present, 0, 0, 0, 0, 0);
    assert(mech2);
    v.commit_status = CommitStatus::uncertain;
    assert(reg.local_contact({0, 1}, {ctx, *mech2, Intent::interact}, v) == Result::native_uncertain);
    assert(reg.needs_native_refresh() == mech2);
    v.commit_status = CommitStatus::applied;
    assert(reg.local_contact({0, 1}, {ctx, *mech2, Intent::interact}, v) == Result::blocked);
    Record observed = *reg.find(*mech2);
    observed.mode = 1;
    assert(reg.observe(observed) == Result::applied);
    assert(!reg.needs_native_refresh().has_value());

    // Duplicate proof stamp rejected.
    v.forced_stamp = 777;
    assert(reg.local_contact({0, 1}, {ctx, *mech, Intent::interact}, v) == Result::applied);
    assert(reg.local_contact({0, 1}, {ctx, *mech, Intent::interact}, v) == Result::duplicate);

    // Unvalidated client request denied.
    v.allow = false;
    v.forced_stamp.reset();
    assert(reg.request({1, 2}, 4, {ctx, *mech, Intent::interact}, v) == Result::denied);

    // Snapshot remains valid and monotonically ordered.
    assert(reg.snapshot().valid());
    std::cout << "shared_world: all checks passed\n";
    return 0;
}
