#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace slylauncher {
namespace fs = std::filesystem;
using W = std::wstring;
enum class Role { ui, host, guest };
enum class IP { invalid, loopback, private_lan };
inline W lower(W s){for(auto&c:s)c=std::towlower(c);return s;}
inline bool ascii_num(wchar_t c){return c>=L'0'&&c<=L'9';}
inline bool ascii_room(wchar_t c){return ascii_num(c)||(c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||c==L'-';}
inline bool valid_room(const W& s){return s.size()>=4&&s.size()<=28&&std::all_of(s.begin(),s.end(),ascii_room);}
inline std::optional<unsigned> port_number(const W& s){
    if(s.empty()||s.size()>5||!std::all_of(s.begin(),s.end(),ascii_num))return {};
    unsigned p=0;for(auto c:s)p=p*10+unsigned(c-L'0');
    if(!p||p>65535||p==42642)return {};return p;
}
inline IP ip_kind(const W& s){
    unsigned v[4]{};size_t i=0;
    for(unsigned part=0;part<4;++part){
        const auto start=i;while(i<s.size()&&ascii_num(s[i]))++i;
        const auto n=i-start;if(n==0||n>3||(n>1&&s[start]==L'0'))return IP::invalid;
        unsigned p=0;for(size_t j=start;j<i;++j)p=p*10+unsigned(s[j]-L'0');
        if(p>255)return IP::invalid;v[part]=p;
        if(part<3){if(i>=s.size()||s[i++]!=L'.')return IP::invalid;}else if(i!=s.size())return IP::invalid;
    }
    if(s==L"127.0.0.1")return IP::loopback;
    if(v[3]==0||v[3]==255)return IP::invalid;
    if(v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168))return IP::private_lan;
    return IP::invalid;
}
inline W quote(const W& x){
    // Always quote using Windows CRT/CommandLineToArgvW-compatible escaping.
    W r=L"\"";size_t slashes=0;
    for(auto c:x){
        if(c==L'\\'){++slashes;continue;}
        if(c==L'"'){r.append(slashes*2+1,L'\\');r+=L'"';}
        else {r.append(slashes,L'\\');r+=c;}
        slashes=0;
    }
    r.append(slashes*2,L'\\');r+=L'"';return r;
}
inline W command_line(const std::vector<W>& args){
    W result;for(const auto&a:args){if(!result.empty())result+=L' ';result+=quote(a);}return result;
}
inline W env(const wchar_t* name){
    DWORD n=GetEnvironmentVariableW(name,nullptr,0);if(!n||n>32767)return {};
    W s(n,L'\0');DWORD m=GetEnvironmentVariableW(name,s.data(),n);if(!m||m>=n)return {};
    s.resize(m);return s;
}
inline fs::path known(REFKNOWNFOLDERID id){
    PWSTR p=nullptr;auto hr=SHGetKnownFolderPath(id,KF_FLAG_DONT_VERIFY,nullptr,&p);
    fs::path out;if(SUCCEEDED(hr)&&p)out=p;if(p)CoTaskMemFree(p);return out;
}
inline fs::path executable(){
    W s(32768,L'\0');DWORD n=GetModuleFileNameW(nullptr,s.data(),static_cast<DWORD>(s.size()));
    if(!n||n>=s.size())return {};s.resize(n);return fs::path(s);
}
inline bool local_abs(const fs::path& p){
    const W s=p.native();if(s.size()<3||!((s[0]>=L'a'&&s[0]<=L'z')||(s[0]>=L'A'&&s[0]<=L'Z'))||s[1]!=L':'||(s[2]!=L'\\'&&s[2]!=L'/'))return false;
    return std::none_of(s.begin(),s.end(),[](wchar_t c){return c<32||c==L'"';});
}
inline bool file(const fs::path& p){std::error_code e;return !p.empty()&&fs::is_regular_file(p,e)&&!e;}
inline bool dir(const fs::path& p){std::error_code e;return !p.empty()&&fs::is_directory(p,e)&&!e;}
inline std::optional<fs::path> canonical(const fs::path& p,bool is_dir){
    if(!local_abs(p)||(is_dir?!dir(p):!file(p)))return {};
    std::error_code e;auto c=fs::canonical(p,e);
    if(e||!local_abs(c))return {}; // Never auto-run on UNC or device paths.
    return c;
}
inline fs::path script_for(const fs::path& r){return r/L"tools"/L"r11-unified-v05469"/L"launch-r11.mjs";}
inline bool root_ok(const fs::path& r){return !r.empty()&&local_abs(r)&&file(script_for(r))&&dir(r/L"dist");}
inline fs::path find_root(fs::path start){
    for(int i=0;i<8&&!start.empty();i++){
        if(root_ok(start))return start;
        auto parent=start.parent_path();if(parent==start)break;start=parent;
    }
    auto d=known(FOLDERID_Desktop);auto r=d/L"Sly 2 Co-op Mod";if(root_ok(r))return r;
    return {};
}
inline bool node_ok(const fs::path& p){return !p.empty()&&local_abs(p)&&lower(p.filename().native())==L"node.exe"&&file(p);}
inline fs::path find_node(){
    for(const auto& p:{known(FOLDERID_ProgramFiles)/L"nodejs"/L"node.exe",known(FOLDERID_LocalAppData)/L"Programs"/L"nodejs"/L"node.exe"})
        if(node_ok(p))return p;
    W paths=env(L"PATH");size_t j=0;
    while(j<=paths.size()){auto k=paths.find(L';',j);if(k==W::npos)k=paths.size();W part=paths.substr(j,k-j);
        if(part.size()>1&&part.front()==L'"'&&part.back()==L'"')part=part.substr(1,part.size()-2);
        fs::path p(part);if(local_abs(p)&&node_ok(p/L"node.exe"))return p/L"node.exe";
        if(k==paths.size())break;j=k+1;
    }
    return {};
}
inline bool install_ok(const fs::path& r){
    if(!local_abs(r))return false;
    const auto b=r/L"bin";
    for(auto n:{L"Sly2-Release.exe",L"SDL2.dll",L"avcodec-61.dll",L"avutil-59.dll",L"swscale-8.dll",L"libc++.dll",L"libunwind.dll",L"libwinpthread-1.dll"})if(!file(b/n))return false;
    return true; // Exact installed version and game hash checked by authoritative script.
}
inline bool data_ok(const fs::path& p){return local_abs(p)&&dir(p/L"Worlds");}
inline W role_name(Role r){switch(r){case Role::host:return L"host";case Role::guest:return L"guest";default:return L"ui";}}
struct Settings{
    Role role=Role::ui;W room=L"PARIS-R11",address=L"127.0.0.1",port=L"42950";bool lan=false;
    fs::path root,node,install,data;
};
inline Settings discover(){
    Settings c;c.root=find_root(executable().parent_path());c.node=find_node();
    auto a=known(FOLDERID_LocalAppData);if(!a.empty()){c.install=a/L"Programs"/L"SafeHouse";c.data=a/L"SafeHouse"/L"installations"/L"sly2";}
    return c;
}
struct LaunchPlan{fs::path application;std::vector<W> arguments;bool dry{};};
struct PlanResult{std::optional<LaunchPlan> plan;W error;};
inline PlanResult make_plan(const Settings& s,bool dry){
    auto fail=[](const W& e)->PlanResult{return {{},e};};
    if(s.role!=Role::ui&&s.role!=Role::host&&s.role!=Role::guest)return fail(L"Unsupported mode.");
    const auto root=canonical(s.root,true),node=canonical(s.node,false),install=canonical(s.install,true),data=canonical(s.data,true);
    if(!root||!root_ok(*root))return fail(L"Choose the local Sly 2 Co-op Mod folder (tools/r11-unified-v05469/launch-r11.mjs and dist).");
    if(!node||!node_ok(*node))return fail(L"Choose a local node.exe installation.");
    if(!install||!install_ok(*install))return fail(L"Choose the SafeHouse installation root containing bin and its required DLLs.");
    if(!data||!data_ok(*data))return fail(L"Choose the installed Sly 2 data folder containing Worlds.");
    auto script=canonical(script_for(*root),false);
    if(!script)return fail(L"Launcher script path is not a local file.");
    // Ensure symlink/junction doesn't substitute a script outside the selected root.
    W prefix=lower(root->native());if(prefix.back()!=L'\\')prefix+=L'\\';
    W script_path=lower(script->native());
    if(!script_path.starts_with(prefix))return fail(L"Launcher script redirects outside selected project.");
    LaunchPlan p{*node,{node->native(),script->native(),L"--role",role_name(s.role),L"--install-root",install->native(),L"--data-dir",data->native()},dry};
    if(s.role!=Role::ui){
        if(!valid_room(s.room))return fail(L"Room code must be 4-28 letters, digits or hyphens.");
        auto port=port_number(s.port);if(!port)return fail(L"Port must be 1-65535; 42642 is reserved.");
        const auto ip=ip_kind(s.address);
        if(ip==IP::invalid)return fail(L"Only 127.0.0.1 or a specific canonical RFC1918 private IPv4 address is allowed.");
        if(ip==IP::private_lan&&!s.lan)return fail(L"Explicitly enable trusted private LAN to use this address.");
        p.arguments.insert(p.arguments.end(),{L"--room",s.room,L"--address",s.address,L"--port",std::to_wstring(*port)});
        if(ip==IP::private_lan)p.arguments.push_back(L"--private-lan");
    }
    // UI mode deliberately ignores stale Host/Guest fields. F4 configures room in-game.
    if(dry)p.arguments.push_back(L"--dry-run");
    if(command_line(p.arguments).size()>=32767)return fail(L"Paths are too long for Windows process arguments.");
    return {std::move(p),{}};
}

inline W win_error(DWORD error){
    wchar_t* p=nullptr;DWORD len=FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,error,0,reinterpret_cast<wchar_t*>(&p),0,nullptr);
    W s=len&&p?W(p,len):L"Windows error "+std::to_wstring(error);
    if(p)LocalFree(p);while(!s.empty()&&(s.back()==L'\r'||s.back()==L'\n'||s.back()==L' '))s.pop_back();return s;
}
struct Handle{
    HANDLE v=nullptr;Handle()=default;explicit Handle(HANDLE h):v(h){}~Handle(){close();}
    Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
    void close(){if(v&&v!=INVALID_HANDLE_VALUE)CloseHandle(v);v=nullptr;}
    bool ok()const{return v&&v!=INVALID_HANDLE_VALUE;}
};
inline std::vector<wchar_t> clean_environment(){
    // Avoid ambient Node injection or stale co-op/QA options before script verifies.
    std::vector<W> values;LPWCH envs=GetEnvironmentStringsW();
    W path=env(L"PATH");
    if(envs){
        for(const wchar_t*p=envs;*p;p+=std::wcslen(p)+1){
            W s=p;size_t eq=s.find(L'=',s.starts_with(L"=")?1:0);if(eq==W::npos)continue;
            W key=lower(s.substr(0,eq));
            if(key==L"path"||key==L"node_options"||key==L"node_path"||key.starts_with(L"s2coop_")||key.starts_with(L"sly2n_"))continue;
            values.push_back(std::move(s));
        }FreeEnvironmentStringsW(envs);
    }
    wchar_t system[MAX_PATH]{},win[MAX_PATH]{};
    GetSystemDirectoryW(system,MAX_PATH);GetWindowsDirectoryW(win,MAX_PATH);
    values.push_back(L"PATH="+W(system)+L";"+W(system)+L"\\WindowsPowerShell\\v1.0;"+W(win)+L";"+path);
    std::sort(values.begin(),values.end(),[](const W&a,const W&b){return _wcsicmp(a.c_str(),b.c_str())<0;});
    std::vector<wchar_t> block;for(const auto&s:values){block.insert(block.end(),s.begin(),s.end());block.push_back(L'\0');}block.push_back(L'\0');return block;
}
using Output=std::function<void(const std::string&)>;
struct ProcessResult{bool started{};DWORD exit_code=1;W error;};
inline ProcessResult run_plan(const LaunchPlan& p,const Output& out){
    HANDLE rd=nullptr,wr=nullptr;SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    if(!CreatePipe(&rd,&wr,&sa,0))return {false,1,win_error(GetLastError())};
    Handle reader(rd),writer(wr);if(!SetHandleInformation(reader.v,HANDLE_FLAG_INHERIT,0))return {false,1,win_error(GetLastError())};
    Handle input(CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!input.ok())return {false,1,win_error(GetLastError())};
    SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);
    std::vector<unsigned char> bytes(size);auto* attrs=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(bytes.data());
    if(!size||!InitializeProcThreadAttributeList(attrs,1,0,&size))return {false,1,win_error(GetLastError())};
    struct AttrCleanup{LPPROC_THREAD_ATTRIBUTE_LIST p;~AttrCleanup(){DeleteProcThreadAttributeList(p);}} cleanup{attrs};
    HANDLE allowed[]{writer.v,input.v};
    if(!UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,allowed,sizeof(allowed),nullptr,nullptr))return {false,1,win_error(GetLastError())};
    STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    si.StartupInfo.hStdOutput=writer.v;si.StartupInfo.hStdError=writer.v;si.StartupInfo.hStdInput=input.v;si.lpAttributeList=attrs;
    auto args=command_line(p.arguments);std::vector<wchar_t> cmd(args.begin(),args.end());cmd.push_back(0);
    auto block=clean_environment();wchar_t sys[MAX_PATH]{};GetSystemDirectoryW(sys,MAX_PATH);
    PROCESS_INFORMATION pi{};
    // Explicit executable + argv quoting + no shell; system cwd (no project exe shadowing).
    if(!CreateProcessW(p.application.c_str(),cmd.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT|CREATE_UNICODE_ENVIRONMENT|CREATE_NO_WINDOW,
       block.data(),sys,&si.StartupInfo,&pi))return {false,1,win_error(GetLastError())};
    Handle process(pi.hProcess),thread(pi.hThread);writer.close();input.close();
    char data[4096];DWORD used=0;bool read_err=false;DWORD err=0;
    while(ReadFile(reader.v,data,sizeof(data),&used,nullptr)&&used){if(out)out(std::string(data,used));}
    err=GetLastError();if(err!=ERROR_BROKEN_PIPE&&err!=ERROR_SUCCESS)read_err=true;
    if(WaitForSingleObject(process.v,INFINITE)!=WAIT_OBJECT_0)return {true,1,win_error(GetLastError())};
    DWORD code=1;if(!GetExitCodeProcess(process.v,&code))return {true,1,win_error(GetLastError())};
    return {true,code,read_err?win_error(err):W{}};
}
inline W utf8(const std::string&s){
    if(s.empty())return {};int n=MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(n<=0)return L"[Unreadable process output]";
    W o(static_cast<size_t>(n),0);MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),o.data(),n);return o;
}
}

