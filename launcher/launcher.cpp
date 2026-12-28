#include "launcher_core.hpp"
#include <shobjidl.h>
#include <commctrl.h>
#include <thread>
#include <array>
#include <memory>
#include <stdexcept>

using namespace slylauncher;
namespace {
constexpr COLORREF bg=RGB(14,22,32),panel=RGB(23,35,48),panel2=RGB(30,46,61),line=RGB(58,78,95),
    teal=RGB(99,230,207),gold=RGB(255,195,98),ink=RGB(234,242,248),muted=RGB(164,184,199),dim=RGB(104,129,148),
    error_col=RGB(255,142,146);
constexpr UINT MsgOutput=WM_APP+10,MsgFinished=WM_APP+11;
enum Id {ModeUi=100,ModeHost,ModeGuest,Room,Address,Port,Lan,Root,Node,Install,Data,BrowseRoot,BrowseNode,BrowseInstall,BrowseData,Verify,Play,Log};
struct Result{ProcessResult p;bool dry;};
HWND hwnd{},room{},address{},port{},lan{},root{},node{},install{},data{},logbox{},verify{},play{};
std::array<HWND,3> modes{};
std::array<HWND,4> browse{};

Role role=Role::ui;bool allowLan=false,busy=false;
W status=L"Ready for a setup check.";COLORREF statusColor=muted;
int dpi=96;HFONT normal{},small{},heading{},title{},bold{};HBRUSH editBrush{};std::size_t logChars=0;
int S(int n){return MulDiv(n,dpi,96);}
RECT R(int x,int y,int w,int h){return {S(x),S(y),S(x+w),S(y+h)};}
void fill(HDC dc,RECT r,COLORREF c){HBRUSH b=CreateSolidBrush(c);FillRect(dc,&r,b);DeleteObject(b);}
HFONT font(int pixels,int weight){return CreateFontW(-S(pixels),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");}
void fonts(){
    for(auto f:{normal,small,heading,title,bold})if(f)DeleteObject(f);
    normal=font(15,FW_NORMAL);small=font(13,FW_NORMAL);heading=font(19,FW_SEMIBOLD);title=font(30,FW_BOLD);bold=font(14,FW_SEMIBOLD);
}
void text(HDC dc,const wchar_t*s,RECT r,HFONT f,COLORREF c,UINT format=DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX){
    auto old=SelectObject(dc,f);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);DrawTextW(dc,s,-1,&r,format);SelectObject(dc,old);
}
void card(HDC dc,RECT r,COLORREF color,COLORREF border,int rad=13){
    HPEN pen=CreatePen(PS_SOLID,S(1),border);HBRUSH b=CreateSolidBrush(color);
    auto p=SelectObject(dc,pen),q=SelectObject(dc,b);RoundRect(dc,r.left,r.top,r.right,r.bottom,S(rad),S(rad));SelectObject(dc,p);SelectObject(dc,q);DeleteObject(pen);DeleteObject(b);
}
HWND edit(Id id,const W& value,bool multiline=false){
    DWORD style=WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_LEFT|ES_AUTOHSCROLL;
    if(multiline)style=WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|WS_HSCROLL|ES_LEFT|ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|ES_AUTOHSCROLL;
    HWND h=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",value.c_str(),style,0,0,60,30,hwnd,reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
    SendMessageW(h,EM_SETLIMITTEXT,multiline?120000:32760,0);
    if(!multiline)SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(S(8),S(8)));
    return h;
}
HWND button(Id id,const wchar_t* name){
    HWND h=CreateWindowExW(0,L"BUTTON",name,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,60,30,hwnd,reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(bold),TRUE);return h;
}
W value(HWND h){int n=GetWindowTextLengthW(h);W s(size_t(n)+1,L'\0');GetWindowTextW(h,s.data(),n+1);s.resize(size_t(n));return s;}
void move(HWND h,int x,int y,int w,int hgt){MoveWindow(h,S(x),S(y),S(std::max(w,1)),S(hgt),TRUE);}
int width_logical(){RECT r{};GetClientRect(hwnd,&r);return MulDiv(r.right,96,dpi);}
int height_logical(){RECT r{};GetClientRect(hwnd,&r);return MulDiv(r.bottom,96,dpi);}
void layout(){
    const int w=width_logical(),h=height_logical(),x=310,avail=w-x-30;
    int modew=(avail-56)/3;
    move(modes[0],x+16,164,modew,39);move(modes[1],x+24+modew,164,modew,39);move(modes[2],x+32+modew*2,164,avail-48-modew*2,39);
    const int roomw=std::max(120,(avail-64)*42/100),ipw=std::max(130,(avail-64)*39/100),portw=avail-64-roomw-ipw;
    move(room,x+16,245,roomw,31);move(address,x+24+roomw,245,ipw,31);move(port,x+32+roomw+ipw,245,portw+16,31);
    move(lan,x+16,288,avail-32,32);
    HWND paths[]{root,node,install,data};for(int i=0;i<4;i++){move(paths[i],x+144,382+i*37,avail-242,29);move(browse[i],w-118,382+i*37,72,29);}
    move(verify,x+16,551,(avail-42)/2,42);move(play,x+26+(avail-42)/2,551,avail-42-(avail-42)/2,42);
    move(logbox,x+16,651,avail-32,std::max(55,h-651-45));
    InvalidateRect(hwnd,nullptr,TRUE);
}
void state(){
    for(auto m:modes){EnableWindow(m,!busy);InvalidateRect(m,nullptr,TRUE);}
    const bool direct=role!=Role::ui&&!busy;
    for(auto h:{room,address,port,lan})EnableWindow(h,direct);
    for(auto h:{root,node,install,data})EnableWindow(h,!busy);
    for(auto h:browse)EnableWindow(h,!busy);
    EnableWindow(play,!busy);EnableWindow(verify,!busy);InvalidateRect(lan,nullptr,TRUE);InvalidateRect(hwnd,nullptr,FALSE);
}
void set_status(W message,COLORREF c=muted){status=std::move(message);statusColor=c;InvalidateRect(hwnd,nullptr,FALSE);}
void append(W s){
    if(s.empty())return;
    W normalized;normalized.reserve(s.size()+8);
    for(size_t i=0;i<s.size();i++){if(s[i]==L'\n'&&(i==0||s[i-1]!=L'\r'))normalized+=L'\r';normalized+=s[i];}
    if(normalized.size()>100000)normalized.erase(0,normalized.size()-100000);
    SendMessageW(logbox,EM_SETREADONLY,FALSE,0);
    if(logChars+normalized.size()>110000){
        int n=GetWindowTextLengthW(logbox);int cut=std::max(0,n-45000);
        SendMessageW(logbox,EM_SETSEL,0,cut);SendMessageW(logbox,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(L""));logChars=size_t(GetWindowTextLengthW(logbox));
    }
    const int end=GetWindowTextLengthW(logbox);
    SendMessageW(logbox,EM_SETSEL,end,end);
    SendMessageW(logbox,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(normalized.c_str()));
    SendMessageW(logbox,EM_SETREADONLY,TRUE,0);
    SendMessageW(logbox,EM_SCROLLCARET,0,0);logChars=size_t(GetWindowTextLengthW(logbox));
}
void clear_log(){SetWindowTextW(logbox,L"");logChars=0;}
void choose(HWND control,bool folder){
    IFileDialog* dialog=nullptr;
    auto hr=CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog));
    if(FAILED(hr)||!dialog){set_status(L"Windows file picker could not open.",error_col);return;}
    DWORD flags{};dialog->GetOptions(&flags);dialog->SetOptions(flags|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|(folder?FOS_PICKFOLDERS:FOS_FILEMUSTEXIST));
    if(!folder){COMDLG_FILTERSPEC spec{L"Node.js executable",L"node.exe"};dialog->SetFileTypes(1,&spec);}
    fs::path start(value(control));if(!folder)start=start.parent_path();
    IShellItem* item=nullptr;if(dir(start)&&SUCCEEDED(SHCreateItemFromParsingName(start.c_str(),nullptr,IID_PPV_ARGS(&item)))){dialog->SetFolder(item);item->Release();}
    hr=dialog->Show(hwnd);
    if(SUCCEEDED(hr)){IShellItem* chosen=nullptr;if(SUCCEEDED(dialog->GetResult(&chosen))&&chosen){PWSTR p=nullptr;if(SUCCEEDED(chosen->GetDisplayName(SIGDN_FILESYSPATH,&p))&&p){SetWindowTextW(control,p);CoTaskMemFree(p);}chosen->Release();}}
    dialog->Release();
}
Settings settings(){Settings c;c.role=role;c.room=value(room);c.address=value(address);c.port=value(port);c.lan=allowLan;c.root=value(root);c.node=value(node);c.install=value(install);c.data=value(data);return c;}
void post_line(HWND window,W s){
    auto p=std::make_unique<W>(std::move(s));
    if(PostMessageW(window,MsgOutput,0,reinterpret_cast<LPARAM>(p.get())))p.release();
}
void start(bool dry){
    if(busy)return;
    const auto c=settings();PlanResult checked;
    try{checked=make_plan(c,dry);}catch(...){set_status(L"Invalid or unsupported path.",error_col);return;}
    clear_log();
    if(!checked.plan){append(L"SETUP ERROR\r\n"+checked.error+L"\r\n");set_status(checked.error,error_col);return;}
    auto plan=std::move(*checked.plan);busy=true;state();
    set_status(dry?L"Checking the installed build and official game files...":L"Opening Sly 2 through the validated launcher...",teal);
    append(dry?L"DRY RUN — no game or profile will be created.\r\n":L"Starting isolated co-op profile. Keep this launcher open while playing.\r\n");
    append(L"Mode: "+role_name(c.role)+L"\r\n");
    if(c.role!=Role::ui)append(L"Room: "+c.room+L" | "+c.address+L":"+c.port+L"\r\n");
    try{
        std::thread([plan=std::move(plan),window=hwnd,dry]{
            auto result=std::make_unique<Result>();result->dry=dry;
            std::string pending;
            try{
                result->p=run_plan(plan,[&](const std::string& chunk){
                    pending+=chunk;
                    auto last=pending.find_last_of('\n');
                    if(last!=std::string::npos){post_line(window,utf8(pending.substr(0,last+1)));pending.erase(0,last+1);}
                    else if(pending.size()>8192){post_line(window,utf8(pending));pending.clear();}
                });
                if(!pending.empty())post_line(window,utf8(pending)+L"\r\n");
            }catch(...){result->p={false,1,L"Could not run validated child process."};}
            if(PostMessageW(window,MsgFinished,0,reinterpret_cast<LPARAM>(result.get())))result.release();
        }).detach();
    }catch(...){busy=false;state();set_status(L"Could not start worker.",error_col);}
}
void paint(){
    PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);
    RECT cr{};GetClientRect(hwnd,&cr);const int w=width_logical(),h=height_logical();
    HDC mem=CreateCompatibleDC(dc);HBITMAP b=CreateCompatibleBitmap(dc,cr.right,cr.bottom);auto old=SelectObject(mem,b);
    fill(mem,cr,bg);
    const int x=310,avail=w-x-30;
    card(mem,R(25,24,49,49),panel2,gold,12);
    text(mem,L"S",R(25,24,49,49),title,gold,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    text(mem,L"SLY CO-OP",R(89,20,400,40),title,ink);
    text(mem,L"NATIVE MULTIPLAYER HUB  /  WINDOWS",R(90,60,600,24),small,muted);
    card(mem,R(w-208,30,178,38),panel,teal,15);text(mem,L"R13b  |  SLY 2",R(w-208,30,178,38),bold,teal,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    fill(mem,R(26,93,w-52,1),line);
    text(mem,L"YOUR GAMES",R(26,109,250,24),bold,muted);
    // Original abstract card decoration, no copied franchise assets.
    card(mem,R(25,141,266,155),panel,teal,13);
    fill(mem,R(25,158,4,117),teal);
    text(mem,L"02",R(213,150,60,48),title,dim,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    text(mem,L"SLY 2",R(42,160,169,32),heading,ink);
    text(mem,L"Band of Thieves",R(42,197,225,22),normal,muted);
    text(mem,L"SafeHouse v0.5.469",R(42,223,225,21),small,muted);
    card(mem,R(42,254,182,26),RGB(20,62,61),RGB(39,112,107),12);
    text(mem,L"AVAILABLE  /  EXPERIMENTAL",R(42,254,182,26),small,teal,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    card(mem,R(25,311,266,150),panel,line,13);
    text(mem,L"03",R(213,320,60,48),title,dim,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    text(mem,L"SLY 3",R(42,331,169,32),heading,muted);
    text(mem,L"Honor Among Thieves",R(42,367,225,22),normal,muted);
    text(mem,L"Co-op coming later",R(42,393,225,21),small,dim);
    card(mem,R(42,423,164,26),bg,line,12);text(mem,L"NOT AVAILABLE",R(42,423,164,26),small,muted,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    card(mem,R(25,478,266,120),panel,line,13);
    text(mem,L"PLAY TOGETHER",R(42,489,230,24),bold,gold);
    text(mem,L"F4 opens the room menu. Host and guest need matching versions and room details.",R(42,518,225,63),small,muted,DT_LEFT|DT_WORDBREAK|DT_NOPREFIX);
    card(mem,R(25,614,266,106),panel,line,13);
    text(mem,L"PRIVATE NETWORK",R(42,625,230,24),bold,teal);
    text(mem,L"Localhost by default. LAN requires a trusted private address and explicit opt-in.",R(42,655,225,53),small,muted,DT_LEFT|DT_WORDBREAK|DT_NOPREFIX);
    card(mem,R(x,112,avail,222),panel,line,13);
    text(mem,L"01  /  SESSION",R(x+16,122,avail-32,28),heading,ink);
    const int roomw=std::max(120,(avail-64)*42/100),ipw=std::max(130,(avail-64)*39/100);
    const COLORREF fc=role==Role::ui?dim:muted;
    text(mem,L"Room code",R(x+16,221,roomw,22),small,fc);
    text(mem,L"Host / bind IPv4",R(x+24+roomw,221,ipw,22),small,fc);
    text(mem,L"Port",R(x+32+roomw+ipw,221,105,22),small,fc);
    card(mem,R(x,347,avail,187),panel,line,13);
    text(mem,L"02  /  INSTALLATION",R(x+16,353,avail-32,27),heading,ink);
    const wchar_t* labels[]{L"Co-op project",L"Node.js",L"SafeHouse root",L"Sly 2 data"};
    for(int i=0;i<4;i++)text(mem,labels[i],R(x+16,382+i*37,126,29),small,muted);
    text(mem,L"03  /  PLAY",R(x+16,534,avail-32,18),small,muted);
    card(mem,R(x,608,avail,std::max(115,h-608-18)),panel,line,13);
    text(mem,L"Activity & diagnostics",R(x+16,615,avail-32,27),heading,ink);
    text(mem,status.c_str(),R(x+16,h-39,avail-32,22),small,statusColor,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    BitBlt(dc,0,0,cr.right,cr.bottom,mem,0,0,SRCCOPY);SelectObject(mem,old);DeleteObject(b);DeleteDC(mem);EndPaint(hwnd,&ps);
}
bool owner_draw(const DRAWITEMSTRUCT& d){
    if(d.CtlType!=ODT_BUTTON)return false;
    const auto id=static_cast<int>(d.CtlID);const auto r=d.rcItem;const bool disabled=d.itemState&ODS_DISABLED,down=d.itemState&ODS_SELECTED;
    COLORREF back=panel2,fore=ink,border=line;
    bool selected=(id==ModeUi&&role==Role::ui)||(id==ModeHost&&role==Role::host)||(id==ModeGuest&&role==Role::guest);
    if(selected){back=RGB(23,69,69);fore=teal;border=teal;}
    if(id==Play){back=gold;fore=bg;border=gold;}
    if(id==Verify){back=RGB(24,64,65);fore=teal;border=teal;}
    if(id==Lan){back=panel;fore=allowLan?teal:muted;border=allowLan?teal:line;}
    if(disabled){back=RGB(23,33,45);fore=dim;border=line;}else if(down){back=RGB(36,78,87);fore=ink;}
    card(d.hDC,r,back,border,9);
    W val=value(d.hwndItem);
    if(id==Lan)val=(allowLan?L"  [ON]   ":L"  [OFF]   ")+W(L"Trusted private LAN  •  explicit opt-in");
    RECT tr=r;if(id==Lan)tr.left+=S(8);
    text(d.hDC,val.c_str(),tr,bold,fore,(id==Lan?DT_LEFT:DT_CENTER)|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    if((d.itemState&ODS_FOCUS)&&!disabled){RECT f=r;InflateRect(&f,-S(4),-S(4));DrawFocusRect(d.hDC,&f);}
    return true;
}
void create_controls(){
    fonts();editBrush=CreateSolidBrush(RGB(16,26,37));auto s=discover();
    modes={button(ModeUi,L"In-game F4"),button(ModeHost,L"Host a room"),button(ModeGuest,L"Join a room")};
    room=edit(Room,s.room);address=edit(Address,s.address);port=edit(Port,s.port);lan=button(Lan,L"Trusted private LAN");
    root=edit(Root,s.root.native());node=edit(Node,s.node.native());install=edit(Install,s.install.native());data=edit(Data,s.data.native());
    browse={button(BrowseRoot,L"Browse"),button(BrowseNode,L"Browse"),button(BrowseInstall,L"Browse"),button(BrowseData,L"Browse")};
    verify=button(Verify,L"Check setup  /  dry run");play=button(Play,L"Launch Sly 2  >");logbox=edit(Log,L"",true);
    append(L"Select Sly 2 mode. Check setup verifies the current candidate hash and official game installation without launching or creating a profile.\r\n");
    append(L"No changes to firewall/router or user saves. Sly 3 is not implemented.\r\n");
    state();layout();
}
LRESULT CALLBACK Wnd(HWND w,UINT m,WPARAM wp,LPARAM lp){
    switch(m){
    case WM_CREATE:hwnd=w;dpi=int(GetDpiForWindow(w));if(!dpi)dpi=96;create_controls();return 0;
    case WM_SIZE:if(logbox&&wp!=SIZE_MINIMIZED)layout();return 0;
    case WM_GETMINMAXINFO:{auto* i=reinterpret_cast<MINMAXINFO*>(lp);i->ptMinTrackSize={S(1010),S(810)};return 0;}
    case WM_DPICHANGED:{dpi=HIWORD(wp);fonts();const auto r=reinterpret_cast<RECT*>(lp);SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        EnumChildWindows(w,[](HWND h,LPARAM)->BOOL{SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);return TRUE;},0);layout();return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:paint();return 0;
    case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:{HDC dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,ink);SetBkColor(dc,RGB(16,26,37));return reinterpret_cast<LRESULT>(editBrush);}
    case WM_DRAWITEM:if(owner_draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)))return TRUE;break;
    case WM_COMMAND:if(HIWORD(wp)==BN_CLICKED&&!busy){
        switch(LOWORD(wp)){
        case ModeUi:role=Role::ui;state();return 0;
        case ModeHost:role=Role::host;state();return 0;
        case ModeGuest:role=Role::guest;state();return 0;
        case Lan:allowLan=!allowLan;state();return 0;
        case BrowseRoot:choose(root,true);return 0;case BrowseNode:choose(node,false);return 0;
        case BrowseInstall:choose(install,true);return 0;case BrowseData:choose(data,true);return 0;
        case Verify:start(true);return 0;case Play:start(false);return 0;
        }}break;
    case MsgOutput:{std::unique_ptr<W> s(reinterpret_cast<W*>(lp));if(s)append(*s);return 0;}
    case MsgFinished:{std::unique_ptr<Result> r(reinterpret_cast<Result*>(lp));busy=false;state();
        if(r){auto& p=r->p;W msg;
            if(!p.started)msg=L"Could not start Node.js: "+p.error;
            else if(p.exit_code!=0)msg=L"Launcher exited with status "+std::to_wstring(p.exit_code)+L". See diagnostics.";
            else if(!p.error.empty())msg=L"Process ended; output warning: "+p.error;
            else msg=r->dry?L"Setup check passed. Ready to launch Sly 2.":L"Game closed successfully.";
            append(L"\r\n"+msg+L"\r\n");set_status(msg,p.started&&p.exit_code==0&&p.error.empty()?teal:error_col);
        }return 0;}
    case WM_CLOSE:if(busy){MessageBoxW(w,L"The launcher is monitoring a running setup/game process. Minimize this window or close the game first. Nothing will be terminated.",L"Sly Co-op",MB_OK|MB_ICONINFORMATION);ShowWindow(w,SW_MINIMIZE);return 0;}DestroyWindow(w);return 0;
    case WM_DESTROY:if(editBrush)DeleteObject(editBrush);for(auto f:{normal,small,heading,title,bold})if(f)DeleteObject(f);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(w,m,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int show){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_STANDARD_CLASSES};InitCommonControlsEx(&ic);
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=Wnd;wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));if(!wc.hIcon)wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);wc.hIconSm=wc.hIcon;
    wc.lpszClassName=L"SlyCoopNativeLauncher";
    if(!RegisterClassExW(&wc)){if(SUCCEEDED(com))CoUninitialize();return 1;}
    const UINT sd=GetDpiForSystem();RECT initial{0,0,MulDiv(1080,sd,96),MulDiv(767,sd,96)};
    AdjustWindowRectExForDpi(&initial,WS_OVERLAPPEDWINDOW,FALSE,0,sd);
    auto w=CreateWindowExW(0,wc.lpszClassName,L"Sly Co-op  |  Native Launcher",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,
        initial.right-initial.left,initial.bottom-initial.top,nullptr,nullptr,instance,nullptr);
    if(!w){if(SUCCEEDED(com))CoUninitialize();return 2;}ShowWindow(w,show);UpdateWindow(w);MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){if(!IsDialogMessageW(w,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    if(SUCCEEDED(com))CoUninitialize();return int(msg.wParam);
}

