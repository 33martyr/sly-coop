// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The DJ table, the TVs and the mirror. Everybody in the room hears the same song and sees the same film: the game's own
// files, which every installation has, or the DJ's own songs, sent as they play.
#include "engine.hpp"
#include "build.hpp"
#include "media_play.hpp"
#include "disc.h"
#include "display.h"
#include "langstore.h"
#include "region.h"
#include "sound.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include "gl.h"
#include <GLFW/glfw3.h>
#if COOP_SLY3
#include "media_names3.hpp"
#endif
void CoopScreenPicture(int screen,const std::uint8_t* rgba,int cx,int cy);   // paint_gl.inc
namespace slycoop::media {
namespace mo=slycoop::motor05469;namespace fs=std::filesystem;
struct Entry{From from{};std::string file,title;};
inline std::vector<Entry> songs,films;inline bool listed=false;
inline State now_song{What::song},now_film{What::film};inline U8 song_by=0,film_by=0;inline U64 song_told=0,film_told=0,alone_since[2]{};
inline Song& song(){static Song s;return s;}inline Film& film(){static Film f;return f;}
inline int near_=-1;inline int asked=-1;                            // what the player stands at, and what they pressed Circle at (build::Kind)
inline std::string note;inline U64 note_at=0;
inline std::string folder(){const auto p=(cane::userDirectory()/"DJ Music").u8string();return {p.begin(),p.end()};}
inline std::string text_of(const fs::path& p){const auto u=p.u8string();return {u.begin(),u.end()};}
inline std::string shown(std::string s){std::string o;for(char c:s)if(c>=32&&c<127)o+=c;else if(o.empty()||o.back()!='_')o+='_';if(o.size()>34)o=o.substr(0,32)+"..";return o;}
inline std::string title(const std::string& file){   // "28 Paris.wav": Paris
    std::string s=file.substr(0,file.rfind('.'));
#if COOP_SLY3
    if(const auto n=name3(s);!n.empty())return n;
#endif
    if(const auto sp=s.find(' ');sp!=std::string::npos&&s.find_first_not_of("0123456789")==sp)s=s.substr(sp+1);return shown(s);
}
inline void look(){
    songs.clear();films.clear();std::error_code ec;const fs::path home=cane::path(g_disc.Path());
    for(const auto& e:fs::directory_iterator(home/"Music",ec))if(e.is_regular_file(ec)&&e.path().extension()==".wav")songs.push_back({From::game,text_of(e.path().filename()),{}});
    for(const auto& e:fs::directory_iterator(home/"Movies",ec))if(e.is_regular_file(ec)&&e.path().extension()==".m2v"&&e.file_size(ec)>6000000)films.push_back({From::game,text_of(e.path().filename()),{}});   // the short ones are company logos
    const auto by=[](const Entry& a,const Entry& b){return a.file<b.file;};std::sort(songs.begin(),songs.end(),by);std::sort(films.begin(),films.end(),by);std::vector<Entry> own;
    const auto mine=cane::userDirectory()/"DJ Music";if(!fs::exists(mine,ec)){fs::create_directories(mine,ec);std::ofstream f(mine/"Put your songs here.txt");f<<"Put your own songs in this folder: mp3, m4a, wma, flac or wav.\nPlace a DJ table with the builder (End, then K), walk up to it and press Circle.\nYour friends hear the song while it plays; the file stays with you.\n";}
    for(const auto& e:fs::directory_iterator(mine,ec)){auto x=text_of(e.path().extension());for(char& c:x)c=char(std::tolower(static_cast<unsigned char>(c)));if(e.is_regular_file(ec)&&(x==".mp3"||x==".m4a"||x==".wma"||x==".flac"||x==".wav"||x==".aac")&&good_name(text_of(e.path().filename())))own.push_back({From::own,text_of(e.path().filename()),{}});}
    std::sort(own.begin(),own.end(),by);songs.insert(songs.begin(),own.begin(),own.end());if(songs.size()>240)songs.resize(240);if(films.size()>240)films.resize(240);for(auto* l:{&songs,&films})for(auto& e:*l)e.title=title(e.file);listed=true;
}
inline std::string voice_language(){
#if COOP_SLY3
    return SzLanguage(g_nLang);
#else
    return SzLanguage(LangVoice());
#endif
}
inline std::string film_sound(const std::string& file){   // in the player's language when there is one
    std::error_code ec;const auto stem=file.substr(0,file.rfind('.'));auto bare=stem;if(const auto sp=bare.find(' ');sp!=std::string::npos)bare=bare.substr(sp+1);
    const fs::path home=cane::path(g_disc.Path())/"Movies";const std::string mine=voice_language();std::vector<fs::path> v{home/(stem+".flac"),home/(stem+".wav")};
    for(const auto& l:{mine,std::string("English"),std::string("English (UK)")}){for(const char* x:{".flac",".wav"}){v.push_back(home/l/(stem+x));v.push_back(home/l/(bare+x));if(!g_disc.DirLanguages().empty())v.push_back(cane::path(g_disc.DirLanguages())/l/"Movies"/(bare+x));}}
    for(const auto& p:v)if(fs::is_regular_file(p,ec))return text_of(p);return {};
}
// YouTube on the TVs: every player's own PC gets the film, with two programs of others that the player has put in a folder.
inline std::string tube_home(){if(auto e=told(L"S2COOP_YOUTUBE");!e.empty())return e;return text_of(cane::userDirectory()/"YouTube");}
inline std::string tube_box(){return text_of(cane::userDirectory()/"YouTube films");}
inline Fetch& fetch(){static Fetch f;return f;}inline std::map<std::string,std::string> tube_title;
struct Tube{std::string id;bool mine=false,on=false;U32 ms=0;U64 heard=0,since=0;};inline Tube tube;   // what is being fetched: for everybody (mine), or because a friend shows it
inline std::string film_title(const State& s){if(s.from!=From::own)return title(s.file);const auto t=tube_title.find(s.file);return "YouTube: "+(t==tube_title.end()?s.file:t->second);}
inline void tube_folder(){
    std::error_code ec;const auto u=tube_home();const fs::path p(std::u8string(u.begin(),u.end()));fs::create_directories(p,ec);const auto f=p/"How to get YouTube on the TVs.txt";if(fs::exists(f,ec))return;std::ofstream o(f);
    o<<"The TVs can show YouTube films with two free programs made by others. They are not part of this mod.\nPut both files in this folder:\n\n  yt-dlp.exe   from  https://github.com/yt-dlp/yt-dlp/releases/latest\n  deno.exe     from  https://github.com/denoland/deno/releases/latest  (inside deno-x86_64-pc-windows-msvc.zip)\n\nThen copy a YouTube link, walk up to a TV, press Circle and choose \"YouTube: play the link I copied\".\nEverybody who wants to see it needs the two files. Your PC gets the film itself (360p) and removes it when the game starts again.\nYouTube's rules do not allow getting films this way; it is your choice. It can stop working when YouTube changes; a newer yt-dlp.exe often helps.\n";
}
inline void tell(std::string s,U64 now){note=std::move(s);note_at=now;}
inline void apply(const State& s,U8 by,U8 self,U64 now){
    const bool is_song=s.what==What::song;auto& cur=is_song?now_song:now_film;auto& who=is_song?song_by:film_by;const bool same=who==by&&cur.serial==s.serial&&cur.file==s.file&&cur.from==s.from;
    if(same){const bool yt=!is_song&&s.from==From::own;if(yt&&tube.on){tube.ms=s.ms;tube.heard=now;return;}if(by==self||(s.from!=From::game&&!yt))return;const U32 at=is_song?song().at_ms():film().at_ms();const bool over=is_song?song().ended():film().ended();if(over||(at>s.ms?at-s.ms:s.ms-at)<1500){cur.ms=s.ms;return;}}
    cur=s;who=by;std::fprintf(stderr,"[Media] slot=%u %s %s at %u ms\n",by,is_song?"song":"film",s.from==From::off?"off":s.file.c_str(),s.ms);
    if(s.from==From::off){is_song?song().stop():film().stop();if(!is_song){const std::vector<U8> dark(8*8*4,24);CoopScreenPicture(1,dark.data(),8,8);}return;}
    const std::string home=text_of(cane::path(g_disc.Path())/(is_song?"Music":"Movies"));
    if(is_song){if(s.from==From::own&&by!=self){song().listen();return;}const auto p=plain_path(s.from==From::own?folder():home,s.file);if(p.empty()){tell("This song is not on this PC.",now);song().stop();return;}song().play(p,s.from==From::own,s.ms,s.from==From::own);}
    else if(s.from==From::own){
        if(!tube_id(s.file))return;film().stop();if(const auto p=plain_path(tube_box(),s.file+".mp4");!p.empty()){film().play(p,p,s.ms);return;}
        if(!Fetch::ready(tube_home())){tell("A friend shows a YouTube film. TV menu: how to see it.",now);return;}
        tube={s.file,false,true,s.ms,now,now};fetch().start(tube_home(),tube_box(),s.file);tell("Getting the YouTube film...",now);}
    else{const auto p=plain_path(home,s.file);if(p.empty()){tell("This film is not on this PC.",now);film().stop();return;}film().play(p,film_sound(s.file),s.ms);}
}
inline std::vector<State> wishes;
inline void tube_ask(const std::string& id,U64 now){   // this player wants it on every TV
    if(!tube_id(id)){tell("Copy a YouTube link first.",now);return;}if(!Fetch::ready(tube_home())){tube_folder();tell("YouTube needs two programs: see the folder.",now);return;}
    if(!plain_path(tube_box(),id+".mp4").empty()){State s;s.what=What::film;s.from=From::own;s.file=id;wishes.push_back(s);return;}
    tube={id,true,true,0,now,now};fetch().start(tube_home(),tube_box(),id);tell("Getting the YouTube film...",now);std::fprintf(stderr,"[Media] gets %s\n",id.c_str());}
inline void tube_step(U64 now){
    static bool clean=false;if(!clean){clean=true;std::error_code ec;const auto u=tube_box();for(const auto& e:fs::directory_iterator(fs::path(std::u8string(u.begin(),u.end())),ec)){auto n=text_of(e.path().filename());if(n.size()>8&&n.compare(n.size()-8,8,".new.mp4")==0)n.erase(n.size()-8);else if(n.size()>4&&n.compare(n.size()-4,4,".mp4")==0)n.erase(n.size()-4);else continue;std::error_code e2;if(tube_id(n))fs::remove(e.path(),e2);}}   // last time's films, ours only
    if(!tube.on)return;const auto is=fetch().is();if(is==Fetch::Is::busy){if(now-note_at>900)tell("Getting the YouTube film... "+std::to_string((now-tube.since)/1000)+" s",now);return;}tube.on=false;
    if(is!=Fetch::Is::done){const auto w=fetch().why();std::fprintf(stderr,"[Media] %s\n",w.c_str());if(!w.empty())tell(w,now);return;}
    tube_title[tube.id]=shown(fetch().title());std::fprintf(stderr,"[Media] has %s: %s\n",tube.id.c_str(),tube_title[tube.id].c_str());tell(tube_title[tube.id],now);
    if(tube.mine){State s;s.what=What::film;s.from=From::own;s.file=tube.id;wishes.push_back(s);}
    else if(now_film.from==From::own&&now_film.file==tube.id)film().play(fetch().path(),{},tube.ms+U32(now-tube.heard));}
inline void wish(What w,const Entry* e){State s;s.what=w;if(e){s.from=e->from;s.file=e->file;}wishes.push_back(s);}
inline void next_song(){for(std::size_t i=0;i<songs.size();++i)if(songs[i].file==now_song.file&&songs[i].from==now_song.from){wish(What::song,&songs[(i+1)%songs.size()]);return;}wish(What::song,nullptr);}
// The DJ's lights: bars that move with the song.
inline void lights(U64 now){
    static U64 last=0;if(now-last<66)return;last=now;const bool on=now_song.from!=From::off&&!song().ended();constexpr int w=64,h=16;static std::array<float,16> bar{};std::vector<U8> px(w*h*4,20);static unsigned dice=1;
    for(int b=0;b<16;++b){dice=dice*1103515245u+12345u;const float beat=.55f+.45f*std::fabs(std::sin(float(now%100000)*.0066f+float(b)*.35f)),want=on?beat*(.35f+.65f*float(dice>>16&255)/255.f):0.f;bar[std::size_t(b)]=std::max(want,bar[std::size_t(b)]-.09f);
        for(int y=0;y<h;++y)if(float(h-1-y)/h<bar[std::size_t(b)])for(int x=0;x<3;++x){auto* q=&px[std::size_t((y*w+b*4+x)*4)];const float k=float(b)/15.f;q[0]=U8(80+175*k);q[1]=U8(y<4?230:90+100*(1-k));q[2]=U8(255-120*k);}}
    CoopScreenPicture(2,px.data(),w,h);
}
inline U16 serial=0;
inline void shots(){   // tests: S2COOP_FILMSHOTS=seconds writes one picture of every film, to give them names
    static const char* t=std::getenv("S2COOP_FILMSHOTS");static std::size_t at=0;static int waited=0;static Film f;if(!t)return;if(!listed)look();if(at>=films.size())return;const auto& e=films[at];
    if(!waited++){f.play(text_of(cane::path(g_disc.Path())/"Movies"/e.file),"",U32(std::atof(t)*1000));return;}std::vector<U8> px;int w=0,h=0;if(!f.picture(px,w,h)&&waited<400)return;
    if(w){std::ofstream o(cane::userDirectory()/("film-"+e.file+".ppm"),std::ios::binary);o<<"P6 "<<w<<" "<<h<<" 255\n";for(std::size_t i=0;i+3<px.size();i+=4)o.write(reinterpret_cast<const char*>(&px[i]),3);}std::fprintf(stderr,"[Media] picture %s %dx%d\n",e.file.c_str(),w,h);f.stop();waited=0;++at;
}
inline void send(mo::Runtime* motor,const Header* h,State s,U8 by){if(motor&&h){Header x=*h;x.origin=by;(void)motor->share_send(encode(x,s));}}
inline void step(mo::Runtime* motor,const Header* h,SW* sw,const LO* player,U64 now,U8 self,const std::function<bool(U8)>& here){
    if(!sw)return;shots();const glm::vec3 me=player?PosLoWorld(const_cast<LO*>(player)):glm::vec3(0);float dj=1e9f,tv=1e9f,best=1e9f;near_=-1;
    for(const auto& [id,b]:build::list)if(build::own_shape(b.o.kind)){const auto d=me-glm::vec3(b.o.p[0],b.o.p[1],b.o.p[2]+75.f);const float l=glm::length(d);if(b.o.kind==build::Kind::dj)dj=std::min(dj,l);if(b.o.kind==build::Kind::tv)tv=std::min(tv,l);
        if(player&&l<150.f+build::reach(sw,b.o)*.6f&&l<best){best=l;near_=int(b.o.kind);}}
    if(static const char* t=std::getenv("S2COOP_TESTMEDIA");t){static unsigned n=0;++n;for(const char* q=t;q;q=std::strchr(q,';')?std::strchr(q,';')+1:nullptr){char w[8]{};int k=0;unsigned at=0;   // tests: "song:3@400;film:0@500;ask:4@600"
        if(std::sscanf(q,"%7[a-z]:%d@%u",w,&k,&at)==3&&at==n){if(!listed)look();const std::string s=w;if(s=="tube"){static const char* y=std::getenv("S2COOP_TESTTUBE");tube_ask(y?y:"",now);}else if(s=="ask")asked=k;else{const auto& l=s=="film"?films:songs;wish(s=="film"?What::film:What::song,k>=0&&k<int(l.size())?&l[std::size_t(k)]:nullptr);}}}}
    tube_step(now);
    for(auto& s:wishes){if(!++serial)++serial;s.serial=serial;apply(s,self,self,now);send(motor,h,s,self);(s.what==What::song?song_told:film_told)=now;}wishes.clear();
    // Whoever started it says how far it is now and then: for those who came later, and to keep everybody together.
    if(now_song.from!=From::off&&song_by==self){if(song().ended())next_song();else if(now-song_told>3000){song_told=now;auto s=now_song;s.ms=song().at_ms();send(motor,h,s,self);}}
    if(now_film.from!=From::off&&film_by==self){if(film().ended())wish(What::film,nullptr);else if(now-film_told>3000){film_told=now;auto s=now_film;s.ms=film().at_ms();send(motor,h,s,self);}}
    if(motor&&h)for(auto& q:song().take()){q.serial=now_song.serial;(void)motor->share_send(encode(*h,q));}else(void)song().take();
    for(int k=0;k<2;++k){auto& s=k?now_film:now_song;const U8 by=k?film_by:song_by;if(s.from==From::off){alone_since[k]=0;continue;}   // no table or TV left here, or the one who started it is gone
        const bool there=(k?tv:dj)<1e8f&&(by==self||here(by));if(there){alone_since[k]=0;continue;}if(!alone_since[k])alone_since[k]=now;if(now-alone_since[k]>4000){State off;off.what=s.what;if(by==self)wish(off.what,nullptr);else apply(off,by,self,now);alone_since[k]=0;}}
    const float s=now_song.from!=From::off&&!song().ended()?loud(dj):0.f,f=now_film.from!=From::off&&!film().ended()?loud(tv):0.f;song().volume(.8f*s*g_saveopts.gMusic*(1.f-.7f*f));film().volume(.9f*f*g_saveopts.gDialog);
    static float dip=0;const float want=std::max(s,f);dip+=(want-dip)*.08f;if(dip<.01f)dip=0;static float sent=0;if(std::fabs(sent-dip)>.02f||(dip==0&&sent!=0)){sent=dip;SetSoundChannelVolume(1,7,1.f-.92f*dip);}   // the level's own music steps back
    if(tv<6000.f){static std::vector<U8> px;int w=0,hh=0;if(film().picture(px,w,hh))CoopScreenPicture(1,px.data(),w,hh);}if(dj<6000.f)lights(now);
    if(static const bool t=std::getenv("S2COOP_SHARE_TRACE")!=nullptr;t){static unsigned n=0;if(++n%60==0&&(now_song.from!=From::off||now_film.from!=From::off))std::fprintf(stderr,"[Media] song=%s by=%u at=%u over=%d loud=%.2f film=%s by=%u at=%u over=%d loud=%.2f\n",now_song.file.c_str(),song_by,song().at_ms(),int(song().ended()),s,now_film.file.c_str(),film_by,film().at_ms(),int(film().ended()),f);}
}
inline void receive(const State& s,U8 from,U8 self,U64 now){apply(s,from,self,now);}
inline void receive(const Sound& s,U8 from){if(now_song.from==From::own&&song_by==from&&s.serial==now_song.serial)song().hear(s);}
inline void text(int w,int h,U64 now){   // what Circle does here
    if(build::open)return;const auto* font=PfontHud();if(!font)return;std::string s;if(!note.empty()&&now-note_at<4000)s=note;else if(near_==int(build::Kind::dj))s=now_song.from==From::off?"Circle: pick a song":"Now: "+title(now_song.file)+"   Circle: change";else if(near_==int(build::Kind::tv))s=now_film.from==From::off?"Circle: pick a film":"Now: "+film_title(now_film)+"   Circle: change";else if(near_==int(build::Kind::mirror))s="Circle: change your look";if(s.empty())return;
    constexpr float depth=16765000.f;g_hud.Begin();g_hud.FillScreenRect(150.f,392.f,490.f,412.f,glm::vec4(4,9,14,90),depth/16777216.f-.0001f);g_hud.DrawTextBox(*font,nullptr,s,-160.f,(396.f-224.f)*1.1f,13.f,1.f,1.f,0.f,0.f,0,0,glm::vec4(120,112,90,0),glm::vec4(1.f),glm::vec4(0.f),depth+100.f,false);g_hud.Flush(w,h);
}
}
#include "media_menu.hpp"
#include <SDL.h>
namespace slycoop::media {
int menu_asked(){const int a=asked;asked=-1;if(a==int(build::Kind::dj)||a==int(build::Kind::tv))look();return a;}
std::vector<std::string> menu_list(bool f){std::vector<std::string> v;if(f)v.push_back(Fetch::ready(tube_home())?"YouTube: play the link I copied":"YouTube: how to get it (a folder)");for(const auto& e:f?films:songs)v.push_back((e.from==From::own?"Mine: ":"")+e.title);return v;}
std::string menu_now(bool f){const auto& s=f?now_film:now_song;return s.from==From::off?"":f?film_title(s):title(s.file);}
namespace {void open_folder(const std::string& s){std::string url="file:///";for(char c:s)if(c==' ')url+="%20";else url+=c=='\\'?'/':c;(void)SDL_OpenURL(url.c_str());}}
void menu_pick(bool f,int i){const auto& l=f?films:songs;if(f&&i==0){const U64 now=mo::bus::steady_ms();if(!Fetch::ready(tube_home())){tube_folder();open_folder(tube_home());return;}const char* t=g_gl.window?glfwGetClipboardString(g_gl.window):nullptr;tube_ask(tube_find(t?t:""),now);return;}if(f&&i>0)--i;wish(f?What::film:What::song,i>=0&&i<int(l.size())?&l[std::size_t(i)]:nullptr);}
void menu_folder(){const auto p=(cane::userDirectory()/"DJ Music").generic_u8string();std::string url="file:///";for(char8_t c:p){if(c==' ')url+="%20";else url+=char(c);}(void)SDL_OpenURL(url.c_str());}
}
