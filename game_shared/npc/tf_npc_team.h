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
#include "tf_team.h"

namespace tf_npc_team
{
constexpr int kNoTeam = tf_team::kNone;
enum class Relation { Ally, Enemy, Ignore };

// otherAliveTarget: false for a dead monster, a dead player or a spectator (never a target). otherIsNpc: false = a player.
Relation Relationship( int selfTeam, int otherTeam, bool otherIsNpc, bool otherAliveTarget );
bool SameTeam( int a, int b );		// a == b && a >= 0

// P14r: a faction next to the team. NPCs of the same non-zero faction are allies whatever their teams (the zombies never fight each other).
constexpr int kFactionNone = 0, kFactionZombie = 1;
struct Party { int team; int faction; };
Relation Relationship( const Party &self, const Party &other, bool otherIsNpc, bool otherAliveTarget );
}
