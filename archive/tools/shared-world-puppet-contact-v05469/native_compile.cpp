// Compile-only fixture against the exact, actual native source types. No game execution.
#include "puppet_contact.hpp"
#include "bus_adapter.hpp"
namespace {
[[maybe_unused]] bool check_binding(SW* sw,const slycoop::bus05469::SessionContext& ctx,
    const slycoop::puppet05469::Roster& roster,opensly::sharedworld::NativeHost& native,
    opensly::sharedworld::HostRegistry& registry,opensly::sharedworld::puppet_contact::Resolver& resolver,std::uint64_t tick){
    if(!opensly::sharedworld::bus::configure_host(registry,ctx))return false;
    if(!resolver.bind(sw,ctx,roster,tick))return false;
    return native.bind(sw,registry.snapshot().context,sw->serial,tick,&resolver,
         &opensly::sharedworld::puppet_contact::Resolver::callback);
}
}
