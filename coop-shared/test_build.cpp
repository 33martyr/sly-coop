// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "coop-shared/build_wire.hpp"
#include <random>
using namespace slycoop::build;
static int bad=0,all=0;static void check(bool ok,const char* w){++all;if(!ok){++bad;std::printf("FAIL %s\n",w);}}
int main(){
    const Header h{Type::clues,1,3,2};const std::vector<Object> v{{{1,5},Kind::object,1234,{1,2,3},.5f,2.f,1,{255,255,255}},{{1,6},Kind::bounce,77,{-9,2,3},-3.f,.2f,4.f,{1,2,3}},{{2,1},Kind::teleporter,5,{0,0,0},0,5,2,{0,0,0}},{{0,9},Kind::light,0,{5,5,5},0,1,1,{255,0,9}}};
    const auto b=encode(h,std::span<const Object>(v));check(slycoop::share::header(b)&&put(b)==v,"objects");check(dropped(encode(h,Id{3,8}))==Id{3,8},"one goes");check(dropped(encode(h,Id{0,0}))==Id{0,0},"all go");
    bool cut=true;for(std::size_t n=14;n<b.size();++n)cut&=!put(std::span(b).first(n));check(cut,"cuts refused");
    const auto no=[&](auto f,const char* w){auto x=v;f(x[1]);check(!put(encode(h,std::span<const Object>(x))),w);};
    no([](Object& o){o.size=9;},"too big");no([](Object& o){o.size=.05f;},"too small");no([](Object& o){o.value=9;},"too bouncy");no([](Object& o){o.p[0]=NAN;},"nowhere");no([](Object& o){o.oid=0;},"nothing");no([](Object& o){o.id.serial=0;},"no number");no([](Object& o){o.kind=Kind(7);},"what kind");no([](Object& o){o.kind=Kind::teleporter;o.value=5;},"no fifth pad");
    std::map<Id,Object> m;for(const auto& o:v)m[o.id]=o;const auto s=save(m);const auto l=load(s);check(l&&l->size()==4,"file");bool same=l.has_value();if(l){std::size_t i=0;for(auto& [id,o]:m){auto x=(*l)[i++];x.id=id;same&=x.kind==o.kind&&x.oid==o.oid&&std::fabs(x.p[0]-o.p[0])<.01f&&std::fabs(x.size-o.size)<.002f&&x.rgb[2]==o.rgb[2];}}check(same,"file says the same");
    check(!load("something else\n1 2 3"),"other file");check(!load("sly co-op layout 1\n0 1 2\n"),"broken line");check(load("sly co-op layout 1\n")&&load("sly co-op layout 1\n")->empty(),"empty layout");
    std::vector<Object> own;for(Kind k:{Kind::dj,Kind::tv,Kind::mirror})own.push_back({{1,U16(20+int(k))},k,0,{10,20,30},1.f,1.5f,1,{255,255,255}});check(put(encode(h,std::span<const Object>(own)))==own,"table, TV and mirror");auto odd=own;odd[0].oid=7;check(!put(encode(h,std::span<const Object>(odd))),"they are no thing of the map");odd=own;odd[0].kind=Kind(kinds);check(!put(encode(h,std::span<const Object>(odd))),"no such kind");
    std::vector<Object> marks;for(Kind k:{Kind::jail,Kind::key,Kind::police,Kind::robbers})marks.push_back({{1,U16(40+int(k))},k,0,{10,20,30},1.f,1.f,1,{255,70,90}});check(put(encode(h,std::span<const Object>(marks)))==marks&&mark(Kind::jail)&&!mark(Kind::mirror)&&!own_shape(Kind::key),"Cops and Robbers places");std::map<Id,Object> mm;for(const auto& o:marks)mm[o.id]=o;check(load(save(mm))&&load(save(mm))->size()==4,"places are kept");
    std::mt19937 g(5);bool fine=true;for(int n=0;n<20000;++n){auto x=b;for(int k=0;k<3;++k)x[14+g()%(x.size()-14)]^=U8(1+g()%255);if(const auto q=put(x))for(const auto& o:*q)fine&=good(o);}check(fine,"damage");
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad!=0;
}
