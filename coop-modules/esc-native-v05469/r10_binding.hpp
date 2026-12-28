// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "esc_native_hooks.hpp"
#include "runtime_proof.hpp"
namespace slycoop::esc05469 {
// Concrete adapter for tools/session-runtime-v05469's current API.
// Construct AFTER Runtime on the same game thread; destroy BEFORE Runtime.
// If an already-bound runtime changes its interface, compilation fails rather
// than silently using environment variables or a guessed native serial.
template<class Runtime> class R10Binding{
    Runtime& runtime_;bool registered_{},healthy_=true;
    static std::optional<Lease> query_cb(void* u,std::uint32_t world,std::uint32_t serial)noexcept{
        auto& b=*static_cast<R10Binding*>(u);auto& r=b.runtime_;
        try{
            const auto* c=r.context();
            if(!b.healthy_||!c||!r.native_ready(world,serial))return {};
            return verified_admitted_lease(*c,r.admitted(),world,serial,{r.local_world(),r.local_serial(),c->self.world_epoch});
        }catch(...){b.healthy_=false;return {};}
    }
    static void pump_cb(void* u,PumpPoint)noexcept{
        auto& b=*static_cast<R10Binding*>(u);
        if(!b.healthy_)return;
        try{b.runtime_.pump();}catch(...){b.healthy_=false;}
    }
    static bool menu_cb(void* u,bool open)noexcept{
        auto& b=*static_cast<R10Binding*>(u);
        if(open&&!b.healthy_)return false;
        // local_menu(false) clears localMenu_ even if the Bus/socket or the
        // native serial was invalidated while the hard menu/cutscene was open.
        try{return b.runtime_.local_menu(open);}catch(...){b.healthy_=false;return false;}
    }
public:
    explicit R10Binding(Runtime& r):runtime_(r){}
    R10Binding(const R10Binding&)=delete;R10Binding& operator=(const R10Binding&)=delete;
    bool activate(){
        if(registered_)return true;
        registered_=bind({this,query_cb,pump_cb,menu_cb});
        return registered_;
    }
    ~R10Binding(){
        if(registered_&&callbacks.user==this)unbind();
    }
};
}

