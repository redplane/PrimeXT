/*
npc_human.cpp - Tactical Force P14c: CNpcHuman (see npc_human.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_human.h"
#include "npc/tf_npc_spawner.h"
#include "monsterevent.h"
#include "weapons.h"
#include "player.h"
#include "gamerules.h"
#include "decals.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_speed.h"
#include <stdlib.h>
#include <string.h>

using namespace tf_nav;

BEGIN_DATADESC( CNpcHuman )
	DEFINE_FIELD( m_ability, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfWeaponId, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfClip, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfHead, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfSmgChance, FIELD_FLOAT ),
	DEFINE_FIELD( m_flNextFlinch, FIELD_TIME ),
END_DATADESC()

//=========================================================
// The patrol schedule: wait, pick a random reachable waypoint far enough away, plan, walk, repeat
//=========================================================
static Task_t tlTfPatrol[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_SET_ACTIVITY,		(float)ACT_IDLE },
	{ TASK_WAIT,			(float)2 },
	{ TASK_WAIT_RANDOM,		(float)3 },
	{ TASK_TF_PICK_PATROL_GOAL,	0 },
	{ TASK_TF_BUILD_PATH,		0 },
	{ TASK_WALK_PATH,		0 },
	{ TASK_WAIT_FOR_MOVEMENT,	0 },
};

static Schedule_t slTfPatrol[] =
{
	{
		tlTfPatrol,
		ARRAYSIZE( tlTfPatrol ),
		bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE,
		0,
		"TfPatrol"
	},
};

DEFINE_CUSTOM_SCHEDULES( CNpcHuman )
{
	slTfPatrol,
};

IMPLEMENT_CUSTOM_SCHEDULES( CNpcHuman, CNpcBase );

//=========================================================
// Keyvalues, precache, spawn
//=========================================================
void CNpcHuman::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "ability" ))
	{
		const unsigned long v = strtoul( pkvd->szValue, nullptr, 0 );
		if( v == 0 || v > 0x7Ful )
			ALERT( at_console, "TFNPC keyvalue ability=%s invalid, using the type default\n", pkvd->szValue );
		else
			m_ability = (AbilityMask)v;
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "weapon" ))
	{
		m_pForcedWeapon = tf_npc_loadout::ForCode( pkvd->szValue );
		if( !m_pForcedWeapon )
			ALERT( at_console, "TFNPC keyvalue weapon=%s is not an NPC weapon, picking at random\n", pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "smg_chance" ))
	{
		m_flTfSmgChance = tf_npc::ClampChance( (float)atof( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

void CNpcHuman::Precache( void )
{
	PRECACHE_MODEL( (char *)Type().model );
	PRECACHE_SOUND( "common/npc_step1.wav" );
	PRECACHE_SOUND( "common/npc_step2.wav" );
	PRECACHE_SOUND( "common/npc_step3.wav" );
	PRECACHE_SOUND( "common/npc_step4.wav" );
	PRECACHE_SOUND( "common/bodydrop1.wav" );
	PRECACHE_SOUND( "common/bodydrop2.wav" );
	PRECACHE_SOUND( "common/bodydrop3.wav" );
	PRECACHE_SOUND( "common/bodydrop4.wav" );
}

void CNpcHuman::Spawn( void )
{
	const tf_npc::NpcType &t = Type();
	Precache();
	SET_MODEL( ENT( pev ), t.model );
	UTIL_SetSize( pev, VEC_HUMAN_HULL_MIN, VEC_HUMAN_HULL_MAX );

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_STEP;
	m_bloodColor = BLOOD_COLOR_RED;
	if( !( pev->max_health > 0.0f ))
		pev->max_health = t.maxHealth;
	pev->health = pev->max_health;
	pev->view_ofs = Vector( 0, 0, 64 );
	m_flFieldOfView = 0.5f;
	m_MonsterState = MONSTERSTATE_NONE;
	if( m_iTfTeam == TF_NPC_NO_TEAM )
		m_iTfTeam = t.defaultTeam;
	if( m_ability == 0 )
		m_ability = t.abilities;
	if( m_flTfSmgChance == 50.0f && t.smgChance != 50.0f )
		m_flTfSmgChance = t.smgChance;

	// one weapon: forced by a keyvalue or the spawner, otherwise rolled by the SMG chance (P14c Q4)
	const tf_weapon_registry::WeaponEntry *w = m_pForcedWeapon;
	if( !w )
		w = tf_npc_loadout::PickWeapon( m_flTfSmgChance, RANDOM_FLOAT( 0.0f, 0.9999f ), RANDOM_FLOAT( 0.0f, 0.9999f ));
	if( w )
	{
		m_iTfWeaponId = w->weaponId;
		m_iTfClip = -1;
		pev->weaponmodel = MAKE_STRING( w->playerModel );
	}

	// bare hands: the weapons body group blank; a random head
	SetBodygroup( t.weaponsBodygroup, t.weaponsBlankValue );
	m_iTfHead = t.headCount > 0 ? RANDOM_LONG( 0, t.headCount - 1 ) : 0;
	SetBodygroup( t.headBodygroup, m_iTfHead );

	MonsterInit();

	if( !FBitSet( pev->flags, FL_KILLME ))
	{
		char abil[64];
		FormatAbilities( m_ability, abil, sizeof( abil ));
		const int node = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() ) : -1;
		ALERT( at_console, "TFNPC spawn idx=%d type=%s weapon=%s ability=%s health=%g team=%d head=%d node=%d wmodel=%d\n", entindex(), t.code,
			w ? w->code : "none", abil, pev->max_health, m_iTfTeam, m_iTfHead, node, pev->weaponmodel ? MODEL_INDEX( STRING( pev->weaponmodel )) : 0 );
	}
}

//=========================================================
// Damage: the player hit-group multipliers (P14c Q9)
//=========================================================
void CNpcHuman::TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType )
{
	if( !pev->takedamage )
		return;
	m_LastHitGroup = ptr->iHitgroup;
	flDamage *= tf_ballistics::PlayerHitgroupMultiplier( ptr->iHitgroup );
	SpawnBlood( ptr->vecEndPos, BloodColor(), flDamage );
	TraceBleed( flDamage, vecDir, ptr, bitsDamageType );
	AddMultiDamage( pevAttacker, this, flDamage, bitsDamageType );
}

//=========================================================
// Death: the weapon drops first (loaded rounds only, like a player), then the model's death animations
//=========================================================
void CNpcHuman::TF_DropNpcWeapon( void )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfWeaponId );
	if( !e )
		return;

	CBaseEntity *pEnt = CreateEntityByName( e->classname );
	if( !pEnt )
		return;
	const Vector at = GetAbsOrigin() + Vector( 0, 0, 36 );
	pEnt->SetAbsOrigin( at );
	pEnt->pev->spawnflags |= SF_NORESPAWN;
	if( DispatchSpawn( pEnt->edict() ) < 0 )
		return;

	CBasePlayerItem *pItem = dynamic_cast<CBasePlayerItem *>( pEnt );
	CBasePlayerWeapon *pWeapon = pItem ? dynamic_cast<CBasePlayerWeapon *>( pItem->GetWeaponPtr() ) : nullptr;
	if( !pItem || !pWeapon || !pWeapon->m_pWeaponContext )
	{
		UTIL_Remove( pEnt );
		return;
	}
	if( m_iTfClip < 0 || m_iTfClip > pWeapon->m_pWeaponContext->iMaxClip() )
		m_iTfClip = pWeapon->m_pWeaponContext->iMaxClip();
	pWeapon->m_pWeaponContext->m_iClip = m_iTfClip;
	pWeapon->m_pWeaponContext->m_iDefaultAmmo = 0;	// a dropped weapon brings its own rounds only (P12m)

	UTIL_MakeVectors( GetAbsAngles() );
	CWeaponBox *pBox = TF_PackWeaponInBox( pItem, at, GetAbsAngles(), gpGlobals->v_forward * 60.0f + Vector( 0, 0, 80 ), edict(), 0 );
	ALERT( at_console, "TFNPC death idx=%d weapon=%s clip=%d box=%d\n", entindex(), e->code, m_iTfClip, pBox ? pBox->entindex() : 0 );
}

void CNpcHuman::Killed( entvars_t *pevAttacker, int iGib )
{
	if( !HasMemory( bits_MEMORY_KILLED ))
	{
		TF_DropNpcWeapon();
		pev->weaponmodel = 0;
		m_iTfWeaponId = 0;
		m_navFollower.Clear();
	}
	BaseClass::Killed( pevAttacker, iGib );
}

//=========================================================
// Speeds (P14c Q7): the same as a player holding the same weapon
//=========================================================
float CNpcHuman::WantedSpeed( bool run ) const
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfWeaponId );
	const float penalty = e ? tf_speed::PenaltyFromWeight( e->weightKg ) : 0.0f;
	return run ? tf_npc::RunSpeed( penalty ) : tf_npc::WalkSpeed( penalty );
}

void CNpcHuman::SetActivity( Activity NewActivity )
{
	BaseClass::SetActivity( NewActivity );
	if(( NewActivity == ACT_WALK || NewActivity == ACT_RUN ) && m_flGroundSpeed > 1.0f )
		pev->framerate = WantedSpeed( NewActivity == ACT_RUN ) / m_flGroundSpeed;
}

void CNpcHuman::MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval )
{
	if(( m_movementActivity == ACT_WALK || m_movementActivity == ACT_RUN ) && m_flGroundSpeed > 1.0f )
		pev->framerate = WantedSpeed( m_movementActivity == ACT_RUN ) / m_flGroundSpeed;
	BaseClass::MoveExecute( pTargetEnt, vecDir, flInterval );
}

//=========================================================
// The navigation adapter: the only place the NPC meets tf_nav (P14b)
//=========================================================
BOOL CNpcHuman::FillRouteFromFollower( int flags )
{
	int nodes[ROUTE_SIZE];
	const int n = m_navFollower.RemainingWindow( nodes, ROUTE_SIZE - 1 );
	const tf_nav::Graph &g = tf_nav_world::Graph();

	RouteNew();
	m_movementGoal = RouteClassify( flags );
	int out = 0;
	for( int i = 0; i < n && out < ROUTE_SIZE - 1; i++ )
	{
		m_Route[out].vecLocation = tf_nav_world::ToVector( g.At( nodes[i] ).floor );
		m_Route[out].iType = flags;
		out++;
	}
	const bool reachesEnd = n == 0 || nodes[n - 1] == m_navFollower.GoalNode();
	if( reachesEnd )
	{
		m_Route[out].vecLocation = tf_nav_world::ToVector( m_navFollower.FinalGoal() );
		m_Route[out].iType = flags | bits_MF_IS_GOAL;
		out++;
	}
	if( out < ROUTE_SIZE )
		m_Route[out].iType = 0;
	return out > 0;
}

BOOL CNpcHuman::BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget )
{
	if( !tf_nav_world::Loaded())
		return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );

	const int from = tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() );
	const int to = tf_nav_world::NearestReachableNode( vecGoal, m_ability, edict() );
	if( from < 0 || to < 0 )
		return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );

	float flDist;
	if( CheckLocalMove( GetAbsOrigin(), vecGoal, pTarget, &flDist ) == LOCALMOVE_VALID )
	{
		m_navFollower.Clear();
		return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );	// a straight walk: the single-segment route
	}

	Path *path = new Path();
	const SearchResult r = tf_nav_world::FindPath( from, to, m_ability, &m_navBlacklist, gpGlobals->time, *path );
	BOOL ok = FALSE;
	if( r == SearchResult::Found && path->count > 0 )
	{
		m_navFollower.Start( tf_nav_world::Graph(), *path, m_ability, tf_nav_world::FromVector( vecGoal ), gpGlobals->time, (unsigned)RANDOM_LONG( 1, 0x7fffffff ));
		m_vecMoveGoal = vecGoal;
		ok = FillRouteFromFollower( iMoveFlag );
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC path idx=%d from=%d to=%d nodes=%d cost=%.0f\n", entindex(), from, to, path->count, path->cost );
	}
	else if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC path idx=%d from=%d to=%d result=%s\n", entindex(), from, to, SearchResultName( r ));
	delete path;
	return ok;	// Busy (budget) or no path: false, the schedule fails and re-asks
}

BOOL CNpcHuman::FRefreshRoute( void )
{
	if( m_navFollower.Active() && m_movementGoal == MOVEGOAL_LOCATION )
		return FillRouteFromFollower( bits_MF_TO_LOCATION );
	return BaseClass::FRefreshRoute();
}

void CNpcHuman::HandleStuck( const Steer &steer )
{
	if( steer.blockedFrom >= 0 && steer.blockedTo >= 0 )
	{
		tf_nav_world::ReportStuck( m_ability, steer.blockedFrom, steer.blockedTo );
		m_navBlacklist.Add( steer.blockedFrom, steer.blockedTo, gpGlobals->time + 30.0f );
	}
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC stuck idx=%d link %d -> %d, re-planning\n", entindex(), steer.blockedFrom, steer.blockedTo );

	const int goalNode = m_navFollower.GoalNode();
	const Vector goal = tf_nav_world::ToVector( m_navFollower.FinalGoal() );
	const int from = tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() );
	Path *path = new Path();
	bool ok = false;
	if( from >= 0 && goalNode >= 0 && tf_nav_world::FindPath( from, goalNode, m_ability, &m_navBlacklist, gpGlobals->time, *path ) == SearchResult::Found && path->count > 0 )
	{
		m_navFollower.Start( tf_nav_world::Graph(), *path, m_ability, tf_nav_world::FromVector( goal ), gpGlobals->time, (unsigned)RANDOM_LONG( 1, 0x7fffffff ));
		m_navFollower.NoteReplan( true );
		ok = FillRouteFromFollower( bits_MF_TO_LOCATION ) != FALSE;
	}
	else
		m_navFollower.NoteReplan( false );
	delete path;
	if( !ok )
	{
		m_navFollower.Clear();
		Stop();
		TaskFail();
	}
}

void CNpcHuman::Move( float flInterval )
{
	if( m_navFollower.Active() && tf_nav_world::Loaded() && m_movementGoal == MOVEGOAL_LOCATION )
	{
		const AgentState as = { tf_nav_world::FromVector( GetAbsOrigin() ), tf_nav_world::FromVector( GetAbsVelocity() ), FBitSet( pev->flags, FL_ONGROUND ) != 0, gpGlobals->time };
		const Steer s = m_navFollower.Update( tf_nav_world::Graph(), as, &tf_nav_world::HullProbe( edict() ));
		if( s.status == Steer::Status::Stuck )
		{
			HandleStuck( s );
			return;
		}
		if( s.status == Steer::Status::Failed )
		{
			if( tf_npc_spawner::DebugLevel() >= 1 )
				ALERT( at_console, "TFNPC path failed idx=%d\n", entindex() );
			m_navFollower.Clear();
			Stop();
			TaskFail();
			return;
		}
		// refill early (two slots left) so the walk does not stop at the end of the 8 slot window
		if( m_iRouteIndex >= ROUTE_SIZE - 3 && !( m_Route[m_iRouteIndex].iType & bits_MF_IS_GOAL ))
			FillRouteFromFollower( bits_MF_TO_LOCATION );
	}
	BaseClass::Move( flInterval );
}

//=========================================================
// Schedules and tasks
//=========================================================
Schedule_t *CNpcHuman::GetSchedule( void )
{
	if( m_MonsterState == MONSTERSTATE_DEAD || m_MonsterState == MONSTERSTATE_SCRIPT )
		return BaseClass::GetSchedule();

	if( HasConditions( bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE ) && gpGlobals->time >= m_flNextFlinch )
	{
		m_flNextFlinch = gpGlobals->time + 1.0f;	// a small flinch at most once per second
		return GetScheduleOfType( SCHED_SMALL_FLINCH );
	}
	return GetScheduleOfType( SCHED_TF_PATROL );
}

Schedule_t *CNpcHuman::GetScheduleOfType( int Type )
{
	if( Type == SCHED_TF_PATROL )
		return &slTfPatrol[0];
	return BaseClass::GetScheduleOfType( Type );
}

void CNpcHuman::StartTask( Task_t *pTask )
{
	switch( pTask->iTask )
	{
	case TASK_TF_PICK_PATROL_GOAL:
	{
		if( !tf_nav_world::Loaded())
		{
			TaskFail();
			break;
		}
		const int start = tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() );
		int goal = -1;
		if( start >= 0 )
		{
			goal = tf_nav::PickRandomNode( tf_nav_world::Graph(), start, m_ability, 512.0f, RANDOM_FLOAT( 0.0f, 0.9999f ));
			if( goal < 0 )
				goal = tf_nav::PickRandomNode( tf_nav_world::Graph(), start, m_ability, 128.0f, RANDOM_FLOAT( 0.0f, 0.9999f ));
		}
		if( goal < 0 )
		{
			TaskFail();
			break;
		}
		m_vecMoveGoal = tf_nav_world::ToVector( tf_nav_world::Graph().At( goal ).floor );
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC patrol idx=%d from=%d goal=%d\n", entindex(), start, goal );
		TaskComplete();
		break;
	}
	case TASK_TF_BUILD_PATH:
		m_movementActivity = ACT_WALK;
		m_moveWaitTime = 2.0f;
		if( BuildRoute( m_vecMoveGoal, bits_MF_TO_LOCATION, nullptr ))
			TaskComplete();
		else
			TaskFail();
		break;
	default:
		BaseClass::StartTask( pTask );
		break;
	}
}

void CNpcHuman::HandleAnimEvent( MonsterEvent_t *pEvent )
{
	switch( pEvent->event )
	{
	case 4: case 5: case 6: case 5001:
		break;	// the model's grunt shoot and muzzle flash events: the NPC fires by its own weapon timer (P14d)
	default:
		BaseClass::HandleAnimEvent( pEvent );
		break;
	}
}

void CNpcHuman::LogInfo( void )
{
	char abil[64];
	FormatAbilities( m_ability, abil, sizeof( abil ));
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfWeaponId );
	const int node = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() ) : -1;
	ALERT( at_console, "TFNPC info idx=%d type=%s weapon=%s ability=%s health=%g/%g team=%d dead=%d patrolling=%d node=%d goal=%d origin=%.0f %.0f %.0f\n", entindex(), STRING( pev->classname ),
		e ? e->code : "none", abil, pev->health, pev->max_health, m_iTfTeam, pev->deadflag != DEAD_NO ? 1 : 0, m_navFollower.Active() ? 1 : 0, node, m_navFollower.GoalNode(),
		GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z );
}
