// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Local engine adapter contract. THIS HEADER IS NEVER A WIRE FORMAT.
#include "wire.hpp"
#include <cstdint>
struct SW;
struct LO;

namespace opensly::sharedworld {
// Source is selected by the host simulation, not by the received request.
enum class ContactSource:U8 {native_owned_actor=1,canonical_capsule=2};
struct ContactWitness {
    Context context;Peer peer;U32 native_serial{};U64 host_tick{},action_stamp{};
    ContactSource source{};
    LO* native_owned_actor{}; // actual host-owned actor, never visual-only clone or external pointer
    bool solid_contact_verified{}; // authoritative opposing-contact capability (native actor case)
    bool geometry_current{},grounded{},reach_clear{}; // host-owned capsule + host-side reach validation
    float root_agreement{}; // native agreement computed by host, not a received client assertion
    float center_x{},center_y{},center_z{},radius{};
};
// Callback must resolve current peer from the *single* SessionBus and actual host-owned simulation.
// It may NOT trust a client's coordinates, an animation marker, or a request's intended target/reach.
using ResolveWitness=bool (*)(void*,const Request&,Peer,ContactWitness&) noexcept;

class NativeHost final : public NativeValidator {
    SW* world_{};Context context_{};U32 serial_{};U64 tick_{};void* user_{};ResolveWitness resolver_{};
public:
    bool bind(SW*,Context,U32 nativeSerial,U64 hostTick,void* user,ResolveWitness)noexcept;
    std::optional<NativeProof> validate(const Request&,Peer,const Record&)noexcept override;
    NativeCommit commit(const NativeProof&,const Record&)noexcept override;
    // Register or refresh absolute authored clue/guard/pocket states from the real host world.
    // No pickup, damage, scripts or AI effects occur on observation.
    bool capture(HostRegistry&)noexcept;
};
// Guest-side clue projection only. Does not write original save files or project guard AI yet.
// Configure only for a valid unified-bus guest; on a valid session but delayed snapshots native local clue awards
// remain blocked to preserve authority. Reset on disabled feature, normal RunGame return and session departure.
bool configure_guest_clues(SW*,Context,U32 nativeSerial)noexcept;
void reset_guest_clues()noexcept;
bool project_guest_clues(SW*,U32 nativeSerial,const Replica&)noexcept;
// Query without creating a native pocket entry.
bool read_native_pocket(const LO* guard,U16& remaining)noexcept;
// Read-only actual authored clue collision geometry, host game-thread ONLY. No world/object pointer is a wire field.
struct ClueGeometry {
    Context context;Key target;U32 native_serial{};
    LO* local_model{};float x{},y{},z{},collect_radius{};
};
std::optional<ClueGeometry> read_native_clue(SW*,const Context&,U32 nativeSerial,Key)noexcept;
}
// Insert in SetClueState before actual award; false means untouched single-player.
bool OpenSlySharedWorldClueBlock(LO*)noexcept;
