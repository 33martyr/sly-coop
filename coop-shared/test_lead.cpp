// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// g++ -std=c++20 -I. test_lead.cpp : a friend who is ahead in a mission
#include "lead_wire.hpp"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::printf("FAILED line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
    using namespace slycoop::lead;const Header h{Type::clues,1,4,7};
    const Ahead step{0,2085,2089},way{1,2085,2091,7,138295,-1};
    const Ahead door{2,1,0,14,120284,-1};
    for(const auto& v:{step,way,door}){const auto b=encode(h,v);const auto g=header(b);CHECK(g&&U8(g->type)==type&&g->origin==1&&g->world==4&&g->epoch==7);CHECK(ahead(b)==v);
        for(std::size_t n=14;n<b.size();++n)CHECK(!ahead(std::span(b).first(n)));}
    CHECK(!ahead(encode(h,Ahead{3,2085,2089})));CHECK(!ahead(encode(h,Ahead{0,-1,2089})));CHECK(!ahead(encode(h,Ahead{0,2085,-1})));
    CHECK(!ahead(encode(h,Ahead{1,2085,2091,0})));CHECK(!ahead(encode(h,Ahead{1,2085,2091,200})));   // no way to the title screen or to a map that is not there
    std::printf("lead: all checks passed\n");
}
