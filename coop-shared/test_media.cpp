// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "media_wire.hpp"
#include <cmath>
#include <cstdio>
using namespace slycoop::media;
int main(){
    int ok=0,bad=0;const auto check=[&](bool b,const char* w){b?++ok:(++bad,std::printf("FAIL %s\n",w));};
    const Header h{Type(1),2,3,4};State s{What::song,From::game,7,91000,"28 Paris.wav"};check(state(encode(h,s))==s,"state");check(header(encode(h,s)).has_value(),"its number is let in");
    s.file="../x";check(!state(encode(h,s)),"no paths");s.file="a\\b";check(!state(encode(h,s)),"no folders");s.file.clear();check(!state(encode(h,s)),"off has no file");s.from=From::off;check(state(encode(h,s)).has_value(),"off");
    s={What::film,From::own,1,0,"a.mp4"};check(!state(encode(h,s)),"no own films");auto b=encode(h,State{What::film,From::game,1,5,"2062.m2v"});for(std::size_t n=0;n<b.size();++n)check(!state(std::span(b).first(n)),"short");b.push_back(0);check(!state(b),"long");
    s={What::film,From::own,1,0,"aqz-KE-bpKQ"};check(state(encode(h,s))==s,"a YouTube film");s.file="aqz-KE-bpK\"";check(!state(encode(h,s)),"only its letters");s.file="aqz-KE-bpKQQ";check(!state(encode(h,s)),"eleven of them");
    for(const char* l:{"https://www.youtube.com/watch?v=aqz-KE-bpKQ","https://youtu.be/aqz-KE-bpKQ?si=abc","https://m.youtube.com/watch?app=desktop&v=aqz-KE-bpKQ&t=10s","youtube.com/shorts/aqz-KE-bpKQ","https://www.youtube.com/live/aqz-KE-bpKQ?x=1"})check(tube_find(l)=="aqz-KE-bpKQ",l);
    for(const char* l:{"","hello","https://youtu.be/","https://www.youtube.com/watch?list=PL123","https://example.com/watch?v=aqz-KE-bpKQ","https://youtu.be/aqz-KE-b\" & calc"})check(tube_find(l).empty(),l);
    Packer p;double err=0,sum=0;for(unsigned k=0;k<40;++k){std::vector<std::int16_t> v(block);for(unsigned i=0;i<block;++i){const double t=double(k*block+i)/rate;v[i]=std::int16_t(9000*std::sin(6.2831853*440*t)+5000*std::sin(6.2831853*1870*t));}
        auto q=pack(p,v);q.serial=9;q.at=k;const auto m=encode(h,q);check(sound(m)==q,"sound");check(m.size()<900,"small");const auto o=unpack(q);check(o.size()==block,"length");for(unsigned i=0;i<block;++i){err+=double(o[i]-v[i])*(o[i]-v[i]);sum+=double(v[i])*v[i];}}
    const double db=10*std::log10(sum/err);std::printf("noise %.1f dB below\n",db);check(db>25,"quality");check(loud(100)==1&&loud(3000)==0&&loud(1000)<loud(600),"distance");
    std::printf("%d of %d\n",ok,ok+bad);return bad!=0;
}
