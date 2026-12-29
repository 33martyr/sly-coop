// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// What the F4 menu needs from the DJ table and the TVs (media.hpp), without the engine.
#include <string>
#include <vector>
namespace slycoop::media {
int menu_asked();                                  // 4 DJ table, 5 TV, 6 mirror: Circle was pressed there; once, else -1
std::vector<std::string> menu_list(bool film);std::string menu_now(bool film);void menu_pick(bool film,int row);   // -1: stop
void menu_folder();                                // shows the folder for one's own songs
}
