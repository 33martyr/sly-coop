// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// The clothing shop without a game: buying, wearing, keeping, telling the room.
#include "looks.hpp"
#include <cstdio>
using namespace slycoop;namespace cl=clothes;
static int good,all;static void check(bool b,const char* what){++all;good+=b;if(!b)std::printf("FAIL %s\n",what);}
int main(){
    int pay=7;check(!cl::choose(cl::hats,10,799,pay)&&!pay&&!cl::has(cl::hats,10)&&!cl::mine.hat,"too few coins: nothing happens");
    check(cl::choose(cl::hats,10,800,pay)&&pay==800&&cl::has(cl::hats,10)&&cl::mine.hat==10,"bought and put on");
    check(cl::choose(cl::hats,10,0,pay)&&!pay&&!cl::mine.hat,"off, for nothing");check(cl::choose(cl::hats,10,0,pay)&&!pay&&cl::mine.hat==10,"on again, for nothing");
    check(cl::choose(cl::glasses,8,1000,pay)&&pay==1000&&cl::mine.hat==10,"glasses leave the hat on");check(cl::choose(cl::hats,16,3000,pay)&&cl::mine.hat==16&&cl::has(cl::hats,10),"another hat; the first stays ours");
    check(!cl::choose(cl::hats,0,9999,pay)&&!cl::choose(cl::hats,17,9999,pay)&&!cl::choose(5,1,9999,pay),"nothing off the shelf");
    cl::look_shelf=cl::hats;cl::look_item=3;check(cl::shown().hat==3&&cl::mine.hat==16,"trying on is not wearing");cl::look_shelf=-1;check(cl::shown()==cl::mine,"and ends with the menu");
    const auto f=std::filesystem::temp_directory_path()/"coop-clothes-test.ini";looks::file=f;looks::save();const auto worn=cl::mine;const auto own=cl::owned;looks::load(f);check(cl::mine==worn&&cl::owned==own,"kept in the file");std::filesystem::remove(f);
    share::Header h{};h.world=3;h.epoch=2;h.origin=1;const auto b=cl::encode(h,worn);const auto g=share::header(b);check(g&&std::uint8_t(g->type)==cl::type,"a message of its own number");const auto v=cl::decode(b);check(v&&*v==worn,"the room hears it right");
    auto wild=b;wild[wild.size()-2]=200;const auto w=cl::decode(wild);check(w&&!w->hat&&w->glasses==worn.glasses,"an unknown hat is no hat");check(!cl::decode(std::span(b).first(b.size()-1)),"a cut message is nothing");
    std::printf("%s %d/%d\n",good==all?"PASS":"FAIL",good,all);return good!=all;}
