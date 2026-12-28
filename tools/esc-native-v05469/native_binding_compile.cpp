#include "runtime_binding.hpp"
namespace slycoop::esc05469 {
struct CompileOnlyRuntime {
    bus::SessionContext ctx{};
    bool admitted()const{return false;}
    const bus::SessionContext& context()const{return ctx;}
    ConfirmedWorld confirmed_world()const{return {};}
    void pump_transport_only(PumpPoint)noexcept{}
    bool local_menu(bool){return false;}
};
Callbacks compile_binding(CompileOnlyRuntime& r){return runtime_callbacks(r);}
}
