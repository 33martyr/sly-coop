// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "coop-shared/things_wire.hpp"
#include <cstdio>
#include <random>
using namespace slycoop::things;
static int bad=0,all=0;static void check(bool ok,const char* w){++all;if(!ok){++bad;std::printf("FAIL %s\n",w);}}
int main(){
    const Header h{Type::clues,2,4,7};const std::vector<Thrown> t{{5,1234,{1,2,3},{0,0,0,1},1},{6,99,{-1e5f,2,3},{1,0,0,0},.5f}};const auto b=encode(h,std::span<const Thrown>(t));
    check(slycoop::share::header(b)&&U8(slycoop::share::header(b)->type)==12&&thrown(b)==t,"thrown");check(thrown(encode(h,std::span<const Thrown>()))&&thrown(encode(h,std::span<const Thrown>()))->empty(),"none left");
    const std::vector<Broke> k{{77,2,false,{1,2,3}},{78,0,true,{4,5,6}}};const auto c=encode(h,std::span<const Broke>(k));check(broke(c)==k,"broke");check(encode(h,std::span<const Broke>()).empty(),"nothing broke");
    const Burst u{321,{1,2,3},.5f,200};const auto d=encode(h,u);check(burst(d)==u,"burst");
    bool cut=true;for(std::size_t n=14;n<b.size();++n)cut&=!thrown(std::span(b).first(n));for(std::size_t n=14;n<c.size();++n)cut&=!broke(std::span(c).first(n));for(std::size_t n=14;n<d.size();++n)cut&=!burst(std::span(d).first(n));check(cut,"cuts refused");
    auto e=t;e[0].oid=0;check(!thrown(encode(h,std::span<const Thrown>(e))),"no object");e=t;e[0].p[1]=INFINITY;check(!thrown(encode(h,std::span<const Thrown>(e))),"nowhere");e=t;e[0].s=0;check(!thrown(encode(h,std::span<const Thrown>(e))),"no size");
    std::mt19937 g(3);bool fine=true;for(int n=0;n<20000;++n){auto x=b;for(int q=0;q<3;++q)x[14+g()%(x.size()-14)]^=U8(1+g()%255);if(const auto v=thrown(x))for(const auto& y:*v)for(float f:y.p)fine&=std::isfinite(f);}check(fine,"damage");
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad!=0;
}
