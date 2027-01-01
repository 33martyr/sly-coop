// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The tips of the loading screen, and the one a newcomer reads in the chat. Short: two lines on the screen at most.
#include <cstdint>
#include <iterator>
namespace slycoop::tips {
inline constexpr const char* all[]={
    "G shows the emotes. A number plays one, G again repeats it.",
    "F4 opens the room menu: players, colours, options.",
    "T is for chat. Up and Down show older lines.",
    "A friend is down in a mission? Stand by them and hold Circle.",
    "End opens the object builder. Everybody sees what you place.",
    "Three Squares and then a Triangle with the dual canes: the spin.",
    "In PvP, hold L2 to face the nearest friend.",
    "Every character has colours of their own: F4, Customize.",
    "F4 lists everybody you can play as on this map.",
    "In free roam, F4 takes the whole room to another map.",
    "Hold Tab to see who plays as whom, and who knocked out the most guards.",
    "F6 in the builder keeps what you built for the next time.",
    "Murray can lift a friend who plays Bentley, and throw him: Circle.",
    "The builder has a DJ table, a TV and a mirror.",
    "Cops and Robbers is in the room menu: F4."};
inline constexpr unsigned count=unsigned(std::size(all));
// Each tip once before one comes back: a fixed step through the list, from a start that differs each time.
inline const char* next(std::uint64_t seed){static unsigned at=unsigned(seed%count);at=(at+4)%count;return all[at];}
static_assert(count%2==1,"the step of 4 has to reach every tip");
}
