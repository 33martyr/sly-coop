// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "coop-shared/card.hpp"
#include "coop-shared/toss_wire.hpp"
#include <cstdio>
#include <random>
using namespace slycoop::card;
static int bad=0,all_=0;static void check(bool ok,const char* w){++all_;if(!ok){++bad;std::printf("FAIL %s\n",w);}}
int main(){
    const Header h{Type::clues,1,3,2};Card c{7,2,{}};c.by[0]=3;c.by[7]=65535;const auto b=encode(h,c);
    check(header(b)&&U8(header(b)->type)==type&&decode(b)==c,"there and back");
    bool cut=true;for(std::size_t n=14;n<b.size();++n)cut&=!decode(std::span(b).first(n));auto more_=b;more_.push_back(0);check(cut&&!decode(more_),"wrong length refused");
    std::array<bool,max_slots> here{};here[0]=here[1]=here[2]=true;all[1].by[0]=2;all[2].by[0]=1;all[3].by[0]=9;all[0].by[0]=5;check(beaten(0,here)==3,"only those here, never oneself");
    left(0);check(beaten(0,here)==0,"a newcomer starts at nothing");U16 top=65535;more(top);check(top==65535,"never round again");
    {namespace q=slycoop::toss;const q::Toss t{2,q::What::thrown,9,-1.5f};const auto w=q::encode(h,t);check(q::decode(w)==t,"throw there and back");auto x=w;x[14]=8;const bool far=!q::decode(x);x=w;x[15]=4;const bool odd=!q::decode(x);x=w;x.pop_back();check(far&&odd&&!q::decode(x),"wrong throws refused");}
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all_-bad,all_);return bad!=0;
}
