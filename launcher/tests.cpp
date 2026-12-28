#include "launcher_core.hpp"
#include <iostream>
#include <fstream>
#include <cstdlib>
using namespace slylauncher;
unsigned checks=0,failures=0;
void check(bool pass,const char* desc){++checks;if(!pass){++failures;std::cerr<<"FAIL "<<desc<<"\n";}}
bool has(const LaunchPlan& p,const W& a){return std::find(p.arguments.begin(),p.arguments.end(),a)!=p.arguments.end();}
void path_fixture(const fs::path& where){
    // Fixed fixture directory in the same private temp branch. No shared or game data writes.
    const auto f=where/L"fixture paths (safe)";
    std::error_code e;fs::create_directories(f/L"Project"/L"tools"/L"r11-unified-v05469",e);
    fs::create_directories(f/L"Project"/L"dist",e);
    fs::create_directories(f/L"Install root"/L"bin",e);fs::create_directories(f/L"Sly data"/L"Worlds",e);fs::create_directories(f/L"Node runtime",e);
    std::ofstream(script_for(f/L"Project"))<<"fixture - never execute";
    std::ofstream(f/L"Node runtime"/L"node.exe")<<"fixture";
    for(auto n:{L"Sly2-Release.exe",L"SDL2.dll",L"avcodec-61.dll",L"avutil-59.dll",L"swscale-8.dll",L"libc++.dll",L"libunwind.dll",L"libwinpthread-1.dll"})std::ofstream(f/L"Install root"/L"bin"/n)<<"fixture";
    Settings s;s.root=f/L"Project";s.node=f/L"Node runtime"/L"node.exe";s.install=f/L"Install root";s.data=f/L"Sly data";
    check(root_ok(s.root)&&node_ok(s.node)&&install_ok(s.install)&&data_ok(s.data),"fixture paths valid");
    check(find_root(s.root/L"tools"/L"r11-unified-v05469")==s.root,"ancestor discovery");
    check(find_root(s.root/L"local"/L"launcher-preview")==s.root,"local/launcher-preview discovery");
    auto r=make_plan(s,true);
    check(r.plan.has_value(),"UI dry plan");
    if(r.plan){
        check(has(*r.plan,L"ui")&&has(*r.plan,L"--dry-run")&&!has(*r.plan,L"--room")&&!has(*r.plan,L"--private-lan"),"F4 UI sets only UI role");
        check(r.plan->application.filename()==L"node.exe","explicit node app path");
        check(r.plan->arguments[1].find(L"fixture paths (safe)")!=W::npos,"path with spaces stays separate arg");
    }
    s.role=Role::host;r=make_plan(s,false);
    check(r.plan&&has(*r.plan,L"host")&&has(*r.plan,L"--room")&&!has(*r.plan,L"--dry-run"),"host local plan");
    s.role=Role::guest;r=make_plan(s,true);
    check(r.plan&&has(*r.plan,L"guest")&&has(*r.plan,L"--dry-run"),"guest dry plan");
    s.address=L"192.168.10.5";s.lan=false;check(!make_plan(s,true).plan,"private IP needs opt-in");
    s.lan=true;r=make_plan(s,true);check(r.plan&&has(*r.plan,L"--private-lan"),"private opt-in emitted");
    s.address=L"8.8.8.8";check(!make_plan(s,true).plan,"public IP forbidden even opt in");
    s.address=L"0.0.0.0";check(!make_plan(s,true).plan,"wildcard forbidden");
    s.address=L"127.0.0.1";s.port=L"42642";check(!make_plan(s,true).plan,"reserved port rejected");
    s.port=L"42950";s.room=L"';calc";check(!make_plan(s,true).plan,"room injection rejected");
    s.room=L"PARIS-R13";s.role=Role::ui;s.address=L"invalid";s.port=L"";check(make_plan(s,true).plan.has_value(),"F4 ignores stale direct fields");
    auto saved=s.root;s.root=L"relative";check(!make_plan(s,true).plan,"relative project rejected");s.root=saved;
    auto old=s.node;s.node=f/L"Node runtime"/L"fake.exe";check(!make_plan(s,true).plan,"not Node rejected");s.node=old;
    auto old_install=s.install;s.install=f/L"Missing";check(!make_plan(s,true).plan,"missing installation rejected");s.install=old_install;
    s.data=f/L"Missing";check(!make_plan(s,true).plan,"missing data rejected");
    check(!local_abs(L"\\\\server\\share\\node.exe"),"UNC rejected");
    check(!local_abs(L"\\\\?\\C:\\node.exe"),"device paths rejected");
    check(!local_abs(L"C:node.exe"),"drive-relative rejected");
}
int wmain(int argc,wchar_t**argv){
    if(argc>1&&W(argv[1])==L"--echo-fixture"){
        for(int i=2;i<argc;i++){W s=argv[i];std::cout<<s.size()<<":";for(auto c:s)std::cout<<unsigned(c)<<",";std::cout<<"\n";}
        std::cout<<"NODE_OPTIONS:"<<env(L"NODE_OPTIONS").size()<<"\n";
        std::cerr<<"stderr-fixture\n";return 19;
    }
    for(auto s:{L"ABCD",L"PARIS-R13",L"0000",L"1234567890123456789012345678"})check(valid_room(s),"room accepted");
    for(auto s:{L"",L"abc",L"12345678901234567890123456789",L"AB C",L"abcd&evil",L"../abc",L"Falcão",L"abcd\r\n"})check(!valid_room(s),"room rejected");
    for(auto s:{L"1",L"42950",L"65535",L"00420"})check(port_number(s).has_value(),"port accepted");
    for(auto s:{L"",L"0",L"65536",L"42642",L"-1",L"1.0",L"42 950",L"999999999",L"1&1"})check(!port_number(s),"port rejected");
    check(ip_kind(L"127.0.0.1")==IP::loopback,"loopback accepted");
    for(auto s:{L"10.0.0.1",L"10.255.255.254",L"172.16.0.1",L"172.31.255.254",L"192.168.1.3"})check(ip_kind(s)==IP::private_lan,"private accepted");
    for(auto s:{L"",L"127.0.0.2",L"localhost",L"0.0.0.0",L"100.64.1.1",L"192.168.1.0",L"10.0.0.255",L"172.15.1.1",L"172.32.0.1",L"8.8.8.8",L"192.168.01.2",L"192.168.0.256",L"192.168.1",L"192.168.1.2.3",L"::1",L"192.168.1.2 ",L"10.0.0.1&echo"})check(ip_kind(s)==IP::invalid,"IP rejected");
    std::vector<W> weird{L"C:\\Program Files\\nodejs\\node.exe",L"",L"a b",L"a\"b",L"trailing\\",L"ab\\\"cd",L"\\\\",L"&|<>^()%!",L"Falcão\\テスト",L"C:\\file name\\",L"'; powershell",L"ends\\\\",L"line\nbreak",L"\t"};
    auto cmd=command_line(weird);int cnt=0;LPWSTR* actual=CommandLineToArgvW(cmd.c_str(),&cnt);
    check(actual&&cnt==int(weird.size()),"argv roundtrip count");
    if(actual){for(int i=0;i<cnt&&i<int(weird.size());i++)check(weird[i]==actual[i],"argv exact roundtrip");LocalFree(actual);}
    auto exe=executable();auto where=exe.parent_path();path_fixture(where);
    // Controlled child fixture only. Tests explicit executable, quoting, pipe capture and exit status.
    SetEnvironmentVariableW(L"NODE_OPTIONS",L"--require must-not-inherit.js");
    LaunchPlan child{exe,{exe.native(),L"--echo-fixture",L"abc def",L"\\\"",L"&|<>"},true};std::string captured;
    auto q=run_plan(child,[&](const std::string&s){captured+=s;});
    check(q.started&&q.exit_code==19&&q.error.empty(),"direct child and exit captured");
    check(captured.find("7:97,98,99,32,100,101,102,")!=std::string::npos,"stdout correct");
    check(captured.find("2:92,34,")!=std::string::npos,"argument quotes preserved");
    check(captured.find("4:38,124,60,62,")!=std::string::npos,"metacharacters literal");
    check(captured.find("NODE_OPTIONS:0")!=std::string::npos,"NODE_OPTIONS removed");
    check(captured.find("stderr-fixture")!=std::string::npos,"stderr captured");
    SetEnvironmentVariableW(L"NODE_OPTIONS",nullptr);
    if(argc==6&&W(argv[1])==L"--actual-dry-run"){
        Settings s;s.root=argv[2];s.node=argv[3];s.install=argv[4];s.data=argv[5];
        check(find_root(s.root/L"local"/L"launcher-preview")==s.root,"actual preview subfolder discovers project");
        for(auto role:{Role::ui,Role::host,Role::guest}){
            s.role=role;auto p=make_plan(s,true);check(p.plan&&has(*p.plan,L"--dry-run"),"actual dry plan");
            if(p.plan){std::string output;auto result=run_plan(*p.plan,[&](const std::string& data){output+=data;});
                std::cout<<output;check(result.started&&result.exit_code==0&&result.error.empty(),"actual script verified");
                check(output.find("DRY RUN: no profile created and no game launched.")!=std::string::npos,"actual safe dry marker");
            }else std::wcerr<<p.error<<"\n";
        }
    }
    std::cout<<(failures?"FAIL":"PASS")<<" "<<(checks-failures)<<"/"<<checks<<" assertions\n";return failures?1:0;
}

