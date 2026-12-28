// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Narrow compile-time checked integration seam to the current SessionBus.
// Source-only. No second bus or transport connection.
#include "menu.hpp"
#include "../session-bus-v05469/session_bus.hpp"
namespace slycoop::lobby05469 {
namespace sb=slycoop::bus05469;
static_assert(slots==sb::slots&&unassigned==sb::no_slot&&cap::known==sb::known_capabilities);
static_assert(cap::native_roots==sb::native_roots&&cap::controls==sb::controls&&
              cap::native_clone==sb::native_clone&&cap::solid_contact==sb::solid_contact&&
              cap::world==sb::world&&cap::mission==sb::mission&&cap::appearance==sb::appearance&&
              cap::combat==sb::combat&&cap::editor==sb::editor&&cap::minigame==sb::minigame&&
              cap::native_hero==sb::native_hero&&cap::chat==sb::chat);
inline Failure admission_failure(sb::RejectReason r) noexcept{
    switch(r){
    case sb::RejectReason::none:return Failure::none;
    case sb::RejectReason::version:return Failure::version_mismatch;
    case sb::RejectReason::capability:return Failure::capability_mismatch;
    case sb::RejectReason::protocol:case sb::RejectReason::queue:return Failure::protocol_error;
    case sb::RejectReason::timeout:return Failure::timeout;
    case sb::RejectReason::wrong_room:return Failure::wrong_room;
    case sb::RejectReason::full:return Failure::full;
    case sb::RejectReason::transport:return Failure::connect_failed;
    case sb::RejectReason::kicked:return Failure::kicked;
    case sb::RejectReason::banned:return Failure::banned;
    }
    return Failure::protocol_error;
}
inline bool observe_admitted(Menu& menu,U64 ticket,const sb::Core& bus,U64 roster_revision)noexcept{
    if(!bus.ready())return false;
    return menu.admitted(ticket,context_from(bus.context()),roster_revision,true);
}
inline bool observe_roster(Menu& menu,const sb::Core& bus,U64 roster_revision)noexcept{
    if(!bus.ready())return false;
    return menu.observe(context_from(bus.context()),roster_revision);
}
}
