// Native hook compile witness; no live game.
#include "runtime.hpp"
std::unique_ptr<slycoop::motor05469::Runtime> open_r10_compile_probe(){return std::make_unique<slycoop::motor05469::Runtime>();}
std::size_t step_r10_compile_probe(slycoop::motor05469::Runtime& m,SW* world,double step,
   std::array<slycoop::bridge::Marker,slycoop::state::max_players>& out){
    m.pump();m.step(world,step);(void)m.context();(void)m.admitted();
    return m.peers(world,out);
}
bool menu_r10_compile_probe(slycoop::motor05469::Runtime& m,bool open){return m.local_menu(open);}
