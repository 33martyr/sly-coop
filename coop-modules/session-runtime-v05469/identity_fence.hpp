// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original exact Bus identity fence for native placement/render audit across
// host process restart, even if legacy generation/serial/slot values repeat.
#include "spawn_plan.hpp"
#include "session_bus.hpp"
namespace slycoop::motor05469 {
class ScopedPlacement {
    bus05469::Identity identity_{};
    JoinPlacement placement_{};
public:
    bool bind(bus05469::Identity id,std::uint32_t localSerial,st::PlayerId peer,int oid){
        if(!id||id.slot!=peer||!peer||peer>=st::max_players||!localSerial||oid<0)return false;
        if(identity_!=id){identity_=id;placement_={};}
        return placement_.key(localSerial,id.generation,peer,oid);
    }
    void reset(){identity_={};placement_={};}
    void observe(bus05469::Identity id){if(identity_&&identity_!=id)reset();}
    bool done()const{return placement_.done();}
    bool attempted()const{return placement_.attempted();}
    bool request(std::uint32_t c,V p){return placement_.request(c,p);}
    bool confirm(std::uint32_t c,V p){return placement_.confirm(c,p);}
};
class ScopedAudit {
    struct Seen {bus05469::Identity identity;std::uint64_t sample{};};
    std::array<Seen,st::max_players> seen_{};
public:
    bool observe(bus05469::Identity id,std::uint64_t sample){
        if(!id||id.slot>=st::max_players||!sample)return false;
        auto& old=seen_[id.slot];
        if(old.identity==id&&sample<=old.sample)return false;
        old={id,sample};return true;
    }
    void reset(){seen_={};}
};
}
