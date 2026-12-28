#include "../session-runtime-v05469/runtime.hpp"
#include "r10_binding.hpp"
// Compile/link witness of the actual current runtime interface, never executed.
bool make_r10_esc_binding_compile_probe(slycoop::motor05469::Runtime& motor){
    slycoop::esc05469::R10Binding<slycoop::motor05469::Runtime> binding(motor);
    return binding.activate();
}
