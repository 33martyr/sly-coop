#include "native_lifecycle.hpp"
#include "bus_lifecycle.hpp"
namespace slycoop::life05469 {
NativeFrame pinned_native_sample(SW* sw){return sample(sw,false,false);}
bool pinned_native_restart(Authority& a,SW* sw){return request_native_checkpoint(a,sw,false);}
}
