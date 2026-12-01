/*
tf_npc_team.h - Tactical Force P14d: who an NPC fights (pure, no engine calls)
Every NPC has a team (an integer, -1 = no team). NPCs of the same team (>= 0) are allies and never attack or damage each other; every
other NPC pairing is hostile, and so is every living player (players count as "no team" for NPCs, P14d Q15; the engine side asks
CNpcBase for a player's team in one place, so a later co-op or player-team task changes only that function).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_npc_team
{
constexpr int kNoTeam = -1;
enum class Relation { Ally, Enemy, Ignore };

// otherAliveTarget: false for a dead monster, a dead player or a spectator (never a target). otherIsNpc: false = a player.
Relation Relationship( int selfTeam, int otherTeam, bool otherIsNpc, bool otherAliveTarget );
bool SameTeam( int a, int b );		// a == b && a >= 0
}
