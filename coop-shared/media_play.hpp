// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Playing songs and films for the DJ table and the TVs. All the slow work is on its own threads (media_play.cpp).
#include "media_wire.hpp"
#include <memory>
namespace slycoop::media {
std::string plain_path(const std::string& folder,const std::string& file);   // "" when there is no such file
class Song {   // one song, heard here
public:
    Song();~Song();
    void play(const std::string& path,bool own,U32 from_ms,bool send);   // send: also hand out its blocks
    void listen();                       // a friend's own song: it comes in blocks
    void hear(const Sound& s);
    void stop();
    void volume(float g);
    bool ended()const;U32 at_ms()const;
    std::vector<Sound> take();           // blocks for the friends
private:struct Work;std::shared_ptr<Work> w_;float g_=0;
};
class Film {
public:
    Film();~Film();
    void play(const std::string& video,const std::string& sound,U32 from_ms);
    void stop();
    void volume(float g);
    bool ended()const;U32 at_ms()const;
    bool picture(std::vector<U8>& rgba,int& w,int& h);   // true: a new one
private:struct Work;std::shared_ptr<Work> w_;float g_=0;
};
}
