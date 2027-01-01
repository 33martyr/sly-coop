// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The shop's hats and glasses as shapes of our own, on the three thieves. Each thief carries the same point on the head in
// both games; the shapes hang on it.
#include "adorn_shapes.hpp"
#include "clothes_list.hpp"
#include "furniture.hpp"
#include "paint.hpp"
#include <map>
namespace slycoop::clothes {
using furniture::Builder;using furniture::Rgb;using glm::vec3;
#if COOP_SLY3
inline constexpr int head_point=6004;
#else
inline constexpr int head_point=4293;
#endif
// That point at rest in the body's space (x ahead, y to the left, z up), and where a hat and glasses go there.
struct Fit{glm::mat4 rest{1.f};vec3 hat{};float hat_size=1;vec3 eyes{};float eye_size=1;};
inline const Fit* fit_of(paint::Who w){
    static const auto at=[](vec3 p){glm::mat4 m(1.f);m[3]=glm::vec4(p,1.f);return m;};
    static const Fit sly{at({6.7f,0,79.9f}),{9.5f,0,100.5f},21,{24.5f,0,90.2f},7.8f};
    static const Fit bentley{at({7.9f,-2.5f,73.3f}),{12,-1.5f,105},18.5f,{38,-1.5f,83},10.f};
    static const Fit murray=[]{Fit f{at({-2.1f,-1.2f,128.7f}),{-5,0,161},21,{31,0,153},9.5f};f.rest[0]={.973f,-.02f,.23f,0};f.rest[1]={.025f,1.f,-.02f,0};f.rest[2]={-.23f,.025f,.973f,0};return f;}();
    return w==paint::Who::sly?&sly:w==paint::Who::bentley?&bentley:w==paint::Who::murray?&murray:nullptr;
}
// A shape turned around the z axis: from below outside to the top.
struct Turn{float r,z;};
inline void lathe(Builder& b,std::initializer_list<Turn> path,Rgb c,vec3 o={},int n=20){
    const Turn* q=path.begin();for(std::size_t k=0;k+1<path.size();++k)for(int i=0;i<n;++i){const auto at=[&](int j,Turn t){const float a=6.2831853f*float(j)/float(n);return o+vec3(std::max(t.r,.004f)*std::cos(a),std::max(t.r,.004f)*std::sin(a),t.z);};
        b.quad(at(i,q[k]),at(i+1,q[k]),at(i+1,q[k+1]),at(i,q[k+1]),c);}
}
inline void ball(Builder& b,vec3 o,float r,Rgb c,int n=10){for(int j=0;j<n/2;++j)for(int i=0;i<n;++i){const auto at=[&](int u,int v){const float a=6.2831853f*float(u)/float(n),e=-1.55f+3.1f*float(v)/float(n/2);return o+r*vec3(std::cos(a)*std::cos(e),std::sin(a)*std::cos(e),std::sin(e));};b.quad(at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1),c);}}
// A bent pipe through the points, each with its thickness.
inline void pipe(Builder& b,const std::vector<glm::vec4>& p,Rgb c,Rgb tip,int n=10){
    for(std::size_t k=0;k+1<p.size();++k){const auto ring=[&](std::size_t i,int j){const vec3 a=vec3(p[i?i-1:0]),d=glm::normalize(vec3(p[std::min(i+1,p.size()-1)])-a);const vec3 s=glm::normalize(glm::cross(std::fabs(d.x)>.9f?vec3(0,1,0):vec3(1,0,0),d)),t=glm::cross(d,s);const float w=6.2831853f*float(j)/float(n);return vec3(p[i])+std::max(p[i].w,.004f)*(s*std::cos(w)+t*std::sin(w));};
        for(int j=0;j<n;++j)b.quad(ring(k,j),ring(k,j+1),ring(k+1,j+1),ring(k+1,j),k+2>=p.size()?tip:c);}
}
inline void plate(Builder& b,const adorn::Poly& in,float x,float thick,Rgb c,float glow=0){   // flat, seen from the front
    adorn::Poly p=in;if(adorn::area(p)<0)std::reverse(p.begin(),p.end());for(const auto& t:adorn::cut(p)){const auto v=[&](int i,float d){const auto& q=p[std::size_t(i)];return vec3(x-d,q.y,q.z);};b.quad(v(t[0],0),v(t[1],0),v(t[2],0),v(t[2],0)+vec3(0,1e-4f,1e-4f),c,glow);b.quad(v(t[2],thick),v(t[1],thick),v(t[0],thick),v(t[0],thick)+vec3(0,1e-4f,1e-4f),c,glow);}
    for(std::size_t i=0;i<p.size();++i){const auto& q=p[i];const auto& r=p[(i+1)%p.size()];b.quad({x-thick,q.y,q.z},{x-thick,r.y,r.z},{x,r.y,r.z},{x,q.y,q.z},c,glow);}
}
inline std::vector<furniture::Part> hat_shape(int n){
    Builder b;b.part.reserve(2);b.next(0);const Rgb black{30,30,36},white{240,240,240},red{205,36,40},gold{238,186,50},blue{52,96,205},green{60,160,80},brown{126,80,42},straw{226,190,110},steel{150,158,172};
    const auto round=[&](float r0,float r1,float h0,float h1,Rgb c){lathe(b,{{r0,h0},{r1,h1}},c);};
    switch(n){
    case 1:for(int i=0;i<6;++i){const float u=float(i)/6,v=float(i+1)/6;round(1.f-u,1.f-v,2.1f*u,2.1f*v,i%2?gold:blue);}ball(b,{0,0,2.15f},.22f,red);break;
    case 2:lathe(b,{{1.08f,-.12f},{1.14f,-.02f},{1.14f,.3f},{1.06f,.36f}},white);lathe(b,{{1.05f,.34f},{1.0f,.7f},{.78f,1.02f},{.42f,1.22f},{0,1.28f}},blue);ball(b,{0,0,1.4f},.26f,white);break;
    case 3:lathe(b,{{1.0f,.1f},{1.6f,-.22f},{1.62f,-.16f},{1.04f,.2f}},green);lathe(b,{{1.04f,.2f},{1.04f,.34f}},white);lathe(b,{{1.04f,.34f},{.92f,.95f},{.86f,1.f},{0,1.03f}},green);break;
    case 4:lathe(b,{{1.0f,-.05f},{.78f,1.25f},{.74f,1.29f},{0,1.3f}},red);b.box({-.04f,-.04f,1.3f},{.04f,.04f,1.42f},black);pipe(b,{{0,0,1.36f,.03f},{-.4f,.35f,1.36f,.03f},{-.62f,.55f,1.2f,.03f},{-.66f,.58f,.8f,.03f}},black,black,6);pipe(b,{{-.66f,.58f,.82f,.05f},{-.67f,.59f,.5f,.1f}},black,black,8);break;
    case 5:b.box({-1.3f,-1.3f,-.08f},{1.3f,1.3f,.08f},{240,110,30});for(int i=0;i<5;++i){const float u=float(i)/5,v=float(i+1)/5;round(1.f-.86f*u,1.f-.86f*v,.08f+2.2f*u,.08f+2.2f*v,i%2?white:Rgb{240,110,30});}round(.14f,0,2.28f,2.29f,black);break;
    case 6:{const Rgb four[]={red,gold,blue,green};for(int k=0;k<6;++k)for(int i=0;i<24;++i){const auto at=[&](int j,int q){const float a=6.2831853f*float(j)/24,e=1.5607f*float(q)/6;return vec3(1.05f*std::cos(e)*std::cos(a),1.05f*std::cos(e)*std::sin(a),1.0f*std::sin(e));};b.quad(at(i,k),at(i+1,k),at(i+1,k+1),at(i,k+1),four[i/6]);}
        plate(b,{{-.7f,-.02f},{.7f,-.02f},{.7f,.06f},{-.7f,.06f}},1.75f,.9f,red);b.box({-.04f,-.04f,1.f},{.04f,.04f,1.25f},steel);b.quad({-.16f,-.9f,1.28f},{.16f,-.9f,1.22f},{.1f,0,1.25f},{-.1f,0,1.25f},gold);b.quad({-.1f,0,1.25f},{.1f,0,1.25f},{.16f,.9f,1.28f},{-.16f,.9f,1.22f},gold);b.quad({-.1f,0,1.24f},{.1f,0,1.24f},{.16f,-.9f,1.21f},{-.16f,-.9f,1.27f},gold);b.quad({-.16f,.9f,1.21f},{.16f,.9f,1.27f},{.1f,0,1.24f},{-.1f,0,1.24f},gold);ball(b,{0,0,1.27f},.1f,red);break;}
    case 7:lathe(b,{{1.0f,-.05f},{1.02f,.55f}},white);for(int i=0;i<7;++i){const float a=6.2831853f*float(i)/7;ball(b,{.62f*std::cos(a),.62f*std::sin(a),1.05f},.62f,{232,232,236});}ball(b,{0,0,1.3f},.72f,white);break;
    case 8:{const auto rim=[&](int j,float r,float lift){const float a=6.2831853f*float(j)/28,s=std::fabs(std::sin(a));return vec3(r*(1.f+.12f*std::fabs(std::cos(a)))*std::cos(a),r*std::sin(a),lift*s*s*s);};for(int i=0;i<28;++i){b.quad(rim(i,.95f,.05f),rim(i+1,.95f,.05f),rim(i+1,1.85f,.62f),rim(i,1.85f,.62f),brown);b.quad(rim(i,1.85f,.66f),rim(i+1,1.85f,.66f),rim(i+1,.95f,.1f),rim(i,.95f,.1f),brown);}
        lathe(b,{{1.0f,0},{1.01f,.22f}},{60,36,20});lathe(b,{{1.0f,.22f},{.9f,.9f},{.72f,1.12f},{.3f,1.02f},{0,.98f}},brown);b.box({.96f,-.14f,.02f},{1.05f,.14f,.22f},gold);break;}
    case 9:lathe(b,{{1.02f,-.12f},{1.2f,-.02f},{1.2f,.26f},{1.02f,.36f}},white);lathe(b,{{1.03f,.3f},{.95f,.7f},{.74f,1.1f}},red);pipe(b,{{0,0,1.05f,.75f},{-.12f,.12f,1.4f,.52f},{-.45f,.4f,1.6f,.36f},{-.85f,.72f,1.45f,.24f},{-1.05f,.9f,1.05f,.14f}},red,red,14);ball(b,{-1.08f,.92f,.92f},.25f,white);break;
    case 10:lathe(b,{{.95f,-.06f},{1.6f,-.06f},{1.6f,.04f},{1.0f,.07f}},black);lathe(b,{{1.0f,.06f},{1.0f,.38f}},red);lathe(b,{{1.0f,.38f},{1.06f,1.7f},{1.03f,1.74f},{0,1.75f}},black);break;
    case 11:lathe(b,{{1.0f,.05f},{1.9f,-.02f},{2.45f,.34f},{2.45f,.42f}},straw);lathe(b,{{2.45f,.42f},{1.9f,.08f}},red);lathe(b,{{1.9f,.08f},{1.6f,.08f}},green);lathe(b,{{1.6f,.08f},{1.0f,.12f}},straw);lathe(b,{{1.0f,.12f},{.97f,.35f}},red);lathe(b,{{.97f,.35f},{.7f,1.25f},{.5f,1.45f},{0,1.5f}},straw);break;
    case 12:lathe(b,{{1.06f,-.1f},{1.12f,-.02f},{1.12f,.24f},{1.06f,.28f}},gold);lathe(b,{{1.05f,.25f},{.98f,.62f},{.72f,.98f},{.36f,1.18f},{0,1.24f}},steel);for(int s:{-1,1}){const float f=float(s);pipe(b,{{0,.95f*f,.35f,.24f},{0,1.35f*f,.42f,.22f},{0,1.68f*f,.7f,.17f},{0,1.8f*f,1.1f,.1f},{0,1.78f*f,1.45f,.0f}},white,{214,200,170},10);}break;
    case 13:lathe(b,{{1.0f,-.02f},{1.8f,-.12f},{1.8f,-.04f},{1.0f,.1f}},{70,44,140});lathe(b,{{1.0f,.1f},{.97f,.3f}},gold);pipe(b,{{0,0,.28f,.97f},{0,0,.95f,.68f},{-.08f,0,1.55f,.42f},{-.3f,.05f,2.05f,.22f},{-.68f,.1f,2.35f,.0f}},{70,44,140},{70,44,140},16);for(int i=0;i<7;++i){const float a=.5f+.9f*float(i),z=.45f+.13f*float(i),r=.99f-.42f*z;const vec3 o{r*std::cos(a),r*std::sin(a),z};ball(b,o,.085f,{255,226,90},6);}break;
    case 14:lathe(b,{{.5f,-.5f},{.5f,.1f}},{240,226,196});lathe(b,{{.5f,.08f},{1.45f,-.02f}},{230,210,180});lathe(b,{{1.45f,-.02f},{1.55f,.2f},{1.4f,.62f},{1.02f,.98f},{.5f,1.18f},{0,1.24f}},red);ball(b,{0,0,1.14f},.3f,white);for(int i=0;i<6;++i){const float a=.4f+1.0472f*float(i);ball(b,{1.2f*std::cos(a),1.2f*std::sin(a),.6f},.27f,white);}break;
    case 15:lathe(b,{{.9f,-.05f},{1.5f,-.05f},{1.5f,.02f},{1.15f,.04f}},steel);lathe(b,{{1.15f,.03f},{1.15f,.55f}},{236,150,180});lathe(b,{{1.15f,.55f},{1.2f,.62f},{1.15f,.72f},{.8f,.73f}},white);lathe(b,{{.8f,.72f},{.8f,1.12f}},{236,150,180});lathe(b,{{.8f,1.12f},{.84f,1.18f},{.8f,1.26f},{0,1.27f}},white);for(int i=0;i<5;++i){const float a=1.2566f*float(i);const vec3 o{.5f*std::cos(a),.5f*std::sin(a),0};b.box(o+vec3(-.05f,-.05f,1.27f),o+vec3(.05f,.05f,1.62f),i%2?blue:red);ball(b,o+vec3(0,0,1.7f),.08f,{255,190,60},6);}break;
    case 16:lathe(b,{{1.02f,-.1f},{1.08f,0},{1.08f,.28f}},gold);for(int i=0;i<8;++i){const auto at=[&](float j,float r,float z){const float a=6.2831853f*j/8;return vec3(r*std::cos(a),r*std::sin(a),z);};const float f=float(i);b.quad(at(f,1.08f,.28f),at(f+1,1.08f,.28f),at(f+.5f,1.2f,1.0f),at(f+.5f,1.2f,1.0f)+vec3(0,0,1e-4f),gold);b.quad(at(f+1,1.05f,.28f),at(f,1.05f,.28f),at(f+.5f,1.17f,1.0f),at(f+.5f,1.17f,1.0f)+vec3(0,0,1e-4f),{200,150,40});ball(b,at(f+.5f,1.2f,1.04f),.11f,i%2?red:white,6);ball(b,at(f+.5f,1.06f,.12f),.1f,i%2?blue:green,6);}lathe(b,{{1.02f,.2f},{.85f,.55f},{.45f,.72f},{0,.76f}},{150,24,40});break;
    }
    return b.part;
}
// One eye apart from the middle is 1; the eyes are at y -1 and 1.
inline std::vector<furniture::Part> glasses_shape(int n){
    Builder b;b.part.reserve(2);b.next(0);const Rgb black{26,26,30},glass{150,200,225},gold{238,186,50},red{220,40,50};
    const auto side=[&](Rgb c,float y=1.75f){for(float s:{-1.f,1.f})b.box({-2.6f,std::min(s*y,s*(y+.12f)),.02f},{.05f,std::max(s*y,s*(y+.12f)),.22f},c);};
    const auto lens=[&](const adorn::Poly& frame,const adorn::Poly& in,Rgb c,Rgb g,float y){const auto to=[&](adorn::Poly p){for(auto& q:p)q.y+=y;return p;};plate(b,to(frame),.0f,.14f,c);plate(b,to(in),.05f,.04f,g,.75f);};
    const auto two=[&](const adorn::Poly& f,const adorn::Poly& i,Rgb c,Rgb g){lens(f,i,c,g,-1);lens(f,i,c,g,1);};
    const auto scaled=[](adorn::Poly p,float k){for(auto& q:p){q.y*=k;q.z*=k;}return p;};const auto bridge=[&](Rgb c){b.box({-.12f,-.3f,.08f},{.02f,.3f,.24f},c);};
    switch(n){
    case 1:two(adorn::round(0,0,.82f,.82f,20),adorn::round(0,0,.68f,.68f,20),black,glass);bridge(black);side(black);break;
    case 2:{const adorn::Poly f{{-.86f,.5f},{-.7f,-.42f},{-.3f,-.62f},{.3f,-.62f},{.7f,-.42f},{.86f,.5f}};two(f,scaled(f,.86f),black,{48,50,62});b.box({-.14f,-1.8f,.38f},{.02f,1.8f,.56f},black);side(black);break;}
    case 3:{const adorn::Poly f{{-.85f,-.6f},{.85f,-.6f},{.85f,.6f},{-.85f,.6f}};lens(f,scaled(f,.8f),{240,240,240},{50,190,225},-1);lens(f,scaled(f,.8f),{240,240,240},{225,50,50},1);bridge({240,240,240});side({240,240,240});break;}
    case 4:plate(b,adorn::round(1,0,.92f,.86f,18),.06f,.2f,black);b.box({-.16f,-2.0f,.34f},{.0f,1.2f,.48f},black);side(black,1.9f);break;
    case 5:{auto h=adorn::outline(3)[0];two(scaled(h,.95f),scaled(h,.72f),red,{255,170,190});bridge(red);side(red);break;}
    case 6:{auto s=adorn::outline(1)[0];two(scaled(s,1.1f),scaled(s,.78f),gold,{255,240,170});bridge(gold);side(gold);break;}
    case 7:{const adorn::Poly f{{-1.95f,.5f},{-1.95f,-.4f},{-1.5f,-.85f},{-.5f,-.85f},{0,-.55f},{.5f,-.85f},{1.5f,-.85f},{1.95f,-.4f},{1.95f,.5f},{1.5f,.9f},{-1.5f,.9f}};plate(b,f,.05f,.34f,{235,235,240});plate(b,scaled(f,.84f),.1f,.06f,{240,130,40},.8f);b.quad({.115f,-1.2f,.1f},{.115f,-.8f,.1f},{.115f,-.5f,.62f},{.115f,-.9f,.62f},{255,214,150},.95f);side(black,1.85f);break;}
    case 8:lens(adorn::round(0,0,.86f,.86f,22),adorn::round(0,0,.72f,.72f,22),gold,glass,-1);pipe(b,{{-.05f,-1.8f,-.1f,.035f},{-.1f,-1.95f,-.8f,.035f},{-.5f,-1.9f,-1.6f,.035f},{-.9f,-1.7f,-2.2f,.035f}},gold,gold,6);break;
    }
    return b.part;
}
// On somebody. `point`: that point of the head now. The shapes are made once in each map.
inline void emit(SW* sw,std::vector<SCENEGLOBSET>& out,int slot,paint::Who who,const Worn& w,const glm::mat4& point){
    const Fit* f=fit_of(who);if(!f||slot<0||slot>8)return;
    static const void* in=nullptr;static unsigned serial=0;static std::map<int,std::shared_ptr<GLOBSET>> made;if(in!=sw||serial!=sw->serial){in=sw;serial=sw->serial;made.clear();}
    for(int s=0;s<shelves;++s){const int n=w.at(s);if(n<1||n>counts[s])continue;const int key=s*100+n;auto it=made.find(key);
        if(it==made.end()){std::shared_ptr<GLOBSET> gs;if(auto p=s==hats?hat_shape(n):glasses_shape(n);!p.empty())gs=furniture::made_of(sw,std::move(p[0]));it=made.emplace(key,std::move(gs)).first;}
        const auto& gs=it->second;if(!gs||!gs->aglob[0].pgl)continue;const float size=s==hats?f->hat_size:f->eye_size;glm::mat4 put(1.f);put[0].x=put[1].y=put[2].z=size;put[3]=glm::vec4(s==hats?f->hat:f->eyes,1.f);const glm::mat4 m=point*glm::inverse(f->rest)*put;
        SCENEGLOBSET e;e.oid=0x7F500000+slot*4+s;e.pglobset=gs;e.fTransform=true;e.amatGlob.assign(1,m);e.aamatBone.resize(1);e.afVisible.assign(1,1);e.fBounds=true;e.posBounds=glm::vec3(m*glm::vec4(gs->aglob[0].posCenter,1.f));e.sBoundsRadius=90.f;e.sMRD=100000.f;CoopScreenBind(e.oid,0);out.push_back(std::move(e));}
}
}
