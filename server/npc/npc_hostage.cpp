/*
npc_hostage.cpp - Tactical Force P15cm.1: CNpcHostage, the hostage of a hostage rescue round (see npc_hostage.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_hostage.h"
#include "npc/tf_npc_spawner.h"
#include "tf_hostage_server.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_map_filter.h"
#include <string.h>
#include <stdlib.h>

BEGIN_DATADESC( CNpcHostage )
	DEFINE_FIELD( m_hLeader, FIELD_EHANDLE ),
	DEFINE_FIELD( m_bRescued, FIELD_INTEGER ),
	DEFINE_FIELD( m_bDying, FIELD_INTEGER ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( hostage_entity, CNpcHostage );

namespace
{
const Vector kHostageMins( -10.0f, -10.0f, 0.0f ), kHostageMaxs( 10.0f, 10.0f, 62.0f );	// the Counter-Strike hostage hull, the origin at the feet
}

void CNpcHostage::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "trait" ))
	{
		strncpy( m_traitText, pkvd->szValue, sizeof( m_traitText ) - 1 );
		m_traitText[sizeof( m_traitText ) - 1] = 0;
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

void CNpcHostage::Precache( void )
{
	// the model of the hostage: the mapper's "model" key when the file exists, else the one of its characteristic (tf_hostage_rules::ModelFor)
	const char *want = pev->model ? STRING( pev->model ) : "";
	const char *model = ( want[0] && tf_npc_spawner::ModelPresent( want )) ? want : tf_hostage_rules::ModelFor( m_trait );
	PRECACHE_MODEL( (char *)model );
	PRECACHE_SOUND( "common/npc_step1.wav" );
	PRECACHE_SOUND( "common/bodydrop1.wav" );
	PRECACHE_SOUND( "common/bodydrop2.wav" );
	m_szModelInUse = model;
}

void CNpcHostage::Spawn( void )
{
	// what a round start needs to put this hostage back (the mapper's keys, taken before SET_MODEL rewrites pev->model)
	tf_hostage_server::Record rec = {};
	rec.origin = pev->origin;
	rec.angles = pev->angles;
	rec.skin = pev->skin;
	rec.body = pev->body;
	if( pev->model )
	{
		strncpy( rec.model, STRING( pev->model ), sizeof( rec.model ) - 1 );
		if( rec.model[0] == '*' )
			rec.model[0] = 0;	// a brush model is never a hostage model
	}
	strncpy( rec.trait, m_traitText, sizeof( rec.trait ) - 1 );

	// H14: the characteristic stays hidden from players; a mapper's "trait" names it, anything else (random, none) is drawn at every round start
	if( !tf_hostage_rules::TraitFromName( m_traitText, m_trait ))
		m_trait = (tf_hostage_rules::Trait)RANDOM_LONG( 0, (int)tf_hostage_rules::Trait::Count - 1 );

	if( rec.model[0] && !tf_npc_spawner::ModelPresent( rec.model ))
		rec.model[0] = 0;
	pev->model = rec.model[0] ? MAKE_STRING( rec.model ) : 0;
	Precache();
	if( !tf_npc_spawner::ModelPresent( m_szModelInUse ))
	{
		ALERT( at_console, "TFHOSTAGE model %s is not installed (scripts\\import-dev-assets.bat): the hostage is removed\n", m_szModelInUse );
		pev->flags |= FL_KILLME;
		return;
	}
	pev->model = 0;
	SET_MODEL( ENT( pev ), m_szModelInUse );
	UTIL_SetSize( pev, kHostageMins, kHostageMaxs );

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_STEP;
	m_bloodColor = BLOOD_COLOR_RED;
	pev->max_health = tf_hostage_rules::kHealth;
	pev->health = pev->max_health;
	pev->view_ofs = Vector( 0, 0, 56 );
	m_flFieldOfView = 0.5f;
	m_MonsterState = MONSTERSTATE_NONE;
	m_iTfTeam = TF_NPC_NO_TEAM;
	m_iTfMission = 0;
	if( m_ability == 0 )
		m_ability = DefaultAbilities();
	m_flTfLastContact = gpGlobals->time;
	if( !AnchorWasSet())
		SetAnchor( GetAbsOrigin());
	SetBodygroup( 0, pev->body );	// the mapper's body (hostage.mdl: the sub-model) and skin stay as set
	MonsterInit();

	if( !( pev->flags & FL_KILLME ) && tf_map_filter::LoadingMapEntities())
	{
		tf_hostage_server::NoteMapHostage( rec );
	}
	if( !( pev->flags & FL_KILLME ))
		ALERT( at_aiconsole, "TFHOSTAGE spawn ent=%d origin=(%.0f %.0f %.0f) model=%s trait=%s\n", entindex(), pev->origin.x, pev->origin.y, pev->origin.z, m_szModelInUse, tf_hostage_rules::TraitName( m_trait ));
}

Schedule_t *CNpcHostage::GetSchedule( void )
{
	if( pev->deadflag != DEAD_NO || m_MonsterState == MONSTERSTATE_DEAD || m_MonsterState == MONSTERSTATE_SCRIPT )
		return BaseClass::GetSchedule();
	return GetScheduleOfType( SCHED_IDLE_STAND );
}

Schedule_t *CNpcHostage::CombatSchedule( CBaseEntity *pEnemy )
{
	return GetScheduleOfType( SCHED_IDLE_STAND );
}

void CNpcHostage::SetLeader( CBaseEntity *leader )
{
	m_hLeader = leader;
}

void CNpcHostage::Killed( entvars_t *pevAttacker, int iGib )
{
	const bool first = !HasMemory( bits_MEMORY_KILLED );
	m_bDying = 1;
	BaseClass::Killed( pevAttacker, iGib );
	if( !first || m_bRescued )
		return;
	m_hLeader = nullptr;
	CBaseEntity *attacker = FNullEnt( pevAttacker ) ? nullptr : CBaseEntity::Instance( pevAttacker );
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->OnHostageKilled( this, attacker );
}

void CNpcHostage::Rescue( void )
{
	if( m_bRescued || pev->deadflag != DEAD_NO )
		return;
	m_bRescued = 1;
	CBaseEntity *leader = m_hLeader;
	CBasePlayer *player = leader && leader->IsPlayer() ? (CBasePlayer *)leader : nullptr;
	m_hLeader = nullptr;
	pev->solid = SOLID_NOT;
	pev->takedamage = DAMAGE_NO;
	pev->effects |= EF_NODRAW;
	UTIL_Remove( this );	// FL_KILLME at once: the round count no longer sees it as alive
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->OnHostageRescued( this, player );
}

void CNpcHostage::MonsterThink( void )
{
	BaseClass::MonsterThink();
	if( pev->deadflag != DEAD_NO || ( pev->flags & FL_KILLME ) || m_bRescued )
		return;
	CBaseEntity *leader = m_hLeader;
	if( !leader )
		return;
	if( !leader->IsAlive())
	{
		m_hLeader = nullptr;
		return;
	}
#ifdef TF_DEV_TESTS
	if( m_bDevFollow )
	{
		// the shell's straight-line follow (test build only): 16 u steps at the player's run speed toward the leader, stopping 64 u from him
		Vector to = leader->GetAbsOrigin() - GetAbsOrigin();
		to.z = 0.0f;
		const float d = to.Length();
		if( d > 64.0f )
		{
			MakeIdealYaw( leader->GetAbsOrigin());
			ChangeYaw( pev->yaw_speed );
			UTIL_MoveToOrigin( ENT( pev ), Vector( leader->GetAbsOrigin().x, leader->GetAbsOrigin().y, GetAbsOrigin().z ), 14.0f, MOVE_NORMAL );
		}
	}
#endif
	if( gpGlobals->time < m_flTfNextRescueCheck )
		return;
	m_flTfNextRescueCheck = gpGlobals->time + 0.1f;
	if( tf_hostage_server::InRescueZone( GetAbsOrigin()) || tf_hostage_server::InRescueZone(( pev->absmin + pev->absmax ) * 0.5f ))
		Rescue();
}
