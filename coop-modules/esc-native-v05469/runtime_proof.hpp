// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "esc_policy.hpp"

namespace slycoop::esc05469 {
// This is a local coordinator-produced proof that the actual active SW serial
// has already been reconciled with the room's authoritative world epoch.
// It must be sourced from NativeLoadObserver + accepted SessionBus context,
// never fabricated by just copying the current native serial into a callback.
struct ConfirmedWorld{
    std::uint32_t world{},local_serial{},world_epoch{};
};
inline std::optional<Lease> verified_admitted_lease(const bus::SessionContext& c,bool admitted,std::uint32_t local_world,std::uint32_t local_serial,ConfirmedWorld verified){
    if(verified.world!=local_world||verified.local_serial!=local_serial||verified.world_epoch!=c.self.world_epoch)return {};
    return admitted_lease(c,admitted,local_world,local_serial);
}
}

