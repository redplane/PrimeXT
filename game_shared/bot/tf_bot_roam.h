/*
tf_bot_roam.h - Tactical Force P15bc.2: bots roam the map in the respawn modes (engine-free): the mode rule, the news / hunt rules without the Server
source, and the destination pick that keeps teammates' destinations apart.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_goals.h"
#include "tf_game_mode.h"

namespace tf_bot
{
constexpr float kRoamSpreadDist = 768.0f;		// D4: a destination this far from every teammate's destination is "spread" (half of it in passes 2 and 4)
bool RoamsFreely( tf_game_mode::Mode m );		// D1: TeamDeathmatch, FreeForAll, Classic
bool NewsStartsHunt( KnowSource src, bool roleNone, bool roam );	// D2 a: Seen -> false; Server -> roleNone && !roam; any other source -> true
bool HuntFollows( KnowSource src, bool roam );		// D2 b: Seen -> true; Server -> !roam; any other -> false
struct RoamPickInfo { int pass; float nearestTaken; };	// pass 1..6 (0 = none), nearestTaken: 1e9 when nothing is taken
// D4: the personality weights of PickRoamNode over passes that relax in this order: 1 far + spread, 2 far + half spread, 3 any + spread, 4 any + half spread, 5 far, 6 any.
// Never an enemy input: the pick cannot depend on where an unseen enemy is. -1 when no node but the current one exists.
int PickRoamNodeSpread( const RoamCandidate *c, int n, int current, Personality p, float roll,
	const Vec3 *taken, int nTaken, RoamPickInfo *out = nullptr );
}
