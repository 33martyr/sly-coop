// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Sly Co-op launcher for Sly 2 and Sly 3: SafeHouse-style layout, own code and drawn artwork. Launching and checks stay in launcher_core.hpp.
#if __has_include("game_hash.hpp")
#include "game_hash.hpp"
#endif
#include "launcher_core.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <windowsx.h>
#include "gate.hpp"
#include "open_rooms.hpp"
#include "news.hpp"
#include "../coop-shared/tips.hpp"
#include <shobjidl.h>
#include <atomic>
#include <cmath>
#include <memory>
#include <ctime>
#include <random>
#include <thread>
using namespace slylauncher;using namespace Gdiplus;
namespace {
int newer=0;   // a later release, when there is one (news.hpp)
constexpr UINT MsgOut=WM_APP+1,MsgDone=WM_APP+2,MsgUnpack=WM_APP+3,MsgRooms=WM_APP+4,MsgNote=WM_APP+5,MsgOther=WM_APP+6,MsgOpen=WM_APP+17,MsgNews=WM_APP+18;
enum Id{None,NavPlay,NavHost,NavJoin,NavSettings,NavLog,Quit,Play,Verify,OpenGame,OpenLogs,NewCode,CopyCode,BIso2,BIso3,BInstall,BRoot,PickIso,Start,Fresh,NavOptions,Pick2,Pick3,Debug,Internet,Manual,FindRooms,Room0,Room1,Room2,Everybody,FindOpen,MoreOpen,Open0,Open1,Open2,GetNew,EditBase=100,OptBack=200,OptNext=300};
enum class Page{play,host,join,options,settings,log};
struct Hot{int id;RectF r;};
HWND win{};HWND eRoom{},eAddr{},ePort{},eName{},eLog{},ePath[4]{};HBRUSH fieldBrush{};HFONT fieldFont{},monoFont{};
Page page=Page::play;std::vector<Hot> hots;int hover=0,down=0,focus=0;float scale=1;bool lan=false,missions=false,fresh=false,internet=false,seeking=false,sought=false,busy=false,playing=false,manual=false;std::atomic<bool> joining{false},cancel{false};Game game=Game::two;
int health=0;W note,logText;std::vector<net::Found> found;std::vector<rooms::Room> openRooms;bool everybody=false,looked=false,offline=false;std::size_t openAt=0;   // health: 0 not checked, 1 checking, 2 ready, 3 problem
Color C(BYTE r,BYTE g,BYTE b,BYTE a=255){return Color(a,r,g,b);}
const Color Side=C(4,7,16),Ink=C(241,245,252),Soft=C(164,178,206),Dim=C(110,126,160),Gold=C(244,199,49),Line=C(34,50,86),Sel=C(20,33,64),Card=C(12,20,40,235);
W hostCode,joinCode;   // one's own room and the friend's: one field shows whichever the page needs
W read_field(HWND h){int n=GetWindowTextLengthW(h);W s(std::size_t(n)+1,0);GetWindowTextW(h,s.data(),n+1);s.resize(std::size_t(n));while(!s.empty()&&std::iswspace(s.back()))s.pop_back();while(!s.empty()&&std::iswspace(s.front()))s.erase(0,1);return s;}
fs::path config(){if(const W t=env(L"SLYCOOP_CONFIG");!t.empty())return t;return known(FOLDERID_LocalAppData)/L"SlyCoop"/L"launcher.ini";}
void save(){
    std::error_code e;const auto f=config();fs::create_directories(f.parent_path(),e);if(e)return;
    auto put=[&](const wchar_t* k,const W& v){WritePrivateProfileStringW(L"launcher",k,v.c_str(),f.c_str());};
    (page==Page::join?joinCode:hostCode)=read_field(eRoom);put(L"room",hostCode);put(L"join",joinCode);put(L"name",read_field(eName));put(L"address",read_field(eAddr));put(L"port",read_field(ePort));put(L"lan",lan?L"1":L"0");put(L"internet",internet?L"1":L"0");put(L"manual",manual?L"1":L"0");put(L"everybody",everybody?L"1":L"0");put(L"missions",missions?L"1":L"0");
    put(L"game",info(game).id);const wchar_t* k[]{L"iso",L"iso3",L"install",L"root"};for(int i=0;i<4;++i)put(k[i],read_field(ePath[i]));
}
W load(const wchar_t* k,const W& d){W b(4096,0);const DWORD n=GetPrivateProfileStringW(L"launcher",k,d.c_str(),b.data(),4096,config().c_str());b.resize(n);return b.empty()?d:b;}
bool any_iso();
int iso_field(){return game==Game::three?1:0;}
bool any_iso(){return file(read_field(ePath[0]))||file(read_field(ePath[1]));}
// A friend may press Join with either disc: the room says which game it is.
bool has_iso(){return file(read_field(ePath[iso_field()]))||(page==Page::join&&!manual&&any_iso());}
Options game_options(){return {read_field(ePath[3]),read_field(ePath[2]),game};}
// Read again only when the page opens, the game changes or an option is set.
std::vector<std::string> shown;bool debugOn=false;
void read_options(){const auto o=game_options();shown.clear();for(const auto& x:options())shown.push_back(o.get(x));debugOn=o.debug();}
W new_code(){return utf8(gate::new_code());}
// The code as friends type it, tidied; empty when it is none.
W code_field(){const W w=read_field(eRoom);std::string n;for(wchar_t c:w)n+=c<128?char(c):'?';return utf8(gate::tidy(n));}
unsigned free_port(){net::Wsa w;net::Sock s(SOCK_STREAM,IPPROTO_TCP);auto a=net::at("127.0.0.1",0);if(bind(s.s,reinterpret_cast<sockaddr*>(&a),sizeof a))return 42951;int n=sizeof a;getsockname(s.s,reinterpret_cast<sockaddr*>(&a),&n);const unsigned p=ntohs(a.sin_port);return p==42642?42951:p;}
// What the connection is doing, in a player's words.
W told(const gate::Status& s,bool host,const W& code){
    using gate::State;const W way=utf8(s.way),ping=s.ping>0?L", "+std::to_wstring(s.ping)+L" ms":W();
    if(host)return s.friends?std::to_wstring(s.friends)+(s.friends==1?L" friend is here":L" friends are here")+(way.empty()?W():L" ("+way+ping+L")")+L". Your code: "+code:L"Your room is open. Send your friend this code: "+code;
    switch(s.state){
    case State::linked:return L"Connected to your friend ("+way+ping+L").";
    case State::reaching:return L"Found your friend. Making the connection\u2026";
    case State::lost:return L"The connection was lost. Trying again\u2026";
    case State::failed:return W(L"Found your friend, but the two routers do not let you through to each other.")+L" Let another friend host, or let one of you use another network (home internet instead of mobile data), then try again.";
    case State::refused:return s.why=="full"?L"That room is full (8 players).":s.why=="version"?L"Your friend has another version of Sly Co-op. You both need the same one.":L"That room plays the other game.";
    default:return L"Looking for the room\u2026 Your friend has to press Host and play first.";}
}
// This PC's address on the home network: the adapter that has a gateway.
W own_address(){
    ULONG n=32768;std::vector<BYTE> b(n);auto* a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());
    const ULONG f=GAA_FLAG_INCLUDE_GATEWAYS|GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER;
    ULONG e=GetAdaptersAddresses(AF_INET,f,nullptr,a,&n);if(e==ERROR_BUFFER_OVERFLOW){b.resize(n);a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(b.data());e=GetAdaptersAddresses(AF_INET,f,nullptr,a,&n);}
    if(e!=NO_ERROR)return {};
    for(;a;a=a->Next)if(a->OperStatus==IfOperStatusUp&&a->FirstGatewayAddress)for(auto* u=a->FirstUnicastAddress;u;u=u->Next){
        const auto* p=reinterpret_cast<const BYTE*>(&reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr)->sin_addr);
        const W s=std::to_wstring(p[0])+L"."+std::to_wstring(p[1])+L"."+std::to_wstring(p[2])+L"."+std::to_wstring(p[3]);if(ip_kind(s)==IP::private_lan)return s;}
    return {};
}
bool own_child(HWND h){return h==eName||h==eRoom||h==eAddr||h==ePort||h==eLog||std::find(std::begin(ePath),std::end(ePath),h)!=std::end(ePath);}

void round(GraphicsPath& p,RectF r,float d){d=std::min({d*2,r.Width,r.Height});p.AddArc(r.X,r.Y,d,d,180,90);p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);p.CloseFigure();}
void box(Graphics& g,RectF r,float d,Color fill,Color edge=Color(0,0,0,0)){GraphicsPath p;round(p,r,d);SolidBrush b(fill);g.FillPath(&b,&p);if(edge.GetA()){Pen e(edge,1);g.DrawPath(&e,&p);}}
void text(Graphics& g,const W& s,RectF r,float size,Color c,int style=FontStyleRegular,StringAlignment h=StringAlignmentNear,StringAlignment v=StringAlignmentCenter,bool wrap=false,const wchar_t* face=L"Segoe UI"){
    FontFamily f(face);Font font(&f,size,style,UnitPixel);StringFormat q;q.SetAlignment(h);q.SetLineAlignment(v);q.SetTrimming(StringTrimmingEllipsisCharacter);if(!wrap)q.SetFormatFlags(StringFormatFlagsNoWrap);
    SolidBrush b(c);g.DrawString(s.c_str(),-1,&font,r,&q,&b);
}
void icon(Graphics& g,wchar_t ch,RectF r,float size,Color c){text(g,W(1,ch),r,size,c,FontStyleRegular,StringAlignmentCenter,StringAlignmentCenter,false,L"Segoe MDL2 Assets");}
// Two crossed hooked staffs under a moon: our own mark for two thieves.
void mark(Graphics& g,float x,float y,float s){
    const auto st=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(s,s);
    SolidBrush moon(C(38,92,176));g.FillEllipse(&moon,-46.f,-50.f,92.f,92.f);SolidBrush in(C(24,60,128));g.FillEllipse(&in,-37.f,-41.f,74.f,74.f);
    for(int i=0;i<2;++i){
        const auto t=g.Save();if(i)g.ScaleTransform(-1,1);g.RotateTransform(32);
        for(int k=0;k<2;++k){Pen p(k?Gold:Color(255,5,9,20),k?8.f:15.f);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);p.SetLineJoin(LineJoinRound);
            GraphicsPath q;q.AddLine(0.f,58.f,0.f,-34.f);q.AddArc(0.f,-54.f,38.f,38.f,180.f,205.f);g.DrawPath(&p,&q);}
        g.Restore(t);
    }
    g.Restore(st);
}
void title_art(Graphics& g,float x,float y,float w){
    mark(g,x,y-34,1.85f);
    FontFamily f(L"Segoe UI Black"),fb(L"Segoe UI");const FontFamily* use=f.IsAvailable()?&f:&fb;StringFormat q;q.SetAlignment(StringAlignmentCenter);
    auto draw=[&](const wchar_t* s,float size,float top,Color a,Color b){
        GraphicsPath p;p.AddString(s,-1,use,FontStyleBold|FontStyleItalic,size,RectF(x-w/2,top,w,size*1.5f),&q);
        for(auto [c,t]:{std::pair{Color(255,3,6,14),13.f},std::pair{Color(255,232,240,252),4.f}}){Pen e(c,t);e.SetLineJoin(LineJoinRound);g.DrawPath(&e,&p);}
        LinearGradientBrush l(RectF(x-w/2,top,w,size*1.4f),a,b,LinearGradientModeVertical);g.FillPath(&l,&p);
    };
    if(game==Game::three)draw(L"SLY 3 CO-OP",74,y+44,C(120,232,214),C(14,104,128));else draw(L"SLY 2 CO-OP",74,y+44,C(82,160,255),C(16,64,190));draw(L"HEISTS TOGETHER",25,y+136,C(255,222,110),C(214,150,20));
}
void hot(int id,RectF r){hots.push_back({id,r});}
void button(Graphics& g,int id,RectF r,const W& s,wchar_t ic,bool primary=false,bool enabled=true){
    const bool h=enabled&&(hover==id||focus==id);
    if(primary)box(g,r,6,enabled?(down==id?C(214,170,30):h?C(255,214,72):Gold):C(70,66,44));
    else box(g,r,6,h?C(26,42,80):C(12,20,42),h?C(86,118,190):Line);
    const Color c=!enabled?Dim:primary?C(12,14,20):Ink;const float size=primary?20.f:15.f;
    RectF m;FontFamily f(L"Segoe UI");Font font(&f,size,primary?FontStyleBold:FontStyleRegular,UnitPixel);g.MeasureString(s.c_str(),-1,&font,PointF(0,0),&m);
    const float gap=ic?size+10:0,x=r.X+(r.Width-m.Width-gap)/2;
    if(ic)icon(g,ic,RectF(x,r.Y,size+4,r.Height),size,c);
    text(g,s,RectF(x+gap,r.Y,m.Width+6,r.Height),size,c,primary?FontStyleBold:FontStyleRegular);
    if(focus==id){Pen p(Gold,1.5f);GraphicsPath q;round(q,RectF(r.X-3,r.Y-3,r.Width+6,r.Height+6),8);g.DrawPath(&p,&q);}
    if(enabled)hot(id,r);
}
void link(Graphics& g,int id,RectF r,const W& s,wchar_t ic){const bool h=hover==id||focus==id;icon(g,ic,RectF(r.X,r.Y,24,r.Height),15,h?Gold:Soft);text(g,s,RectF(r.X+36,r.Y,r.Width-36,r.Height),15,h?Ink:Soft);hot(id,r);}
float pill(Graphics& g,float x,float y,const W& s,Color dot,bool green){
    RectF m;FontFamily f(L"Segoe UI");Font font(&f,13,FontStyleRegular,UnitPixel);g.MeasureString(s.c_str(),-1,&font,PointF(0,0),&m);
    RectF r(x,y,m.Width+34,30);box(g,r,15,green?C(16,48,38):C(18,26,46),green?C(40,110,78):Line);SolidBrush b(dot);g.FillEllipse(&b,x+12,y+11,8.f,8.f);text(g,s,RectF(x+26,y,m.Width+6,30),13,Ink);return r.GetRight()+8;
}
void size_of(float& w,float& h){RECT r;GetClientRect(win,&r);w=float(r.right)/scale;h=float(r.bottom)/scale;}
struct Place{float x,y,w,h;};
void put(HWND h,bool show,Place p){if(show)SetWindowPos(h,nullptr,int(p.x*scale),int(p.y*scale),int(p.w*scale),int(p.h*scale),SWP_NOZORDER|SWP_NOACTIVATE);if(bool(IsWindowVisible(h))!=show)ShowWindow(h,show?SW_SHOWNA:SW_HIDE);}
constexpr float side=244;
void layout(){
    float w,h;size_of(w,h);const bool room=page==Page::host||page==Page::join;const float x=side+48;
    put(eRoom,room,{x+14,h-330,250,24});put(eAddr,room&&manual,{x+14,h-250,170,24});put(ePort,room&&manual,{x+214,h-250,74,24});
    for(int i=0;i<4;++i)put(ePath[i],page==Page::settings,{x+14,136+float(i)*80,w-x-48-14-134,24});
    put(eName,page==Page::settings,{x+14,456,250,24});put(eLog,page==Page::log,{x+12,112,w-x-48-24,h-112-72});InvalidateRect(win,nullptr,FALSE);
}
void field(Graphics& g,Place p,const W& label){text(g,label,RectF(p.x-14,p.y-36,p.w+60,22),13,Soft);box(g,RectF(p.x-14,p.y-9,p.w+28,p.h+18),6,C(9,15,32),Line);}
void paint(Graphics& g){
    float w,h;size_of(w,h);hots.clear();g.ScaleTransform(scale,scale);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);g.SetPixelOffsetMode(PixelOffsetModeHalf);
    LinearGradientBrush bg(RectF(side,0,w-side,h+1),page==Page::join?C(34,24,58):page==Page::host?C(16,34,72):C(16,42,40),C(4,7,18),LinearGradientModeVertical);g.FillRectangle(&bg,side,0.f,w-side,h);
    const float mid=side+(w-side)/2;
    if(page==Page::play||page==Page::host||page==Page::join){
        GraphicsPath p;p.AddEllipse(mid-420,-140.f,840.f,560.f);PathGradientBrush glow(&p);glow.SetCenterColor(page==Page::join?C(120,84,190,120):page==Page::host?C(48,104,210,120):C(48,132,92,130));Color none[]{C(0,0,0,0)};int n=1;glow.SetSurroundColors(none,&n);g.FillPath(&glow,&p);
        title_art(g,mid,page==Page::play?188.f:std::clamp(h-526,150.f,188.f),640);
    }
    SolidBrush sb(Side);g.FillRectangle(&sb,0.f,0.f,side,h);Pen ln(Line,1);g.DrawLine(&ln,side,0.f,side,h);
    mark(g,52,50,.52f);text(g,L"Sly Co-op",RectF(92,26,150,48),23,Ink,FontStyleBold);
    // Which game: on every page, so rooms and options always say what they are for.
    if(page!=Page::settings&&page!=Page::log){
        const float gw=232,gx=page==Page::options?w-48-gw*2-8:mid-gw-4;int i=0;
        for(auto [id,which]:{std::pair{Pick2,Game::two},std::pair{Pick3,Game::three}}){
            const RectF r(gx+float(i++)*(gw+8),page==Page::options?30.f:16.f,gw,38);const bool on=game==which,h=hover==id||focus==id;
            box(g,r,19,on?Gold:h?C(26,42,80):C(12,20,42,200),on?Gold:h?C(86,118,190):Line);text(g,page==Page::options?W(info(which).name):W(info(which).title),r,14,on?C(12,14,20):h?Ink:Soft,on?FontStyleBold:FontStyleRegular,StringAlignmentCenter);
            if(focus==id){Pen q(Ink,1.5f);GraphicsPath z;round(z,RectF(r.X-3,r.Y-3,r.Width+6,r.Height+6),22);g.DrawPath(&q,&z);}
            if(!busy)hot(id,r);
        }
    }
    text(g,L"PLAY",RectF(21,92,180,20),11,Dim,FontStyleBold);
    struct N{int id;Page p;const wchar_t* s;wchar_t ic;float y;};
    for(const N& n:{N{NavPlay,Page::play,L"Play",0xE7FC,120},N{NavHost,Page::host,L"Host a room",0xE716,176},N{NavJoin,Page::join,L"Join a room",0xE8FA,232},
        N{NavOptions,Page::options,L"Game options",0xE9E9,288},N{NavSettings,Page::settings,L"Settings",0xE713,h-190},N{NavLog,Page::log,L"Activity log",0xE7C3,h-140}}){
        const RectF r(8,n.y,side-16,48);if(page==n.p){box(g,r,10,Sel);SolidBrush b(Gold);g.FillRectangle(&b,8.f,n.y+8,3.f,32.f);}else if(hover==n.id||focus==n.id)box(g,r,10,C(12,20,40));
        icon(g,n.ic,RectF(20,n.y,28,48),17,page==n.p?Gold:Soft);text(g,n.s,RectF(58,n.y,side-70,48),15,page==n.p?Ink:Soft,page==n.p?FontStyleBold:FontStyleRegular);hot(n.id,r);
    }
    g.DrawLine(&ln,15.f,h-204,side-15,h-204);
    {const RectF r(8,h-90,side-16,48);if(hover==Quit||focus==Quit)box(g,r,10,C(12,20,40));icon(g,0xE7E8,RectF(20,h-90,28,48),17,Soft);text(g,L"Quit",RectF(58,h-90,120,48),15,Soft);hot(Quit,r);}
    text(g,L"R"+std::to_wstring(news::version),RectF(21,h-34,60,20),12,Dim);
    if(newer>news::version){const RectF r(58,h-40,side-70,30);box(g,r,15,hover==GetNew||focus==GetNew?C(255,214,90):Gold);text(g,L"R"+std::to_wstring(newer)+L" is out: get it",r,12,C(12,14,20),FontStyleBold,StringAlignmentCenter);hot(GetNew,r);}
    const float x=side+48,rx=w-48-340;
    if(page==Page::play||page==Page::host||page==Page::join){
        const bool ready=!busy;
        button(g,Play,RectF(rx,h-404,340,58),joining?W(L"Cancel"):playing?W(L"Playing…"):busy?W(L"Checking…"):!has_iso()?L"Choose your "+W(info(game).name)+L" ISO":W(page==Page::play?L"Play":page==Page::host?L"Host and play":L"Join and play"),busy?0:0xE768,true,ready||joining);
        button(g,Verify,RectF(rx,h-334,340,38),L"Check files",0xE73E,false,ready);
        const bool kept=has_progress(read_field(ePath[3]),game,missions);   // what the last game left: go on, or start over
        if(kept)button(g,Fresh,RectF(rx+206,h-286,134,38),fresh?L"Start over":L"Continue",fresh?0xE72C:0xE768,false,ready);
        button(g,Start,RectF(rx,h-286,kept?198.f:340.f,38),game==Game::three?(missions?L"Venice: missions":L"Venice: free roam"):missions?L"Paris: missions":L"Paris: free roam",0xE707,false,ready);
        if(page==Page::join&&!manual){   // rooms that strangers opened to everybody; asked for only by a press
            box(g,RectF(rx,h-236,340,152),8,C(9,15,32,225),Line);text(g,L"Open rooms",RectF(rx+14,h-232,110,30),13,Soft,FontStyleBold);const std::size_t many=openRooms.size();
            if(!seeking)link(g,FindOpen,RectF(rx+222,h-232,110,30),looked?L"Again":L"Search",0xE72C);if(many>3)link(g,MoreOpen,RectF(rx+116,h-232,106,30),std::to_wstring(openAt/3+1)+L" of "+std::to_wstring((many+2)/3),0xE76C);
            for(std::size_t i=0;i<3&&openAt+i<many;++i){
                const auto& f=openRooms[openAt+i];const int id=Open0+int(i);const RectF r(rx+8,h-200+float(i)*37,324,34);const bool on=hover==id||focus==id;box(g,r,6,on?C(26,42,80):C(14,22,44),on?C(86,118,190):Line);
                text(g,(f.name.empty()?W(L"A room"):utf8(f.name))+L"  \u00b7  Sly "+std::to_wstring(f.game),RectF(r.X+12,r.Y,220,r.Height),14,Ink);text(g,std::to_wstring(f.players)+L"/8",RectF(r.X+240,r.Y,72,r.Height),14,C(120,220,160),FontStyleBold,StringAlignmentFar);if(!busy)hot(id,r);
            }
            if(!many)text(g,seeking?L"Searching\u2026":offline?L"The list did not answer. Check your internet connection.":looked?L"Nobody has an open room right now. Host one: turn on \"Let everybody join\".":L"No friend online? See who lets everybody join. You and the host can see each other's internet address.",RectF(rx+14,h-198,312,60),13,Dim,FontStyleRegular,StringAlignmentNear,StringAlignmentNear,true);
        }else if(page==Page::join&&manual){   // rooms that answered on the home network
            box(g,RectF(rx,h-236,340,152),8,C(9,15,32,225),Line);text(g,L"Rooms on your network",RectF(rx+14,h-232,200,30),13,Soft,FontStyleBold);
            if(!seeking)link(g,FindRooms,RectF(rx+222,h-232,110,30),sought?L"Again":L"Search",0xE72C);
            for(int i=0;i<3&&i<int(found.size());++i){
                const auto& f=found[std::size_t(i)];const RectF r(rx+8,h-200+float(i)*37,324,34);const bool on=hover==Room0+i||focus==Room0+i;box(g,r,6,on?C(26,42,80):C(14,22,44),on?C(86,118,190):Line);
                text(g,(f.room.name.empty()?W(L"A room"):utf8(f.room.name))+L"  \u00b7  Sly "+std::to_wstring(int(f.room.game)),RectF(r.X+12,r.Y,220,r.Height),14,Ink);
                text(g,std::to_wstring(int(f.room.players))+L"/"+std::to_wstring(int(f.room.most)),RectF(r.X+240,r.Y,72,r.Height),14,f.room.players<f.room.most?C(120,220,160):C(255,150,150),FontStyleBold,StringAlignmentFar);if(!busy)hot(Room0+i,r);
            }
            if(found.empty())text(g,seeking?L"Searching\u2026":sought?L"No rooms found. The host has to be playing with \"Play with other PCs\" on.":L"Search for friends who are hosting on the same network.",RectF(rx+14,h-198,312,60),13,Dim,FontStyleRegular,StringAlignmentNear,StringAlignmentNear,true);
        }else{
            link(g,PickIso,RectF(rx+14,h-168,320,30),has_iso()?L"Change ISO":L"Choose ISO",0xE958);
            link(g,OpenGame,RectF(rx+14,h-236,320,30),L"Open the mod folder",0xE8B7);
            link(g,OpenLogs,RectF(rx+14,h-202,320,30),L"Open game logs",0xE8B7);
        }
        if(page!=Page::play){
            const bool host=page==Page::host;field(g,{x+14,h-330,250,24},host?L"Your room code":L"Your friend's code");
            if(host)link(g,NewCode,RectF(x+296,h-333,90,30),L"New",0xE72C);
            link(g,CopyCode,RectF(x+(host?386.f:296.f),h-333,100,30),host?L"Copy":L"Paste",host?0xE8C8:0xE77F);
            const auto flip=[&](int id,float y,bool on,const wchar_t* t){box(g,RectF(x,y,44,22),11,on?C(40,130,88):C(30,40,66),on?C(70,170,120):Line);SolidBrush k(Ink);g.FillEllipse(&k,on?x+24:x+3,y+2.5f,17.f,17.f);
                if(focus==id){Pen q(Gold,1.5f);g.DrawRectangle(&q,x-3,y-3,50.f,28.f);}text(g,t,RectF(x+56,y-4,rx-x-60,30),14,Soft);if(!busy)hot(id,RectF(x,y-3,rx-x-10,28));};
            if(manual){
                field(g,{x+14,h-250,170,24},host?L"Your IP address":L"Host's IP address");field(g,{x+214,h-250,74,24},L"Port");
                if(host)flip(Internet,h-207,internet,L"Ask my router to open the port");
            }else{
                const wchar_t* lines[]{host?L"1.  Press Host and play.":L"1.  Paste the code your friend sent you.",host?L"2.  Send the code to your friend. That is all they need.":L"2.  Press Join and play. The rest happens by itself."};
                for(int k=0;k<2;++k)text(g,lines[k],RectF(x,h-(host?290.f:284.f)+float(k)*(host?21.f:24.f),rx-x-16,24),15,Ink);
                text(g,L"Free, nothing to install. Works over your home network and the internet.",RectF(x,h-(host?246.f:228.f),rx-x-16,38),13,Dim,FontStyleRegular,StringAlignmentNear,StringAlignmentNear,true);
            }
            flip(Manual,h-180,manual,L"Connect by address instead (for experts)");
            if(host&&!manual)flip(Everybody,h-208,everybody,L"Let everybody join: show my room in the list");
        }
        const Color dot=health==2?C(74,214,120):health==3?C(255,110,110):health==1?Gold:C(126,144,186);
        float px=pill(g,x,h-152,!has_iso()?L"ISO needed":health==2?L"Ready to play":health==3?L"Needs attention":health==1?L"Checking":L"Not checked yet",dot,health==2);
        if(px+130<rx)pill(g,px,h-152,health==2?(game==Game::three?L"Europe v1.00":L"Europe v2.01"):L"SafeHouse",C(126,144,186),false);
        text(g,page==Page::play?info(game).title:page==Page::host?L"Host a room":L"Join a room",RectF(x-3,h-124,rx-x,46),page==Page::play?31.f:29.f,Ink,FontStyleBold);
        W d=note.empty()?(!has_iso()?L"Choose your own "+W(info(game).name)+L" ISO to start. You only need to do this once.":page==Page::play?W(game==Game::three?L"Plays alone, straight in Venice. To play together, use Host a room and Join a room.":L"Plays alone, straight in Paris. To play together, use Host a room and Join a room."):W(manual?(page==Page::host?L"Your friend uses Join a room with this code, address and port, also with \"Connect by address\" on.":L"Use the code, address and port the host gave you. You both need the same game selected."):page==Page::host?L"Keep this window open while you play: it holds the connection to your friends.":L"The right game is chosen for you. Keep this window open while you play.")):note;
        text(g,d,RectF(x,h-76,w-x-48,44),15,health==3&&!note.empty()?C(255,164,164):Soft,FontStyleRegular,StringAlignmentNear,StringAlignmentNear,true);
    }else if(page==Page::options){
        text(g,L"Game options",RectF(x-3,28,400,46),29,Ink,FontStyleBold);
        text(g,L"SafeHouse's options for "+W(info(game).name)+L" co-op. Your normal SafeHouse settings stay as they are.",RectF(x,76,w-x-48,24),14,Soft);
        const bool can=!busy;
        {   // the debug menu
            const RectF r(x,108,w-x-48,58);box(g,r,8,hover==Debug&&can?C(18,30,58):C(9,15,32),Line);const RectF t(x+16,125,44,24);box(g,t,12,debugOn?C(40,130,88):C(30,40,66),debugOn?C(70,170,120):Line);SolidBrush k(Ink);g.FillEllipse(&k,debugOn?t.X+23:t.X+3,t.Y+3,18.f,18.f);
            if(focus==Debug){Pen q(Gold,1.5f);g.DrawRectangle(&q,t.X-3,t.Y-3,50.f,30.f);}
            text(g,L"Debug menu",RectF(x+76,113,300,24),15,Ink,FontStyleBold);text(g,L"F10 opens it in the game (F1 is a free camera). Its cheats and map changes affect your game only, so friends may see things differently.",RectF(x+76,136,w-x-48-92,22),13,Soft);if(can)hot(Debug,r);
        }
        const auto& o=options();const float cw=(w-x-48-24)/2,row=std::min(46.f,(h-178-20)/9);
        for(std::size_t i=0;i<o.size()&&i<shown.size();++i){
            const float ox=x+float(i/9)*(cw+24),oy=178+float(i%9)*row;const int back=OptBack+int(i),next=OptNext+int(i);
            text(g,o[i].label,RectF(ox,oy,cw-172,row-6),14,Soft);const RectF b(ox+cw-172,oy,172,row-8);box(g,b,6,C(9,15,32),Line);
            const auto arrow=[&](int id,float ax,wchar_t c){const RectF a(ax,oy,34,row-8);const bool q=can&&(hover==id||focus==id);if(q)box(g,a,6,C(26,42,80));icon(g,c,a,11,can?(q?Gold:Soft):Dim);if(can)hot(id,a);};
            arrow(back,b.X,0xE76B);arrow(next,b.GetRight()-34,0xE76C);text(g,utf8(shown[i]),RectF(b.X+34,oy,b.Width-68,row-8),14,can?Ink:Dim,FontStyleRegular,StringAlignmentCenter);
        }
        if(!note.empty()||playing)text(g,playing?W(L"Close the game to change its options."):note,RectF(x,h-24,w-x-48,20),13,playing?Gold:C(255,164,164));
    }else if(page==Page::settings){
        text(g,L"Settings",RectF(x-3,28,500,46),29,Ink,FontStyleBold);
        const wchar_t* s[]{L"Sly 2 ISO",L"Sly 3 ISO",L"SafeHouse folder",L"Co-op mod folder"};
        for(int i=0;i<4;++i){const float y=136+float(i)*80;field(g,{x+14,y,w-x-48-14-134,24},s[i]);button(g,BIso2+i,RectF(w-48-108,y-9,108,42),L"Browse",0);}
        field(g,{x+14,456,250,24},L"Your name (friends see it, up to 16 letters)");
        text(g,L"You only need the ISO of the game you want to play. The folders are found automatically.",RectF(x,500,w-x-48,50),14,Soft,FontStyleRegular,StringAlignmentNear,StringAlignmentNear,true);
    }else{
        text(g,L"Activity log",RectF(x-3,28,500,46),29,Ink,FontStyleBold);box(g,RectF(x,100,w-x-48,h-100-60),8,C(9,15,32),Line);
    }
}
void redraw(){InvalidateRect(win,nullptr,FALSE);}
void show_code(){SetWindowTextW(eRoom,(page==Page::join?joinCode:hostCode).c_str());}
void go(Page p){(page==Page::join?joinCode:hostCode)=read_field(eRoom);page=p;show_code();note.clear();focus=0;if(p==Page::options)read_options();layout();}
void choose(Game g){if(busy||g==game)return;game=g;health=0;note.clear();if(page==Page::options)read_options();save();redraw();}
void set_option(int i,int step){
    if(busy||i<0||std::size_t(i)>=options().size())return;const auto o=game_options();const auto& x=options()[std::size_t(i)];
    note=o.set(x,Options::next(x,o.get(x),step))?W():W(L"That option could not be saved. Is the mod's folder writable?");read_options();redraw();
}
void set_debug(){if(busy)return;const auto o=game_options();note=o.set_debug(!o.debug())?W():W(L"That option could not be saved. Is the mod's folder writable?");read_options();redraw();}
void log(const W& s){
    for(wchar_t c:s){if(c==L'\r')continue;if(c==L'\n')logText+=L'\r';logText+=c;}
    if(logText.size()>120000)logText.erase(0,logText.size()-90000);
    SetWindowTextW(eLog,logText.c_str());SendMessageW(eLog,EM_SETSEL,WPARAM(logText.size()),LPARAM(logText.size()));SendMessageW(eLog,EM_SCROLLCARET,0,0);
}
struct Done{ProcessResult r;bool dry;W last;bool unpack=false,quiet=false;};   // quiet: no game was started; `last` says why
void run(bool dry){
    if(busy)return;
    Settings s;s.role=page==Page::host?Role::host:page==Page::join?Role::guest:Role::ui;s.room=read_field(eRoom);s.address=read_field(eAddr);s.port=read_field(ePort);s.lan=lan;s.missions=missions;s.fresh=fresh;if(!dry)fresh=false;s.internet=internet&&manual&&page==Page::host;s.name=read_field(eName);
    s.game=game;s.iso=read_field(ePath[iso_field()]);s.root=read_field(ePath[3]);s.install=read_field(ePath[2]);
    const bool by_code=!manual&&s.role!=Role::ui;
    const bool listed=by_code&&everybody&&s.role==Role::host&&!dry;if(listed)SetWindowTextW(eRoom,new_code().c_str());   // strangers never learn the code friends know
    if(by_code){W c=code_field();if(c.empty()){if(s.role==Role::host)c=new_code();else if(!dry){note=L"Type or paste your friend's code. It looks like SLY-ABCDE-FGHJK.";health=0;SetFocus(eRoom);redraw();return;}else c=new_code();}   // a check of the files needs no code
        if(s.role==Role::host||!code_field().empty())SetWindowTextW(eRoom,c.c_str());s.room=c;s.address=L"127.0.0.1";s.lan=false;s.port=std::to_wstring(s.role==Role::host?free_port():42950u);}
    else if(s.role!=Role::ui)s.lan=lan=ip_kind(where(s.address).host)!=IP::loopback;
    cancel=false;save();busy=true;playing=!dry;health=dry?1:health;note=dry?W(L"Checking the game files…"):L"The game is opening. You can minimise this window. Tip: "+utf8(slycoop::tips::next(GetTickCount64()));redraw();
    std::thread([s,dry,by_code,listed,to=win]()mutable{
        auto d=std::make_unique<Done>();d->dry=dry;std::string rest;
        auto line=[&](std::string t){auto o=std::make_unique<W>(utf8(t)+L"\n");if(t.find_first_not_of(" \r\n")!=std::string::npos)d->last=utf8(t);if(PostMessageW(to,MsgOut,0,LPARAM(o.get())))o.release();};
        auto stop=[&](const W& e){d->r={false,1,e};if(PostMessageW(to,MsgDone,0,LPARAM(d.get())))d.release();};
        if(s.role!=Role::ui&&!by_code){   // the address may carry its port, and a friend's may be a name
            const Where a=where(s.address);s.address=a.host;if(a.port)s.port=*a.port;
            if(s.role==Role::guest&&host_name(s.address)){const std::string n(s.address.begin(),s.address.end()),ip=net::look_up(n);if(ip.empty())return stop(L"No such address: "+s.address+L". Check the name and your internet connection.");
                auto o=std::make_unique<W>(s.address+L" is "+utf8(ip)+L"\n");if(PostMessageW(to,MsgOut,0,LPARAM(o.get())))o.release();s.address=utf8(ip);}
        }
        auto say=[&](const W& t){auto o=std::make_unique<W>(t+L"\n");d->last=t;if(PostMessageW(to,MsgOut,0,LPARAM(o.get())))o.release();};
        const auto show=[&](const W& t){say(t);auto o=std::make_unique<W>(t);if(PostMessageW(to,MsgNote,0,LPARAM(o.get())))o.release();};
        std::unique_ptr<net::Wsa> sockets;std::unique_ptr<gate::Gate> way;
        const auto open_way=[&]{sockets=std::make_unique<net::Wsa>();gate::Config c;c.host=s.role==Role::host;c.game=s.game==Game::three?3:2;c.code=std::string(s.room.begin(),s.room.end());c.game_port=*port_number(s.port);return std::make_unique<gate::Gate>(std::move(c));};
        // A friend finds the room first: it says which game is played, before any disc is looked at or unpacked.
        if(by_code&&!dry&&s.role==Role::guest){
            way=open_way();
            joining=true;show(told(way->status(),false,s.room));gate::State last=gate::State::starting;gate::Status q;const auto start=net::now();
            for(;;){Sleep(100);q=way->status();if(cancel||q.state==gate::State::linked||q.state==gate::State::refused||q.state==gate::State::failed||net::now()-start>300000)break;if(q.state!=last){last=q.state;show(told(q,false,s.room));}}
            joining=false;
            if(q.state==gate::State::refused&&q.why=="game"&&!cancel){PostMessageW(to,MsgOther,q.game,0);d->r={true,0,{}};d->quiet=true;if(PostMessageW(to,MsgDone,0,LPARAM(d.get())))d.release();return;}
            if(cancel||q.state!=gate::State::linked){d->quiet=true;d->r={true,0,{}};d->last=cancel?W(L"Stopped looking."):q.state==gate::State::refused||q.state==gate::State::failed?told(q,false,s.room):q.board?W(L"Nobody is hosting with that code right now. Check the code, and that your friend pressed Host and play."):W(L"The room was not found, and this PC could not reach the internet service that helps friends meet. Check your connection.");if(PostMessageW(to,MsgDone,0,LPARAM(d.get())))d.release();return;}
            show(told(q,false,s.room));
        }
        PlanResult p;try{p=make_plan(s);}catch(...){p.error=L"One of the folders is not valid.";}
        if(p.unpack&&!dry){   // the first time with a game that SafeHouse has not installed
            PostMessageW(to,MsgUnpack,1,0);say(L"Unpacking your "+W(info(s.game).name)+L" disc. This happens once and takes a few minutes.");
            const W e=unpack(s,[](const std::string&){});if(!e.empty())return stop(e);
            say(L"Unpacked.");PostMessageW(to,MsgUnpack,0,0);p=make_plan(s);
        }
        if(!p.plan){if(p.unpack){say(p.error);d->unpack=true;d->r={true,0,{}};if(PostMessageW(to,MsgDone,0,LPARAM(d.get())))d.release();return;}return stop(p.error);}
        for(const auto& t:p.plan->notes)say(t);
        if(dry){d->r={true,0,{}};if(PostMessageW(to,MsgDone,0,LPARAM(d.get())))d.release();return;}
        if(by_code&&s.role==Role::host)way=open_way();
        if(way&&s.role==Role::guest)p.plan->environment[L"S2COOP_MOTOR_PORT"]=std::to_wstring(way->local_port());
        const Profile profile(*p.plan);if(!profile.error().empty())return stop(profile.error());
        p.plan->folder=profile.path();p.plan->arguments.push_back(L"--user-dir");p.plan->arguments.push_back(profile.path().native());
        std::ofstream file(profile.path()/L"coop.log",std::ios::binary);file<<"Sly Co-op R33, "<<(s.game==Game::three?"Sly 3":"Sly 2")<<'\n';
        // The game prints a lot: keep what helps, and never let the window fall behind.
        auto keep=[&](const std::string& t){
            if(t.starts_with("[Share] guard "))return;
            const bool ours=t.starts_with("[Share]")||t.starts_with("[Rescue]")||t.starts_with("[Fight]")||t.starts_with("[Open motor]")||(t.starts_with("[Room] slot")&&t.find("follows")!=std::string::npos);
            if(ours||t.starts_with("[Native puppet]")||t.starts_with("[Hero]")||t.starts_with("[Room]"))file<<t<<'\n'<<std::flush;
            if(ours&&t.find("status")==std::string::npos)line(t);
        };
        // While the game runs: say who is there, and let the router help friends whose own router is strict.
        std::atomic<bool> over{false};std::thread news;
        if(way)news=std::thread([&]{
            net::Router box;if(s.role==Role::host){const W a=own_address();const std::string own(a.begin(),a.end());if(!own.empty())box=net::find_router(own,1500);
                if(box&&!over&&box.open(way->port,"UDP")){const auto out=box.outside();if(slycoop::guard::reach(out)==slycoop::guard::Reach::internet)way->also_at(gate::addr(out,way->port));}}
            std::unique_ptr<rooms::Sign> sign;if(listed)sign=std::make_unique<rooms::Sign>(gate::Board{},rooms::Room{true,s.game==Game::three?3:2,1,std::string(s.room.begin(),s.room.end()),rooms::clean(std::string(s.name.begin(),s.name.end()))});
            W last;for(int n=0;!over;++n){Sleep(100);if(n%10)continue;const auto q=way->status();if(sign&&n>=100)sign->step(n/10,q.friends);const W t=told(q,s.role==Role::host,s.room);W key=t;if(const auto c=key.find(L" ms");c!=W::npos)key.erase(key.rfind(L',',c),c+3-key.rfind(L',',c));
                if(key!=last||n%50==0){auto o=std::make_unique<W>(t);if(key!=last){auto l=std::make_unique<W>(t+L"\n");if(PostMessageW(to,MsgOut,0,LPARAM(l.get())))l.release();}last=key;if(PostMessageW(to,MsgNote,0,LPARAM(o.get())))o.release();}}
            box.close();});
        net::Router router;std::unique_ptr<net::Wsa> wsa;
        if(s.internet){
            wsa=std::make_unique<net::Wsa>();say(L"Asking your router to let friends in...");const std::string own(s.address.begin(),s.address.end());const unsigned port=*port_number(s.port);router=net::find_router(own);
            const auto tell=[&](const W& t){say(t);auto o=std::make_unique<W>(t);if(PostMessageW(to,MsgNote,0,LPARAM(o.get())))o.release();};
            if(router&&router.open(port)){const auto out=router.outside();const bool real=slycoop::guard::reach(out)==slycoop::guard::Reach::internet;
                tell(real?L"Friends on the internet can join: address "+utf8(out)+L", port "+s.port+L", and your room code.":L"The port is open, but your provider shares one address between homes, so friends outside cannot reach it. A private network app such as Tailscale works.");}
            else tell(router?L"Your router refused. Open TCP port "+s.port+L" to "+s.address+L" in its settings, or use a private network app such as Tailscale.":L"Your router did not answer. Turn on UPnP there, or open TCP port "+s.port+L" to "+s.address+L" by hand.");
        }
        d->r=run_plan(*p.plan,[&](const std::string& c){rest+=c;for(std::size_t i;(i=rest.find('\n'))!=std::string::npos;rest.erase(0,i+1))keep(rest.substr(0,i));});
        router.close();over=true;if(news.joinable())news.join();way.reset();
        if(!rest.empty())keep(rest);
        file<<"Game closed "<<d->r.exit_code<<'\n';
        if(PostMessageW(to,MsgDone,0,LPARAM(d.get())))d.release();
    }).detach();
}
void run(bool);
void pick(int i){
    IFileOpenDialog* d{};if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&d))))return;
    DWORD o{};d->GetOptions(&o);d->SetOptions(o|FOS_FORCEFILESYSTEM|(i<2?FOS_FILEMUSTEXIST:FOS_PICKFOLDERS));
    if(i<2){COMDLG_FILTERSPEC f[]{{L"PlayStation 2 disc image (*.iso)",L"*.iso"}};d->SetFileTypes(1,f);d->SetTitle(i?L"Choose your Sly 3 ISO":L"Choose your Sly 2 ISO");}
    if(SUCCEEDED(d->Show(win))){IShellItem* s{};if(SUCCEEDED(d->GetResult(&s))){PWSTR p{};if(SUCCEEDED(s->GetDisplayName(SIGDN_FILESYSPATH,&p))){SetWindowTextW(ePath[i],p);CoTaskMemFree(p);health=0;note.clear();save();if(i==iso_field()&&page!=Page::settings)run(true);}s->Release();}}
    d->Release();
}
void find_rooms(){
    if(seeking)return;seeking=true;redraw();
    std::thread([to=win]{auto v=std::make_unique<std::vector<net::Found>>(net::rooms());if(PostMessageW(to,MsgRooms,0,LPARAM(v.get())))v.release();}).detach();
}
void find_open(){
    if(seeking)return;seeking=true;offline=false;redraw();
    std::thread([to=win]{auto v=std::make_unique<std::optional<std::vector<rooms::Room>>>(rooms::look(gate::Board{},(long long)std::time(nullptr)));if(PostMessageW(to,MsgOpen,0,LPARAM(v.get())))v.release();}).detach();
}
void take_open(std::size_t i){
    if(busy||i>=openRooms.size())return;const auto f=openRooms[i];choose(f.game==3?Game::three:Game::two);SetWindowTextW(eRoom,utf8(f.code).c_str());note=L"Press Join and play to enter "+(f.name.empty()?W(L"this room"):utf8(f.name)+L"'s room")+L". You will see each other's internet address.";save();redraw();
}
void take_room(int i){
    if(i<0||std::size_t(i)>=found.size())return;const auto f=found[std::size_t(i)];choose(f.room.game==3?Game::three:Game::two);lan=true;
    SetWindowTextW(eAddr,utf8(f.ip).c_str());SetWindowTextW(ePort,std::to_wstring(int(f.room.port)).c_str());note=L"Now type the room code that "+(f.room.name.empty()?W(L"the host"):utf8(f.room.name))+L" gave you.";save();
    SetFocus(eRoom);SendMessageW(eRoom,EM_SETSEL,0,-1);redraw();
}
void open_folder(fs::path p){std::error_code e;if(dir(p))ShellExecuteW(win,L"open",p.c_str(),nullptr,nullptr,SW_SHOWNORMAL);else{note=L"No logs yet: they appear after your first game.";redraw();}}
void paste_code(){
    W s;if(OpenClipboard(win)){if(HANDLE m=GetClipboardData(CF_UNICODETEXT))if(const auto* q=static_cast<const wchar_t*>(GlobalLock(m))){s.assign(q,wcsnlen(q,400));GlobalUnlock(m);}CloseClipboard();}
    // the code may sit in the middle of a message
    std::string n;for(wchar_t c:s)n+=c<128?char(c):' ';std::string found_code=gate::tidy(n);for(std::size_t i=0;found_code.empty()&&i<n.size();++i)if((i==0||!std::isalnum(static_cast<unsigned char>(n[i-1])))&&(n.compare(i,3,"SLY")==0||n.compare(i,3,"sly")==0||n.compare(i,3,"Sly")==0))found_code=gate::tidy(n.substr(i,15));
    if(found_code.empty())note=L"There is no room code to paste. Copy the code your friend sent you first.";else{SetWindowTextW(eRoom,utf8(found_code).c_str());note=L"Code pasted. Press Join and play.";save();}redraw();
}
void copy_code(){
    if(!manual&&code_field().empty())SetWindowTextW(eRoom,new_code().c_str());save();
    const W s=read_field(eRoom);if(!OpenClipboard(win))return;EmptyClipboard();
    if(HGLOBAL m=GlobalAlloc(GMEM_MOVEABLE,(s.size()+1)*sizeof(wchar_t))){if(void* q=GlobalLock(m)){std::memcpy(q,s.c_str(),(s.size()+1)*sizeof(wchar_t));GlobalUnlock(m);if(!SetClipboardData(CF_UNICODETEXT,m))GlobalFree(m);}else GlobalFree(m);}
    CloseClipboard();note=manual?L"Code copied.":L"Code copied. Send it to your friend, then press Host and play.";redraw();
}
void act(int id){
    switch(id){
    case NavPlay:go(Page::play);break;case NavHost:go(Page::host);break;case NavJoin:go(Page::join);break;case NavOptions:go(Page::options);break;case NavSettings:go(Page::settings);break;case Pick2:choose(Game::two);break;case Pick3:choose(Game::three);break;case Debug:set_debug();break;case NavLog:go(Page::log);break;
    case Quit:SendMessageW(win,WM_CLOSE,0,0);break;case Play:if(joining){cancel=true;break;}if(has_iso())run(false);else pick(iso_field());break;case Verify:run(true);break;
    case GetNew:ShellExecuteW(win,L"open",news::page,nullptr,nullptr,SW_SHOWNORMAL);break;
    case OpenGame:open_folder(read_field(ePath[3]));break;case OpenLogs:open_folder(fs::path(read_field(ePath[3]))/L"local"/L"profiles");break;
    case NewCode:SetWindowTextW(eRoom,new_code().c_str());save();break;case CopyCode:if(page==Page::join)paste_code();else copy_code();break;case Manual:manual=!manual;note.clear();if(!manual&&page==Page::host&&code_field().empty())SetWindowTextW(eRoom,new_code().c_str());if(manual&&page==Page::host){const W a=own_address();if(!a.empty())SetWindowTextW(eAddr,a.c_str());}save();layout();break;
    case Internet:internet=!internet;note.clear();save();redraw();break;case FindRooms:find_rooms();break;case FindOpen:find_open();break;case MoreOpen:openAt=openAt+3<openRooms.size()?openAt+3:0;redraw();break;case Open0:case Open1:case Open2:take_open(openAt+std::size_t(id-Open0));break;
    case Everybody:everybody=!everybody;note=everybody?W(L"Everybody with this launcher will see your name and can join. They can see your internet address. A new code is made for this."):W();save();redraw();break;case Room0:case Room1:case Room2:take_room(id-Room0);break;
    case PickIso:pick(iso_field());break;case Start:missions=!missions;fresh=false;save();redraw();break;case Fresh:fresh=!fresh;redraw();break;
    case BIso2:case BIso3:case BInstall:case BRoot:pick(id-BIso2);break;
    default:if(id>=OptNext)set_option(id-OptNext,1);else if(id>=OptBack)set_option(id-OptBack,-1);
    }
}
int at(LPARAM l){const float x=float(GET_X_LPARAM(l))/scale,y=float(GET_Y_LPARAM(l))/scale;for(auto i=hots.rbegin();i!=hots.rend();++i)if(i->r.Contains(x,y))return i->id;return 0;}
void fonts(){
    if(fieldFont)DeleteObject(fieldFont);if(monoFont)DeleteObject(monoFont);
    fieldFont=CreateFontW(-int(16*scale),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");monoFont=CreateFontW(-int(13*scale),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Consolas");
    for(HWND h:{eName,eRoom,eAddr,ePort,ePath[0],ePath[1],ePath[2],ePath[3]})if(h)SendMessageW(h,WM_SETFONT,WPARAM(fieldFont),TRUE);
    if(eLog)SendMessageW(eLog,WM_SETFONT,WPARAM(monoFont),TRUE);
}
HWND edit(int id,const W& v,DWORD style=0){return CreateWindowExW(0,L"EDIT",v.c_str(),WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL|style,0,0,10,10,win,HMENU(INT_PTR(EditBase+id)),nullptr,nullptr);}
void step_focus(bool back){   // Tab moves through buttons and fields in the order they appear
    struct Stop{float y,x;int id;HWND h;};std::vector<Stop> v;for(auto& q:hots)v.push_back({q.r.Y,q.r.X,q.id,nullptr});
    for(HWND h:{eName,eRoom,eAddr,ePort,ePath[0],ePath[1],ePath[2],ePath[3],eLog})if(IsWindowVisible(h)){RECT r;GetWindowRect(h,&r);POINT p{r.left,r.top};ScreenToClient(win,&p);v.push_back({float(p.y)/scale,float(p.x)/scale,0,h});}
    if(v.empty())return;std::sort(v.begin(),v.end(),[](auto& a,auto& b){const bool sa=a.x<side,sb=b.x<side;if(sa!=sb)return sb;return std::abs(a.y-b.y)>12?a.y<b.y:a.x<b.x;});
    const HWND now=GetFocus();int i=-1;for(int k=0;k<int(v.size());++k)if(own_child(now)?v[std::size_t(k)].h==now:focus&&v[std::size_t(k)].id==focus)i=k;
    const int n=int(v.size());i=i<0?(back?n-1:0):(i+(back?n-1:1))%n;focus=v[std::size_t(i)].id;SetFocus(v[std::size_t(i)].h?v[std::size_t(i)].h:win);if(v[std::size_t(i)].h&&v[std::size_t(i)].h!=eLog)SendMessageW(v[std::size_t(i)].h,EM_SETSEL,0,-1);redraw();
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_CREATE:{
        win=h;scale=float(GetDpiForWindow(h))/96;fieldBrush=CreateSolidBrush(RGB(9,15,32));const Settings d=discover();
        eRoom=edit(0,load(L"room",new_code()));eAddr=edit(1,load(L"address",d.address));ePort=edit(2,load(L"port",d.port),ES_NUMBER);lan=load(L"lan",L"0")==L"1";internet=load(L"internet",L"0")==L"1";manual=load(L"manual",L"0")==L"1";everybody=load(L"everybody",L"0")==L"1";if(!manual&&code_field().empty())SetWindowTextW(eRoom,new_code().c_str());hostCode=read_field(eRoom);joinCode=load(L"join",L"");missions=load(L"missions",L"0")==L"1";eName=edit(8,load(L"name",L""));SendMessageW(eName,EM_SETLIMITTEXT,16,0);SendMessageW(eRoom,EM_SETLIMITTEXT,25,0);SendMessageW(eAddr,EM_SETLIMITTEXT,120,0);SendMessageW(ePort,EM_SETLIMITTEXT,5,0);
        game=load(L"game",L"sly2")==L"sly3"?Game::three:Game::two;
        const fs::path found[]{find_iso(d.root,Game::two),find_iso(d.root,Game::three),d.install,d.root};const wchar_t* k[]{L"iso",L"iso3",L"install",L"root"};
        // The launcher's own folder always wins, so an unpacked copy never starts another one.
        for(int i=0;i<4;++i){fs::path p=i==3&&!found[3].empty()?found[3]:fs::path(load(k[i],found[i].native()));std::error_code e;if(!fs::exists(p,e))p=found[i];ePath[i]=edit(3+i,p.native());}
        eLog=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,0,0,10,10,h,HMENU(INT_PTR(EditBase+9)),nullptr,nullptr);SendMessageW(eLog,EM_SETLIMITTEXT,200000,0);
        fonts();layout();const BOOL dark=TRUE;if(HMODULE dwm=LoadLibraryW(L"dwmapi.dll"))if(auto f=reinterpret_cast<HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD)>(reinterpret_cast<void*>(GetProcAddress(dwm,"DwmSetWindowAttribute"))))f(h,20,&dark,sizeof dark);
        return 0;}
    case WM_SIZE:layout();return 0;
    case WM_DPICHANGED:{scale=float(HIWORD(w))/96;fonts();auto* r=reinterpret_cast<RECT*>(l);SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);layout();return 0;}
    case WM_GETMINMAXINFO:{RECT r{0,0,int(1020*scale),int(680*scale)};AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW,FALSE,0,UINT(96*scale));reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={r.right-r.left,r.bottom-r.top};return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);if(r.right>0&&r.bottom>0){Bitmap b(r.right,r.bottom,PixelFormat32bppPARGB);{Graphics g(&b);paint(g);}Graphics s(dc);s.DrawImage(&b,0,0,r.right,r.bottom);}EndPaint(h,&ps);return 0;}
    case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:SetTextColor(HDC(w),RGB(226,233,246));SetBkColor(HDC(w),RGB(9,15,32));return LRESULT(fieldBrush);
    case WM_COMMAND:if(HIWORD(w)==EN_CHANGE&&LOWORD(w)>=EditBase+3&&LOWORD(w)<EditBase+7)health=0;return 0;
    case WM_MOUSEMOVE:{const int n=at(l);if(n!=hover){hover=n;redraw();}TRACKMOUSEEVENT t{sizeof t,TME_LEAVE,h,0};TrackMouseEvent(&t);return 0;}
    case WM_MOUSELEAVE:hover=0;redraw();return 0;
    case WM_SETCURSOR:if(LOWORD(l)==HTCLIENT&&HWND(w)==h){SetCursor(LoadCursorW(nullptr,hover?IDC_HAND:IDC_ARROW));return TRUE;}break;
    case WM_LBUTTONDOWN:SetFocus(h);focus=0;down=at(l);SetCapture(h);redraw();return 0;
    case WM_LBUTTONUP:{ReleaseCapture();const int d=down;down=0;redraw();if(d&&d==at(l))act(d);return 0;}
    case MsgOut:{std::unique_ptr<W> s(reinterpret_cast<W*>(l));log(*s);return 0;}
    case MsgOpen:{std::unique_ptr<std::optional<std::vector<rooms::Room>>> v(reinterpret_cast<std::optional<std::vector<rooms::Room>>*>(l));offline=!*v;openRooms=*v?std::move(**v):std::vector<rooms::Room>{};openAt=0;seeking=false;looked=true;redraw();return 0;}
    case MsgRooms:{std::unique_ptr<std::vector<net::Found>> v(reinterpret_cast<std::vector<net::Found>*>(l));found=std::move(*v);seeking=false;sought=true;redraw();return 0;}
    case MsgNote:{std::unique_ptr<W> s(reinterpret_cast<W*>(l));note=*s;redraw();return 0;}
    case MsgUnpack:playing=!w;note=w?L"Unpacking your disc. This happens once and takes a few minutes…":L"The game is opening. You can minimise this window.";redraw();return 0;
    case MsgDone:{std::unique_ptr<Done> d(reinterpret_cast<Done*>(l));busy=playing=false;const bool ok=d->r.started&&!d->r.exit_code;health=ok?(d->unpack?0:2):3;
        if(d->quiet){health=0;if(!d->last.empty())note=d->last;log(note+L"\n");redraw();return 0;}
        note=d->unpack?d->last:ok?(d->dry?L"Everything checks out. You can play.":L"The game closed normally."):(d->dry?L"The check failed: ":L"The game stopped with an error: ")+(d->r.error.empty()?d->last:d->r.error);
        log(note+L"\n");redraw();return 0;}
    case MsgOther:{const Game g=w==3?Game::three:Game::two;PostMessageW(h,MsgOther+1,0,LPARAM(g));return 0;}
    case MsgOther+1:{if(busy){PostMessageW(h,MsgOther+1,0,l);Sleep(10);return 0;}choose(Game(l));note=L"That room plays "+W(info(game).name)+L", so I switched to it.";if(file(read_field(ePath[iso_field()])))run(false);else{note+=L" Choose your ISO to go on.";redraw();}return 0;}
    case MsgNews:newer=std::max(newer,int(w));redraw();return 0;
    case WM_APP+20:act(Play);return 0;
    case WM_CLOSE:if(playing&&!joining&&MessageBoxW(h,L"The game is still open. This launcher holds the connection to your friends: if you close it, they lose you. Close?",L"Sly Co-op",MB_YESNO|MB_ICONQUESTION)!=IDYES)return 0;save();DestroyWindow(h);return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
}
int WINAPI wWinMain(HINSTANCE i,HINSTANCE,PWSTR cmd,int show){
    const W args=cmd;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
    ULONG_PTR token{};GdiplusStartupInput in;if(GdiplusStartup(&token,&in,nullptr)!=Ok)return 1;
    WNDCLASSEXW c{};c.cbSize=sizeof c;c.style=CS_HREDRAW|CS_VREDRAW;c.lpfnWndProc=proc;c.hInstance=i;c.hCursor=LoadCursorW(nullptr,IDC_ARROW);const auto pic=[&](int n){return static_cast<HICON>(LoadImageW(i,MAKEINTRESOURCEW(101),IMAGE_ICON,GetSystemMetrics(n),GetSystemMetrics(n),LR_SHARED));};c.hIcon=pic(SM_CXICON);c.hIconSm=pic(SM_CXSMICON);c.lpszClassName=L"SlyCoopLauncher2";RegisterClassExW(&c);
    const UINT dpi=GetDpiForSystem();RECT r{0,0,MulDiv(1280,int(dpi),96),MulDiv(780,int(dpi),96)};AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW,FALSE,0,dpi);
    HWND h=CreateWindowExW(0,c.lpszClassName,L"Sly Co-op",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,i,nullptr);
    if(!h)return 1;if(args.find(L"--page=host")!=W::npos)go(Page::host);if(args.find(L"--page=join")!=W::npos)go(Page::join);if(args.find(L"--game=3")!=W::npos)game=Game::three;if(args.find(L"--page=options")!=W::npos)go(Page::options);if(args.find(L"--page=settings")!=W::npos)go(Page::settings);
    ShowWindow(h,show);
    if(args.find(L"--quiet")==W::npos)std::thread([h]{if(const int n=news::ask())PostMessageW(h,MsgNews,WPARAM(n),0);}).detach();
    if(const auto q=args.find(L"--newer=");q!=W::npos)newer=_wtoi(args.c_str()+q+8);   // tests
    if(args.find(L"--go")!=W::npos)PostMessageW(h,WM_APP+20,0,0);   // tests: press the big button
    for(MSG m;GetMessageW(&m,nullptr,0,0)>0;){
        if(m.message==WM_KEYDOWN){
            if(m.wParam==VK_TAB){step_focus(GetKeyState(VK_SHIFT)<0);continue;}
            if(m.wParam==VK_RETURN&&own_child(GetFocus())&&GetFocus()!=eLog){if(page==Page::host||page==Page::join)act(Play);continue;}
            if((m.wParam==VK_RETURN||m.wParam==VK_SPACE)&&focus&&GetFocus()==win){act(focus);continue;}
        }
        TranslateMessage(&m);DispatchMessageW(&m);
    }
    GdiplusShutdown(token);CoUninitialize();return 0;
}
