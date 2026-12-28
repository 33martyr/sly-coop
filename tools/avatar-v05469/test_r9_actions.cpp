// Check all wire values of R9 action schema; extended motions are Sly-only.
#include "motion.hpp"
#include <iostream>
using namespace slycoop::avatar05469;
int main() {
    unsigned accepted=0;
    for(unsigned i=0;i<65536;i++) {
        const auto d=read_action(static_cast<std::uint16_t>(i));
        const bool ok=(i>=0xA011&&i<=0xA017)||(i>=0xA021&&i<=0xA025)||(i>=0xA031&&i<=0xA035);
        if(bool(d)!=ok || (d&&wire_action(*d)!=i)) {std::cerr<<"FAIL value "<<i<<'\n';return 1;}
        accepted+=bool(d);
    }
    if(accepted!=17 || wire_action({Hero::sly,Motion::double_rise})!=0xA016 || wire_action({Hero::sly,Motion::attack})!=0xA017 ||
       wire_action({Hero::murray,Motion::attack}) || wire_action({Hero::bentley,Motion::double_rise})) return 1;
    std::cout<<"PASS 65536 R9 wire actions; 17 allowed, extra action tags Sly only; legacy motion tags preserved.\n";
}
