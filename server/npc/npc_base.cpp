/*
npc_base.cpp - Tactical Force P14c: CNpcBase (see npc_base.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_base.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_team.h"
#include <stdlib.h>

BEGIN_DATADESC( CNpcBase )
	DEFINE_FIELD( m_iTfTeam, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfTeamSet, FIELD_INTEGER ),
END_DATADESC()

void CNpcBase::SetMaxHealth( float value )
{
	if( !( value > 0.0f ))
		return;
	pev->max_health = value;
	if( pev->health > value )
		pev->health = value;
}

void CNpcBase::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "team" ))
	{
		SetTeam( atoi( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "max_health" ))
	{
		const float v = (float)atof( pkvd->szValue );
		if( v > 0.0f )
			pev->max_health = v;
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

int CNpcBase::TeamOf( CBaseEntity *pEntity )
{
	const CNpcBase *npc = pEntity ? dynamic_cast<CNpcBase *>( pEntity ) : nullptr;
	return npc ? npc->Team() : tf_npc_team::kNoTeam;	// players (and anything else) have no NPC team
}

int CNpcBase::IRelationship( CBaseEntity *pTarget )
{
	if( !pTarget )
		return R_NO;
	const bool isPlayer = pTarget->IsPlayer();
	const bool isNpc = !isPlayer && dynamic_cast<CNpcBase *>( pTarget ) != nullptr;
	if( !isPlayer && !isNpc )
		return BaseClass::IRelationship( pTarget );		// a Half-Life monster: the class table

	const bool alive = pTarget->pev->deadflag == DEAD_NO && pTarget->pev->health > 0 && !FBitSet( pTarget->pev->flags, FL_SPECTATOR );
	switch( tf_npc_team::Relationship( m_iTfTeam, TeamOf( pTarget ), isNpc, alive ))
	{
	case tf_npc_team::Relation::Ally: return R_AL;
	case tf_npc_team::Relation::Enemy: return R_HT;
	default: return R_NO;
	}
}

BOOL CNpcBase::TF_MonsterAllowed( void )
{
	return tf_npc_spawner::Enabled() ? TRUE : FALSE;
}
