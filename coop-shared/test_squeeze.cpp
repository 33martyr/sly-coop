// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Poses of a body that moves, guards that walk, and noise: all must come back the same, the first two much smaller.
#include "squeeze.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
using namespace slycoop::squeeze;
static int bad=0,all=0;static void check(bool ok,const char* w){++all;if(!ok){++bad;std::printf("FAIL %s\n",w);}}
// A walking figure of 150 joints in the games' own packing: a trunk and ten chains, each joint swinging on the one before.
static Bytes body(int t,int who){
    const auto put=[](Bytes& b,long n,int k){for(int i=0;i<k;++i)b.push_back(U8(n>>(8*i)));};Bytes b{'O','S','B','1',U8(who),U8(t),U8(t>>8),'B','S','P','1',U8(who),1};put(b,150,2);put(b,7,4);put(b,1000+t,8);put(b,2,4);
    struct F{double q[4],p[3];};std::vector<F> f(150);
    for(int j=0;j<150;++j){if(j%50==0){put(b,900+j,4);put(b,50,2);}const int a=j<15?j-1:j-10;const double w=(j<15?.02:.25)*std::sin(t*.2+j*.7+who),h[4]{std::sin(w/2)*(j%3==0),std::sin(w/2)*(j%3==1),std::sin(w/2)*(j%3==2),std::cos(w/2)},o[3]{j%2?6.:0.,j%5-2.,7.};
        F& x=f[std::size_t(j)];if(a<0){std::copy_n(h,4,x.q);x.p[0]=x.p[1]=0;x.p[2]=3*std::sin(t*.2);}else{const F& y=f[std::size_t(a)];const double* q=y.q;x.q[0]=q[3]*h[0]+q[0]*h[3]+q[1]*h[2]-q[2]*h[1];x.q[1]=q[3]*h[1]-q[0]*h[2]+q[1]*h[3]+q[2]*h[0];x.q[2]=q[3]*h[2]+q[0]*h[1]-q[1]*h[0]+q[2]*h[3];x.q[3]=q[3]*h[3]-q[0]*h[0]-q[1]*h[1]-q[2]*h[2];
            const double c[3]{q[1]*o[2]-q[2]*o[1]+q[3]*o[0],q[2]*o[0]-q[0]*o[2]+q[3]*o[1],q[0]*o[1]-q[1]*o[0]+q[3]*o[2]};x.p[0]=y.p[0]+o[0]+2*(q[1]*c[2]-q[2]*c[1]);x.p[1]=y.p[1]+o[1]+2*(q[2]*c[0]-q[0]*c[2]);x.p[2]=y.p[2]+o[2]+2*(q[0]*c[1]-q[1]*c[0]);}
        const bool odd=who==2&&(j%40==7||(j*7+t)%53==0);put(b,j|(odd?0x8000:0),2);const double flip=t%9==j%9?-1:1;if(odd)for(int i=0;i<9;++i)put(b,0x3C00+(t*i)%50,2);else{for(double q:x.q)put(b,std::lround(q*flip*2047)*16,2);put(b,0x3C00,2);}for(double p:x.p)put(b,std::lround(p*32)*16,3);}
    return b;}
int main(int argc,char** argv){
    std::mt19937 g(3);std::vector<Bytes> v;std::size_t pose=0,poses=0;
    const auto put=[](Bytes& b,long n,int k){for(int i=0;i<k;++i)b.push_back(U8(n>>(8*i)));};
    for(int t=0;t<600;++t){
        for(int who=0;who<3;++who)v.push_back(body(t,who));
        if(t%3==0){Bytes b{'G'};put(b,t,8);for(int j=0;j<10+(t/90)%3;++j){put(b,19900+j*77,4);put(b,long(2000+t*(j%4)),4);put(b,long(-900+j*50),4);put(b,40,2);}v.push_back(b);}
        if(t%7==0){Bytes b(60+g()%900);for(auto& x:b)x=U8(g());v.push_back(b);}
        if(t%11==0)v.push_back(Bytes(48+g()%200,U8(t)));
    }
    Packer p;Unpacker u;std::size_t raw=0,small=0;bool same=true;const auto t0=std::chrono::steady_clock::now();std::vector<Bytes> w;for(const auto& b:v){w.push_back(p.pack(b));raw+=b.size();small+=w.back().size();if(b[0]=='O'&&b[1]=='S'){++poses;pose+=w.back().size();}}
    const auto t1=std::chrono::steady_clock::now();for(std::size_t i=0;i<v.size();++i){const auto o=u.unpack(w[i]);same=same&&o&&*o==v[i];}const auto t2=std::chrono::steady_clock::now();
    const auto ms=[&](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count()/double(v.size());};
    check(same,"everything comes back the same");std::printf("%zu messages, %zu -> %zu bytes; a pose %zu -> %zu; %.3f ms to pack, %.3f ms to unpack\n",v.size(),raw,small,v[0].size(),pose/poses,ms(t0,t1),ms(t1,t2));check(pose/poses<v[0].size()/4,"poses a quarter or less");
    check(p.pack(Bytes(10,1)).empty()&&p.pack(Bytes(20000,1)).empty(),"too short and too long go as they are");
    {Packer p2;Unpacker u2;int fine=0;for(int t=0;t<60;++t){auto x=p2.pack(body(t,0));if(t%5==4&&x.size()>9)x[3+g()%(x.size()-3)]^=U8(1+g()%255);const auto o=u2.unpack(x);fine+=!o||o->size()<=most;}check(fine==60,"damage does no harm");}
    if(argc>1){std::FILE* f=std::fopen(argv[1],"rb");std::vector<Bytes> r;for(U32 n;f&&std::fread(&n,4,1,f)==1&&n<20000;){Bytes b(n);if(std::fread(b.data(),1,n,f)!=n)break;r.push_back(b);}if(f)std::fclose(f);
        Packer a;Unpacker z;std::size_t in=0,out=0,late=0,m=0;bool ok=!r.empty();for(std::size_t i=0;i<r.size();++i){const auto x=a.pack(r[i]);if(x.empty())continue;const auto o=z.unpack(x);const bool same=o&&*o==r[i];if(ok&&!same)std::printf("  message %zu of %zu bytes, packed %zu, first %02x: %s\n",i,r[i].size(),x.size(),x[0],o?"other bytes":"refused");ok=ok&&same;in+=r[i].size();out+=x.size();if(i>=r.size()/2){late+=x.size();++m;}}check(ok,"recorded poses come back the same");std::printf("recorded: %zu poses, %zu -> %zu bytes each, later %zu\n",r.size(),in/std::max<std::size_t>(1,r.size()),out/std::max<std::size_t>(1,r.size()),late/std::max<std::size_t>(1,m));}
    int took=0;for(int i=0;i<20000;++i){Unpacker x;Bytes b(g()%300);for(auto& q:b)q=U8(g());if(!b.empty()&&i%2)b[0]|=0x80;if(b.size()>2&&i%3)b[2]&=0x0F;const auto o=x.unpack(b);took+=o&&o->size()>most;}check(took==0,"nonsense does no harm");
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad;}
