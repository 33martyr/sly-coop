// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "paint.hpp"
#include <cstdio>
#include <vector>
using namespace slycoop::paint;int n=0,bad=0;void ck(bool b,const char* s){++n;if(!b){++bad;std::printf("FAIL %s\n",s);}}
int at(Who w,const char* k){const auto p=parts(w);for(std::size_t i=0;i<p.size();++i)if(!std::string_view(p[i].key).compare(k))return int(i);return -9;}
int main(){
    for(Who w:{Who::sly,Who::bentley,Who::murray,Who::carmelita}){ck(!parts(w).empty()&&parts(w).size()<=max_parts,"has parts");ck(part_of(w,8,8,8)==at(w,"dark"),"dark part");for(const auto& o:outfits){const auto l=dressed(w,o);int k=0;for(const auto& t:l)k+=t.strength!=0;ck(k>=4,o.name);}}
    ck(part_of(Who::sly,30,90,220)==at(Who::sly,"clothes"),"blue shirt");ck(part_of(Who::sly,230,180,40)==at(Who::sly,"gold"),"gold cane");ck(part_of(Who::sly,190,30,30)==at(Who::sly,"red"),"red pouch");ck(part_of(Who::sly,150,150,155)==at(Who::sly,"fur"),"grey fur");
    ck(part_of(Who::bentley,110,170,60)==at(Who::bentley,"skin"),"green skin");ck(part_of(Who::murray,235,150,170)==at(Who::murray,"skin"),"pink skin");ck(part_of(Who::murray,40,90,200)==at(Who::murray,"clothes"),"blue mask");
    ck(part_of(Who::carmelita,40,70,150)==at(Who::carmelita,"clothes")&&part_of(Who::carmelita,210,120,50)==at(Who::carmelita,"fur"),"jacket and fur");
    std::vector<std::uint8_t> px{30,90,220,255, 230,180,40,200, 8,8,8,255};const auto old=px;Look l{};ck(!apply(Who::sly,l,px)&&px==old,"no colour, no change");
    l[std::size_t(at(Who::sly,"clothes"))]={220,20,20,255};ck(apply(Who::sly,l,px),"changes");ck(px[0]>px[2]&&px[3]==255,"blue became red");ck(px[4]==230&&px[5]==180&&px[8]==8,"the rest stays");
    auto half=old;l[std::size_t(at(Who::sly,"clothes"))].strength=128;apply(Who::sly,l,half);ck(half[2]<220&&half[2]>px[2],"half strength is in between");
    Look m=l;ck(key(Who::sly,l)==key(Who::sly,m)&&key(Who::sly,l)!=key(Who::murray,l),"keys");
    std::uint8_t a[4]={200,60,60,0},b[4]={100,30,30,0};pixel(a,{0,200,0,255});pixel(b,{0,200,0,255});ck(a[1]>b[1],"shading stays");
    {Look d{};d[std::size_t(at(Who::sly,"dark"))]={255,0,0,255};std::vector<std::uint8_t> q{10,10,12,255,30,90,220,255};ck(apply(Who::sly,d,q)&&q[0]>120&&q[4]==30,"mask shows");}
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",n-bad,n);return bad!=0;}
