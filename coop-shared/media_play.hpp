// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Playing songs and films for the DJ table and the TVs. All the slow work is on its own threads (media_play.cpp).
#include "media_wire.hpp"
#include <memory>
namespace slycoop::media {
std::string told(const wchar_t* name);   // an environment value, in UTF-8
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
// Gets one YouTube film with the two programs the player has put in `tools`; nothing happens without them.
class Fetch {
public:
    enum class Is{idle,busy,done,failed};
    ~Fetch();
    static bool ready(const std::string& tools);
    void start(const std::string& tools,const std::string& cache,const std::string& id);
    void stop();
    Is is()const;std::string title()const,path()const,why()const;
private:struct Work;std::shared_ptr<Work> w_;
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
