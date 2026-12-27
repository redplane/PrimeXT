/*
tf_team_vote.h - Tactical Force P15cn.1: the rules of the Team stage of the end-of-match vote (pure, no engine calls)
The Team stage runs between the Map and the Weather stage when the next map is played with teams (Default, Team Deathmatch, Ghost). Three tiles: Rebel, Special Force, Random
(Ghost: "Ghosts (Rebel)", "Special Force", "Random"). Random counts as a pick for the early close but is no vote for the team placement (P15cn.2).
Compiled into the server DLL (the stage), the client DLL (the self-test) and the menu DLL (labels through tf_map_vote.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_teams.h"
#include <string>

namespace tf_team_vote
{
enum class Pick : unsigned char { None = 0, Rebel = 1, SpecialForce = 2, Random = 3 };	// the tile number on the wire (1..3)
constexpr int kOptions = 3;

// one connected human at the close of the stage; order: a larger number was picked later, 0 = never picked
struct Voter { int slot; int userId; Pick pick; unsigned order; };

// does the Team stage run before the match that `next` (tf_game_mode::Resolve of the next map and game play, multiplayer) describes? Modes with Rebel / Special Force
// teams: bomb defuse, team rounds, hostage rescue, VIP, team deathmatch (Ghost is an overlay on the mission modes). Classic, Free For All and Zombie: no
bool StageApplies( const tf_game_mode::Resolution &next );
const char *OptionLabel( Pick p, bool ghost );	// "Rebel" ("Ghosts (Rebel)" for ghost), "Special Force", "Random"; "" for None
const char *TeamLabel( tf_teams::Team t, bool ghost );	// "Rebel" ("Ghosts (Rebel)" for ghost), "Special Force"; "" for Unassigned
bool IsTeamLabel( const std::string &s );	// exactly "Rebel", "Ghosts (Rebel)" or "Special Force"
Pick PickFromOption( int option );	// 1..3; anything else None
const char *PickLogName( Pick p );	// "none", "rebel", "sf", "random"
bool IsVote( Pick p );	// Rebel or Special Force (Random is treated as no vote)
}
