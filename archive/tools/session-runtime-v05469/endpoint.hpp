#pragma once
#include <array>
#include <charconv>
#include <string_view>
namespace slycoop::motor05469 {
// Only explicit single-interface RFC1918 unicast or the one loopback address. No DNS, wildcard, WAN, NAT or UPnP.
inline bool private_motor_endpoint(std::string_view ip,bool optIn) {
    if(ip=="127.0.0.1")return true;
    if(!optIn||ip.empty()||ip.size()>15)return false;
    std::array<unsigned,4> v{};
    for(unsigned i=0;i<4;i++){
        const auto dot=ip.find('.');
        if((i==3)!=(dot==std::string_view::npos))return false;
        const auto oct=ip.substr(0,dot);
        if(oct.empty()||oct.size()>3||(oct[0]=='0'&&oct.size()>1))return false;
        const auto [end,e]=std::from_chars(oct.data(),oct.data()+oct.size(),v[i]);
        if(e!=std::errc{}||end!=oct.data()+oct.size()||v[i]>255)return false;
        if(i<3)ip.remove_prefix(dot+1);
    }
    if(v[3]==0||v[3]==255)return false; // intentionally conservative; do not bind broadcast-like addresses
    return v[0]==10||(v[0]==172&&v[1]>=16&&v[1]<=31)||(v[0]==192&&v[1]==168);
}
}