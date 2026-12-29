// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Rooms open to everybody. Only a host who asks for it is listed: name, game, code and how many are inside, on the same
// free message board that private rooms use for their sealed letters. A list nobody guards, so every line is checked.
#include "gate.hpp"
#include <cstdlib>
#include <optional>
namespace slylauncher::rooms {
using gate::S;
inline const S page="slycoop-open-rooms-1";                   // the board's name for the list
inline constexpr long long again=480,old=660;                 // seconds: a host repeats the line; a line this old is gone
struct Room{bool open=true;int game=2,players=1;S code,name;long long at=0;bool operator==(const Room&)const=default;};
inline S clean(std::string_view n){S o;for(char c:n)if(c>=32&&c<127&&c!='"'&&c!='\\'&&c!='<'&&c!='>'&&c!='&'&&o.size()<16)o+=c;while(!o.empty()&&o.back()==' ')o.pop_back();while(!o.empty()&&o.front()==' ')o.erase(0,1);return o;}
inline S write(const Room& r){return "SLYROOM1 "+S(r.open?"open ":"shut ")+std::to_string(r.game)+" "+r.code+" "+std::to_string(r.players)+" "+clean(r.name);}
inline std::optional<Room> read(std::string_view t){
    const auto word=[&]{const auto i=t.find(' ');const auto w=t.substr(0,i);t=i==t.npos?std::string_view():t.substr(i+1);return w;};
    if(t.size()>80||word()!="SLYROOM1")return {};Room r;const auto how=word(),game=word(),code=word(),players=word();
    if((how!="open"&&how!="shut")||(game!="2"&&game!="3")||players.size()!=1||players[0]<'1'||players[0]>'8')return {};
    r.open=how=="open";r.game=game[0]-'0';r.code=code;if(gate::tidy(code)!=r.code||r.code.empty())return {};r.players=players[0]-'0';r.name=clean(t);if(r.name!=t)return {};return r;
}
// What the board answers, one line for each message; the newest word of every room counts.
inline std::vector<Room> sort(const S& answer,long long now){
    std::map<S,Room> m;for(std::size_t i=0;i<answer.size();){auto e=answer.find('\n',i);if(e==S::npos)e=answer.size();const S line=answer.substr(i,e-i);i=e+1;if(line.size()>1000||line.find("\"event\":\"message\"")==S::npos)continue;
        auto r=read(net::between(line,"\"message\":\"","\""));if(!r)continue;const S when=net::between(line,"\"time\":",",");r->at=std::strtoll(when.c_str(),nullptr,10);if(r->at>now+120||now-r->at>old)continue;
        auto& x=m[r->code];if(x.code.empty()||r->at>=x.at)x=*r;if(m.size()>400)break;}
    std::vector<Room> v;for(auto& [k,r]:m)if(r.open&&r.players<8)v.push_back(r);std::sort(v.begin(),v.end(),[](const Room& a,const Room& b){return a.at!=b.at?a.at>b.at:a.code<b.code;});if(v.size()>60)v.resize(60);return v;
}
inline bool say(const gate::Board& b,const Room& r){   // kept by the board for a while, unlike the letters
    const std::wstring h(b.host.begin(),b.host.end()),p=L"/"+std::wstring(page.begin(),page.end());const S body=write(r);bool ok=false;const HINTERNET s=gate::Board::session();if(!s)return false;WinHttpSetTimeouts(s,5000,5000,5000,5000);
    if(const HINTERNET c=WinHttpConnect(s,h.c_str(),b.port,0)){if(const HINTERNET q=WinHttpOpenRequest(c,L"POST",p.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,b.tls?WINHTTP_FLAG_SECURE:0)){
        if(WinHttpSendRequest(q,L"Firebase: no\r\nContent-Type: text/plain\r\n",DWORD(-1),const_cast<char*>(body.data()),DWORD(body.size()),DWORD(body.size()),0)&&WinHttpReceiveResponse(q,nullptr)){DWORD code=0,n=sizeof code;WinHttpQueryHeaders(q,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr);ok=code==200;}
        WinHttpCloseHandle(q);}WinHttpCloseHandle(c);}WinHttpCloseHandle(s);return ok;
}
inline std::optional<std::vector<Room>> look(const gate::Board& b,long long now){   // nothing: the board did not answer
    const std::wstring h(b.host.begin(),b.host.end()),p=L"/"+std::wstring(page.begin(),page.end())+L"/json?poll=1&since="+std::to_wstring(old)+L"s";std::optional<S> got;const HINTERNET s=gate::Board::session();if(!s)return {};WinHttpSetTimeouts(s,5000,5000,5000,8000);
    if(const HINTERNET c=WinHttpConnect(s,h.c_str(),b.port,0)){if(const HINTERNET q=WinHttpOpenRequest(c,L"GET",p.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,b.tls?WINHTTP_FLAG_SECURE:0)){
        if(WinHttpSendRequest(q,nullptr,0,nullptr,0,0,0)&&WinHttpReceiveResponse(q,nullptr)){DWORD code=0,n=sizeof code;WinHttpQueryHeaders(q,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr);
            if(code==200){got.emplace();char t[4096];for(DWORD k=0,here=0;got->size()<(1u<<20)&&WinHttpQueryDataAvailable(q,&here)&&here&&WinHttpReadData(q,t,std::min<DWORD>(here,sizeof t),&k)&&k;)got->append(t,k);}}
        WinHttpCloseHandle(q);}WinHttpCloseHandle(c);}WinHttpCloseHandle(s);if(!got)return {};return sort(*got,now);
}
// Keeps one's own line on the list while the room is open.
class Sign{
    gate::Board b_;Room r_;long long told_=-100000;int shown_=0;bool up_=false;
public:
    Sign(gate::Board b,Room r):b_(std::move(b)),r_(std::move(r)){}
    void step(long long seconds,int friends){const int n=std::clamp(friends+1,1,8);if(seconds-told_<(n==shown_?again:60))return;told_=seconds;shown_=n;r_.players=n;up_=say(b_,r_)||up_;}
    ~Sign(){if(up_){r_.open=false;(void)say(b_,r_);}}
    Sign(const Sign&)=delete;Sign& operator=(const Sign&)=delete;
};
}
