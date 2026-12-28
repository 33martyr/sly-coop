// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors

#pragma once
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>
namespace open_sly_combined {
inline std::string_view env(const char* key){const auto* p=std::getenv(key);return p?p:"";}
inline bool room_valid(std::string_view r){
 if(r.size()<4||r.size()>28)return false;
 for(char c:r)if(!(c>='a'&&c<='z')&&!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='-')return false;
 return true;
}
inline unsigned port(std::string_view s){
 unsigned v{};const auto r=std::from_chars(s.data(),s.data()+s.size(),v);
 return !s.empty()&&r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&v&&v<=65535?v:0;
}
inline bool valid_ip(std::string_view ip,bool lan){
 if(ip.empty()||ip=="127.0.0.1")return true;
 if(!lan||ip.size()>15)return false;
 std::array<unsigned,4> v{};
 for(unsigned i=0;i<4;++i){
  const auto dot=ip.find('.');
  if((i==3)!=(dot==std::string_view::npos))return false;
  const auto oct=ip.substr(0,dot);
  if(oct.empty()||oct.size()>3||(oct[0]=='0'&&oct.size()>1))return false;
  const auto r=std::from_chars(oct.data(),oct.data()+oct.size(),v[i]);
  if(r.ec!=std::errc{}||r.ptr!=oct.data()+oct.size()||v[i]>255)return false;
  if(i<3)ip.remove_prefix(dot+1);
 }
 if(v[3]==0||v[3]==255)return false;
 return v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168);
}
inline bool allow(){
 const auto reject=[](const char* reason){std::fprintf(stderr,"[R11 single bus] refused: %s\n",reason);return false;};
 for(const char* key:{"S2COOP_PORT","S2COOP_WORLD_PORT","S2COOP_MPORT","S2COOP_OBJECT_PORT"})
  if(!env(key).empty())return reject("legacy sidecar port configured");
 for(const char* key:{"S2COOP_WORLD_SYNC","S2COOP_MISSION","S2COOP_OBJECT_SYNC","S2COOP_MOTOR_CONTACTS",
                     "S2COOP_WORLD_LAN","S2COOP_MISSION_LAN","S2COOP_OBJECT_LAN",
                     "S2COOP_MOTOR_RECONCILE","S2COOP_CLIP_PROBE"})
  if(env(key)=="1")return reject("unsupported independent/experimental feature enabled");
 const auto role=env("S2COOP_ROLE");
 const auto p=env("S2COOP_MOTOR_PORT");
 if(role.empty()||role=="off")return p.empty()?true:reject("offline has a configured Bus port");
 if((role!="host"&&role!="guest")||!room_valid(env("S2COOP_ROOM")))return reject("role/room invalid");
 if(!valid_ip(env("S2COOP_ADDRESS"),env("S2COOP_MOTOR_LAN")=="1"))return reject("loopback or explicit RFC1918 LAN IP required");
 if(!port(p)||port(p)==42642)return reject("explicit usable single Bus port required");
 return true;
}
} // namespace open_sly_combined
