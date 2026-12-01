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
#include "npc/tf_npc_corpse.h"
#include <stdlib.h>

BEGIN_DATADESC( CNpcBase )
	DEFINE_FIELD( m_iTfTeam, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfTeamSet, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfMission, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfMissionSet, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfDefendRadius, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfHuntAfter, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfLastContact, FIELD_TIME ),
	DEFINE_FIELD( m_vecTfAnchor, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_bTfAnchorSet, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfCorpse, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfCorpseFailsafeAt, FIELD_TIME ),
	DEFINE_FIELD( m_flTfCorpseStart, FIELD_TIME ),
	DEFINE_FIELD( m_flTfCorpseRemoveAt, FIELD_TIME ),
	DEFINE_FUNCTION( CorpseThink ),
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
	else if( FStrEq( pkvd->szKeyName, "mission" ))
	{
		tf_npc_mission::MissionMask m = 0;
		bool unknown = false;
		if( tf_npc_mission::Parse( pkvd->szValue, m, &unknown ))
			SetMission( m );
		else
			ALERT( at_console, "TFNPC mission keyvalue '%s' has no valid name or number, using the default\n", pkvd->szValue );
		if( unknown )
			ALERT( at_console, "TFNPC mission unknown name in '%s' ignored\n", pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "defend_radius" ))
	{
		SetDefendRadius( (float)atof( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "hunt_after" ))
	{
		SetHuntAfter( (float)atof( pkvd->szValue ));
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

//=========================================================
// P14h: corpse removal
//=========================================================
void CNpcBase::Killed( entvars_t *pevAttacker, int iGib )
{
	const bool first = !HasMemory( bits_MEMORY_KILLED );
	const bool gibbed = first && ShouldGibMonster( iGib );
	BaseClass::Killed( pevAttacker, iGib );
	// a gibbed NPC is removed by the Half-Life code; a second Killed call keeps the first one's times
	if( first && !gibbed && m_iTfCorpse == 0 && !FBitSet( pev->flags, FL_KILLME ))
	{
		m_iTfCorpse = 1;
		m_flTfCorpseFailsafeAt = gpGlobals->time + tf_npc::kCorpseFailsafe;
	}
}

void CNpcBase::RunTask( Task_t *pTask )
{
	BaseClass::RunTask( pTask );
	// TASK_DIE sets DEAD_DEAD and clears the think when the death animation ends: the count starts here
	if( pTask->iTask == TASK_DIE && pev->deadflag == DEAD_DEAD && m_iTfCorpse == 1 )
		ArmCorpseTimer( gpGlobals->time );
}

void CNpcBase::MonsterThink( void )
{
	BaseClass::MonsterThink();
	// the animation did not end in time: start the count anyway (the think still runs)
	if( m_iTfCorpse == 1 && tf_npc::CorpseFailsafeDue( gpGlobals->time, m_flTfCorpseFailsafeAt, false ))
		ArmCorpseTimer( gpGlobals->time );
}

void CNpcBase::ArmCorpseTimer( float animEndTime )
{
	m_iTfCorpse = 2;
	m_flTfCorpseStart = animEndTime;
	const float at = tf_npc::CorpseRemoveAt( animEndTime, tf_npc_spawner::CorpseTime() );	// the setting is read once, here
	if( at < 0.0f )
	{
		m_flTfCorpseRemoveAt = 0.0f;	// kept
		return;
	}
	m_flTfCorpseRemoveAt = at;
	SetThink( &CNpcBase::CorpseThink );
	pev->nextthink = at;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC corpse armed idx=%d at=%.2f in=%.1f\n", entindex(), at, at - gpGlobals->time );
}

void CNpcBase::CorpseThink( void )
{
	ALERT( at_console, "TFNPC corpse removed idx=%d after=%.1f\n", entindex(), gpGlobals->time - m_flTfCorpseStart );
	UTIL_Remove( this );
}
