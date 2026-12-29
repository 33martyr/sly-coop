// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Sly 3's song files are named after the maps' short names. These are ours.
#include <iterator>
#include <string>
namespace slycoop::media {
inline std::string name3(const std::string& stem){   // "15 p_ext"
    const auto sp=stem.find(' ');if(sp==std::string::npos){
        static constexpr const char* film[]={"Credits","Extra: Dimitri","Venice, briefing 1","Venice, briefing 2","Venice, Operation Tar-Be Gone","Venice, intro","Venice, ending","Outback, briefing 1","Outback, briefing 2","Outback, the operation","Outback, intro","Outback, ending","Holland, briefing 1","Holland, briefing 2","Holland, the operation","Holland, intro","Holland, ending","China, briefing 1","China, briefing 2","China, briefing 3","China, the operation","China, intro","China, ending 1","China, ending 2","Blood Bath Bay, briefing 1","Blood Bath Bay, briefing 2","Blood Bath Bay, the operation","Blood Bath Bay, intro","Blood Bath Bay, ending","Kaine Island, intro","Kaine Island, the vault","The ending","Extra: the gang at home","Extra: the gang outside"};   // 343.m2v and on, named after what they show
        if(stem.empty()||stem.size()>4||stem.find_first_not_of("0123456789")!=std::string::npos)return {};const int n=std::stoi(stem)-343;return n>=0&&n<int(std::size(film))?film[n]:"Film "+stem;}const auto s=stem.substr(sp+1);if(s=="dvd_menu")return "Title screen "+std::to_string(std::stoi(stem)-50);
    if(s.size()<3||s[1]!='_')return {};const char* where=s[0]=='i'?"Training":s[0]=='m'?"Kaine Island":s[0]=='v'?"Venice":s[0]=='o'?"Outback":s[0]=='h'?"Holland":s[0]=='c'?"China":s[0]=='p'?"Blood Bath Bay":nullptr;if(!where)return {};
    auto part=s.substr(2);for(char& c:part)if(c=='_')c=' ';if(part=="ext")part="outside";else if(part=="apt")part="hideout";return std::string(where)+", "+part+" ("+std::to_string(std::stoi(stem)+1)+")";
}
}
