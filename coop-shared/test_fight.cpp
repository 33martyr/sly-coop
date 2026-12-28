// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include <algorithm>
#include "fight_wire.hpp"
#include <cstdio>
using namespace slycoop::fight;
int n=0,bad=0;void ck(bool b,const char* s){++n;if(!b){++bad;std::printf("FAIL %s\n",s);}}
int main(){
    const Header h{Type::clues,3,4,5};const Hit v{2,77,10,450,-20,520};const auto b=encode(h,v);
    const auto g=header(b);ck(g&&U8(g->type)==type&&g->origin==3,"header");ck(hit(b)==v,"round trip");
    for(std::size_t i=0;i<b.size();++i)ck(!hit(std::span(b).first(i)).has_value()||i<14,"cut short");
    auto c=b;c.push_back(0);ck(!hit(c),"too long");
    auto with=[&](Hit x){return hit(encode(h,x)).has_value();};
    ck(!with({8,1,10,0,0,0}),"no such player");ck(!with({1,0,10,0,0,0}),"no serial");ck(!with({1,1,0,0,0,0}),"no power");ck(!with({1,1,41,0,0,0}),"too strong");ck(!with({1,1,10,NAN,0,0})&&!with({1,1,10,0,1e9f,0}),"bad push");
    ck(power_of(-10)==10&&power_of(-50)==20&&power_of(-1)==5,"strength");
    Seen s;ck(s.fresh(1,5)&&!s.fresh(1,5)&&!s.fresh(1,4)&&s.fresh(1,6)&&s.fresh(2,1)&&!s.fresh(9,1),"once each");Seen w;ck(w.fresh(1,65535)&&w.fresh(1,2)&&!w.fresh(1,65535),"the count goes round");
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",n-bad,n);return bad!=0;
}
