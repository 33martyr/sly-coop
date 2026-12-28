// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// A friend runs at an even speed; the places arrive about 30 times a second, unevenly. Shown at 60 pictures a second.
#include "smooth.hpp"
#include <cstdio>
#include <random>
#include <vector>
using namespace slycoop::smooth;
static int bad=0,all=0;static void check(bool ok,const char* s){++all;if(!ok){++bad;std::printf("FAIL %s\n",s);}}
struct Got{double rough,raw,late;};
static Got run(double shake,double lose){
    std::mt19937 g(7);std::uniform_real_distribution<double> r(0,1);struct In{double t;std::uint64_t s;Place p;};std::vector<In> in;
    double prev=0;for(int i=1;i<900;++i){const double sent=i*33.3;if(r(g)<lose)continue;Place p;p.at={float(sent*.4),0,0};double t=std::max(prev+.1,sent+40+shake*r(g));prev=t;in.push_back({t,std::uint64_t(i),p});}
    Friend<int> f;std::size_t k=0;double lastS=-1,lastR=-1,sum=0,sumr=0,late=0;int n=0;float raw=0;
    for(double now=0;now<29000;now+=16.667){while(k<in.size()&&in[k].t<=now){f.take(1,in[k].s,in[k].t,in[k].p);raw=in[k].p.at[0];++k;}
        const Place *a,*b;float u;if(!f.place.around(f.when(now),a,b,u))continue;const double x=between(*a,*b,u).at[0];
        if(now>4000){const double even=16.667*.4;if(lastS>=0){sum+=(x-lastS-even)*(x-lastS-even);sumr+=(raw-lastR-even)*(raw-lastR-even);late+=now-x/.4;++n;}lastS=x;lastR=raw;}}
    return {std::sqrt(sum/n),std::sqrt(sumr/n),late/n};
}
// The line stands still for `stall` ms every two seconds: how many pictures show a runner frozen, and the worst jump.
struct Held{double still,worst;};
static Held hold(double stall,bool bridge){
    struct In{double t;std::uint64_t s;Place p;};std::vector<In> in;double prev=0,next=2000,add=0;
    for(int i=1;i<900;++i){const double sent=i*33.3;double t=sent+50;if(t>=next){add=t+stall;next+=2000;}t=std::max({t,add,prev+.01});prev=t;Place p;p.at={float(sent*.4),0,0};in.push_back({t,std::uint64_t(i)*2,p});}
    Friend<int> f;std::size_t k=0;double last=-1,worst=0;int n=0,still=0;
    for(double now=0;now<29000;now+=16.667){while(k<in.size()&&in[k].t<=now){f.take(1,in[k].s,in[k].t,in[k].p);++k;}
        Place o;const double t=f.when(now);if(bridge){if(!f.shown(t,now,o))continue;}else{const Place *a,*b;float u;if(!f.place.around(t,a,b,u))continue;o=between(*a,*b,u);}
        const double x=o.at[0];if(now>4000&&last>=0){++n;still+=x-last<.8;worst=std::max(worst,std::fabs(x-last-6.667));}last=x;}
    return {100.*still/n,worst};}
int main(){
    for(double st:{150.,250.,400.}){const auto a=hold(st,false),b=hold(st,true);std::printf("line still %.0f ms: frozen %.1f%% -> %.1f%%, worst jump %.0f -> %.0f\n",st,a.still,b.still,a.worst,b.worst);
        check(b.still<=a.still*.6+.2,"fewer frozen pictures");check(b.worst<=a.worst+1,"no harder jumps");}
    {Friend<int> f;double x=0;Place o;double top=0,now=0;std::uint64_t s=0;for(;now<6000;now+=16.667){if(int(now/33.3)!=int((now-16.667)/33.3)||now==0){if(now<3000)x=now*.4;Place p;p.at={float(x),0,7};f.take(1,s+=2,now,p);}
        if(f.shown(f.when(now),now,o))top=std::max(top,double(o.at[0]));}check(std::fabs(o.at[0]-x)<.5&&o.at[2]==7,"stands where they stand");check(top<x+3,"does not run past a stop");}
    for(auto [shake,lose]:{std::pair{0.,0.},{15.,0.},{40.,.02},{60.,.05}}){const Got q=run(shake,lose);std::printf("shake %.0f ms, lost %.0f%%: roughness %.2f (was %.2f), shown %.0f ms late\n",shake,lose*100,q.rough,q.raw,q.late);
        check(q.rough<q.raw*.35,"smoother");check(q.late<330,"not too late");}
    Friend<int> f;Place a,b;b.at={5000,0,0};f.take(1,1,0,a);f.take(1,2,33,a);f.take(1,3,66,b);const Place *p,*q;float u;f.place.around(f.when(70),p,q,u);check(between(*p,*q,u).at[0]==5000.f,"no flight after a jump");
    f.take(2,1,100,a);f.place.around(f.when(100),p,q,u);check(p->at[0]==0,"another player starts anew");
    a.yaw=3.1f;b.yaw=-3.1f;check(std::fabs(std::remainder(between(a,b,.5f).yaw-3.14159f,6.2831853f))<.01f,"turns the short way");
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad;}
