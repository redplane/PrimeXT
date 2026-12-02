/*
npc_zombie.cpp - Tactical Force P14r: CBaseNpcPlayerZombie (see npc_zombie.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_zombie.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_weapon.h"
#include "weapons.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

BEGIN_DATADESC( CBaseNpcPlayerZombie )
	DEFINE_FIELD( m_flTfNextPrimary, FIELD_TIME ),
	DEFINE_FIELD( m_flTfNextSecondary, FIELD_TIME ),
	DEFINE_FIELD( m_flTfReactUntil, FIELD_TIME ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( npc_zombie, CBaseNpcPlayerZombie );

// stop and face the enemy in reach; the strikes themselves come from the think (TryStrike), so the legs and the upper body never wait for a task
static Task_t tlTfMelee[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_TF_MELEE_HOLD,		0 },
};

static Schedule_t slTfMelee[] =
{
	{
		tlTfMelee,
		ARRAYSIZE( tlTfMelee ),
		bits_COND_NEW_ENEMY | bits_COND_ENEMY_DEAD | bits_COND_ENEMY_OCCLUDED | bits_COND_HEAVY_DAMAGE,
		0,
		"TfMelee"
	},
};

DEFINE_CUSTOM_SCHEDULES( CBaseNpcPlayerZombie )
{
	slTfMelee,
};

IMPLEMENT_CUSTOM_SCHEDULES( CBaseNpcPlayerZombie, CBaseNpcPlayer );

namespace
{
const char *kPain[] = { "npc/zombie/zombie_pain1.wav", "npc/zombie/zombie_pain2.wav", "npc/zombie/zombie_pain3.wav", "npc/zombie/zombie_pain4.wav", "npc/zombie/zombie_pain5.wav" };
const char *kDie[] = { "npc/zombie/zombie_die1.wav", "npc/zombie/zombie_die2.wav", "npc/zombie/zombie_die3.wav", "npc/zombie/zombie_die4.wav", "npc/zombie/zombie_die5.wav" };
const char *kIdle[] = { "npc/zombie/zombie_brains1.wav", "npc/zombie/zombie_brains2.wav" };
const char *kAlert = "npc/zombie/zombie_madness1.wav";
const char *kSlash[] = { "npc/zombie/knife_slash1.wav", "npc/zombie/knife_slash2.wav" };
const char *kHit[] = { "npc/zombie/knife_hit1.wav", "npc/zombie/knife_hit2.wav", "npc/zombie/knife_hit3.wav", "npc/zombie/knife_hit4.wav" };
const char *kStab = "npc/zombie/knife_stab.wav";
const char *kHitWall = "npc/zombie/knife_hitwall1.wav";
template<size_t N> const char *PickOf( const char *( &list )[N] ) { return list[RANDOM_LONG( 0, (int)N - 1 )]; }
}

void CBaseNpcPlayerZombie::Precache( void )
{
	BaseClass::Precache();
	for( const char *s : kPain ) PRECACHE_SOUND( (char *)s );
	for( const char *s : kDie ) PRECACHE_SOUND( (char *)s );
	for( const char *s : kIdle ) PRECACHE_SOUND( (char *)s );
	for( const char *s : kSlash ) PRECACHE_SOUND( (char *)s );
	for( const char *s : kHit ) PRECACHE_SOUND( (char *)s );
	PRECACHE_SOUND( (char *)kAlert );
	PRECACHE_SOUND( (char *)kStab );
	PRECACHE_SOUND( (char *)kHitWall );
}

void CBaseNpcPlayerZombie::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "patrol_radius" ))
	{
		SetDefendRadius( (float)atof( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

//=========================================================
// Sounds (a missing file is a precache warning, never an error)
//=========================================================
void CBaseNpcPlayerZombie::PainSound( void )
{
	if( gpGlobals->time < m_flTfNextPain )
		return;
	m_flTfNextPain = gpGlobals->time + 0.6f;
	EMIT_SOUND_DYN( edict(), CHAN_VOICE, PickOf( kPain ), 1.0f, ATTN_NORM, 0, 95 + RANDOM_LONG( 0, 9 ));
}

void CBaseNpcPlayerZombie::DeathSound( void )
{
	EMIT_SOUND_DYN( edict(), CHAN_VOICE, PickOf( kDie ), 1.0f, ATTN_NORM, 0, 95 + RANDOM_LONG( 0, 9 ));
}

void CBaseNpcPlayerZombie::IdleSound( void )
{
	EMIT_SOUND_DYN( edict(), CHAN_VOICE, PickOf( kIdle ), 0.8f, ATTN_NORM, 0, 95 + RANDOM_LONG( 0, 9 ));
}

void CBaseNpcPlayerZombie::AlertSound( void )
{
	if( gpGlobals->time < m_flTfNextAlert )
		return;
	m_flTfNextAlert = gpGlobals->time + 5.0f;
	EMIT_SOUND_DYN( edict(), CHAN_VOICE, kAlert, 1.0f, ATTN_NORM, 0, 100 );
}

int CBaseNpcPlayerZombie::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	const int took = BaseClass::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );
	if( took && pev->deadflag == DEAD_NO )
		PainSound();		// the flinch schedule (which plays it) is skipped (D12)
	return took;
}

//=========================================================
// Melee (Q7)
//=========================================================
BOOL CBaseNpcPlayerZombie::CheckMeleeAttack1( float flDot, float flDist )
{
	CBaseEntity *pEnemy = m_hEnemy;
	if( !pEnemy )
		return FALSE;
	return ( EnemyReach( pEnemy ) <= tf_npc_melee::kStandDist && flDot >= 0.7f ) ? TRUE : FALSE;
}

bool CBaseNpcPlayerZombie::CanFight( void ) const
{
	return tf_npc_spawner::AttackEnabled();
}

float CBaseNpcPlayerZombie::EnemyReach( CBaseEntity *pEnemy )
{
	const Vector eye = EyePosition();
	return tf_npc_melee::ReachDistance( tf_nav::MakeVec3( eye.x, eye.y, eye.z ), tf_nav::MakeVec3( pEnemy->pev->absmin.x, pEnemy->pev->absmin.y, pEnemy->pev->absmin.z ),
		tf_nav::MakeVec3( pEnemy->pev->absmax.x, pEnemy->pev->absmax.y, pEnemy->pev->absmax.z ));
}

bool CBaseNpcPlayerZombie::CanHitFromHere( void )
{
	CBaseEntity *pEnemy = m_hEnemy;
	return pEnemy && HasConditions( bits_COND_SEE_ENEMY ) && EnemyReach( pEnemy ) <= tf_npc_melee::kPrimary.reach;
}

void CBaseNpcPlayerZombie::Strike( CBaseEntity *target, tf_npc_melee::Attack a, bool wall )
{
	const tf_npc_melee::Spec &sp = tf_npc_melee::SpecOf( a );
	const float now = gpGlobals->time;
	// the swing plays on the upper body; the legs go on (the swing is sped up to fit the strike rate)
	const bool primary = a == tf_npc_melee::Attack::Primary;
	PlayUpper( tf_npc_player::UpperAction::Shoot, primary ? 2.5f : 1.4f );
	EMIT_SOUND_DYN( edict(), CHAN_WEAPON, PickOf( kSlash ), 0.9f, ATTN_NORM, 0, 95 + RANDOM_LONG( 0, 9 ));
	const float before = target ? target->pev->health : 0.0f;
	if( target )
	{
		if( wall )
			EMIT_SOUND_DYN( edict(), CHAN_ITEM, kHitWall, 0.9f, ATTN_NORM, 0, 100 );
		else
		{
			target->TakeDamage( pev, pev, sp.damage, DMG_SLASH );		// flat: no hit-group multiplier wherever it lands
			EMIT_SOUND_DYN( edict(), CHAN_ITEM, primary ? PickOf( kHit ) : kStab, 0.9f, ATTN_NORM, 0, 100 );
		}
	}
	NoteContact();
	if( primary )
		m_flTfNextPrimary = now + tf_npc_melee::kPrimary.interval;
	else
	{
		m_flTfNextSecondary = now + tf_npc_melee::kSecondary.interval;
		m_flTfNextPrimary = now + tf_npc_melee::kPrimary.interval;		// one swing at a time
	}
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC melee t=%.2f idx=%d target=%d attack=%s dmg=%.0f dist=%.0f hp=%.0f->%.0f%s\n", now, entindex(), target ? target->entindex() : 0, tf_npc_melee::AttackName( a ),
			sp.damage, target ? EnemyReach( target ) : 0.0f, before, target ? target->pev->health : 0.0f, wall ? " wall" : "" );
}

bool CBaseNpcPlayerZombie::TryStrike( void )
{
	if( pev->deadflag != DEAD_NO || !CanFight())
		return false;
	CBaseEntity *pEnemy = m_hEnemy;
	if( !pEnemy || !pEnemy->IsAlive() || !HasConditions( bits_COND_SEE_ENEMY ) || IRelationship( pEnemy ) != R_HT )
		return false;
	const float now = gpGlobals->time;
	if( now < m_flTfReactUntil || !tf_npc_melee::Ready( now, m_flTfNextPrimary ))		// a swing at a time: the decision comes when the primary is ready
		return false;

	const float d = EnemyReach( pEnemy );
	Vector to = pEnemy->GetAbsOrigin() - GetAbsOrigin();
	to.z = 0.0f;
	const float len = to.Length();
	UTIL_MakeVectors( GetAbsAngles());
	const Vector fwd( gpGlobals->v_forward.x, gpGlobals->v_forward.y, 0.0f );
	if( len > 1.0f && DotProduct( to * ( 1.0f / len ), fwd.Normalize()) < 0.7f )
	{
		// not in front: within reach it turns to the enemy (a walk blocked beside it kept it facing the wall, and it never struck)
		if( d <= tf_npc_melee::kPrimary.reach )
		{
			MakeIdealYaw( pEnemy->GetAbsOrigin());
			ChangeYaw( pev->yaw_speed );
		}
		return false;
	}

	const tf_npc_melee::Attack a = tf_npc_melee::Choose( d, true, tf_npc_melee::Ready( now, m_flTfNextSecondary ), RANDOM_FLOAT( 0.0f, 1.0f ));
	if( a == tf_npc_melee::Attack::None )
		return false;
	// no wall between the eye and the target
	TraceResult tr;
	UTIL_TraceLine( EyePosition(), pEnemy->BodyTarget( EyePosition()), dont_ignore_monsters, edict(), &tr );
	if( tr.pHit != pEnemy->edict() && tr.flFraction < 1.0f )
		return false;
	Strike( pEnemy, a, false );
	return true;
}

void CBaseNpcPlayerZombie::TypeThink( float dt )
{
	const float now = gpGlobals->time;
	CBaseEntity *pEnemy = m_hEnemy;
	const bool seen = pEnemy != nullptr && HasConditions( bits_COND_SEE_ENEMY );
	if( seen && now - m_flTfLastSeen > 1.0f )
	{
		const tf_npc_weapon::CombatStyle &style = tf_npc_weapon::StyleFor( tf_npc::WeaponPose::Smg );		// the Black Ops reaction time (D10)
		m_flTfReactUntil = now + RANDOM_FLOAT( style.reactionMin, style.reactionMax ) * tf_npc_spawner::ReactionScale();
	}
	if( pEnemy != (CBaseEntity *)m_hTfAlertEnemy )
	{
		m_hTfAlertEnemy = pEnemy;
		if( pEnemy && seen )
		{
			AlertSound();
			if( tf_npc_spawner::DebugLevel() >= 1 )
				ALERT( at_console, "TFNPC enemy t=%.1f idx=%d enemy=%s enemyidx=%d team=%d dist=%.0f\n", now, entindex(), STRING( pEnemy->pev->classname ), pEnemy->entindex(), TeamOf( pEnemy ),
					( pEnemy->GetAbsOrigin() - GetAbsOrigin()).Length());
		}
	}
	BaseClass::TypeThink( dt );
	TryStrike();
}

//=========================================================
// Schedules and tasks
//=========================================================
Schedule_t *CBaseNpcPlayerZombie::GetScheduleOfType( int Type )
{
	if( Type == SCHED_TF_MELEE )
	{
		NoteSchedule( Type );
		return &slTfMelee[0];
	}
	return BaseClass::GetScheduleOfType( Type );
}

Schedule_t *CBaseNpcPlayerZombie::CombatSchedule( CBaseEntity *pEnemy )
{
	if( HasConditions( bits_COND_SEE_ENEMY ))
	{
		if( EnemyReach( pEnemy ) <= tf_npc_melee::kStandDist )
			return GetScheduleOfType( SCHED_TF_MELEE );
		if( GuardMode() || ChaseBlocked())
		{
			m_vecLastPosition = pEnemy->GetAbsOrigin();
			return GetScheduleOfType( SCHED_TF_GUARD_TURN );
		}
		return GetScheduleOfType( SCHED_TF_CHASE );			// the strikes still happen on the way (legs keep running)
	}
	if( !HasConditions( bits_COND_ENEMY_OCCLUDED ))
	{
		if( GuardMode() || ChaseBlocked())
		{
			m_vecLastPosition = pEnemy->GetAbsOrigin();
			return GetScheduleOfType( SCHED_TF_GUARD_TURN );
		}
		return GetScheduleOfType( FInViewCone( pEnemy ) ? SCHED_TF_CHASE : SCHED_COMBAT_FACE );
	}
	return GetScheduleOfType(( GuardMode() || ChaseBlocked()) ? SCHED_TF_GUARD : SCHED_TF_SEARCH );
}

void CBaseNpcPlayerZombie::StartTask( Task_t *pTask )
{
	switch( pTask->iTask )
	{
	case TASK_TF_MELEE_HOLD:
		m_flTfMeleeUntil = gpGlobals->time + 1.0f;
		break;
	default:
		BaseClass::StartTask( pTask );
		break;
	}
}

void CBaseNpcPlayerZombie::RunTask( Task_t *pTask )
{
	switch( pTask->iTask )
	{
	case TASK_TF_MELEE_HOLD:
	{
		CBaseEntity *pEnemy = m_hEnemy;
		if( !pEnemy || !pEnemy->IsAlive())
		{
			TaskComplete();
			break;
		}
		MakeIdealYaw( pEnemy->GetAbsOrigin());
		ChangeYaw( pev->yaw_speed );
		if( gpGlobals->time >= m_flTfMeleeUntil || EnemyReach( pEnemy ) > 40.0f || !HasConditions( bits_COND_SEE_ENEMY ))
			TaskComplete();
		break;
	}
	default:
		BaseClass::RunTask( pTask );
		break;
	}
}

// P14r fix (2026-12-02, human report "still stuck, not attack"): the chase route ends at the enemy's origin, inside its body. The stock monster walk checks the whole
// remaining segment before it moves, so with the target 45 u away (each strike pushes a player back a few units, out of the 48 u reach) the walk always failed and
// the zombie stood there, the chase failing and starting again. Near a seen target (160 u, within a step or two of height, no wall between for the crouched hull)
// it walks straight at it in 16 u steps that slide along walls and stop at its body, ducking where only the crouched hull fits; the melee schedule takes over in reach.
bool CBaseNpcPlayerZombie::CloseInTarget( Vector &feet )
{
	CBaseEntity *pEnemy = m_hEnemy;
	if( !pEnemy || !pEnemy->IsAlive() || !HasConditions( bits_COND_SEE_ENEMY ) || !FBitSet( pev->flags, FL_ONGROUND ) || pev->waterlevel >= 2 || m_bTfAir || pev->deadflag != DEAD_NO )
		return false;
	feet = Vector( pEnemy->GetAbsOrigin().x, pEnemy->GetAbsOrigin().y, pEnemy->pev->absmin.z + 1.0f );
	return StraightLineTo( feet, 160.0f );
}

bool CBaseNpcPlayerZombie::StraightLineTo( const Vector &feet, float maxDist )
{
	const Vector mine = FeetPos();
	if(( feet - mine ).Length2D() > maxDist || fabsf( feet.z - mine.z ) > 40.0f )
		return false;
	TraceResult tr;
	const Vector lift( 0, 0, -VEC_DUCK_HULL_MIN.z + 18.0f );		// the crouched hull, one step up (stairs do not count as a wall)
	UTIL_TraceHull( mine + lift, feet + lift, ignore_monsters, head_hull, edict(), &tr );
	return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 1.0f;
}

// P14r fix (2026-12-02, human report "the rest stand and watch"): when the waypoints give no route to the target (a spot with no reachable node), a target it
// sees in a clear straight line within 600 u is walked at directly (the route is the goal alone; Move walks it with WalkToward), instead of standing and facing it.
BOOL CBaseNpcPlayerZombie::BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget )
{
	m_bTfDirect = 0;
	if( BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget ))
		return TRUE;
	CBaseEntity *pEnemy = m_hEnemy;
	if( !pEnemy || !pEnemy->IsAlive() || !HasConditions( bits_COND_SEE_ENEMY ))
		return FALSE;
	const Vector feet( vecGoal.x, vecGoal.y, pEnemy->pev->absmin.z + 1.0f );
	if( !StraightLineTo( feet, 600.0f ))
		return FALSE;
	RouteNew();
	m_navFollower.Clear();
	m_movementGoal = RouteClassify( iMoveFlag );
	m_Route[0].vecLocation = vecGoal;
	m_Route[0].iType = iMoveFlag | bits_MF_IS_GOAL;
	m_bTfDirect = 1;
	m_vecTfDirectFrom = GetAbsOrigin();
	m_flTfDirectCheckAt = gpGlobals->time + 2.0f;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC direct idx=%d no waypoint route: walking straight at the target (%.0f u)\n", entindex(), ( feet - FeetPos()).Length2D());
	return TRUE;
}

// A crowd surrounds its target: when another body stands in the straight walk, the zombie goes to the nearest free spot beside the target (12 spots, 36 u from
// its centre, where the standing or the crouched hull fits and nothing solid lies between the spot and the target); none free (a nook already full): it waits.
// a living monster or player (not this zombie, not its target) whose feet are within 28 u of the spot
bool CBaseNpcPlayerZombie::LivingBodyAt( const Vector &spot )
{
	CBaseEntity *pEnemy = m_hEnemy;
	for( int i = 1; i < gpGlobals->maxEntities; i++ )
	{
		edict_t *ed = INDEXENT( i );
		if( FNullEnt( ed ) || ed->free || !( ed->v.flags & ( FL_MONSTER | FL_CLIENT )) || ed->v.deadflag != DEAD_NO || ed->v.solid == SOLID_NOT || ed == edict())
			continue;
		CBaseEntity *e = CBaseEntity::Instance( ed );
		if( !e || e == pEnemy )
			continue;
		const Vector feet( e->GetAbsOrigin().x, e->GetAbsOrigin().y, ed->v.absmin.z );
		if(( feet - spot ).Length2D() < 28.0f && fabsf( feet.z - spot.z ) < 60.0f )
			return true;
	}
	return false;
}

bool CBaseNpcPlayerZombie::FreeSlotAround( const Vector &enemyFeet, Vector &out )
{
	const Vector mine = FeetPos();
	float best = 1e9f;
	bool found = false;
	for( int i = 0; i < 12; i++ )
	{
		const float a = (float)i * ( 2.0f * (float)M_PI / 12.0f );
		const Vector spot = enemyFeet + Vector( cosf( a ) * 36.0f, sinf( a ) * 36.0f, 0.0f );
		TraceResult tr;
		UTIL_TraceHull( spot + Vector( 0, 0, -VEC_DUCK_HULL_MIN.z + 1.0f ), spot + Vector( 0, 0, -VEC_DUCK_HULL_MIN.z + 1.0f ), ignore_monsters, head_hull, edict(), &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			continue;		// a wall there
		if( LivingBodyAt( spot ))
			continue;		// another living NPC or player stands there (a corpse lies flat and is walked over: it never takes a spot)
		UTIL_TraceHull( spot + Vector( 0, 0, -VEC_DUCK_HULL_MIN.z + 1.0f ), enemyFeet + Vector( 0, 0, -VEC_DUCK_HULL_MIN.z + 1.0f ), ignore_monsters, point_hull, edict(), &tr );
		if( tr.flFraction < 1.0f )
			continue;		// a wall between the spot and the target
		const float d = ( spot - mine ).Length2D();
		if( d < best )
		{
			best = d;
			out = spot;
			found = true;
		}
	}
	return found;
}

void CBaseNpcPlayerZombie::Move( float flInterval )
{
	Vector feet;
	if( m_pSchedule && !strcmp( m_pSchedule->pName, "TfChase" ) && CloseInTarget( feet ))
	{
		m_flGroundSpeed = MoveSpeed();
		Vector goal = feet;
		const float now = gpGlobals->time;
		CBaseEntity *body = BodyInTheWay( feet );
		if( body && body != (CBaseEntity *)m_hEnemy && body->pev->deadflag == DEAD_NO )		// a corpse is walked over, never waited for
		{
			if( now >= m_flTfSlotAt )
			{
				m_flTfSlotAt = now + 0.5f;
				m_bTfHasSlot = FreeSlotAround( feet, m_vecTfSlot ) ? 1 : 0;
				if( tf_npc_spawner::DebugLevel() >= 1 )
					ALERT( at_console, "TFNPC slot idx=%d %s %.0f %.0f target=%.0f %.0f %.0f\n", entindex(), m_bTfHasSlot ? "going to" : "none free, waiting", m_vecTfSlot.x, m_vecTfSlot.y, feet.x, feet.y, feet.z );
			}
			if( !m_bTfHasSlot )
			{
				MakeIdealYaw( feet );
				ChangeYaw( pev->yaw_speed );
				return;		// wait for room
			}
			goal = m_vecTfSlot;
		}
		else if( m_bTfHasSlot && ( m_vecTfSlot - FeetPos()).Length2D() > 8.0f && now < m_flTfSlotAt + 1.0f )
			goal = m_vecTfSlot;		// keep going round to the spot for a moment
		else
			m_bTfHasSlot = 0;
		m_bTfDirect = 0;
		UpdateAutoDuckToward( goal + Vector( 0, 0, -pev->mins.z ));
		WalkToward( goal, flInterval );
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC closein idx=%d dist=%.0f\n", entindex(), ( feet - FeetPos()).Length2D());
		return;
	}
	if( m_bTfDirect )
	{
		CBaseEntity *pEnemy = m_hEnemy;
		const float now = gpGlobals->time;
		if( pEnemy && pEnemy->IsAlive())
			m_Route[0].vecLocation = pEnemy->GetAbsOrigin();		// follow it
		const Vector goal( m_Route[0].vecLocation.x, m_Route[0].vecLocation.y, FeetPos().z );
		if( now >= m_flTfDirectCheckAt )
		{
			// no progress in 2 s (a wall the slide cannot round): give up, the schedule re-plans
			if(( GetAbsOrigin() - m_vecTfDirectFrom ).Length2D() < 24.0f )
			{
				m_bTfDirect = 0;
				Stop();
				TaskFail();
				return;
			}
			m_vecTfDirectFrom = GetAbsOrigin();
			m_flTfDirectCheckAt = now + 2.0f;
		}
		m_flGroundSpeed = MoveSpeed();
		UpdateAutoDuckToward( goal );
		WalkToward( goal, flInterval );
		return;
	}
	BaseClass::Move( flInterval );
}

// a chase of a seen enemy follows it: the route is refreshed toward its position when it moved more than 48 u from the route goal, at most every 0.5 s
void CBaseNpcPlayerZombie::ChaseRefresh( void )
{
	if( pev->deadflag != DEAD_NO || !m_pSchedule || strcmp( m_pSchedule->pName, "TfChase" ))
		return;
	CBaseEntity *pEnemy = m_hEnemy;
	const float now = gpGlobals->time;
	if( !pEnemy || !HasConditions( bits_COND_SEE_ENEMY ) || now < m_flTfChaseRefreshAt )
		return;
	m_flTfChaseRefreshAt = now + 0.5f;
	if(( m_vecEnemyLKP - m_vecMoveGoal ).Length2D() <= 48.0f )
		return;
	if( BuildRoute( m_vecEnemyLKP, bits_MF_TO_LOCATION, nullptr ) && tf_npc_spawner::DebugLevel() >= 2 )
		ALERT( at_console, "TFNPC chase idx=%d route refreshed\n", entindex());
}

// Q9: a breakable in the way is hit with the primary attack until it breaks (the base ends it after the give-up time and re-plans)
void CBaseNpcPlayerZombie::BreakAttackStep( CBaseEntity *target, float now )
{
	Vector aim;
	if( !PickAimPoint( target, aim ))
		aim = ( target->pev->absmin + target->pev->absmax ) * 0.5f;
	const float dt = m_flTfBreakStepAt > 0.0f && now - m_flTfBreakStepAt < 0.5f ? now - m_flTfBreakStepAt : 0.1f;
	m_flTfBreakStepAt = now;
	MakeIdealYaw( aim );
	ChangeYaw( pev->yaw_speed );
	const Vector eye = EyePosition();
	const float d = tf_npc_melee::ReachDistance( tf_nav::MakeVec3( eye.x, eye.y, eye.z ), tf_nav::MakeVec3( target->pev->absmin.x, target->pev->absmin.y, target->pev->absmin.z ),
		tf_nav::MakeVec3( target->pev->absmax.x, target->pev->absmax.y, target->pev->absmax.z ));
	if( d > BreakReach())
	{
		// walk up to it
		m_flGroundSpeed = MoveSpeed();
		UTIL_MoveToOrigin( ENT( pev ), Vector( aim.x, aim.y, GetAbsOrigin().z ), WantedSpeed( false ) * dt, MOVE_NORMAL );
		return;
	}
	if( !tf_npc_melee::Ready( now, m_flTfNextPrimary ))
		return;
	PlayUpper( tf_npc_player::UpperAction::Shoot, 2.5f );
	EMIT_SOUND_DYN( edict(), CHAN_WEAPON, PickOf( kSlash ), 0.9f, ATTN_NORM, 0, 95 + RANDOM_LONG( 0, 9 ));
	EMIT_SOUND_DYN( edict(), CHAN_ITEM, kHitWall, 0.9f, ATTN_NORM, 0, 100 );
	target->TakeDamage( pev, pev, tf_npc_melee::kPrimary.damage, DMG_SLASH );
	m_flTfNextPrimary = now + tf_npc_melee::kPrimary.interval;
	m_iTfBreakShots++;
}
