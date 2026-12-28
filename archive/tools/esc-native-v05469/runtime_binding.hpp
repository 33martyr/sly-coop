#pragma once
#include "esc_native_hooks.hpp"
#include "runtime_proof.hpp"
namespace slycoop::esc05469 {
// Example strongly typed bridge for the owning main-thread Runtime:
//   bool admitted() const;
//   const bus::SessionContext& context() const;
//   ConfirmedWorld confirmed_world() const;
//   void pump_transport_only(PumpPoint); // wall-time inbox/socket service only
//   bool local_menu(bool);              // own-input gate accepted/cached
// The Runtime must call unbind() before destruction.
template<class Runtime> Callbacks runtime_callbacks(Runtime& r){
    static_assert(noexcept(std::declval<Runtime&>().pump_transport_only(PumpPoint::before_step)), "Transport-only callback must handle failures and be noexcept");
    return Callbacks{
        &r,
        [](void* p,std::uint32_t w,std::uint32_t serial)noexcept->std::optional<Lease>{
            try{auto& x=*static_cast<Runtime*>(p);return verified_admitted_lease(x.context(),x.admitted(),w,serial,x.confirmed_world());}
            catch(...){return {};}
        },
        [](void* p,PumpPoint at)noexcept{
            // The Runtime's transport callback must itself handle failures
            // and revoke the admission proof if disconnected. No gameplay here.
            static_cast<Runtime*>(p)->pump_transport_only(at);
        },
        [](void* p,bool open)noexcept->bool{
            try{return static_cast<Runtime*>(p)->local_menu(open);}
            catch(...){return false;}
        }
    };
}
}

