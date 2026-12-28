#include "config.hpp"
#include <iostream>
using namespace open_sly_combined;
int main(){
    unsigned count=0;
    auto check=[&](Config c,bool allowed){++count;if((invalid(c)==nullptr)!=allowed){std::cerr<<"case "<<count<<" failed\n";return false;}return true;};
    Config b{"host","PARIS-42","127.0.0.1","42642","42643","42644","42645",true,true,false,true,false};
    if(!check(b,true))return 1;
    auto c=b;c.missionPort=c.cluePort;if(!check(c,false))return 1;
    c=b;c.motorPort=c.presencePort;if(!check(c,false))return 1;
    c=b;c.cluePort="";c.missionPort="42643";if(!check(c,false))return 1;
    c=b;c.presencePort="65535";c.cluePort="";if(!check(c,false))return 1;
    c=b;c.motorPort="42645x";if(!check(c,false))return 1;
    c=b;c.motorPort="0";if(!check(c,false))return 1;
    c=b;c.role="off";if(!check(c,false))return 1;
    c=b;c.room="!!!";if(!check(c,false))return 1;
    c=b;c.address="0.0.0.0";if(!check(c,false))return 1;
    c=b;c.address="192.168.10.1";if(!check(c,false))return 1;
    c.motorLan=true;if(!check(c,false))return 1;c.missionLan=true;if(!check(c,true))return 1;
    c.address="8.8.8.8";if(!check(c,false))return 1;
    c.address="172.16.0.1";if(!check(c,true))return 1;
    c.address="172.32.0.1";if(!check(c,false))return 1;
    c.address="192.168.000.1";if(!check(c,false))return 1;
    c.address="192.168.1.1.2";if(!check(c,false))return 1;
    c.address="192.168.1.255";if(!check(c,false))return 1;
    c=b;c.mission=false;c.missionPort=c.motorPort;if(!check(c,false))return 1;
    Config inactive{};if(!check(inactive,true))return 1;
    std::cout<<count<<" configuration checks passed\n";
}
