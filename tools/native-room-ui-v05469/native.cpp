#include "native.hpp"
// Pinned engine APIs, not a reconstruction of another mod's overlay.
#include "hud.h"
#include "screenrt.h"
#include "joy.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <string>

namespace slycoop::roomui05469 {
namespace{
constexpr unsigned max_keyboard=512;
static_assert(GLFW_KEY_LAST<static_cast<int>(max_keyboard));
std::array<bool,max_keyboard> own_keys(GLFWwindow* w){
    std::array<bool,max_keyboard> keys{};
    auto read=[&](int k){keys[static_cast<unsigned>(k)]=glfwGetKey(w,k)==GLFW_PRESS;};
    constexpr std::array special{
        GLFW_KEY_F4,GLFW_KEY_ENTER,GLFW_KEY_KP_ENTER,GLFW_KEY_ESCAPE,GLFW_KEY_UP,
        GLFW_KEY_DOWN,GLFW_KEY_LEFT,GLFW_KEY_RIGHT,GLFW_KEY_BACKSPACE,GLFW_KEY_DELETE,
        GLFW_KEY_MINUS,GLFW_KEY_PERIOD,GLFW_KEY_KP_DECIMAL,GLFW_KEY_KP_SUBTRACT,
        GLFW_KEY_LEFT_SHIFT,GLFW_KEY_RIGHT_SHIFT
    };
    for(int k:special)read(k);
    for(int k=GLFW_KEY_A;k<=GLFW_KEY_Z;++k)read(k);
    for(int k=GLFW_KEY_0;k<=GLFW_KEY_9;++k)read(k);
    for(int k=GLFW_KEY_KP_0;k<=GLFW_KEY_KP_9;++k)read(k);
    return keys;
}
}
void NativeRoomUi::filter_pc_input(GLFWwindow* w,bool ordinary_local_play,bool scripted,
                                  U16& buttons,float& xl,float& yl,float& xr,float& yr){
    // Refuse to poll anything unless the game's own supplied window is
    // focused. Never use global GetAsyncKeyState, capture, or overlay pause.
    if(!w||!ordinary_local_play||scripted||glfwGetWindowAttrib(w,GLFW_FOCUSED)!=GLFW_TRUE){
        if(panel_.visible())panel_.show(false);
        previous_={};prev_pad_=0;was_focused_=false; // keep local release fence until the next own focused sample
        return;
    }
    const auto now=own_keys(w);
    const auto current_pad=buttons;
    if(!was_focused_){
        // A key/pad held while refocusing the game is not a new menu action.
        previous_=now;prev_pad_=current_pad;was_focused_=true;
        auto filtered=fence_.filter({buttons,{xl,yl,xr,yr}},panel_.visible());
        buttons=filtered.buttons;xl=filtered.sticks[0];yl=filtered.sticks[1];xr=filtered.sticks[2];yr=filtered.sticks[3];return;
    }
    auto rising=[&](int k){auto i=static_cast<unsigned>(k);return now[i]&&!previous_[i];};
    auto pad=[&](U16 bit){return bool(current_pad&bit)&&!(prev_pad_&bit);};
    Input in{};
    in.toggle=rising(GLFW_KEY_F4);
    in.back=rising(GLFW_KEY_ESCAPE)||pad(BTN_Circle);
    in.up=rising(GLFW_KEY_UP)||pad(BTN_Up);in.down=rising(GLFW_KEY_DOWN)||pad(BTN_Down);
    in.left=rising(GLFW_KEY_LEFT)||pad(BTN_Left);in.right=rising(GLFW_KEY_RIGHT)||pad(BTN_Right);
    const bool enter=rising(GLFW_KEY_ENTER)||rising(GLFW_KEY_KP_ENTER);
    if(panel_.editing()){
        in.commit_edit=enter||pad(BTN_Start);
        in.add_palette=pad(BTN_Cross)&&!enter;
        in.erase=rising(GLFW_KEY_BACKSPACE)||pad(BTN_Square);
        in.clear=rising(GLFW_KEY_DELETE)||pad(BTN_Triangle);
        const bool shift=now[GLFW_KEY_LEFT_SHIFT]||now[GLFW_KEY_RIGHT_SHIFT];
        for(int k=GLFW_KEY_A;k<=GLFW_KEY_Z&&!in.typed;++k)
            if(rising(k))in.typed=static_cast<char>((shift?'A':'a')+k-GLFW_KEY_A);
        for(int k=GLFW_KEY_0;k<=GLFW_KEY_9&&!in.typed;++k)
            if(rising(k)&&!shift)in.typed=static_cast<char>('0'+k-GLFW_KEY_0);
        for(int k=GLFW_KEY_KP_0;k<=GLFW_KEY_KP_9&&!in.typed;++k)
            if(rising(k))in.typed=static_cast<char>('0'+k-GLFW_KEY_KP_0);
        if(!in.typed&&(rising(GLFW_KEY_PERIOD)||rising(GLFW_KEY_KP_DECIMAL)))in.typed='.';
        if(!in.typed&&(rising(GLFW_KEY_MINUS)||rising(GLFW_KEY_KP_SUBTRACT))&&!shift)in.typed='-';
    }else in.choose=enter||pad(BTN_Cross);
    const bool was_open=panel_.visible();
    panel_.input(in);
    previous_=now;prev_pad_=current_pad;
    // Mask ONLY the own window's local game input, including a key held on
    // closing. Raw scripted input and remote players' admitted controls are
    // kept by their owners outside this function. Do not freeze any clock.
    auto filtered=fence_.filter({buttons,{xl,yl,xr,yr}},was_open||panel_.visible());
    buttons=filtered.buttons;xl=filtered.sticks[0];yl=filtered.sticks[1];
    xr=filtered.sticks[2];yr=filtered.sticks[3];
}
void NativeRoomUi::draw(int width,int height,bool ordinary_desktop)const{
    if(!ordinary_desktop||!panel_.visible()||width<=0||height<=0)return;
    const auto* font=PfontHud();if(!font)return;
    auto v=panel_.view();
    // Original overlay art direction. Draw in the engine's documented
    // 640x448 canvas using its existing 2D batch and text-box coordinate API.
    // PfontHud and the render target are owned by the active native world.
    constexpr float x0=42.f,x1=598.f,y0=20.f,y1=428.f;
    constexpr float depth=16765000.f;
    const glm::vec4 ink(108.f,118.f,128.f,0.f),muted(54.f,62.f,72.f,0.f),
        heading(86.f,128.f,128.f,0.f),accent(100.f,128.f,92.f,0.f),warning(128.f,78.f,30.f,0.f);
    auto draw_line=[&](std::string const& text,float x,float y,float size,glm::vec4 color){
        g_hud.DrawTextBox(*font,nullptr,text,x-320.f,(y-224.f)*1.1f,size,1.f,1.f,
            0.f,0.f,0,0,color,glm::vec4(1.f),glm::vec4(0.f),depth+100.f,false);
    };
    g_hud.Begin();
    g_hud.FillScreenRect(x0,y0,x1,y1,glm::vec4(4.f,9.f,14.f,112.f),depth/16777216.f-0.0001f);
    g_hud.FillScreenRect(x0,y0,x1,y0+3.f,glm::vec4(35.f,100.f,110.f,128.f),depth/16777216.f-0.00005f);
    draw_line(v.title,x0+16.f,y0+9.f,20.f,heading);
    float y=y0+40.f;
    for(const auto& fact:v.facts){
        if(y>y1-53.f)break;
        draw_line(fact,x0+16.f,y,15.f,ink);y+=17.f;
    }
    y+=5.f;
    for(unsigned i=v.top;i<v.rows.size()&&i<v.top+8&&y<y1-44.f;i++){
        const auto& row=v.rows[i];const bool selected=i==v.selected;
        if(selected)g_hud.FillScreenRect(x0+10.f,y-1.f,x1-10.f,y+19.f,
            glm::vec4(25.f,48.f,65.f,95.f),depth/16777216.f-0.00004f);
        draw_line(row.label,x0+18.f,y+1.f,17.f,row.selectable?(selected?accent:ink):muted);
        y+=22.f;
    }
    if(!v.error.empty())draw_line(v.error,x0+16.f,y1-44.f,13.f,warning);
    draw_line(v.hint,x0+16.f,y1-24.f,12.f,muted);
    g_hud.Flush(width,height);
}
}
