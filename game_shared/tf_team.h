/*
tf_team.h - Tactical Force: the team numbers (pure, no engine calls)
One list for every side of the game: the real players (a later team-play task), the player-model NPCs and the human NPCs. A team is an integer;
the same team (>= 0) is allied, everything else fights (tf_npc_team::Relationship). A mapper or tf_dev_npc_spawn team=<n> may still use any other
number >= 0.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_team
{
enum Team : int
{
	kNone = -1,		// no team: hostile to everyone (and to everyone else with no team)
	kBlackOps = 12,		// the Black Ops (npc_blackops) by default
	kZombie = 13,		// the zombies (npc_zombie) by default
};
}
