#include "lifecycle.hpp"

#include <cassert>
#include <iostream>

using namespace slycoop::life05469;

int main() {
    // 1. NativeLoadObserver steady-frame confirmation & inconsistency detection.
    NativeLoadObserver obs;
    NativeFrame f{};
    f.serial = 1;
    f.world = 2;
    assert(obs.observe(f) == LoadNotice::waiting);
    assert(obs.observe(f) == LoadNotice::new_load);
    assert(obs.observe(f) == LoadNotice::none);
    f.world = 3; // same serial, different world -> inconsistent
    assert(obs.observe(f) == LoadNotice::inconsistent);
    f.serial = 2;
    f.transition_busy = true;
    assert(obs.observe(f) == LoadNotice::waiting);
    f.transition_busy = false;
    assert(obs.observe(f) == LoadNotice::waiting);
    assert(obs.observe(f) == LoadNotice::new_load);

    // 2. Job lifecycle, local menu non-blocking, cutscene pause, revive 15s/3s.
    Authority auth;
    const Scope s1{0xABCULL, 2, 1};
    NativeFrame nf{};
    nf.serial = 10;
    nf.world = 2;
    nf.episode = 1;
    nf.job = 7;
    nf.task = 1;
    nf.checkpoint = 2;
    nf.checkpoint_point = 3;
    nf.checkpoint_key = 4;

    assert(auth.bind_world(s1, nf));
    const Identity host{0xABCULL, 0, 1, 1};
    const Identity guest{0xABCULL, 1, 1, 1};
    assert(auth.join(host));
    assert(auth.join(guest));
    assert(auth.spawn(host, {0, 0, 0}, 100));
    assert(auth.spawn(guest, {100, 0, 0}, 100));

    // Local menu blocks that player's drive/revive hold, not the world.
    assert(auth.local_menu(guest, true));
    assert(!auth.can_drive(guest));
    assert(auth.can_drive(host));
    assert(auth.view().paused == running);
    assert(auth.local_menu(guest, false));
    assert(auth.can_drive(guest));

    // Guest goes down in job -> 15s timer (450 ticks).
    assert(auth.damage(guest, 100));
    assert(auth.view().members[1].life == Life::down);
    assert(auth.view().members[1].down_left == down_ticks);

    // Tick 10 times, then cutscene pauses timer completely.
    for (int i = 0; i < 10; ++i) auth.tick();
    assert(auth.view().members[1].down_left == down_ticks - 10);
    auth.set_pause(cutscene);
    for (int i = 0; i < 30; ++i) auth.tick();
    assert(auth.view().members[1].down_left == down_ticks - 10);
    auth.set_pause(running);

    // Host holds revive near guest for 3s (90 ticks) -> ticket issued -> confirm revive at half health (50).
    U64 seq = 1;
    const U32 epoch = auth.view().mission_epoch;
    for (unsigned t = 0; t < hold_ticks; ++t) {
        if (t % 5 == 0) {
            assert(auth.intent(host, 2, seq++, {epoch, 1, 1, true}) == Result::ok);
        }
        auth.tick();
    }
    auto rev = auth.revive(1);
    assert(rev.has_value());
    assert(auth.confirm_revive(*rev, {100, 0, 0}, 50));
    assert(auth.view().members[1].life == Life::alive);
    assert(auth.view().members[1].health == 50);

    // Guest goes down again and timer expires -> spectating.
    assert(auth.damage(guest, 50));
    for (unsigned i = 0; i < down_ticks; ++i) auth.tick();
    assert(auth.view().members[1].life == Life::spectating);

    // Host goes down too -> full team wipe -> Stage::restarting & RestartRequest.
    assert(auth.damage(host, 100));
    assert(auth.view().stage == Stage::restarting);
    auto rr = auth.take_restart(nf);
    assert(rr.has_value());
    nf.restart_confirmed = true;
    assert(auth.confirm_same_world_restart(*rr, nf));
    assert(auth.view().stage == Stage::job);

    // Complete job via explicit native event (missing job pointer alone does not complete).
    nf.restart_confirmed = false;
    assert(auth.spawn(host, {0, 0, 0}, 100));
    nf.job = 0;
    assert(!auth.observe(nf));
    assert(auth.view().stage == Stage::job);
    nf.job = 7;
    nf.complete = true;
    assert(auth.observe(nf));
    assert(auth.view().stage == Stage::completed);

    std::cout << "lifecycle: all checks passed\n";
    return 0;
}
