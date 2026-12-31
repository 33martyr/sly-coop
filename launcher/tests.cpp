// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "launcher_core.hpp"
#include <iostream>
#include <fstream>
#include <cstdlib>
using namespace slylauncher;
unsigned checks=0,failures=0;
void check(bool pass,const char* desc){++checks;if(!pass){++failures;std::cerr<<"FAIL "<<desc<<"\n";}}
bool has(const LaunchPlan& p,const W& a){return std::find(p.arguments.begin(),p.arguments.end(),a)!=p.arguments.end();}
void put(const fs::path& p,const std::string& s="x"){std::error_code e;fs::create_directories(p.parent_path(),e);std::ofstream(p,std::ios::binary)<<s;}
std::string iso_with(const std::string& boot){   // a very small ISO 9660 image with one SYSTEM.CNF
    std::string b(20*2048,0);auto le=[&](std::size_t i,std::uint32_t v){for(int k=0;k<4;++k)b[i+std::size_t(k)]=char(v>>(8*k));};
    b.replace(16*2048+1,5,"CD001");le(16*2048+158,18);le(16*2048+166,2048);
    const std::string cnf="BOOT2 = cdrom0:\\"+boot+";1\r\nVER = 1.00\r\n",name="SYSTEM.CNF;1";const std::size_t e=18*2048;
    b[e]=char(34);b[e+32]=1;b[e+34]=char(33+name.size()+1);le(e+34+2,19);le(e+34+10,std::uint32_t(cnf.size()));b[e+34+32]=char(name.size());b.replace(e+34+33,name.size(),name);b.replace(19*2048,cnf.size(),cnf);return b;
}
void path_fixture(const fs::path& where){
    const auto f=where/L"fixture paths (Falcão テスト)";std::error_code e;fs::remove_all(f,e);
    put(f/L"Mod"/L"game"/L"Sly2-Release.exe");put(f/L"Mod"/L"game"/L"Sly3-Release.exe");put(f/L"Dev"/L"dist"/L"sly2-r29"/L"Sly2-Release.exe");
    for(auto n:{L"Sly2-Release.exe",L"SDL2.dll",L"avcodec-61.dll",L"avutil-59.dll",L"swscale-8.dll",L"libc++.dll",L"libunwind.dll",L"libwinpthread-1.dll"})put(f/L"Safe House"/L"bin"/n);
    const auto eu=iso_with("SCES_525.29"),us=iso_with("SCUS_973.16");
    const auto inst=f/L"Safe House"/L"data"/L"installations";put(f/L"Safe House"/L"portable.txt");const auto d2=inst/L"sly2";
    const auto s3=iso_with("SCES_534.09");put(f/L"s3.iso",s3);fs::create_directories(d2/L"Worlds",e);put(d2/L"SYSTEM.CNF","BOOT2 = cdrom0:\\SCES_525.29;1\r\n");
    put(f/L"eu.iso",eu);put(f/L"us.ISO",us);put(f/L"text.iso","not a disc");put(f/L"short.iso",eu.substr(0,17*2048));put(f/L"eu.bin",eu);
    put(f/L"user"/L"Saves"/L"slot.bin","save");put(f/L"user"/L"Settings.ini","mine");
    Settings s;s.root=f/L"Mod";s.install=f/L"Safe House";s.iso=f/L"eu.iso";
    check(root_ok(s.root)&&root_ok(f/L"Dev")&&install_ok(s.install)&&data_ok(data_for(s.install,s.root,Game::two)),"fixture paths valid");
    check(find_root(s.root/L"local"/L"profiles")==s.root,"folder found from inside it");check(find_root(known(FOLDERID_Windows)/L"System32").empty(),"no other folder is guessed");
    auto err=[&](const wchar_t* t){const auto r=make_plan(s);return !r.plan&&r.error.find(t)!=W::npos;};
    auto r=make_plan(s);check(r.plan.has_value(),"plan for the in-game menu");
    if(r.plan){auto& p=*r.plan;check(p.application==s.root/L"game"/L"Sly2-Release.exe","starts the game beside the launcher");check(has(p,L"complete")&&!p.environment.contains(L"S2COOP_ROLE"),"free roam, no room");
        check(p.notes.size()==2&&p.notes[1].find(L"0.5.469")!=W::npos,"another SafeHouse version is allowed, with a note");check(!dir(p.profiles),"checking writes nothing");
        p.saves=f/L"user";fs::path one;{Profile a(p),b(p);one=a.path();check(a.error().empty()&&b.error().empty()&&a.path().filename()==L"coop"&&b.path().filename()==L"coop-2","two games, two profiles");check(file(one/L"Saves"/L"slot.bin")&&file(one/L"Settings.ini"),"saves copied");}
        put(one/L"Saves"/L"slot.bin","played on");{Profile a(p);std::ifstream q(a.path()/L"Saves"/L"slot.bin");std::string t;q>>t;check(a.path()==one&&t=="played","a profile is reused, never overwritten");}
        std::ifstream q(f/L"user"/L"Saves"/L"slot.bin");std::string t;q>>t;check(t=="save","SafeHouse's saves untouched");
        put(f/L"plain");p.profiles=f/L"plain";Profile bad(p);check(!bad.error().empty(),"unwritable folder is explained");}
    {auto q=s;q.role=Role::guest;q.lan=true;q.address=L"81.2.69.142";auto z=make_plan(q);check(z.plan&&z.plan->environment[L"S2COOP_ADDRESS"]==L"81.2.69.142"&&z.plan->environment[L"S2COOP_MOTOR_LAN"]==L"1","guest over the internet");q.lan=false;check(!make_plan(q).plan,"only when switched on");q.lan=true;q.role=Role::host;check(!make_plan(q).plan,"a host uses their own address");}
    s.name=L"  Falc\u00e3o Silva o Grande Ladrao ";r=make_plan(s);check(r.plan&&r.plan->environment[L"S2COOP_NAME"]==L"Falcao Silva o G","name cleaned");{auto k=s;k.missions=true;auto q=make_plan(k);check(q.plan&&q.plan->environment[L"S2COOP_SAVE"]==L"missions"&&q.plan->environment[L"S2COOP_CONTINUE"]==L"1","goes on");k.fresh=true;q=make_plan(k);check(q.plan&&q.plan->environment[L"S2COOP_SAVE"]==L"missions"&&!q.plan->environment.contains(L"S2COOP_CONTINUE"),"starts over");k.missions=false;q=make_plan(k);check(q.plan&&q.plan->environment[L"S2COOP_SAVE"]==L"free","free roam kept apart");check(progress_kind(Game::three,false)==L"free"&&!has_progress(L"Z:/none",Game::two,true),"nothing kept yet");}
    s.name=L"";r=make_plan(s);check(r.plan&&!r.plan->environment.contains(L"S2COOP_NAME"),"no name");
    s.missions=true;r=make_plan(s);check(r.plan&&has(*r.plan,L"before:1760"),"missions start");
    s.role=Role::host;r=make_plan(s);check(r.plan&&r.plan->environment[L"S2COOP_ROLE"]==L"host"&&r.plan->environment[L"S2COOP_ROOM"]==s.room&&!r.plan->environment.contains(L"S2COOP_MOTOR_LAN"),"host plan");
    s.role=Role::guest;s.address=L"192.168.10.5";check(err(L"other PCs"),"another PC needs opt-in");s.lan=true;r=make_plan(s);check(r.plan&&r.plan->environment[L"S2COOP_MOTOR_LAN"]==L"1","opt-in accepted");
    for(auto a:{L"224.0.0.1",L"0.0.0.0"}){s.address=a;check(!make_plan(s).plan,"other addresses refused");}
    s.address=L"127.0.0.1";s.port=L"42642";check(!make_plan(s).plan,"reserved port refused");s.port=L"42950";s.room=L"';calc";check(!make_plan(s).plan,"bad room refused");
    s.role=Role::ui;check(make_plan(s).plan.has_value(),"room fields ignored without a room");
    s.iso=f/L"us.ISO";check(err(L"European"),"USA disc explained");put(d2/L"SYSTEM.CNF","BOOT2 = cdrom0:\\SCUS_973.16;1\r\n");s.iso=f/L"eu.iso";check(err(L"installed game is SCUS_973.16"),"other disc than installed");put(d2/L"SYSTEM.CNF","BOOT2 = cdrom0:\\SCES_525.29;1\r\n");
    for(auto n:{L"text.iso",L"short.iso"}){s.iso=f/n;check(!make_plan(s).plan,"broken image refused");}
    for(auto n:{L"eu.bin",L"none.iso"}){s.iso=f/n;check(err(L"Choose your Sly 2 ISO"),"no ISO, no game");}s.iso=f/L"eu.iso";
    fs::remove_all(d2,e);r=make_plan(s);check(!r.plan&&r.unpack&&r.error.find(L"Press Play")!=W::npos,"not installed: offers to unpack");
    s.install=f/L"none";check(err(L"Install SafeHouse"),"SafeHouse missing");s.install=f/L"Safe House";
    // Sly 3
    s.game=Game::three;s.missions=false;check(err(L"This is your Sly 2 ISO"),"the other game's ISO is explained");s.iso=f/L"s3.iso";check(make_plan(s).unpack,"Sly 3 must be unpacked first");
    fs::create_directories(own_data(s.root,Game::three)/L"Worlds",e);put(own_data(s.root,Game::three)/L"SYSTEM.CNF","BOOT2 = cdrom0:\\SCES_534.09;1\r\n");
    r=make_plan(s);check(r.plan&&r.plan->application==s.root/L"game"/L"Sly3-Release.exe"&&has(*r.plan,L"--mod-free-roam")&&!has(*r.plan,L"--map-state")&&has(*r.plan,own_data(s.root,Game::three).native()),"Sly 3 plan uses the unpacked disc");
    s.missions=true;r=make_plan(s);check(r.plan&&!has(*r.plan,L"--mod-free-roam")&&has(*r.plan,L"--world"),"Sly 3 missions");s.missions=false;
    fs::create_directories(inst/L"sly3"/L"Worlds",e);put(inst/L"sly3"/L"SYSTEM.CNF","BOOT2 = cdrom0:\\SCES_534.09;1\r\n");r=make_plan(s);check(r.plan&&has(*r.plan,(inst/L"sly3").native()),"SafeHouse's own installation comes first");
    s.role=Role::host;s.room=L"HOME-1";r=make_plan(s);check(r.plan&&r.plan->environment[L"S2COOP_ROOM"]==L"S3-HOME-1","Sly 3 rooms are kept apart");s.room=W(26,L'A');check(!make_plan(s).plan,"room too long with its prefix");s.room=L"HOME-1";
    r=make_plan(s);if(r.plan){r.plan->saves=f/L"user";Profile a(*r.plan);check(a.error().empty()&&a.path().filename()==L"sly3","Sly 3 has its own profile");}
    put(s.root/L"my.iso",s3);check(find_iso(s.root,Game::three)==s.root/L"my.iso"&&find_iso(s.root,Game::two).empty(),"an ISO in the folder is found");
    s.role=Role::ui;s.game=Game::two;s.iso=f/L"eu.iso";
    // options
    {const auto user=s.install/L"data"/L"user"/L"sly2";const std::string mine="; note\r\n[Display]\r\n; size\r\nWindow Mode = Fullscreen\r\n\r\n[Audio]\r\nMusic Volume = 33\r\n[Mouse]\r\nInvert = Off\r\n";put(user/L"Settings.ini",mine);
        const auto root=f/L"Fresh";fs::create_directories(root,e);const Options o(root,s.install,Game::two),o3(root,s.install,Game::three);const auto& all=options();
        check(o.get(all[0])=="Fullscreen"&&o.get(all[1])=="Off"&&!dir(root/L"local"),"options show SafeHouse's values and write nothing");
        check(!o.debug()&&o.set_debug(true)&&o.debug()&&!o3.debug(),"debug menu on for one game only");check(o.set_debug(false)&&!o.debug()&&o.set_debug(true),"debug menu off and on");
        check(o.set(all[0],"Borderless")&&o.set(all[1],"On")&&o.get(all[0])=="Borderless"&&o.get(all[1])=="On","options are saved");
        std::ifstream q(user/L"Settings.ini",std::ios::binary);const std::string t((std::istreambuf_iterator<char>(q)),{});check(t==mine,"SafeHouse's settings untouched");
        const auto v=ini_lines(o.first()/L"Settings.ini");check(std::count(v.begin(),v.end(),"; size")==1&&ini_get(o.first()/L"Settings.ini","Mouse","Invert")=="Off"&&ini_get(o.first()/L"Settings.ini","Audio","Music Volume")=="33","comments and other settings kept");
        for(const auto& x:all){auto now=o.get(x);bool ok=true;for(std::size_t i=0;i<=x.values.size();++i){now=Options::next(x,now,1);ok&=o.set(x,now)&&o.get(x)==now;}check(ok&&Options::next(x,Options::next(x,x.usual,1),-1)==x.usual,x.key);}
        check(Options::next(all[10],"33",1)=="100","an unlisted value steps to the usual one");
        LaunchPlan z;z.profiles=o.profiles;z.saves=user;Profile a(z),b(z);check(Options(root,s.install,Game::two).debug()&&ini_get(b.path()/L"Debug Mode.ini","Debug","Debug Mode")=="1"&&ini_get(b.path()/L"Settings.ini","Display","Window Mode")==o.get(all[0]),"a second game gets the same options");
        check(o.set(all[0],"Windowed")&&ini_get(b.path()/L"Settings.ini","Display","Window Mode")=="Windowed","options reach every profile");}
    s.root=L"relative";check(!make_plan(s).plan,"relative folder refused");
    check(data_for(s.install,f/L"none",Game::two)==inst/L"sly2","portable SafeHouse");
    put(f/L"abc","abc");check(sha256(f/L"abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","sha256");check(sha256(f/L"none").empty(),"sha256 of nothing");
    check(!local_abs(L"\\\\server\\share\\a.exe"),"UNC refused");check(!local_abs(L"\\\\?\\C:\\a.exe"),"device paths refused");check(!local_abs(L"C:a.exe"),"drive-relative refused");
    fs::remove_all(f,e);
}
int wmain(int argc,wchar_t**argv){
    if(argc>1&&W(argv[1])==L"--echo-fixture"){
        for(int i=2;i<argc;i++){W s=argv[i];std::cout<<s.size()<<":";for(auto c:s)std::cout<<unsigned(c)<<",";std::cout<<"\n";}
        std::cout<<"OLD:"<<env(L"S2COOP_ROLE").size()<<" NEW:"<<env(L"S2COOP_ROOM").size()<<"\n";
        std::cerr<<"stderr-fixture\n";return 19;
    }
    for(auto s:{L"ABCD",L"PARIS-R13",L"0000",L"1234567890123456789012345678"})check(valid_room(s),"room accepted");
    for(auto s:{L"",L"abc",L"12345678901234567890123456789",L"AB C",L"abcd&evil",L"../abc",L"Falcão",L"abcd\r\n"})check(!valid_room(s),"room rejected");
    for(auto s:{L"1",L"42950",L"65535",L"00420"})check(port_number(s).has_value(),"port accepted");
    for(auto s:{L"",L"0",L"65536",L"42642",L"-1",L"1.0",L"42 950",L"999999999",L"1&1"})check(!port_number(s),"port rejected");
    check(ip_kind(L"127.0.0.1")==IP::loopback,"loopback accepted");
    for(auto s:{L"10.0.0.1",L"10.255.255.254",L"172.16.0.1",L"172.31.255.254",L"192.168.1.3"})check(ip_kind(s)==IP::private_lan,"private accepted");
    check(ip_kind(L"25.10.20.30")==IP::private_lan&&ip_kind(L"26.1.2.3")==IP::private_lan,"other private networks");
    {const auto w=where(L"night-fox.gl.at.ply.gg:51234");check(w.host==L"night-fox.gl.at.ply.gg"&&w.port==L"51234"&&host_name(w.host),"tunnel address with its port");}
    check(!where(L"192.168.1.20").port&&where(L"81.2.69.142:7000").port==L"7000"&&!where(L"::1").port,"port only when written");
    for(auto s:{L"",L"localhost",L"1.2.3.4",L"a..b",L".a.b",L"a.b.",L"a b.c",L"-x.y",L"a.b&c",L"a/b.c"})check(!host_name(s),"not a name");
    check(ip_kind(L"100.64.1.1")==IP::private_lan,"private network app");for(auto s:{L"172.15.1.1",L"172.32.0.1",L"8.8.8.8"})check(ip_kind(s)==IP::internet,"internet address");
    for(auto s:{L"",L"127.0.0.2",L"localhost",L"0.0.0.0",L"224.0.0.1",L"169.254.3.4",L"192.168.1.0",L"10.0.0.255",L"192.168.01.2",L"192.168.0.256",L"192.168.1",L"192.168.1.2.3",L"::1",L"192.168.1.2 ",L"10.0.0.1&echo"})check(ip_kind(s)==IP::invalid,"IP rejected");
    std::vector<W> weird{L"C:\\Program Files\\nodejs\\node.exe",L"",L"a b",L"a\"b",L"trailing\\",L"ab\\\"cd",L"\\\\",L"&|<>^()%!",L"Falcão\\テスト",L"C:\\file name\\",L"'; powershell",L"ends\\\\",L"line\nbreak",L"\t"};
    auto cmd=command_line(weird);int cnt=0;LPWSTR* actual=CommandLineToArgvW(cmd.c_str(),&cnt);
    check(actual&&cnt==int(weird.size()),"argv roundtrip count");
    if(actual){for(int i=0;i<cnt&&i<int(weird.size());i++)check(weird[i]==actual[i],"argv exact roundtrip");LocalFree(actual);}
    auto exe=executable();auto where=exe.parent_path();path_fixture(where);
    // Controlled child fixture only. Tests explicit executable, quoting, pipe capture and exit status.
    SetEnvironmentVariableW(L"S2COOP_ROLE",L"stale");
    LaunchPlan child{exe,{exe.native(),L"--echo-fixture",L"abc def",L"\\\"",L"&|<>"},{{L"S2COOP_ROOM",L"ROOM"}},{},{},{},{},{}};std::string captured;
    auto q=run_plan(child,[&](const std::string&s){captured+=s;});
    check(q.started&&q.exit_code==19&&q.error.empty(),"direct child and exit captured");
    check(captured.find("7:97,98,99,32,100,101,102,")!=std::string::npos,"stdout correct");
    check(captured.find("2:92,34,")!=std::string::npos,"argument quotes preserved");
    check(captured.find("4:38,124,60,62,")!=std::string::npos,"metacharacters literal");
    check(captured.find("OLD:0 NEW:4")!=std::string::npos,"stale options removed, ours set");
    check(captured.find("stderr-fixture")!=std::string::npos,"stderr captured");
    SetEnvironmentVariableW(L"S2COOP_ROLE",nullptr);
    if(argc==4&&W(argv[1])==L"--here"){   // this PC's real SafeHouse: tests --here MOD_FOLDER ISO
        Settings s=discover(read_disc(argv[3]).name==info(Game::three).boot?Game::three:Game::two);s.root=argv[2];s.iso=argv[3];const auto p=make_plan(s);check(p.plan.has_value(),"this PC is ready");
        std::wcout<<L"SafeHouse "<<s.install.native()<<L"\ndata "<<data_for(s.install,s.root,s.game).native()<<L"\n"<<p.error<<L"\n";if(p.plan)for(auto& n:p.plan->notes)std::wcout<<n<<L"\n";
    }
    if(argc==4&&W(argv[1])==L"--unpack"){   // the launcher's own unpacking of a disc that SafeHouse has not installed: --unpack MOD_FOLDER ISO
        Settings s=discover(read_disc(argv[3]).name==info(Game::three).boot?Game::three:Game::two);s.root=argv[2];s.iso=argv[3];
        auto p=make_plan(s);check(!p.plan&&p.unpack,"needs unpacking first");const W e=unpack(s,[](const std::string&){});check(e.empty(),"unpacked");std::wcout<<e<<L"\n";p=make_plan(s);check(p.plan.has_value(),"ready after unpacking");
    }
    if(argc==6&&W(argv[1])==L"--start"){   // the launcher's own start, without its window: --start host|guest MOD_FOLDER ISO PORT
        Settings s=discover(read_disc(argv[4]).name==info(Game::three).boot?Game::three:Game::two);s.role=W(argv[2])==L"host"?Role::host:Role::guest;s.root=argv[3];s.iso=argv[4];s.port=argv[5];s.room=L"PACK-TEST";
        auto p=make_plan(s);check(p.plan.has_value(),"plan");if(!p.plan){std::wcerr<<p.error<<L"\n";return 1;}
        const Profile profile(*p.plan);check(profile.error().empty(),"profile");p.plan->folder=profile.path();
        for(W x:{W(L"--user-dir"),profile.path().native(),W(L"--headless"),W(L"--fixed-dt"),W(L"--frames"),W(s.role==Role::host?L"1500":L"1200")})p.plan->arguments.push_back(x);
        p.plan->environment[L"SLY2N_REALTIME"]=L"1";p.plan->environment[L"SDL_AUDIODRIVER"]=L"dummy";std::string out;const auto q=run_plan(*p.plan,[&](const std::string& t){out+=t;});
        check(q.started&&!q.exit_code,"game ran and closed normally");if(const W keep=env(L"KEEP_OUTPUT");!keep.empty())std::ofstream(fs::path(keep),std::ios::binary)<<out;const auto i=out.rfind("[Share] status");check(i!=std::string::npos,"joined the room");
        std::wcout<<profile.path().native()<<L" exit "<<q.exit_code<<L" "<<q.error<<L"\n";if(i!=std::string::npos)std::cout<<out.substr(i,150)<<"\n";
    }
    std::cout<<(failures?"FAIL":"PASS")<<" "<<(checks-failures)<<"/"<<checks<<" assertions\n";return failures?1:0;
}

