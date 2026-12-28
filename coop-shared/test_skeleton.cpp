// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// The joint packing: exact keys, small error, refuses damage.
#include "session-runtime-v05469/skeleton_pose.hpp"
#include <cstdio>
#include <random>
using namespace slycoop::skel05469;
static int bad=0,all=0;static void check(bool ok,const char* what){++all;if(!ok){++bad;std::printf("FAIL %s\n",what);}}
int main(){
    std::mt19937 g(7);std::uniform_real_distribution<float> u(-1.f,1.f);
    SkeletonFrame f;f.slot=1;f.generation=2;f.world=3;f.sample=4;
    for(int n=0;n<360;++n){JointPose j;j.owner_oid=100+n/12;j.xf_index=std::uint16_t(n%12);
        float q[4];float l=0;for(float& v:q){v=u(g);l+=v*v;}l=std::sqrt(l);for(float& v:q)v/=l;
        const float s=n%9==0?1.7f:1.f;j.lin=detail::matrix(q,s);
        if(n%20==3)j.lin[4]*=1.6f;              // stretched on one side: must stay a full matrix
        if(n%20==7)for(int k=0;k<3;++k)j.lin[k]=-j.lin[k];   // mirrored: too
        j.pos={u(g)*400,u(g)*400,u(g)*400};f.joints.push_back(j);}
    const auto b=encode(f);check(!b.empty()&&b.size()<=max_bytes,"360 joints fit");std::printf("360 joints: %zu bytes\n",b.size());
    const auto r=decode(b);check(r&&r->joints.size()==f.joints.size()&&r->slot==1&&r->generation==2&&r->world==3&&r->sample==4,"comes back");
    float dl=0,dp=0;bool keys=true;if(r)for(std::size_t i=0;i<f.joints.size();++i){keys&=r->joints[i].owner_oid==f.joints[i].owner_oid&&r->joints[i].xf_index==f.joints[i].xf_index;
        for(int k=0;k<9;++k)dl=std::max(dl,std::fabs(r->joints[i].lin[k]-f.joints[i].lin[k]));for(int k=0;k<3;++k)dp=std::max(dp,std::fabs(r->joints[i].pos[k]-f.joints[i].pos[k]));}
    check(keys,"same joints");check(dl<0.004f,"turn error");check(dp<0.003f,"place error");std::printf("largest error: turn %.5f place %.5f\n",dl,dp);
    bool cut=true;for(std::size_t n=0;n<b.size();++n)cut&=!decode(std::span(b).first(n));check(cut,"every cut refused");
    auto more=b;more.push_back(0);check(!decode(more),"extra byte refused");
    for(int n=0;n<20000;++n){auto x=b;for(int k=0;k<3;++k)x[g()%x.size()]^=std::uint8_t(1+g()%255);if(const auto d=decode(x))for(const auto& j:d->joints)if(!finite_joint(j)){check(false,"damage gives a finite pose");n=1<<30;break;}}
    auto twice=f;twice.joints.push_back(f.joints[5]);check(encode(twice).empty(),"same joint twice refused");
    auto far=f;far.joints[0].pos[0]=6000;check(encode(far).empty(),"far joint refused");
    std::printf("%s %d/%d\n",bad?"FAIL":"PASS",all-bad,all);return bad!=0;
}
