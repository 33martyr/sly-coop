// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The picture that stays on the screen while another map is read: where to, and a tip. Drawn once, just before the
// game stops to load, with the letters of the map that is about to go. Own drawing: a night, a moon and roofs.
#include "places.hpp"
#include "tips.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
namespace slycoop::loading {
inline std::uint64_t since=0;   // when the last picture went up
inline std::uint64_t clock(){return std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
inline const char* name_of(int world){
#if COOP_SLY3
    for(const auto& l:places::sly3)
#else
    for(const auto& l:places::sly2)
#endif
        if(l.world==world)return l.name;
    return nullptr;
}
inline void box(float x0,float y0,float x1,float y1,glm::vec4 c,int layer){g_hud.FillScreenRect(x0,y0,x1,y1,c,.5f+.01f*float(layer));}
inline void write(const FONTBRX& font,const std::string& s,float y,float size,glm::vec4 c){c.w=0.f;
    g_hud.DrawTextBox(font,nullptr,s,-250.f,(y-224.f)*1.1f,size,1.f,1.f,500.f,0.f,1,0,c,glm::vec4(1.f),glm::vec4(0.f),16765200.f,false);}
inline void draw(const FONTBRX& font,const char* where,const char* tip){
    constexpr float L=-1200.f,R=1840.f;   // wide screens show more than 0..640
    for(int i=0;i<14;++i){const float u=float(i)/13.f;box(L,-40.f+float(i)*30.f,R,-10.f+float(i)*30.f,{6.f+20.f*u,9.f+30.f*u,26.f+52.f*u,128.f},0);}
    box(L,380.f,R,600.f,{26.f,39.f,78.f,128.f},0);
    const auto disc=[](glm::vec2 m,float r,glm::vec4 c,int layer){std::vector<glm::vec2> t;for(int i=0;i<40;++i){const float a=float(i)*.15707963f,b=a+.15707963f;t.push_back(m);t.push_back(m+r*glm::vec2(std::cos(a),std::sin(a)*.93f));t.push_back(m+r*glm::vec2(std::cos(b),std::sin(b)*.93f));}g_hud.FillScreenTris(t.data(),int(t.size()),c,.5f+.01f*float(layer));};
    disc({500.f,104.f},62.f,{70.f,84.f,120.f,40.f},1);disc({500.f,104.f},46.f,{236.f,226.f,184.f,128.f},2);disc({486.f,94.f},9.f,{214.f,202.f,160.f,128.f},3);disc({515.f,116.f},6.f,{214.f,202.f,160.f,128.f},3);
    static constexpr float stars[][2]={{60,40},{130,92},{214,36},{286,110},{352,58},{410,30},{594,44},{38,150},{180,160},{620,150},{-60,70},{-130,130},{-190,50},{700,80},{770,140},{830,52}};
    for(const auto& s:stars)box(s[0],s[1],s[0]+2.f,s[1]+2.f,{200.f,210.f,235.f,110.f},1);
    // Roofs: a far row and a near one
    unsigned k=7;const auto any=[&k](int n){k=k*1103515245u+12345u;return int((k>>16)%unsigned(n));};
    for(int row=0;row<2;++row){const glm::vec4 c=row?glm::vec4(7.f,9.f,20.f,128.f):glm::vec4(16.f,22.f,46.f,128.f);const float base=row?300.f:262.f;
        for(float x=L;x<R;){const float w=float(44+any(52)),y=base-float(any(44));box(x,y,x+w+1.f,600.f,c,4+row);
            const glm::vec2 roof[]={{x-5.f,y+1.f},{x+w+6.f,y+1.f},{x+w*.5f,y-float(12+any(22))}};if(any(3))g_hud.FillScreenTris(roof,3,c,.54f+.01f*float(row));
            if(!any(3))box(x+w*.7f,y-22.f,x+w*.7f+7.f,y+1.f,c,4+row);
            if(row)for(float wy=y+12.f;wy<338.f;wy+=20.f)for(float wx=x+8.f;wx<x+w-10.f;wx+=17.f)if(!any(4))box(wx,wy,wx+6.f,wy+8.f,{226.f,176.f,82.f,96.f},6);
            x+=w;}}
    box(L,346.f,R,600.f,{5.f,7.f,16.f,128.f},7);box(L,346.f,R,348.f,{214.f,168.f,66.f,128.f},8);
    write(font,where?where:"Loading",356.f,24.f,{255.f,214.f,104.f,0.f});
    write(font,std::string("Tip: ")+tip,390.f,15.f,{224.f,234.f,250.f,0.f});
}
}
// game.cpp, just before the map goes. Nothing for the same map again (a fall, a new try): that is over at once.
void OpenLoadScreen(bool window){
    using namespace slycoop;const auto& t=g_transition;if(!window||!g_gl.window||!t.fHaveCur||vr::FActive())return;
    if(!std::memcmp(t.req.abChk,t.abChkCur,64))return;
    const auto* font=PfontHud();if(!font)return;
    int to=-1;const auto& w=AwrecWorlds();for(std::size_t i=0;i<w.size();++i)if(!std::memcmp(w[i].abRecord,t.req.abChk,64))to=int(i);
    static MOVIEGL paper;static const std::uint8_t black[16*16*4]{};
    const char* tip=tips::next(loading::clock());
    DrawMoviePicture(paper,black,16,16);   // leaves the whole window black, and the state as a film does
    g_hud.Begin();loading::draw(*font,loading::name_of(to),tip);g_hud.Flush(g_gl.renderWidth,g_gl.renderHeight);
    std::fprintf(stderr,"[Load] map %d: %s\n",to,tip);
    if(static const char* shot=std::getenv("S2COOP_LOADSHOT");shot)g_gl.FWriteScreenshot(std::string(shot)+"/load_"+std::to_string(to)+".png");
    g_gl.Present();cane::gl::SwapBuffers(g_gl.window);loading::since=loading::clock();
}
