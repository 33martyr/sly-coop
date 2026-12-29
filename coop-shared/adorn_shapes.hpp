// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Our own belt emblems and masks for Sly, as triangles. Drawn in the space of his body at rest, the same in both games:
// x ahead, y to his left, z up; the belt buckle is at (8.4, 0, 19), the eyes at (22, +-7.5, 90). No engine types.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>
namespace slycoop::adorn {
struct P2{float y,z;};struct Vtx{std::array<float,3> at{},n{};bool dark=false;};
struct Mesh{std::vector<Vtx> v;std::vector<std::uint32_t> tri;};
inline constexpr const char* emblems[]={"None","Star","Moon","Heart","Lightning","Crown","Paw","Diamond","Clover","Flame"};
inline constexpr const char* masks[]={"None","Domino","Cat eyes","Phantom","Bandit","Owl","Visor"};
inline constexpr int emblem_count=int(std::size(emblems)),mask_count=int(std::size(masks));
using Poly=std::vector<P2>;
inline float area(const Poly& p){float a=0;for(std::size_t i=0;i<p.size();++i){const auto& q=p[(i+1)%p.size()];a+=p[i].y*q.z-q.y*p[i].z;}return a/2;}
inline std::vector<std::array<int,3>> cut(Poly p){   // ears off, one by one; anticlockwise input
    std::vector<int> id(p.size());for(std::size_t i=0;i<id.size();++i)id[i]=int(i);std::vector<std::array<int,3>> t;const auto x=[&](P2 a,P2 b,P2 c){return (b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);};
    for(int guard=0;id.size()>3&&guard<4000;++guard){bool found=false;for(std::size_t i=0;i<id.size();++i){const int a=id[(i+id.size()-1)%id.size()],b=id[i],c=id[(i+1)%id.size()];const P2 A=p[std::size_t(a)],B=p[std::size_t(b)],C=p[std::size_t(c)];if(x(A,B,C)<=1e-6f)continue;
            bool clear=true;for(int k:id)if(k!=a&&k!=b&&k!=c){const P2 q=p[std::size_t(k)];if(x(A,B,q)>=0&&x(B,C,q)>=0&&x(C,A,q)>=0){clear=false;break;}}if(!clear)continue;t.push_back({a,b,c});id.erase(id.begin()+std::ptrdiff_t(i));found=true;break;}if(!found)break;}
    if(id.size()==3)t.push_back({id[0],id[1],id[2]});return t;}
inline Poly round(float y,float z,float ry,float rz,int n=14){Poly p;for(int i=0;i<n;++i){const float a=6.2831853f*float(i)/float(n);p.push_back({y+ry*std::cos(a),z+rz*std::sin(a)});}return p;}
inline std::vector<Poly> outline(int e){   // about 1 in size, around the middle
    const auto polar=[](int n,auto r){Poly p;for(int i=0;i<n;++i){const float a=6.2831853f*float(i)/float(n);const float q=r(a);p.push_back({q*std::cos(a),q*std::sin(a)});}return p;};
    switch(e){
    case 1:{Poly p;for(int i=0;i<10;++i){const float a=1.5708f+.62832f*float(i),r=i%2?.44f:1.05f;p.push_back({r*std::cos(a),r*std::sin(a)});}return {p};}
    case 2:{Poly p;for(int i=0;i<=16;++i){const float a=.95f+4.38f*float(i)/16;p.push_back({std::cos(a),std::sin(a)});}for(int i=15;i>0;--i){const float a=1.25f+3.78f*float(i)/16;p.push_back({.38f+.80f*std::cos(a),.80f*std::sin(a)});}return {p};}
    case 3:{Poly p;for(int i=0;i<32;++i){const float a=6.2831853f*float(i)/32;p.push_back({-.066f*16*std::pow(std::sin(a),3.f),.066f*(13*std::cos(a)-5*std::cos(2*a)-2*std::cos(3*a)-std::cos(4*a))+.12f});}return {p};}
    case 4:return {{{.25f,1.1f},{-.62f,-.08f},{-.08f,-.08f},{-.32f,-1.1f},{.62f,.22f},{.08f,.22f},{.62f,1.1f}}};
    case 5:return {{{-.95f,-.62f},{.95f,-.62f},{1.08f,.62f},{.5f,.02f},{0,.88f},{-.5f,.02f},{-1.08f,.62f}}};
    case 6:return {round(0,-.38f,.60f,.48f),round(-.78f,.12f,.22f,.29f,10),round(-.30f,.55f,.22f,.31f,10),round(.30f,.55f,.22f,.31f,10),round(.78f,.12f,.22f,.29f,10)};
    case 7:return {{{0,-1.05f},{.95f,.32f},{.55f,.82f},{-.55f,.82f},{-.95f,.32f}}};
    case 8:return {round(-.42f,.02f,.44f,.44f),round(.42f,.02f,.44f,.44f),round(0,.60f,.44f,.44f),{{-.10f,.2f},{-.30f,-1.05f},{.30f,-1.05f},{.10f,.2f}}};
    case 9:return {polar(28,[](float a){const float u=std::sin(a);return u>0?.62f+.62f*std::pow(u,6.f)+.10f*std::sin(a*6):.70f;})};
    default:return {};}
}
inline void flat(Mesh& m,const Poly& in,float x0,float x1,float swell,bool dark,const std::function<std::array<float,3>(float,float,float)>& put){   // a plate with sloping sides
    Poly p=in;if(area(p)<0)std::reverse(p.begin(),p.end());P2 c{0,0};for(auto& q:p){c.y+=q.y/float(p.size());c.z+=q.z/float(p.size());}const auto at=std::uint32_t(m.v.size());const auto n=std::uint32_t(p.size());
    for(const auto& q:p)m.v.push_back({put(q.y,q.z,x1),{1,0,0},dark});for(const auto& t:cut(p))for(int k:t)m.tri.push_back(at+std::uint32_t(k));
    for(std::uint32_t i=0;i<n;++i){const P2 a=p[i],b=p[(i+1)%n];float ny=b.z-a.z,nz=-(b.y-a.y);const float l=std::max(1e-4f,std::hypot(ny,nz));ny/=l;nz/=l;const auto s=std::uint32_t(m.v.size());const std::array<float,3> nn{.45f,ny*.89f,nz*.89f};const auto big=[&](P2 q){return P2{c.y+(q.y-c.y)*swell,c.z+(q.z-c.z)*swell};};const P2 A=big(a),B=big(b);
        m.v.push_back({put(a.y,a.z,x1),nn,dark});m.v.push_back({put(b.y,b.z,x1),nn,dark});m.v.push_back({put(B.y,B.z,x0),nn,dark});m.v.push_back({put(A.y,A.z,x0),nn,dark});for(std::uint32_t k:{0u,3u,1u,1u,3u,2u})m.tri.push_back(s+k);}
}
inline Mesh emblem(int e){
    Mesh m;constexpr float size=5.3f,z0=19.f;const auto put=[&](float y,float z,float x){return std::array<float,3>{x,y*size,z*size+z0};};
    for(const auto& p:outline(e)){Poly q=p;P2 c{0,0};for(auto& a:q){c.y+=a.y/float(q.size());c.z+=a.z/float(q.size());}(void)c;flat(m,q,8.7f,10.3f,1.06f,false,put);}
    if(!m.v.empty())flat(m,round(0,0,1.36f,1.30f,20),7.6f,8.9f,1.04f,true,put);   // a dark plate under it
    return m;}
// How far ahead the face reaches at a height and to the side, a little in front of the fur.
inline float face(float y,float z){const float a=std::fabs(y);const float x=a<8?24.2f-a*.09f:a<13?23.48f-(a-8)*.62f:a<17?20.4f-(a-13)*.85f:17.f-(a-17)*1.9f;return x-(z>95?(z-95)*.42f:0)-(z<85?(85-z)*-.10f:0);}
inline bool covers(int k,float y,float z){   // the mask's outline, less its eyes
    const float a=std::fabs(y),e=std::hypot((a-7.6f)/5.f,(z-90.2f-(k==2?(a-7.6f)*.28f:0))/(k==2?2.7f:3.5f));
    switch(k){
    case 1:return e>1&&a<18.2f&&z>90-5.6f+(a<3?(3-a)*1.1f:0)&&z<90+6.2f-(a>14?(a-14)*.9f:0)-(a<2.4f?(2.4f-a)*.9f:0);
    case 2:return e>1&&a<19.5f&&z>85.0f+(a>8?(a-8)*.62f:0)&&z<95.0f+(a>9?(a-9)*.38f:0)-(a<3?(3-a)*.8f:0);
    case 3:return e>1&&y>-1.2f&&a<18.5f&&z>78.5f+(a<9?(9-a)*.75f:0)+(a>14?(a-14)*1.4f:0)&&z<99.5f-(a>10?(a-10)*.55f:0);
    case 4:return e>1&&a<21.5f&&z>85.5f&&z<95.8f;
    case 5:return e>1&&(std::hypot((a-7.6f)/8.6f,(z-90.2f)/7.4f)<1||(a<3.4f&&z>84-(3.4f-a)*0.f&&z<93)||(a>9&&a<17&&z>94&&z<94+(a-9)*.85f));
    case 6:return a<20.5f&&z>84.2f+(a>12?(a-12)*.35f:0)+(a<2.5f?(2.5f-a)*.9f:0)&&z<94.6f-(a>12?(a-12)*.22f:0);
    default:return false;}
}
inline Mesh mask(int k){
    Mesh m;if(k<=0||k>=mask_count)return m;constexpr float step=.55f;constexpr int ny=84,nz=52;const auto Y=[](int i){return (float(i)-ny/2)*step;};const auto Z=[](int j){return 76.f+float(j)*step;};
    std::vector<int> id(std::size_t((ny+1)*(nz+1)),-1);const auto in=[&](int i,int j){return i>=0&&j>=0&&i<ny&&j<nz&&covers(k,Y(i)+step/2,Z(j)+step/2);};
    // Points on the rim are moved onto the true outline, and are dark: the black line the game draws around everything.
    const auto point=[&](int i,int j){int& n=id[std::size_t(j*(ny+1)+i)];if(n<0){float y=Y(i),z=Z(j);float cy=0,cz=0;int c=0;for(int a=-1;a<=0;++a)for(int b=-1;b<=0;++b)if(in(i+a,j+b)){cy+=Y(i+a)+step/2;cz+=Z(j+b)+step/2;++c;}
        const bool edge=c<4;if(edge){cy/=float(c);cz/=float(c);const float dy=(y-cy)*2.4f,dz=(z-cz)*2.4f;float lo=0,hi=1;if(std::hypot(dy,dz)>1e-4f){for(int q=0;q<12;++q){const float t=(lo+hi)/2;(covers(k,cy+dy*t,cz+dz*t)?lo:hi)=t;}y=cy+dy*lo;z=cz+dz*lo;}}
        const float h=.4f,dy=(face(y+h,z)-face(y-h,z))/(2*h),dz=(face(y,z+h)-face(y,z-h))/(2*h),l=std::sqrt(1+dy*dy+dz*dz);
        n=int(m.v.size());m.v.push_back({{face(y,z)-(edge?.5f:0),y,z},{1/l,-dy/l,-dz/l},edge});}return std::uint32_t(n);};
    for(int j=0;j<nz;++j)for(int i=0;i<ny;++i)if(in(i,j)){const auto a=point(i,j),b=point(i+1,j),c=point(i+1,j+1),d=point(i,j+1);for(auto v:{a,b,c,a,c,d})m.tri.push_back(v);}
    return m;}
}
