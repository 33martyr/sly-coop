// Native source/ABI compile-only fixture against the exact tagged headers. No game code executes.
#include "native_puppet.hpp"
namespace slycoop::puppet05469 {
NativePuppet* compile_native_contract(Roster& r,SW* world,Scope scope,Identity peer,ALO* root,
                                     std::span<const SourcePart> source,RootSample sample,
                                     avatar05469::Root observed,ControlFrame control) {
    auto* p=r.ensure(world,scope,peer,peer,root,source);
    if(p){p->observe(peer,scope.world,control);(void)p->take_edges(peer);p->apply(world,peer,source,sample,observed);
        std::vector<SCENEGLOBSET> entries;(void)p->stage(world,source,observed,entries);(void)p->handle(world,peer);
        (void)p->candidate_status(world,peer,sample.host_tick);(void)p->contact_stamp(world,peer,sample.host_tick);
        (void)p->own_graph_isolated();}
    return p;
}
}
