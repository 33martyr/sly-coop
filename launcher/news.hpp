// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Is there a newer Sly Co-op? One question to GitHub when the launcher opens; nothing about the player is sent, and nothing
// is downloaded: the player is shown where to get it.
#include "gate.hpp"
namespace slylauncher::news {
inline constexpr int version=31;   // ours: R31 = v0.31.0
inline constexpr const wchar_t* page=L"https://github.com/33martyr/sly-coop/releases/latest";
// The number in "tag_name": "v0.31.0"; 0 when the answer is something else.
inline int number(const std::string& answer){
    const auto k=answer.find("\"tag_name\"");if(k==std::string::npos)return 0;auto i=answer.find("\"v0.",k);if(i==std::string::npos||i>k+20)return 0;i+=4;int n=0,c=0;
    for(;i<answer.size()&&answer[i]>='0'&&answer[i]<='9'&&c<4;++i,++c)n=n*10+(answer[i]-'0');return c&&i<answer.size()&&answer[i]=='.'?n:0;}
inline int ask(){
    std::string got;const HINTERNET s=gate::Board::session();if(!s)return 0;WinHttpSetTimeouts(s,5000,5000,5000,5000);
    if(const HINTERNET c=WinHttpConnect(s,L"api.github.com",443,0)){if(const HINTERNET r=WinHttpOpenRequest(c,L"GET",L"/repos/33martyr/sly-coop/releases/latest",nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)){
        if(WinHttpSendRequest(r,L"Accept: application/vnd.github+json\r\n",DWORD(-1),nullptr,0,0,0)&&WinHttpReceiveResponse(r,nullptr)){DWORD code=0,n=sizeof code;WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr);
            char t[4096];DWORD k=0;while(code==200&&got.size()<200000&&WinHttpReadData(r,t,sizeof t,&k)&&k)got.append(t,k);}
        WinHttpCloseHandle(r);}WinHttpCloseHandle(c);}WinHttpCloseHandle(s);return number(got);}
}
