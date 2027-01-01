// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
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
#include <bcrypt.h>
#include <fstream>
#include <map>
#include <algorithm>
#include <cwctype>
#include <cstring>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace slylauncher {
namespace fs = std::filesystem;
using W = std::wstring;
enum class Role { ui, host, guest };
enum class IP { invalid, loopback, private_lan, internet };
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
    // The same rules as the games (coop-shared/net_guard.hpp); 100.64/10 is what private networks such as Tailscale use.
    if(v[0]==0||v[0]==127||v[0]>=224||v[3]==0||v[3]==255||(v[0]==169&&v[1]==254))return IP::invalid;
    if(v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168)||(v[0]==100&&v[1]>=64&&v[1]<=127)||v[0]==25||v[0]==26)return IP::private_lan;   // 25, 26: private networks some programs make
    return IP::internet;
}
// "name.ply.gg:12345" or "81.2.3.4:12345": the address, and the port when one is written along.
struct Where{W host;std::optional<W> port;};
inline Where where(const W& s){const auto c=s.find(L':');if(c==W::npos||s.find(L':',c+1)!=W::npos)return {s,{}};return {s.substr(0,c),s.substr(c+1)};}
inline bool host_name(const W& s){   // a.b with letters somewhere: what tunnels such as playit.gg hand out
    if(s.size()<4||s.size()>253||s.find(L'.')==W::npos||s.front()==L'.'||s.back()==L'.'||s.find(L"..")!=W::npos||s.front()==L'-')return false;
    bool letter=false;for(wchar_t c:s){const bool a=(c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z');letter|=a;if(!a&&!ascii_num(c)&&c!=L'-'&&c!=L'.')return false;}return letter;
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
#ifndef GAME2_SHA256
#define GAME2_SHA256 ""
#endif
#ifndef GAME3_SHA256
#define GAME3_SHA256 ""
#endif
enum class Game{two=2,three=3};
struct GameInfo{const wchar_t* name;const wchar_t* title;const wchar_t* exe;const wchar_t* dev;const wchar_t* id;const wchar_t* profile;const char* boot;const wchar_t* disc;const char* sha;const wchar_t* room;};
inline const GameInfo& info(Game g){
    static const GameInfo two{L"Sly 2",L"Sly 2: Band of Thieves",L"Sly2-Release.exe",L"dist/sly2-r34",L"sly2",L"coop","SCES_525.29",L"SCES-52529",GAME2_SHA256,L""};
    static const GameInfo three{L"Sly 3",L"Sly 3: Honour Among Thieves",L"Sly3-Release.exe",L"dist/sly3-r34",L"sly3",L"sly3","SCES_534.09",L"SCES-53409",GAME3_SHA256,L"S3-"};
    return g==Game::three?three:two;
}
// The game beside the launcher ("game"), or in the project this was built from ("dist").
inline fs::path game_in(const fs::path& r,Game g){for(const fs::path& n:{fs::path(L"game"),fs::path(info(g).dev)})if(file(r/n/info(g).exe))return r/n/info(g).exe;return {};}
inline bool root_ok(const fs::path& r){return !r.empty()&&local_abs(r)&&(!game_in(r,Game::two).empty()||!game_in(r,Game::three).empty());}
inline fs::path find_root(fs::path start){
    for(int i=0;i<8&&!start.empty();i++){
        if(root_ok(start))return start;
        auto parent=start.parent_path();if(parent==start)break;start=parent;
    }
    return {};
}
inline bool install_ok(const fs::path& r){
    if(!local_abs(r))return false;
    const auto b=r/L"bin";
    for(auto n:{L"SDL2.dll",L"avcodec-61.dll",L"avutil-59.dll",L"swscale-8.dll",L"libc++.dll",L"libunwind.dll",L"libwinpthread-1.dll"})if(!file(b/n))return false;
    return true;
}
inline bool data_ok(const fs::path& p){return local_abs(p)&&dir(p/L"Worlds");}
// What the games' font can draw, 16 letters at most.
inline W player_name(const W& in){
    W v(in.size()*3+1,0),o;const int n=FoldStringW(MAP_COMPOSITE,in.c_str(),int(in.size()),v.data(),int(v.size()));v.resize(std::size_t(std::max(n,0)));   // a letter without its accent
    for(wchar_t c:v)if(c>=32&&c<127&&o.size()<16&&!(o.empty()&&c==L' '))o+=c;while(!o.empty()&&o.back()==L' ')o.pop_back();while(!o.empty()&&o.front()==L' ')o.erase(0,1);return o;}
inline W role_name(Role r){switch(r){case Role::host:return L"host";case Role::guest:return L"guest";default:return L"ui";}}
// Co-op's own progress: one for the missions and one for free roam (Sly 3's free roam starts complete and keeps nothing).
inline W progress_kind(Game g,bool missions){(void)g;return missions?L"missions":L"free";}
inline bool has_progress(const fs::path& root,Game g,bool missions){const W k=progress_kind(g,missions);return !k.empty()&&file(root/L"local"/L"profiles"/info(g).profile/L"Saves"/(L"coop-"+k));}
struct Settings{
    Game game=Game::two;Role role=Role::ui;W room=L"PARIS-R11",address=L"127.0.0.1",port=L"42950";W name;bool lan=false,missions=false,internet=false;
    fs::path iso,root,install;
    bool fresh=false;   // start over instead of going on from the kept progress
};
inline W reg(HKEY k,const wchar_t* path,const wchar_t* name){
    wchar_t b[1024]{};DWORD n=sizeof b-sizeof(wchar_t);
    return RegGetValueW(k,path,name,RRF_RT_REG_SZ,nullptr,b,&n)==ERROR_SUCCESS?W(b):W();
}
// Where SafeHouse says it is, then its usual place. A portable copy keeps its data in its own folder.
inline fs::path find_install(){
    const wchar_t* key=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\SafeHouse";
    for(HKEY k:{HKEY_CURRENT_USER,HKEY_LOCAL_MACHINE})if(const fs::path p=reg(k,key,L"InstallLocation");install_ok(p))return p;
    return known(FOLDERID_LocalAppData)/L"Programs"/L"SafeHouse";
}
inline fs::path safehouse_files(const fs::path& install){return file(install/L"portable.txt")?install/L"data":file(install/L"bin"/L"portable.txt")?install/L"bin"/L"data":known(FOLDERID_LocalAppData)/L"SafeHouse";}
// Our own unpacked copy of a disc, for a game that is not installed in SafeHouse.
inline fs::path own_data(const fs::path& root,Game g){return root/L"local"/L"games"/info(g).id;}
inline fs::path data_for(const fs::path& install,const fs::path& root,Game g){
    const auto a=safehouse_files(install)/L"installations"/info(g).id;return !data_ok(a)&&data_ok(own_data(root,g))?own_data(root,g):a;
}
inline Settings discover(Game g=Game::two){Settings c;c.game=g;c.root=find_root(executable().parent_path());c.install=find_install();return c;}
inline std::string sha256(const fs::path& p){
    std::ifstream f(p,std::ios::binary);BCRYPT_ALG_HANDLE a{};BCRYPT_HASH_HANDLE h{};std::string out;
    if(!f||BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
    if(BCryptCreateHash(a,&h,nullptr,0,nullptr,0,0)>=0){
        std::vector<char> b(1<<20);bool ok=true;while(ok&&(f.read(b.data(),std::streamsize(b.size())),f.gcount()>0))ok=BCryptHashData(h,reinterpret_cast<PUCHAR>(b.data()),ULONG(f.gcount()),0)>=0;
        unsigned char d[32]{};if(ok&&f.eof()&&BCryptFinishHash(h,d,32,0)>=0)for(auto c:d){out+="0123456789abcdef"[c>>4];out+="0123456789abcdef"[c&15];}
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(a,0);return out;
}
inline W product_version(const fs::path& p){
    DWORD z=0;const DWORD n=GetFileVersionInfoSizeW(p.c_str(),&z);if(!n)return {};
    std::vector<BYTE> b(n);if(!GetFileVersionInfoW(p.c_str(),0,n,b.data()))return {};
    struct Lang{WORD l,c;}* t{};UINT k=0;if(!VerQueryValueW(b.data(),L"\\VarFileInfo\\Translation",reinterpret_cast<void**>(&t),&k)||k<sizeof(Lang))return {};
    wchar_t q[80];swprintf(q,80,L"\\StringFileInfo\\%04x%04x\\ProductVersion",t->l,t->c);wchar_t* v{};
    return VerQueryValueW(b.data(),q,reinterpret_cast<void**>(&v),&k)&&k?W(v):W();
}
inline std::string boot_name(const std::string& cnf){   // "BOOT2 = cdrom0:\SCES_525.29;1" -> SCES_525.29
    const auto i=cnf.find("cdrom0:");if(i==std::string::npos||cnf.find("BOOT2")==std::string::npos)return {};
    auto j=i+7;if(j<cnf.size()&&cnf[j]=='\\')++j;std::string s=cnf.substr(j,11);
    if(s.size()!=11||s[4]!='_'||s[8]!='.')return {};
    for(auto& c:s)if(c>='a'&&c<='z')c=char(c-32);
    return s;
}
struct Disc{std::string name;W error;};
// The disc's own SYSTEM.CNF names its executable. Read straight from the image: nothing is mounted or copied.
inline Disc read_disc(const fs::path& iso){
    std::ifstream f(iso,std::ios::binary);
    auto read=[&](std::uint32_t lba,std::size_t n){std::string b(n,0);f.clear();f.seekg(std::streamoff(lba)*2048);f.read(b.data(),std::streamsize(n));b.resize(std::size_t(std::max<std::streamsize>(f.gcount(),0)));return b;};
    auto le=[](const std::string& b,std::size_t i){std::uint32_t v=0;for(int k=0;k<4;++k)v|=std::uint32_t(static_cast<unsigned char>(b[i+std::size_t(k)]))<<(8*k);return v;};
    const auto pvd=read(16,2048);
    if(pvd.size()!=2048||pvd.compare(1,5,"CD001"))return {{},L"That file is not a PlayStation 2 disc image. Choose your own Sly ISO."};
    const auto root=read(le(pvd,158),std::min<std::uint32_t>(le(pvd,166),65536));
    for(std::size_t i=0;i<root.size();){
        const std::size_t n=static_cast<unsigned char>(root[i]);if(!n){i=(i/2048+1)*2048;continue;}
        if(n<34||i+n>root.size())break;
        const std::size_t c=static_cast<unsigned char>(root[i+32]);
        if(33+c<=n&&c>=10&&!_strnicmp(root.data()+i+33,"SYSTEM.CNF",10)){const auto name=boot_name(read(le(root,i+2),std::min<std::uint32_t>(le(root,i+10),2048)));if(!name.empty())return {name,{}};break;}
        i+=n;
    }
    return {{},L"That disc image has no PlayStation 2 game on it. Choose your own Sly ISO."};
}
// An ISO lying in the mod's folder is found by itself.
inline fs::path find_iso(const fs::path& root,Game g){
    std::error_code e;for(fs::directory_iterator i(root,e),z;!e&&i!=z;i.increment(e))if(lower(i->path().extension().native())==L".iso"&&file(i->path())&&read_disc(i->path()).name==info(g).boot)return i->path();
    return {};
}
struct LaunchPlan{fs::path application;std::vector<W> arguments;std::map<W,W> environment;W path;fs::path folder,profiles,saves;std::vector<W> notes;Game game=Game::two;};
struct PlanResult{std::optional<LaunchPlan> plan;W error;bool unpack=false;};   // unpack: all is well, but the disc must be unpacked first
// Everything a start needs, checked. Nothing is written here.
inline PlanResult make_plan(const Settings& s){
    const GameInfo& g=info(s.game);const W name=g.name;
    auto fail=[](const W& e)->PlanResult{return {{},e};};
    if(s.role!=Role::ui&&s.role!=Role::host&&s.role!=Role::guest)return fail(L"Unsupported mode.");
    const auto iso=canonical(s.iso,false);
    if(!iso||lower(iso->extension().native())!=L".iso")return fail(L"Choose your "+name+L" ISO first.");
    const auto root=canonical(s.root,true),install=canonical(s.install,true);
    if(!root||game_in(*root,s.game).empty())return fail(L"The co-op game file is missing. Keep the launcher in its folder, next to \"game\".");
    if(!install||!install_ok(*install))return fail(L"SafeHouse was not found. Install SafeHouse first, or choose its folder in Settings.");
    const auto disc=read_disc(*iso);if(!disc.error.empty())return fail(disc.error);
    auto wide=[](const std::string& t){return W(t.begin(),t.end());};
    if(disc.name!=g.boot){
        const Game other=s.game==Game::two?Game::three:Game::two;
        if(disc.name==info(other).boot)return fail(L"This is your "+W(info(other).name)+L" ISO. Choose the "+name+L" one, or switch the game at the top.");
        return fail(L"Co-op works with the European "+name+L" disc ("+g.disc+L") for now. Yours is "+wide(disc.name)+L".");
    }
    const auto data=canonical(data_for(*install,*root,s.game),true);
    if(!data||!data_ok(*data)){auto r=fail(name+L" is not unpacked yet. Press Play: the launcher unpacks it from your ISO, once.");r.unpack=true;return r;}
    std::ifstream f(*data/L"SYSTEM.CNF",std::ios::binary);const std::string cnf((std::istreambuf_iterator<char>(f)),{});const auto have=boot_name(cnf);
    if(disc.name!=have)return fail(L"This ISO is "+wide(disc.name)+L", but the installed game is "+(have.empty()?W(L"unknown"):wide(have))+L". Choose the ISO SafeHouse installed from.");
    LaunchPlan p;p.game=s.game;p.application=game_in(*root,s.game);p.folder=*root;p.profiles=*root/L"local"/L"profiles";p.saves=safehouse_files(*install)/L"user"/g.id;p.path=(*install/L"bin").native();
    if(const std::string want=g.sha;!want.empty()&&sha256(p.application)!=want)return fail(L"The co-op game file is damaged or was changed. Unpack the mod again.");
    p.notes.push_back(L"Disc: "+wide(disc.name));
    if(const W v=product_version(*install/L"bin"/g.exe);v!=L"0.5.469"&&v!=L"0.6.531")p.notes.push_back(L"Your SafeHouse is "+(v.empty()?W(L"another version"):v)+L". Co-op was tried with 0.5.469 and 0.6.531 and may not start with this one.");
    p.environment={{L"S2COOP_PROFILE",L"1"},{L"S2COOP_NATIVE_PUPPET",L"1"},{L"S2COOP_AVATAR",L"1"}};
    p.environment[L"S2COOP_YOUTUBE"]=(*root/L"YouTube").native();   // where a player may put two programs of others for the TVs
    if(const W n=player_name(s.name);!n.empty())p.environment[L"S2COOP_NAME"]=n;
    if(s.game==Game::two)p.environment.insert({{L"S2COOP_NATIVE_CLIP",L"1"},{L"S2COOP_NATIVE_ROOT_TRACE",L"1"}});
    if(s.role!=Role::ui){
        // A Sly 3 room has its own code, so the two games never meet by mistake.
        const W room=g.room+s.room;if(!valid_room(s.room)||!valid_room(room))return fail(L"Room code must be 4-28 letters, digits or hyphens (25 in Sly 3).");
        auto port=port_number(s.port);if(!port)return fail(L"Port must be 1-65535; 42642 is reserved.");
        const auto ip=ip_kind(s.address);
        if(ip==IP::invalid)return fail(L"Type the host's address, like 192.168.1.20 or name.ply.gg:12345.");
        if(ip==IP::internet&&s.role==Role::host)return fail(L"As the host, use this PC's own network address (like 192.168.1.20). Friends type your internet address.");
        if(ip!=IP::loopback&&!s.lan)return fail(L"Turn on \"Play with other PCs\" to use this address.");
        p.environment.insert({{L"S2COOP_ROLE",role_name(s.role)},{L"S2COOP_ROOM",room},{L"S2COOP_ADDRESS",s.address},{L"S2COOP_MOTOR_PORT",std::to_wstring(*port)},{L"S2COOP_MOTOR_SPAWN_ALIGN",L"1"}});
        if(ip!=IP::loopback)p.environment[L"S2COOP_MOTOR_LAN"]=L"1";
    }
    if(const W k=progress_kind(s.game,s.missions);!k.empty()){p.environment[L"S2COOP_SAVE"]=k;if(!s.fresh)p.environment[L"S2COOP_CONTINUE"]=L"1";}
    // Straight into Paris (Sly 3: Venice), everything completed or with the first mission ready. The engine writes no saves in such a run.
    p.arguments={p.application.native(),L"--data-dir",data->native(),L"--renderer",L"opengl"};
    for(const wchar_t* t:s.game==Game::three?std::vector<const wchar_t*>{L"--world",L"3",s.missions?nullptr:L"--mod-free-roam"}:std::vector<const wchar_t*>{L"--world",L"2",L"--map-state",s.missions?L"before:1760":L"complete"})if(t)p.arguments.push_back(t);
    if(command_line(p.arguments).size()>=30000)return fail(L"The folder path is too long.");
    return {std::move(p),{}};
}
// ---- SafeHouse's options, in the co-op profile's own Settings.ini and Debug Mode.ini ("Key = Value" under [Section]; comments are kept)
inline std::string trim(std::string t){while(!t.empty()&&std::isspace(static_cast<unsigned char>(t.back())))t.pop_back();std::size_t i=0;while(i<t.size()&&std::isspace(static_cast<unsigned char>(t[i])))++i;return t.substr(i);}
inline std::vector<std::string> ini_lines(const fs::path& p){std::ifstream f(p,std::ios::binary);std::vector<std::string> v;for(std::string l;std::getline(f,l);){if(!l.empty()&&l.back()=='\r')l.pop_back();v.push_back(l);}return v;}
// The line a key is on, or where it belongs: {found, index}
inline std::pair<bool,std::size_t> ini_find(const std::vector<std::string>& v,const std::string& section,const std::string& key){
    bool in=false;std::size_t end=std::string::npos;
    for(std::size_t i=0;i<v.size();++i){
        const auto t=trim(v[i]);if(t.empty()||t[0]==';')continue;
        if(t[0]=='['){in=t=="["+section+"]";if(in)end=i+1;continue;}
        if(!in)continue;end=i+1;const auto q=t.find('=');if(q!=std::string::npos&&trim(t.substr(0,q))==key)return {true,i};
    }
    return {false,end};
}
inline std::optional<std::string> ini_get(const fs::path& p,const std::string& section,const std::string& key){
    const auto v=ini_lines(p);const auto [found,i]=ini_find(v,section,key);if(!found)return {};return trim(v[i].substr(v[i].find('=')+1));
}
inline bool ini_set(const fs::path& p,const std::string& section,const std::string& key,const std::string& value){
    auto v=ini_lines(p);const auto [found,i]=ini_find(v,section,key);const std::string line=key+" = "+value;
    if(found)v[i]=line;else if(i!=std::string::npos)v.insert(v.begin()+std::ptrdiff_t(i),line);else{if(!v.empty())v.push_back("");v.push_back("["+section+"]");v.push_back(line);}
    const auto t=fs::path(p.native()+L".new");{std::ofstream f(t,std::ios::binary);for(const auto& l:v)f<<l<<'\n';if(!f.flush())return false;}
    return MoveFileExW(t.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING)!=0;
}
struct Option{const char* section;const char* key;const wchar_t* label;std::vector<const char*> values;const char* usual;};
inline const std::vector<Option>& options(){
    static const std::vector<const char*> onoff{"Off","On"},volume{"0","25","50","75","100"};
    static const std::vector<Option> v{
        {"Display","Window Mode",L"Window",{"Windowed","Borderless","Fullscreen"},"Windowed"},
        {"Display","VSync",L"VSync",onoff,"Off"},
        {"Display","Frame Rate Limit",L"Frame rate limit",{"30","60","120","144","Uncapped"},"60"},
        {"Display","Aspect Ratio",L"Picture shape",{"Fit","4:3","16:9","16:10"},"Fit"},
        {"Display","HUD Placement",L"HUD placement",{"4:3","16:9","16:10","Match Screen"},"4:3"},
        {"Graphics","Internal Resolution",L"3D resolution",{"Native","720","1080","1440","2160"},"Native"},
        {"Graphics","Anti-Aliasing",L"Smooth edges (MSAA)",{"Off","2x","4x","8x"},"Off"},
        {"Display","Upscaling",L"Upscaling (FSR 1)",onoff,"Off"},
        {"Graphics","Draw Distance",L"Draw distance",{"1.00","1.50","2.00","3.00"},"1.00"},
        {"Graphics","Outline Thickness",L"Outlines (%)",{"25","50","75","100","150","200"},"100"},
        {"Audio","Music Volume",L"Music (%)",volume,"100"},
        {"Audio","Effects Volume",L"Effects (%)",volume,"100"},
        {"Audio","Dialogue Volume",L"Voices (%)",volume,"100"},
        {"Controls","Vibration",L"Vibration",onoff,"On"},
        {"Controls","Button Icons",L"Button icons",{"Automatic","PlayStation","Xbox","Nintendo Switch","Steam Deck"},"Automatic"},
        {"Controls","Automatic Camera Rotation",L"Camera turns by itself",onoff,"On"},
        {"Mouse","Mouse Camera",L"Mouse moves camera",onoff,"On"},
        {"Controls","Instant Skip Cutscenes",L"Skip cutscenes at once",onoff,"Off"},
    };
    return v;
}
// What a co-op profile starts with: SafeHouse's saves and settings, or an earlier co-op profile's settings.
inline void seed(const fs::path& d,const fs::path& first,const fs::path& from,std::error_code& e){
    fs::create_directories(d,e);if(e)return;
    if(!dir(d/L"Saves")){if(dir(from/L"Saves"))fs::copy(from/L"Saves",d/L"Saves",fs::copy_options::recursive,e);else fs::create_directory(d/L"Saves",e);}
    for(const wchar_t* n:{L"Settings.ini",L"Debug Mode.ini"})if(!file(d/n)){
        if(d!=first&&file(first/n))fs::copy_file(first/n,d/n,e);
        else if(n[0]==L'S'&&file(from/n))fs::copy_file(from/n,d/n,e);
        else if(n[0]==L'S')std::ofstream(d/n)<<"[Controls]\nIgnore Controller When Unfocused = On\n";
        else std::ofstream(d/n)<<"[Debug]\nDebug Mode=0\n";
    }
}
struct Options{   // one game's options: read from its first co-op profile, written to all of them
    fs::path profiles,from;Game game=Game::two;
    Options(const fs::path& root,const fs::path& install,Game g):profiles(root/L"local"/L"profiles"),from(safehouse_files(install)/L"user"/info(g).id),game(g){}
    fs::path first()const{return profiles/info(game).profile;}
    fs::path source(const wchar_t* n)const{return file(first()/n)?first()/n:from/n;}
    std::string get(const Option& o)const{return ini_get(source(L"Settings.ini"),o.section,o.key).value_or(o.usual);}
    bool debug()const{const auto v=ini_get(first()/L"Debug Mode.ini","Debug","Debug Mode");return v&&*v!="0"&&*v!="false";}
    bool write(const wchar_t* n,const char* section,const char* key,const std::string& v)const{
        std::error_code e;seed(first(),first(),from,e);if(e)return false;bool ok=true;
        for(int i=1;i<=8;++i){const auto d=i==1?first():profiles/(W(info(game).profile)+L"-"+std::to_wstring(i));if(file(d/n))ok=ini_set(d/n,section,key,v)&&ok;}
        return ok;
    }
    bool set(const Option& o,const std::string& v)const{return write(L"Settings.ini",o.section,o.key,v);}
    bool set_debug(bool on)const{return write(L"Debug Mode.ini","Debug","Debug Mode",on?"1":"0");}
    static std::string next(const Option& o,const std::string& now,int step){
        const int n=int(o.values.size());int i=-1;for(int k=0;k<n;++k)if(now==o.values[std::size_t(k)])i=k;
        if(i<0){for(int k=0;k<n;++k)if(!std::strcmp(o.usual,o.values[std::size_t(k)]))return o.values[std::size_t(k)];return o.values[0];}
        return o.values[std::size_t((i+step+n)%n)];
    }
};
// Co-op keeps its own saves and settings: copied from SafeHouse the first time, never written back. A second game
// open at the same time gets the next profile.
class Profile{
    HANDLE lock_=INVALID_HANDLE_VALUE;fs::path dir_;W error_;
public:
    explicit Profile(const LaunchPlan& p){
        std::error_code e;
        for(int i=1;i<=8;++i){
            const W base=info(p.game).profile;const auto d=p.profiles/(i==1?base:base+L"-"+std::to_wstring(i));fs::create_directories(d,e);
            if(e||!dir(d)){error_=L"The mod's folder cannot be written to. Move it somewhere like your Desktop or Documents.";return;}
            const HANDLE h=CreateFileW((d/L"in-use.lock").c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
            if(h==INVALID_HANDLE_VALUE){if(GetLastError()==ERROR_SHARING_VIOLATION||GetLastError()==ERROR_ACCESS_DENIED)continue;error_=L"The mod's folder cannot be written to. Move it somewhere like your Desktop or Documents.";return;}
            lock_=h;dir_=d;
            seed(d,p.profiles/base,p.saves,e);
            if(e)error_=L"Your saves could not be copied into the co-op profile.";
            return;
        }
        error_=L"Too many co-op games are open, or the mod's folder cannot be written to.";
    }
    ~Profile(){if(lock_!=INVALID_HANDLE_VALUE)CloseHandle(lock_);}
    Profile(const Profile&)=delete;Profile& operator=(const Profile&)=delete;
    const fs::path& path()const{return dir_;}
    const W& error()const{return error_;}
};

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
inline std::vector<wchar_t> clean_environment(const std::map<W,W>& extra={},const W& first={}){
    // No stale co-op or test options from outside.
    std::vector<W> values;LPWCH envs=GetEnvironmentStringsW();
    W path=env(L"PATH");
    if(envs){
        for(const wchar_t*p=envs;*p;p+=std::wcslen(p)+1){
            W s=p;size_t eq=s.find(L'=',s.starts_with(L"=")?1:0);if(eq==W::npos)continue;
            W key=lower(s.substr(0,eq));
            if(key==L"path"||key.starts_with(L"s2coop_")||key.starts_with(L"sly2n_")||key.starts_with(L"sly3_"))continue;
            values.push_back(std::move(s));
        }FreeEnvironmentStringsW(envs);
    }
    wchar_t system[MAX_PATH]{},win[MAX_PATH]{};
    GetSystemDirectoryW(system,MAX_PATH);GetWindowsDirectoryW(win,MAX_PATH);
    values.push_back(L"PATH="+(first.empty()?W():first+L";")+W(system)+L";"+W(win)+L";"+path);
    for(const auto& [k,v]:extra)values.push_back(k+L"="+v);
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
    auto block=clean_environment(p.environment,p.path);const W cwd=p.folder.native();
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(p.application.c_str(),cmd.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT|CREATE_UNICODE_ENVIRONMENT|CREATE_NO_WINDOW,
       block.data(),cwd.empty()?nullptr:cwd.c_str(),&si.StartupInfo,&pi))return {false,1,win_error(GetLastError())};
    Handle process(pi.hProcess),thread(pi.hThread);writer.close();input.close();
    char data[4096];DWORD used=0;bool read_err=false;DWORD err=0;
    while(ReadFile(reader.v,data,sizeof(data),&used,nullptr)&&used){if(out)out(std::string(data,used));}
    err=GetLastError();if(err!=ERROR_BROKEN_PIPE&&err!=ERROR_SUCCESS)read_err=true;
    if(WaitForSingleObject(process.v,INFINITE)!=WAIT_OBJECT_0)return {true,1,win_error(GetLastError())};
    DWORD code=1;if(!GetExitCodeProcess(process.v,&code))return {true,1,win_error(GetLastError())};
    return {true,code,read_err?win_error(err):W{}};
}
// Unpacks the disc with SafeHouse's own tool into the mod's folder. SafeHouse itself is not changed.
inline W unpack(const Settings& s,const Output& out){
    const auto tool=s.install/L"bin"/L"cane-extractor.exe";const auto to=own_data(s.root,s.game);
    if(!file(tool))return L"SafeHouse's unpacking tool is missing. Install the game in SafeHouse instead, then come back.";
    std::error_code e;fs::create_directories(to.parent_path(),e);if(e)return L"The mod's folder cannot be written to. Move it somewhere like your Desktop or Documents.";
    const auto room=fs::space(to.parent_path(),e);if(!e&&room.available<6ull<<30)return L"Unpacking the disc needs about 6 GB of free space.";
    LaunchPlan p;p.application=tool;p.path=(s.install/L"bin").native();p.folder=to.parent_path();
    p.arguments={tool.native(),L"--iso",s.iso.native(),L"--output",to.native(),L"--game",info(s.game).id,L"--non-interactive"};
    const auto r=run_plan(p,out);if(!r.started)return r.error;
    if(r.exit_code||!data_ok(to))return L"The disc could not be unpacked. Check that the ISO is complete.";
    return {};
}
inline W utf8(const std::string&s){
    if(s.empty())return {};int n=MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(n<=0)return L"[Unreadable process output]";
    W o(static_cast<size_t>(n),0);MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),o.data(),n);return o;
}
}

