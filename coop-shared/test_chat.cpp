// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "chat.hpp"
#include <cstdio>
using namespace slycoop::chat;int n=0,bad=0;void ck(bool b,const char* s){++n;if(!b){++bad;std::printf("FAIL %s\n",s);}}
int main(){const Header h{Type::clues,1,4,5};Say s{Kind::say,3,"Hello, you!"};auto b=encode(h,s);ck(decode(b)==s,"line");b.pop_back();ck(!decode(b),"cut");
 ck(!decode(encode(h,{Kind::say,1,"bad\nline"})),"control characters");ck(!decode(encode(h,{Kind::name,1,std::string(17,'a')})),"long name");ck(clean("  a\tb\x80  ",9)=="ab","clean");
 Room r;ck(!r.keys({.typed='x'},true)&&!r.open,"closed: keys go to the game");ck(!r.keys({.t=true},false),"not in a cutscene");ck(r.keys({.t=true},true)&&r.open,"T opens");
 for(char c:{'H','i','!'})r.keys({.typed=c},true);r.keys({.erase=true},true);ck(r.typing=="Hi","typing");r.keys({.enter=true},true);ck(!r.open&&r.out.size()==1&&r.out[0]=="Hi","sent");
 r.keys({.t=true},true);r.keys({.typed='z'},true);r.keys({.escape=true},true);ck(!r.open&&r.out.size()==1,"Escape cancels");r.keys({.t=true},true);r.keys({.enter=true},true);ck(r.out.size()==1,"empty line not sent");
 r.receive({Kind::name,1,"Ana"},2,5);r.receive({Kind::say,7,"yo"},2,6);r.receive({Kind::say,7,"yo"},2,6);r.receive({Kind::say,6,"old"},2,6);ck(r.log.size()==1&&r.log.back().text=="Ana: yo","once, with the name");
 Room q;std::array<bool,max_slots> here{};here[0]=here[1]=true;q.roster(here,0,1);ck(q.log.empty(),"no notice for who was here first");q.names[2]="Rui";here[2]=true;q.roster(here,0,2);ck(q.log.back().text=="Rui joined","joined");here[2]=false;q.roster(here,0,3);ck(q.log.back().text=="Rui left"&&q.names[2].empty(),"left");
 for(int i=0;i<150;++i)q.add("x",1);ck(q.log.size()==max_log,"log is bounded");q.open=true;for(int i=0;i<200;++i)q.keys({.up=true},true);ck(q.back==max_log-1,"scrolls to the first line");
 std::printf("%s %d/%d\n",bad?"FAIL":"PASS",n-bad,n);return bad!=0;}
