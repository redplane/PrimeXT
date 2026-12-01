/*
tf_npc_team.cpp - Tactical Force P14d: who an NPC fights (see tf_npc_team.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_team.h"

namespace tf_npc_team
{
bool SameTeam( int a, int b )
{
	return a == b && a >= 0;
}

Relation Relationship( int selfTeam, int otherTeam, bool otherIsNpc, bool otherAliveTarget )
{
	if( !otherAliveTarget )
		return Relation::Ignore;
	if( !otherIsNpc )
		return Relation::Enemy;		// a living player, whatever the NPC team (Q15)
	return SameTeam( selfTeam, otherTeam ) ? Relation::Ally : Relation::Enemy;
}

Relation Relationship( const Party &self, const Party &other, bool otherIsNpc, bool otherAliveTarget )
{
	if( !otherAliveTarget )
		return Relation::Ignore;
	if( otherIsNpc && self.faction != kFactionNone && self.faction == other.faction )
		return Relation::Ally;		// the same faction: allies, whatever the team
	return Relationship( self.team, other.team, otherIsNpc, otherAliveTarget );
}
}
