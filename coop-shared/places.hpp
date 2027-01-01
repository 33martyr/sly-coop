// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// F4: who to play as, and where to go. The game fills the lists, the menu shows them and leaves the choice here.
#include <string>
#include <vector>
namespace slycoop::places {
struct Who{std::string name;int oid=0,guest=0;bool can=false,now=false;};   // oid: a thief of this map; guest: one of SafeHouse's other models (looks::wanted)
inline std::vector<Who> people;inline int pick=-1;inline std::string people_note;
struct Land{int world;const char* name;};
inline std::vector<Land> lands;inline int go=-1,here=-1;inline bool host=true;inline std::string lands_note;
// Main maps first, as the games tell their story; then the insides. Left out: the front ends, and maps that only run a small game.
inline constexpr Land sly2[]={{2,"Paris"},{8,"India: the palace"},{12,"India: the temple"},{14,"Prague: the prison"},{17,"Prague: the castle"},{27,"Canada: the trains"},{32,"Canada: the sawmill"},{38,"The blimp"},
    {0,"Cairo museum"},{3,"Paris: wine cellar"},{4,"Paris: disco"},{5,"Paris: the heist"},{6,"Paris: Moulin Rouge"},{7,"Paris: water pump"},{9,"India: inside the palace"},{10,"India: palace basement"},{11,"India: ballroom"},{13,"India: inside the temple"},
    {15,"Prague: inside the prison"},{16,"Prague: the vault"},{21,"Prague: wolf tomb"},{28,"Canada: train cabins"},{35,"Canada: lighthouse"},{36,"Canada: bear cave"},{39,"Inside the blimp"}};
inline constexpr Land sly3[]={{3,"Venice"},{8,"The Outback"},{15,"Holland"},{23,"China"},{31,"Blood Bath Bay"},{35,"Kaine Island"},
    {4,"Venice: canals"},{5,"Venice: apartment"},{7,"Venice: police station"},{9,"Outback: quarry"},{10,"Outback: arena"},{11,"Outback: first cave"},{12,"Outback: second cave"},{13,"Outback: bar"},{14,"Outback: Murray's cave"},
    {17,"Holland: first hangar"},{18,"Holland: second hangar"},{19,"Holland: third hangar"},{20,"Holland: sewer"},{26,"China: forest"},{27,"China: apartment"},{28,"China: first hall"},{29,"China: second hall"},{37,"Kaine Island: vault"}};
}
