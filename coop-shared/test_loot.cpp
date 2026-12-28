// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include <algorithm>
#include "loot_wire.hpp"
#include "looks.hpp"
#include <cstdio>
using namespace slycoop;int n=0,bad=0;void ck(bool b,const char* s){++n;if(!b){++bad;std::printf("FAIL %s\n",s);}}
int main(){const share::Header h{share::Type::clues,2,4,5};std::vector<loot::Drop> v{{1,0,{1,2,3},{4,5,-6},.1f},{2,1,{-1,0,9},{0,0,0},0}};auto b=loot::encode(h,v);ck(loot::drops(b)==v,"drops");ck(share::header(b)&&unsigned(share::header(b)->type)==9,"type");
 b.pop_back();ck(!loot::drops(b),"cut");v[0].serial=0;ck(!loot::drops(loot::encode(h,v)),"no serial");v[0]={1,2,{},{},0};ck(!loot::drops(loot::encode(h,v)),"kind");v[0]={1,0,{},{9999,0,0},0};ck(!loot::drops(loot::encode(h,v)),"too fast");ck(loot::encode(h,std::vector<loot::Drop>(25)).empty(),"too many");
 ck(loot::picked(loot::encode(h,loot::Picked{3,8}))==loot::Picked{3,8},"picked");ck(!loot::picked(loot::encode(h,loot::Picked{8,8})),"owner");
 looks::Style s;s.who=paint::Who::murray;s.look[1]={1,2,3,200};s.name={9,9,9,255};auto c=looks::encode(h,s);ck(looks::decode(c)==s,"look");c[14]=9;ck(!looks::decode(c),"unknown hero");
 const auto f=std::filesystem::temp_directory_path()/"coop-looks-test.ini";looks::load(f);looks::playing=paint::Who::bentley;looks::set(0,{10,20,30,128});looks::set(99,{7,8,9,255});looks::mine={};looks::name={};looks::load(f);ck(looks::mine[2][0]==paint::Tint{10,20,30,128}&&looks::name==paint::Tint{7,8,9,255},"kept on disk");looks::clear();looks::load(f);ck(!paint::any(looks::mine[2]),"reset kept");std::filesystem::remove(f);
 std::printf("%s %d/%d\n",bad?"FAIL":"PASS",n-bad,n);return bad!=0;}
