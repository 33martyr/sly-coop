// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "native.hpp"
// Pinned engine APIs, not a reconstruction of another mod's overlay.
#include "hud.h"
#include "screenrt.h"
#include "joy.h"
#include "coop-shared/chat.hpp"
#include "coop-shared/build_keys.hpp"
#include "coop-shared/card.hpp"
#include <chrono>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <string>
void OpenEmoteKey(int n);   // dual_pose.hpp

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
        GLFW_KEY_LEFT_SHIFT,GLFW_KEY_RIGHT_SHIFT,GLFW_KEY_TAB
    };
    for(int k:special)read(k);
    for(int k=GLFW_KEY_A;k<=GLFW_KEY_Z;++k)read(k);
    for(int k=GLFW_KEY_0;k<=GLFW_KEY_9;++k)read(k);
    for(int k=GLFW_KEY_KP_0;k<=GLFW_KEY_KP_9;++k)read(k);
    return keys;
}
}
namespace{
bool chat_keys(GLFWwindow* w,const std::array<bool,max_keyboard>& now,const std::array<bool,max_keyboard>& before,bool can_open){
    // Keys the room menu does not poll. Read only while this window has the focus.
    static std::array<bool,16> prev{};static constexpr std::array more{GLFW_KEY_SPACE,GLFW_KEY_COMMA,GLFW_KEY_SLASH,GLFW_KEY_SEMICOLON,GLFW_KEY_APOSTROPHE,GLFW_KEY_EQUAL,GLFW_KEY_PAGE_UP,GLFW_KEY_PAGE_DOWN};
    std::array<bool,16> cur{};for(std::size_t i=0;i<more.size();++i)cur[i]=glfwGetKey(w,more[i])==GLFW_PRESS;
    const auto up=[&](int k){return now[unsigned(k)]&&!before[unsigned(k)];};const auto ex=[&](std::size_t i){return cur[i]&&!prev[i];};
    const bool shift=now[GLFW_KEY_LEFT_SHIFT]||now[GLFW_KEY_RIGHT_SHIFT];chat::Room::Keys k;
    k.t=up(GLFW_KEY_T);k.enter=up(GLFW_KEY_ENTER)||up(GLFW_KEY_KP_ENTER);k.escape=up(GLFW_KEY_ESCAPE);k.erase=up(GLFW_KEY_BACKSPACE);
    k.up=ex(6)||up(GLFW_KEY_UP);k.down=ex(7)||up(GLFW_KEY_DOWN);
    if(chat::room.open){
        for(int c=GLFW_KEY_A;c<=GLFW_KEY_Z&&!k.typed;++c)if(up(c))k.typed=char((shift?'A':'a')+c-GLFW_KEY_A);
        static constexpr char high[]=")!@#$%^&*(";for(int c=GLFW_KEY_0;c<=GLFW_KEY_9&&!k.typed;++c)if(up(c))k.typed=shift?high[c-GLFW_KEY_0]:char('0'+c-GLFW_KEY_0);
        if(!k.typed&&up(GLFW_KEY_PERIOD))k.typed=shift?':':'.';if(!k.typed&&up(GLFW_KEY_MINUS))k.typed=shift?'_':'-';
        static constexpr char low[]=" ,/;'=",top[]=" ;?:\"+";for(std::size_t i=0;i<6&&!k.typed;++i)if(ex(i))k.typed=shift?top[i]:low[i];
    }
    prev=cur;return chat::room.keys(k,can_open);
}
}
namespace{
// The object builder's keys, only while this window has the focus and nobody is typing.
void builder_keys(GLFWwindow* w){
    static constexpr std::array map{GLFW_KEY_END,GLFW_KEY_LEFT,GLFW_KEY_RIGHT,GLFW_KEY_DOWN,GLFW_KEY_UP,GLFW_KEY_PAGE_UP,GLFW_KEY_PAGE_DOWN,GLFW_KEY_COMMA,GLFW_KEY_PERIOD,GLFW_KEY_MINUS,GLFW_KEY_EQUAL,GLFW_KEY_K,GLFW_KEY_V,GLFW_KEY_C,GLFW_KEY_ENTER,GLFW_KEY_BACKSPACE,GLFW_KEY_F6,GLFW_KEY_F7,GLFW_KEY_F8};
    static std::array<bool,map.size()> before{};static std::array<unsigned,map.size()> held{};std::array<bool,map.size()> now{};
    for(std::size_t i=0;i<map.size();++i){now[i]=glfwGetKey(w,map[i])==GLFW_PRESS;held[i]=now[i]?held[i]+1:0;const bool repeats=i>=1&&i<=10;OpenBuildKey(int(i),(now[i]&&!before[i])||(repeats&&held[i]>24&&held[i]%4==0));}
    before=now;
}
}
void NativeRoomUi::filter_pc_input(GLFWwindow* w,bool ordinary_local_play,bool scripted,
                                  U16& buttons,float& xl,float& yl,float& xr,float& yr){
    card::show=false;
    // Refuse to poll anything unless the game's own supplied window is
    // focused. Never use global GetAsyncKeyState, capture, or overlay pause.
    if(!w||!ordinary_local_play||scripted||glfwGetWindowAttrib(w,GLFW_FOCUSED)!=GLFW_TRUE){
        if(panel_.visible())panel_.show(false);
        previous_={};prev_pad_=0;was_focused_=false; // keep local release fence until the next own focused sample
        if(!scripted){auto still=fence_.filter({buttons,{xl,yl,xr,yr}},false);buttons=still.buttons;xl=still.sticks[0];yl=still.sticks[1];xr=still.sticks[2];yr=still.sticks[3];}   // the Enter that chose a map is not the pause on the way there
        return;
    }
    const auto now=own_keys(w);
    const auto current_pad=buttons;
    if(was_focused_&&!panel_.visible()&&!chat::room.open){builder_keys(w);if(OpenBuildOpen()){if(now[GLFW_KEY_ENTER]||now[GLFW_KEY_KP_ENTER])buttons&=U16(~BTN_Start);if(now[GLFW_KEY_UP]||now[GLFW_KEY_DOWN]||now[GLFW_KEY_LEFT]||now[GLFW_KEY_RIGHT])buttons&=U16(~(BTN_Up|BTN_Down|BTN_Left|BTN_Right));}   // Enter places: it is not the pause too
        card::show=now[GLFW_KEY_TAB]&&chat::room.scoped;   // Tab held: the player card
        // G: the list of emotes; then a number, or G again for the last one.
        if(now[GLFW_KEY_G]&&!previous_[GLFW_KEY_G])OpenEmoteKey(0);for(int n=1;n<=9;++n)if(now[unsigned(GLFW_KEY_0+n)]&&!previous_[unsigned(GLFW_KEY_0+n)])OpenEmoteKey(n);}
    if(was_focused_&&!panel_.visible()&&chat_keys(w,now,previous_,chat::room.scoped)){   // typing: the character stands still
        previous_=now;prev_pad_=current_pad;auto still=fence_.filter({buttons,{xl,yl,xr,yr}},true);
        buttons=still.buttons;xl=still.sticks[0];yl=still.sticks[1];xr=still.sticks[2];yr=still.sticks[3];return;
    }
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
namespace{
void draw_chat(int width,int height){
    auto& c=chat::room;if(c.log.empty()&&!c.open)return;const auto* font=PfontHud();if(!font)return;
    const auto now=std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    constexpr float depth=16765000.f,x=352.f,right=622.f,size=12.f,step=15.f;std::vector<const chat::Line*> show;
    const std::size_t n=c.log.size(),end=c.open?n-std::min<std::size_t>(c.back,n):n;
    for(std::size_t i=end;i>0&&show.size()<(c.open?12u:5u);--i){const auto& l=c.log[i-1];if(!c.open&&now-l.at>9000)break;show.push_back(&l);}
    if(show.empty()&&!c.open)return;
    const float h=float(show.size())*step+(c.open?22.f:6.f),y1=c.open?404.f:350.f,y0=y1-h;
    g_hud.Begin();g_hud.FillScreenRect(x-8.f,y0,right,y1,glm::vec4(4.f,9.f,14.f,c.open?112.f:70.f),depth/16777216.f-.0001f);
    static const glm::vec4 who[]={{72,120,128,0},{128,95,40,0},{80,125,60,0},{110,75,128,0},{128,65,75,0},{60,95,128,0},{120,118,62,0},{62,118,104,0}};
    const auto line=[&](std::string t,float y,glm::vec4 col){const std::size_t most=44;if(t.size()>most)t=t.substr(0,most-2)+"..";g_hud.DrawTextBox(*font,nullptr,t,x-320.f,(y-224.f)*1.1f,size,1.f,1.f,0.f,0.f,0,0,col,glm::vec4(1.f),glm::vec4(0.f),depth+100.f,false);};
    float y=y0+3.f;for(auto i=show.rbegin();i!=show.rend();++i,y+=step)line((*i)->text,y,(*i)->slot<8?who[(*i)->slot]:glm::vec4(100.f,108.f,116.f,0.f));
    if(c.open){const std::size_t most=36;const auto t=c.typing.size()>most?".."+c.typing.substr(c.typing.size()-most):c.typing;line("Say: "+t+"_",y+2.f,glm::vec4(128.f,128.f,110.f,0.f));}
    g_hud.Flush(width,height);
}
}
namespace{
// Says on screen what the room is doing, so nobody plays alone without knowing why.
void draw_status(const Panel& panel,int width,int height){
    const auto* font=PfontHud();if(!font)return;const auto now=std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    static lb::State before=lb::State::offline;static std::uint64_t since=0;const auto st=panel.model().state();if(st!=before){before=st;since=now;}const auto t=now-since;std::string a,b;
    if(st==lb::State::joining&&t>2500){a="Looking for the room"+std::string(1+now/600%3,'.');if(t>9000)b="Is your friend in the game? They must use Host and play, with the same code.";}
    else if(st==lb::State::reconnecting)a="Connection lost. Trying again"+std::string(1+now/600%3,'.');
    else if(st==lb::State::failed&&t<15000){a=std::string(panel.model().failure_label());b="Press F4 to try again.";}
    else if(st==lb::State::hosting&&panel.model().count()<2&&t<12000){a="Your room is open. Waiting for friends.";}
    if(a.empty())return;constexpr float depth=16765000.f;g_hud.Begin();g_hud.FillScreenRect(150.f,392.f,490.f,b.empty()?414.f:430.f,glm::vec4(4.f,9.f,14.f,96.f),depth/16777216.f-.0001f);
    const auto line=[&](const std::string& s,float y,float size,glm::vec4 c){g_hud.DrawTextBox(*font,nullptr,s,320.f-520.f,(y-224.f)*1.1f,size,1.f,1.f,400.f,0.f,1,0,c,glm::vec4(1.f),glm::vec4(0.f),depth+100.f,false);};
    line(a,395.f,15.f,glm::vec4(120.f,112.f,72.f,0.f));if(!b.empty())line(b,413.f,11.f,glm::vec4(100.f,110.f,120.f,0.f));g_hud.Flush(width,height);
}
}
void NativeRoomUi::draw(int width,int height,bool ordinary_desktop)const{
    static int stay=-1;if(const int k=media::menu_asked();k>=0){const_cast<Panel&>(panel_).open_at(k);std::fprintf(stderr,"[Menu] opened by %d\n",k);static const bool test=std::getenv("S2COOP_TESTSTAY")!=nullptr;if(test)stay=k;}else if(stay>=0&&!panel_.visible())const_cast<Panel&>(panel_).open_at(stay);   // tests: a window without the focus closes it
    
    if(static const char* t=std::getenv("S2COOP_TESTMENU");t){static int at=0;++at;   // tests: "Play as:2@300;Mask:3@350"
        for(const char* q=t;q&&*q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr){char what[40]{};int n=0,when=0;if(std::sscanf(q,"%39[^:]:%d@%d",what,&n,&when)==3&&when==at)const_cast<Panel&>(panel_).test_press(what,n);}}
    if(static const char* t=std::getenv("S2COOP_TESTCUSTOM");t)const_cast<Panel&>(panel_).test_customize(unsigned(std::atoi(t)));looks::dressing=panel_.dressing();
    if(static const char* t=std::getenv("S2COOP_TESTSHOPTOUR");t){static int n=0;const int total=clothes::counts[0]+clothes::counts[1],k=(++n-std::atoi(t))/50;if(n>=std::atoi(t)&&k<total){const int a=clothes::counts[0];const_cast<Panel&>(panel_).test_shop(k<a?0:1,k<a?k+1:k-a+1);looks::dressing=panel_.dressing();}}   // tests
    if(ordinary_desktop&&width>0&&height>0&&!panel_.visible())draw_status(panel_,width,height);
    if(ordinary_desktop&&width>0&&height>0&&!panel_.visible())draw_chat(width,height);
    if(!ordinary_desktop||!panel_.visible()||width<=0||height<=0)return;
    const auto* font=PfontHud();if(!font)return;
    auto v=panel_.view();
    // Original overlay art direction. Draw in the engine's documented
    // 640x448 canvas using its existing 2D batch and text-box coordinate API.
    // PfontHud and the render target are owned by the active native world.
    constexpr float x0=42.f,y0=20.f,y1=428.f;const float x1=v.narrow?344.f:598.f;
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
