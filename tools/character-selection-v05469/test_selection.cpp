#include "selection.hpp"
#include <iostream>
#include <cstdlib>
#include <string>
using namespace slycoop::select05469;
int checks;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<"FAILED "<<__LINE__<<": "<<#b<<'\n';std::exit(1);}}while(0)
int main(){
    unsigned count=0,guards=0,bosses=0;
    for(unsigned n=0;n<65536;n++){
      auto c=choice(static_cast<Id>(n));
      if(c){++count;CHECK(parse(std::to_string(n))==n);if(c->kind==Kind::guard)++guards;if(c->kind==Kind::boss)++bosses;CHECK(c->id==n);}
    }
    CHECK(count==38);CHECK(guards==27);CHECK(bosses==4);
    CHECK(choice(1)->hero_class==0x35);CHECK(choice(2)->hero_class==0x37);CHECK(choice(3)->hero_class==0x36);
    CHECK(choice(4)->native_index==0);CHECK(choice(5)->native_index==1);CHECK(choice(6)->native_index==2);CHECK(choice(7)->native_index==3);
    CHECK(choice(0x100)->native_index==4);CHECK(choice(0x11a)->kind==Kind::guard);CHECK(choice(0x11b)->kind==Kind::boss);CHECK(choice(0x11e)->native_index==34);
    for(auto s:{"0","-1","1.0","001","0x100","256 "," 4","4;task","65536","1\n","guest","8","2869","299","287"})CHECK(!parse(s));
    for(auto s:{"host","guest","remote","Off","false"})CHECK(!offline(s));CHECK(offline("off"));CHECK(offline(""));
    Fence f;CHECK(!f.bind(0));CHECK(f.bind(42));CHECK(f.bind(42));CHECK(!f.bind(43));CHECK(!f.bind(42));CHECK(f.done);
    Fence g;CHECK(g.bind(1));g.stop();CHECK(!g.bind(1));
    std::cout<<"PASS "<<checks<<" validation assertions; exhaustive 16-bit selector space, 38 IDs/27 guard entries/4 bosses, offline-only, one-shot map serial\n";
}
