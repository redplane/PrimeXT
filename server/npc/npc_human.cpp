/*
npc_human.cpp - Tactical Force P14c / P14d: CNpcHuman (see npc_human.h)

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
#include "weapons/tf_accuracy.h"
#include "npc/tf_npc_aim.h"
#include "npc/tf_npc_team.h"
#include "soundent.h"
#include "tf_bullets.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

using namespace tf_nav;

BEGIN_DATADESC( CNpcHuman )
	DEFINE_FIELD( m_iTfWeaponId, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfClip, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfHead, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfSmgChance, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfAccuracy, FIELD_FLOAT ),
	DEFINE_FIELD( m_iTfShots, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfAge, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfSustained, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfMinAccuracy, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfMaxAccuracy, FIELD_FLOAT ),
	DEFINE_FIELD( m_iTfReserve, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfAimTime, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfNextShot, FIELD_TIME ),
	DEFINE_FIELD( m_flTfReactionUntil, FIELD_TIME ),
	DEFINE_FIELD( m_flTfReloadDone, FIELD_TIME ),
	DEFINE_FIELD( m_flTfLastShotTime, FIELD_TIME ),
	DEFINE_FIELD( m_iTfBurstLeft, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfCrouched, FIELD_INTEGER ),
	DEFINE_FIELD( m_hTfAimEnemy, FIELD_EHANDLE ),
END_DATADESC()

// P14d: stop, face the enemy, settle (the reaction time and the pause between bursts), fire one burst
static Task_t tlTfEngage[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_FACE_ENEMY,		0 },
	{ TASK_TF_AIM,			0 },
	{ TASK_TF_FIRE_BURST,		0 },
};

static Schedule_t slTfEngage[] =
{
	{
		tlTfEngage,
		ARRAYSIZE( tlTfEngage ),
		bits_COND_NEW_ENEMY | bits_COND_ENEMY_DEAD | bits_COND_ENEMY_OCCLUDED | bits_COND_HEAVY_DAMAGE | bits_COND_NO_AMMO_LOADED,
		0,
		"TfEngage"
	},
};

static Task_t tlTfReload[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_TF_RELOAD,		0 },
};

static Schedule_t slTfReload[] =
{
	{
		tlTfReload,
		ARRAYSIZE( tlTfReload ),
		0,
		0,
		"TfReload"
	},
};

DEFINE_CUSTOM_SCHEDULES( CNpcHuman )
{
	slTfEngage,
	slTfReload,
};

IMPLEMENT_CUSTOM_SCHEDULES( CNpcHuman, CNpcBase );

//=========================================================
// Keyvalues, precache, spawn
//=========================================================
void CNpcHuman::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "weapon" ))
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
	else if( FStrEq( pkvd->szKeyName, "min_accuracy" ))
	{
		m_flTfMinAccuracy = tf_npc_aim::ClampPercent( (float)atof( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "max_accuracy" ))
	{
		m_flTfMaxAccuracy = tf_npc_aim::ClampPercent( (float)atof( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "reserve_ammo" ))
	{
		SetReserveAmmo( atoi( pkvd->szValue ));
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
	for( int i = 0; i < tf_npc_weapon::Count(); i++ )	// P14d: every weapon sound an NPC can fire
		PRECACHE_SOUND( (char *)tf_npc_weapon::At( i ).fireSound );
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
	m_afCapability |= bits_CAP_RANGE_ATTACK1 | bits_CAP_TURN_HEAD;	// P14d: it fires by its own timer, whatever the model's activities say
	if( m_flTfMinAccuracy < 0.0f ) m_flTfMinAccuracy = t.minAccuracy;
	if( m_flTfMaxAccuracy < 0.0f ) m_flTfMaxAccuracy = t.maxAccuracy;
	if( m_iTfReserve < tf_npc_weapon::kUnlimitedReserve ) m_iTfReserve = t.reserveAmmo;
	if( !TeamWasSet())
		m_iTfTeam = t.defaultTeam;
	// P14f: mission defaults (the type row, the server settings), the anchor (the floor under the spawn point) and the contact timer
	if( !MissionWasSet())
		m_iTfMission = t.defaultMission;
	if( m_flTfDefendRadius < 0.0f )
		m_flTfDefendRadius = tf_npc_spawner::DefendRadius();
	if( m_flTfHuntAfter < 0.0f )
		m_flTfHuntAfter = tf_npc_spawner::HuntAfter();
	m_flTfLastContact = gpGlobals->time;
	if( !AnchorWasSet())
	{
		TraceResult tr;
		const Vector o = GetAbsOrigin();
		UTIL_TraceLine( o + Vector( 0, 0, 40 ), o - Vector( 0, 0, 300 ), ignore_monsters, edict(), &tr );
		SetAnchor( tr.fStartSolid ? o : tr.vecEndPos );
	}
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
		pev->weaponmodel = MAKE_STRING( w->playerModel );
	}
	{
		const tf_npc_weapon::Spec *spec = Spec();
		m_iTfClip = spec ? spec->clip : 0;
		const tf_accuracy::Profile *profile = tf_accuracy::GetProfile( m_iTfWeaponId );
		if( profile )
		{
			tf_accuracy::State st = LoadAccuracy();
			tf_accuracy::ResetState( *profile, st );
			StoreAccuracy( st );
		}
	}

	// bare hands: the weapons body group blank; a random head
	SetBodygroup( t.weaponsBodygroup, t.weaponsBlankValue );
	m_iTfHead = t.headCount > 0 ? RANDOM_LONG( 0, t.headCount - 1 ) : 0;
	if( t.headCount > 0 && tf_npc_spawner::ForcedHead() >= 0 )
		m_iTfHead = tf_npc_spawner::ForcedHead() % t.headCount; // P14j test build: reproducible head
	SetBodygroup( t.headBodygroup, m_iTfHead );

	MonsterInit();
	{
		// MonsterInit sets the Half-Life default sight (2048) and "too far" (1024) distances: the weapon decides here (P14d Q2)
		const tf_npc_weapon::CombatStyle &style = Style();
		const float sight = Pose() == tf_npc::WeaponPose::Sniper ? tf_npc_spawner::SniperSight() : style.sightRange;	// P14f Q9: tf_npc_sniper_sight
		m_flDistLook = sight;
		m_flDistTooFar = ( sight > style.engageRange ? sight : style.engageRange ) + 64.0f;
	}

	if( !FBitSet( pev->flags, FL_KILLME ) && tf_npc_spawner::DebugLevel() >= 3 )
	{
		// which model sequence each activity and each by-name animation resolves to (debug 3)
		ALERT( at_console, "TFNPC seqmap act: idle=%d walk=%d run=%d turnL=%d turnR=%d die=%d range1=%d reload=%d | by name:", LookupActivity( ACT_IDLE ), LookupActivity( ACT_WALK ), LookupActivity( ACT_RUN ),
			LookupActivity( ACT_TURN_LEFT ), LookupActivity( ACT_TURN_RIGHT ), LookupActivity( ACT_DIESIMPLE ), LookupActivity( ACT_RANGE_ATTACK1 ), LookupActivity( ACT_RELOAD ));
		for( int pose = 0; pose < (int)tf_npc::WeaponPose::Count; pose++ )
			for( int a = 0; a < (int)tf_npc::AnimAction::Count; a++ )
			{
				const char *nm = tf_npc::AnimName( t, (tf_npc::WeaponPose)pose, (tf_npc::AnimAction)a, 0 );
				ALERT( at_console, " %s=%d", nm ? nm : "-", nm ? LookupSequence( nm ) : -1 );
			}
		ALERT( at_console, "\n" );
	}

	if( !FBitSet( pev->flags, FL_KILLME ))
	{
		char abil[64];
		FormatAbilities( m_ability, abil, sizeof( abil ));
		const int node = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() ) : -1;
		ALERT( at_console, "TFNPC spawn idx=%d type=%s weapon=%s ability=%s health=%g team=%d head=%d node=%d wmodel=%d acc=%g-%g reserve=%d\n", entindex(), t.code,
			w ? w->code : "none", abil, pev->max_health, m_iTfTeam, m_iTfHead, node, pev->weaponmodel ? MODEL_INDEX( STRING( pev->weaponmodel )) : 0,
			m_flTfMinAccuracy, m_flTfMaxAccuracy, m_iTfReserve );
	}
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
	pev->gaitsequence = 0;					// P14n: the death animation plays whole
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

float CNpcHuman::RateFor( bool run ) const
{
	const tf_npc::NpcType &t = Type();
	return tf_npc::LocomotionRate( WantedSpeed( run ), m_flGroundSpeed, run, tf_npc_spawner::RunRateMin( t.runRateMin ), t.walkRateMax );
}

void CNpcHuman::SetActivity( Activity NewActivity )
{
	BaseClass::SetActivity( NewActivity );
	ApplyFireLegs( tf_npc::AnimAction::Idle );	// P14n: any activity set through here is not the firing pose (PlayPose sets it itself)
	if(( NewActivity == ACT_WALK || NewActivity == ACT_RUN ) && m_flGroundSpeed > 1.0f )
		pev->framerate = RateFor( NewActivity == ACT_RUN );
}

void CNpcHuman::MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval )
{
	if(( m_movementActivity == ACT_WALK || m_movementActivity == ACT_RUN ) && m_flGroundSpeed > 1.0f )
		pev->framerate = RateFor( m_movementActivity == ACT_RUN );
	BaseClass::MoveExecute( pTargetEnt, vecDir, flInterval );
}

//=========================================================
// Schedules and tasks (the shared ones are CNpcBase's); the P14q hooks hold today's gun code
//=========================================================
Schedule_t *CNpcHuman::GetScheduleOfType( int Type )
{
	switch( Type )
	{
	case SCHED_TF_ENGAGE: NoteSchedule( Type ); return &slTfEngage[0];
	case SCHED_TF_RELOAD: NoteSchedule( Type ); return &slTfReload[0];
	default: return BaseClass::GetScheduleOfType( Type );
	}
}

bool CNpcHuman::CanFight( void ) const
{
	return Spec() && HasAmmoLeft() && tf_npc_spawner::AttackEnabled();
}

bool CNpcHuman::CanHitFromHere( void )
{
	return HasConditions( bits_COND_CAN_RANGE_ATTACK1 );
}

tf_nav::AbilityMask CNpcHuman::DefaultAbilities( void ) const
{
	return Type().abilities;
}

Schedule_t *CNpcHuman::CombatSchedule( CBaseEntity *pEnemy )
{
	if( NeedsReload())
		return GetScheduleOfType( SCHED_TF_RELOAD );
	if( !HasAmmoLeft())
		return GetScheduleOfType( GuardMode() ? SCHED_TF_GUARD : SCHED_TF_SEARCH );	// P14d Q17: out of ammunition it stops attacking (IRelationship makes no more enemies): search (Q11), then patrol
	if( HasConditions( bits_COND_SEE_ENEMY ))
	{
		if( HasConditions( bits_COND_CAN_RANGE_ATTACK1 ))
			return GetScheduleOfType( SCHED_TF_ENGAGE );
		const float dist = ( pEnemy->GetAbsOrigin() - GetAbsOrigin()).Length();
		if( dist <= Style().engageRange && EnemyDot( pEnemy ) < 0.9f )
			return GetScheduleOfType( SCHED_COMBAT_FACE );		// close enough but not facing it
		if( GuardMode() || ChaseBlocked())
		{
			m_vecLastPosition = pEnemy->GetAbsOrigin();		// P14f: a guard never leaves its post: it turns to the enemy and fires when it can (P14q: so does an NPC with no path to the enemy, for 3 s)
			return GetScheduleOfType( SCHED_TF_GUARD_TURN );
		}
		return GetScheduleOfType( SCHED_TF_CHASE );			// too far, or no clear line from the gun
	}
	if( !HasConditions( bits_COND_ENEMY_OCCLUDED ))
	{
		if( GuardMode() || ChaseBlocked())
		{
			m_vecLastPosition = pEnemy->GetAbsOrigin();
			return GetScheduleOfType( SCHED_TF_GUARD_TURN );
		}
		return GetScheduleOfType( FInViewCone( pEnemy ) ? SCHED_TF_CHASE : SCHED_COMBAT_FACE );	// in the open but not yet seen: close in; behind or beside: turn to it
	}
	return GetScheduleOfType(( GuardMode() || ChaseBlocked()) ? SCHED_TF_GUARD : SCHED_TF_SEARCH );	// hidden: run to the last known position, look around, forget (a guard only looks around)
}

Schedule_t *CNpcHuman::IdleTopUpSchedule( void )
{
	const tf_npc_weapon::Spec *spec = Spec();
	if( spec && m_iTfReserve != 0 && m_iTfClip < spec->clip / 2 && gpGlobals->time - m_flTfLastSeen >= 3.0f )
		return GetScheduleOfType( SCHED_TF_RELOAD );		// Q8: no enemy for 3 s and the magazine below half
	return nullptr;
}

void CNpcHuman::InfoGun( const char *&weapon, int &clip, int &reserve ) const
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfWeaponId );
	weapon = e ? e->code : "none";
	clip = m_iTfClip;
	reserve = m_iTfReserve;
}

void CNpcHuman::BreakFacePose( void )
{
	PlayPose( tf_npc::AnimAction::AimStand, ACT_RANGE_ATTACK1, true );
}

void CNpcHuman::TypeThinkEarly( float dt )
{
	UpdateAimPitch();						// P14n

	if( pev->gaitsequence != 0 && ( m_bTfCrouched || ( m_Activity != ACT_RANGE_ATTACK1 && m_Activity != ACT_RELOAD )))
		ApplyFireLegs( tf_npc::AnimAction::Idle );	// P14n: the legs layer only belongs to the standing aim, fire and reload
}

void CNpcHuman::TypeThink( float dt )
{
	const float now = gpGlobals->time;
	if( now - m_flTfLastShotTime > 0.15f )
		pev->effects &= ~EF_MUZZLEFLASH;			// the muzzle light is one flash per shot

	// the weapon's accuracy recovers while the NPC stands still (the sustained-fire rule: moving pauses it)
	const tf_accuracy::Profile *profile = tf_accuracy::GetProfile( m_iTfWeaponId );
	if( profile && dt > 0.0f )
	{
		const tf_accuracy::Sustained su = tf_accuracy::SustainedFor( m_iTfWeaponId );
		tf_accuracy::State st = LoadAccuracy();
		tf_accuracy::AdvanceSustained( su, st, dt, TF_Movement());
		tf_accuracy::AdvanceAge( st, dt );
		StoreAccuracy( st );
	}

	// the aim-in time (Q16) and the reaction delay (Q3)
	CBaseEntity *pEnemy = m_hEnemy;
	if( pEnemy != (CBaseEntity *)m_hTfAimEnemy )
	{
		m_hTfAimEnemy = pEnemy;
		m_flTfAimTime = 0.0f;
		if( pEnemy && tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC enemy t=%.1f idx=%d enemy=%s enemyidx=%d team=%d dist=%.0f\n", entindex(), STRING( pEnemy->pev->classname ), pEnemy->entindex(), TeamOf( pEnemy ), ( pEnemy->GetAbsOrigin() - GetAbsOrigin()).Length());
	}
	const bool seen = pEnemy != nullptr && HasConditions( bits_COND_SEE_ENEMY );
	if( seen )
	{
		if( now - m_flTfLastSeen > 1.0f )
		{
			const tf_npc_weapon::CombatStyle &style = Style();
			m_flTfReactionUntil = now + RANDOM_FLOAT( style.reactionMin, style.reactionMax ) * tf_npc_spawner::ReactionScale();
		}
		m_flTfLastSeen = now;
		NoteContact();		// P14f: an enemy in sight
	}
	m_flTfAimTime = tf_npc_aim::AdvanceAimTime( m_flTfAimTime, dt, seen, m_flTfSpeed < tf_accuracy::kStillSpeed, now - m_flTfLastSeen );
}

void CNpcHuman::StartTask( Task_t *pTask )
{
	if( pTask->iTask != TASK_TF_AIM && pTask->iTask != TASK_TF_FIRE_BURST )
		m_bTfCrouched = 0;		// only the aiming and firing tasks crouch (the sniper)

	switch( pTask->iTask )
	{
	case TASK_TF_AIM:
	{
		const tf_npc_weapon::CombatStyle &style = Style();
		m_bTfCrouched = style.crouchToFire ? 1 : 0;
		PlayPose( m_bTfCrouched ? tf_npc::AnimAction::AimCrouch : tf_npc::AnimAction::AimStand, ACT_RANGE_ATTACK1, true );
		break;
	}
	case TASK_TF_FIRE_BURST:
	{
		const tf_npc_weapon::CombatStyle &style = Style();
		m_iTfBurstLeft = RANDOM_LONG( style.burstMin, style.burstMax );
		if( m_iTfBurstLeft < 1 ) m_iTfBurstLeft = 1;
		pev->animtime = gpGlobals->time;	// the shooting sequence plays (it loops) for the length of the burst, instead of the frozen aiming pose
		pev->framerate = 1.0f;
		break;
	}
	case TASK_TF_RELOAD:
	{
		const tf_npc_weapon::Spec *spec = Spec();
		if( !spec || m_iTfReserve == 0 )
		{
			TaskFail();
			break;
		}
		PlayPose( tf_npc::AnimAction::Reload, ACT_RELOAD, false );
		m_flTfReloadDone = gpGlobals->time + spec->reloadTime;
		break;
	}
	default:
		BaseClass::StartTask( pTask );
		break;
	}
}

void CNpcHuman::RunTask( Task_t *pTask )
{
	switch( pTask->iTask )
	{
	case TASK_TF_AIM:
	{
		CBaseEntity *pEnemy = m_hEnemy;
		if( !pEnemy )
		{
			TaskFail();
			break;
		}
		MakeIdealYaw( pEnemy->GetAbsOrigin());
		ChangeYaw( pev->yaw_speed );
		if( gpGlobals->time >= m_flTfReactionUntil && fabsf( FlYawDiff()) <= 10.0f )
			TaskComplete();
		break;
	}
	case TASK_TF_FIRE_BURST:
	{
		CBaseEntity *pEnemy = m_hEnemy;
		if( !pEnemy || !pEnemy->IsAlive() || !HasConditions( bits_COND_SEE_ENEMY ) || !HasConditions( bits_COND_CAN_RANGE_ATTACK1 ))
		{
			TaskComplete();		// the enemy is gone, hidden or out of range: the schedule is chosen again
			break;
		}
		MakeIdealYaw( pEnemy->GetAbsOrigin());
		ChangeYaw( pev->yaw_speed );
		const tf_npc_weapon::Spec *spec = Spec();
		int guard = 0;
		// the think runs every 0.1 s, a fast weapon (MP7 0.075 s) owes more than one round per think
		while( spec && m_iTfBurstLeft > 0 && m_iTfClip > 0 && gpGlobals->time >= m_flTfNextShot && guard++ < 3 )
		{
			TF_FireOnce( pEnemy );
			m_iTfBurstLeft--;
		}
		if( m_iTfBurstLeft <= 0 || m_iTfClip <= 0 )
		{
			const tf_npc_weapon::CombatStyle &style = Style();
			m_flTfReactionUntil = gpGlobals->time + RANDOM_FLOAT( style.burstPauseMin, style.burstPauseMax );
			TaskComplete();
		}
		break;
	}
	case TASK_TF_RELOAD:
		if( gpGlobals->time >= m_flTfReloadDone )
		{
			FinishReload();
			TaskComplete();
		}
		break;
	default:
		BaseClass::RunTask( pTask );
		break;
	}
}

//=========================================================
// Combat (P14d)
//=========================================================
const tf_npc_weapon::CombatStyle &CNpcHuman::Style( void ) const
{
	return tf_npc_weapon::StyleFor( Pose());
}

tf_npc::WeaponPose CNpcHuman::Pose( void ) const
{
	const tf_npc_weapon::Spec *spec = Spec();
	return spec ? spec->pose : tf_npc::WeaponPose::Smg;
}

bool CNpcHuman::HasAmmoLeft( void ) const
{
	return Spec() != nullptr && !tf_npc_weapon::OutOfAmmo( m_iTfClip, m_iTfReserve );
}

bool CNpcHuman::NeedsReload( void ) const
{
	return Spec() != nullptr && m_iTfClip <= 0 && m_iTfReserve != 0;
}

void CNpcHuman::SetAccuracyRange( float minPercent, float maxPercent )
{
	m_flTfMinAccuracy = tf_npc_aim::ClampPercent( minPercent );
	m_flTfMaxAccuracy = tf_npc_aim::ClampPercent( maxPercent );
}

float CNpcHuman::CurrentAccuracy( void ) const
{
	return tf_npc_aim::CurrentAccuracy( m_flTfMinAccuracy, m_flTfMaxAccuracy, m_flTfAimTime, Style().aimInTime );
}

float CNpcHuman::EnemyDot( CBaseEntity *pEnemy ) const
{
	Vector2D los = ( pEnemy->GetAbsOrigin() - GetAbsOrigin()).Make2D();
	if( los.Length() < 1.0f )
		return 1.0f;
	los = los.Normalize();
	UTIL_MakeVectors( GetAbsAngles());
	return DotProduct( los, gpGlobals->v_forward.Make2D());
}

tf_accuracy::State CNpcHuman::LoadAccuracy( void ) const
{
	tf_accuracy::State s;
	s.accuracy = m_flTfAccuracy;
	s.shots = m_iTfShots;
	s.age = m_flTfAge;
	s.sustained = m_flTfSustained;
	return s;
}

void CNpcHuman::StoreAccuracy( const tf_accuracy::State &s )
{
	m_flTfAccuracy = s.accuracy;
	m_iTfShots = s.shots;
	m_flTfAge = s.age;
	m_flTfSustained = s.sustained;
}

tf_accuracy::Movement CNpcHuman::TF_Movement( void ) const
{
	tf_accuracy::Movement mv;
	mv.onGround = FBitSet( pev->flags, FL_ONGROUND ) != 0;
	mv.ducking = m_bTfCrouched != 0;
	mv.speed2D = m_flTfSpeed;
	return mv;
}

void CNpcHuman::PlayPose( tf_npc::AnimAction action, Activity act, bool hold )
{
	const char *name = tf_npc::AnimName( Type(), Pose(), action, 0 );
	const int seq = name ? LookupSequence( name ) : -1;
	if( seq < 0 )
		return;
	if( pev->sequence != seq || !hold )
	{
		pev->sequence = seq;
		ResetSequenceInfo();
		SetYawSpeed();
	}
	m_Activity = m_IdealActivity = act;
	pev->frame = 0;					// the aiming pose is the first frame of the shooting sequence (held until a shot plays it)
	pev->framerate = hold ? 0.0f : 1.0f;
	ApplyFireLegs( action );				// P14n
}

void CNpcHuman::TfLegsForCurrentSequence( void )
{
	for( int a = 0; a < (int)tf_npc::AnimAction::Count; a++ )
	{
		const char *name = tf_npc::AnimName( Type(), Pose(), (tf_npc::AnimAction)a, 0 );
		if( name && LookupSequence( name ) == pev->sequence )
		{
			ApplyFireLegs( (tf_npc::AnimAction)a );
			UpdateAimPitch();
			return;
		}
	}
	ApplyFireLegs( tf_npc::AnimAction::Idle );
}

void CNpcHuman::UpdateAimPitch( void )
{
	float pitch = 0.0f;
	CBaseEntity *pEnemy = m_hEnemy;
	if( tf_npc_spawner::ForcedPitch( pitch ))
	{
	}
	else 	if( pEnemy && pev->deadflag == DEAD_NO && ( m_Activity == ACT_RANGE_ATTACK1 || m_Activity == ACT_RELOAD ))
	{
		const Vector src = GetGunPosition();
		const Vector d = ( pEnemy->pev->absmin + pEnemy->pev->absmax ) * 0.5f - src;		// the centre, not BodyTarget (it jitters)
		pitch = tf_npc_aim::PitchToward( d.z, sqrtf( d.x * d.x + d.y * d.y ), 45.0f );
	}
	SetBlending( 0, -pitch );				// the model: a positive blend value aims UP (checked on screenshots)
	SetBoneController( 0, -pitch );
	if( tf_npc_spawner::DebugLevel() >= 2 && fabsf( pitch - m_flTfLastPitchLog ) > 5.0f )
	{
		m_flTfLastPitchLog = pitch;
		ALERT( at_console, "TFNPC pitch idx=%d pitch=%.1f blend=%d controller=%d\n", entindex(), pitch, pev->blending[0], pev->controller[0] );
	}
}

void CNpcHuman::ApplyFireLegs( tf_npc::AnimAction action )
{
	const char *name = tf_npc_spawner::FireLegsName( tf_npc::FireLegsFor( Type(), action ));
	int seq = 0;
	if( name && !m_bTfCrouched && pev->deadflag == DEAD_NO )
	{
		const int found = LookupSequence( name );
		if( found > 0 ) seq = found;
	}
	pev->gaitsequence = seq;
	pev->fuser1 = 0.0f;			// the gait frame: the still first frame (nothing else uses fuser1 on an NPC)
	if( tf_npc_spawner::DebugLevel() >= 2 )
		ALERT( at_console, "TFNPC pose idx=%d seq=%d gait=%d rate=%.2f\n", entindex(), pev->sequence, pev->gaitsequence, pev->framerate );
}

void CNpcHuman::FinishReload( void )
{
	const tf_npc_weapon::Spec *spec = Spec();
	if( !spec )
		return;
	const int before = m_iTfClip;
	const int loaded = tf_npc_weapon::Reload( spec->clip, m_iTfClip, m_iTfReserve );
	const tf_accuracy::Profile *profile = tf_accuracy::GetProfile( m_iTfWeaponId );
	if( profile )
	{
		tf_accuracy::State st = LoadAccuracy();
		tf_accuracy::ResetState( *profile, st );		// as a player reload
		StoreAccuracy( st );
	}
	if( tf_npc_spawner::DebugLevel() >= 1 )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfWeaponId );
		ALERT( at_console, "TFNPC reload idx=%d weapon=%s clip=%d->%d loaded=%d reserve=%d\n", entindex(), e ? e->code : "none", before, m_iTfClip, loaded, m_iTfReserve );
	}
}

BOOL CNpcHuman::CheckRangeAttack1( float flDot, float flDist )
{
	CBaseEntity *pEnemy = m_hEnemy;
	if( !Spec() || !pEnemy || !tf_npc_spawner::AttackEnabled() || m_iTfClip <= 0 )
		return FALSE;
	if( flDot < 0.9f || flDist > Style().engageRange )
	{
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC no attack idx=%d dot=%.2f dist=%.0f\n", entindex(), flDot, flDist );
		return FALSE;
	}
	// a clear line from the gun to the target: the world and NPCs of the same team block it. The line starts where the gun is in the AIMING
	// pose (chest height, 26 u above the origin standing, 13 crouched; about 40 u forward), not where the animated attachment is now: the gun
	// hangs low while the NPC runs, and a check from there flips with every step of a chase over a ramp edge.
	UTIL_MakeVectors( GetAbsAngles());
	const Vector src = GetAbsOrigin() + gpGlobals->v_forward * 40.0f + Vector( 0, 0, Style().crouchToFire ? 13.0f : 26.0f );
	const Vector target = pEnemy->BodyTarget( src );
	TraceResult tr;
	UTIL_TraceLine( src, target, dont_ignore_monsters, edict(), &tr );
	if( tr.flFraction < 1.0f && tr.pHit != pEnemy->edict())
	{
		if( tf_npc_spawner::DebugLevel() >= 2 )
		{
			CBaseEntity *pBlock = CBaseEntity::Instance( tr.pHit );
			ALERT( at_console, "TFNPC line blocked idx=%d by=%s frac=%.2f gun=%.0f %.0f %.0f\n", entindex(), pBlock ? STRING( pBlock->pev->classname ) : "world", tr.flFraction, src.x, src.y, src.z );
		}
		return FALSE;
	}
	return TRUE;
}

BOOL CNpcHuman::CheckRangeAttack2( float flDot, float flDist )
{
	return FALSE;		// P14d Q12: the grenade attack is a later task; the schedule selection already asks here
}

void CNpcHuman::CheckAmmo( void )
{
	if( Spec() && m_iTfClip <= 0 )
		SetConditions( bits_COND_NO_AMMO_LOADED );
	else
		ClearConditions( bits_COND_NO_AMMO_LOADED );
}


int CNpcHuman::IRelationship( CBaseEntity *pTarget )
{
	const int r = BaseClass::IRelationship( pTarget );
	if( r == R_HT && ( !Spec() || tf_npc_weapon::OutOfAmmo( m_iTfClip, m_iTfReserve ) || !tf_npc_spawner::AttackEnabled()))
		return R_NO;		// Q17: out of ammunition (and tf_npc_attack 0 in the test build) it makes no enemies
	return r;
}

Vector CNpcHuman::GetGunPosition( void )
{
	Vector origin, angles;
	GetAttachment( 0, origin, angles );
	if( origin == g_vecZero || ( origin - GetAbsOrigin()).Length() > 96.0f )
		return GetAbsOrigin() + pev->view_ofs;
	return origin;
}

namespace
{
// Q1: a bullet that meets an NPC of the shooter's own team does no damage
class NpcTeamFilter : public IBulletDamageFilter
{
public:
	bool ApplyDamage( CBaseEntity *shooter, CBaseEntity *hit ) const override
	{
		const bool ok = !tf_npc_team::SameTeam( CNpcBase::TeamOf( shooter ), CNpcBase::TeamOf( hit ));
		if( ok && hit && ( hit->IsPlayer() || dynamic_cast<CNpcBase *>( hit ) != nullptr ))
			if( CNpcBase *npc = dynamic_cast<CNpcBase *>( shooter ))
				npc->NoteContact();		// P14f: damage dealt
		if( ok && hit && hit->IsPlayer() && tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC hitplayer t=%.2f idx=%d player=%d\n", gpGlobals->time, shooter ? shooter->entindex() : 0, hit->entindex());
		return ok;
	}
};
}

// Design 4.5: one round of the weapon, with its accuracy model on top of the aim error of the NPC
void CNpcHuman::TF_FireOnce( CBaseEntity *pEnemy )
{
	if( !pEnemy )
		return;
	TF_FireAt( pEnemy->BodyTarget( GetGunPosition()), -1.0f );
}

// One round at a point: the weapon spread, the sustained-fire rule, the magazine and the sounds are the ones of a shot at an enemy. A negative accuracy
// override uses the aim error of the moment; a still obstacle takes the NPC's best accuracy (no aim-in time).
void CNpcHuman::TF_FireAt( const Vector &aimPoint, float accuracyOverride )
{
	const tf_npc_weapon::Spec *spec = Spec();
	if( !spec )
		return;
	const tf_accuracy::Profile *profile = tf_accuracy::GetProfile( m_iTfWeaponId );
	const tf_accuracy::Sustained su = tf_accuracy::SustainedFor( m_iTfWeaponId );

	float spread = 0.0f;
	float sustained = 100.0f;
	if( profile )
	{
		tf_accuracy::State st = LoadAccuracy();
		spread = tf_accuracy::ConsumeShot( *profile, tf_accuracy::ModeForTrigger( *profile, 0 ), st, TF_Movement(), &su );
		StoreAccuracy( st );
		sustained = st.sustained;
	}

	const float accuracy = accuracyOverride >= 0.0f ? accuracyOverride : CurrentAccuracy();
	const Vector src = GetGunPosition();
	const Vector target = aimPoint;
	Vector axis = ( target - src );
	if( axis.Length() < 1.0f )
		axis = Vector( 1, 0, 0 );
	axis = axis.Normalize();
	const tf_nav::Vec3 dv = tf_npc_aim::Deviate( tf_nav::MakeVec3( axis.x, axis.y, axis.z ), accuracy, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ));
	const Vector dir( dv.x, dv.y, dv.z );

	// the weapon spread is applied around the deviated axis by TF_FireBullets
	Vector right = CrossProduct( Vector( 0, 0, 1 ), dir );
	if( right.Length() < 0.001f )
		right = Vector( 0, 1, 0 );
	right = right.Normalize();
	const Vector up = CrossProduct( dir, right );
	const matrix3x3 orientation( dir.x, dir.y, dir.z, right.x, right.y, right.z, up.x, up.y, up.z );

	const NpcTeamFilter filter;
	TF_FireBullets( this, spec->pellets, src, orientation, spec->distance, spread, spec->bulletType, (uint32_t)RANDOM_LONG( 1, 0x7fffffff ), 0, &filter );

	EMIT_SOUND( ENT( pev ), CHAN_WEAPON, spec->fireSound, 1.0f, ATTN_NORM );
	pev->effects |= EF_MUZZLEFLASH;
	m_flTfLastShotTime = gpGlobals->time;
	if( m_iTfClip > 0 )
		m_iTfClip--;
	CSoundEnt::InsertSound( bits_SOUND_COMBAT, GetAbsOrigin(), 384, 0.3f );		// other NPCs hear it
	m_flTfNextShot = gpGlobals->time + spec->cycleTime;

	if( spec->tracer || tf_npc_spawner::DebugLevel() >= 1 )
	{
		TraceResult tr;
		UTIL_TraceLine( src, src + dir * spec->distance, dont_ignore_monsters, edict(), &tr );
		if( spec->tracer )
		{
			MESSAGE_BEGIN( MSG_PAS, SVC_TEMPENTITY, src );
				WRITE_BYTE( TE_TRACER );
				WRITE_COORD( src.x );
				WRITE_COORD( src.y );
				WRITE_COORD( src.z );
				WRITE_COORD( tr.vecEndPos.x );
				WRITE_COORD( tr.vecEndPos.y );
				WRITE_COORD( tr.vecEndPos.z );
			MESSAGE_END();
		}
		if( tf_npc_spawner::DebugLevel() >= 1 )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfWeaponId );
			CBaseEntity *pHit = tr.flFraction < 1.0f ? CBaseEntity::Instance( tr.pHit ) : nullptr;
			ALERT( at_console, "TFNPC shot t=%.2f idx=%d weapon=%s clip=%d reserve=%d acc=%.1f cone=%.2f spread=%.4f sustained=%.2f dist=%.0f hit=%s gun=%.0f %.0f %.0f rel=%.0f\n", gpGlobals->time, entindex(), e ? e->code : "none",
				m_iTfClip, m_iTfReserve, accuracy, tf_npc_aim::ConeHalfAngleDeg( accuracy ), spread, sustained, tr.flFraction * spec->distance,
				pHit ? ( pHit->IsPlayer() ? "player" : STRING( pHit->pev->classname )) : "none", src.x, src.y, src.z, src.z - GetAbsOrigin().z );
		}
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

// P14g: the damage per second of the current weapon on a still target (the obstacle break context)
float CNpcHuman::WeaponDps( void ) const
{
	const tf_npc_weapon::Spec *spec = Spec();
	if( !spec || !( spec->cycleTime > 0.0f ))
		return 0.0f;
	const tf_ballistics::BulletDef *def = tf_ballistics::GetBulletDef( spec->bulletType );
	if( !def )
		return 0.0f;
	const float perShot = (float)tf_ballistics::DamageAtDistance( *def, 300.0f ) * (float)( spec->pellets > 0 ? spec->pellets : 1 );
	return perShot / spec->cycleTime;
}

// P14g: the shots at the obstacle (the base did the target-gone and give-up checks)
void CNpcHuman::BreakAttackStep( CBaseEntity *t, float now )
{
	const float healthNow = t->pev->health;
	const tf_npc_weapon::Spec *spec = Spec();
	if( !spec )
	{
		EndBreak( "gaveup", true );
		TaskFail();
		return;
	}
	if( m_bTfBreakReloading )
	{
		if( now >= m_flTfReloadDone )
		{
			FinishReload();
			m_bTfBreakReloading = false;
			pev->animtime = now;
			PlayPose( tf_npc::AnimAction::AimStand, ACT_RANGE_ATTACK1, false );
		}
		return;
	}
	if( m_iTfClip <= 0 )
	{
		tf_npc_break::NoteMagazine( m_tfBreakGiveUp, healthNow );
		if( m_iTfReserve == 0 )
		{
			EndBreak( "gaveup", true );		// out of ammunition
			TaskFail();
			return;
		}
		PlayPose( tf_npc::AnimAction::Reload, ACT_RELOAD, false );
		m_flTfReloadDone = now + spec->reloadTime;
		m_bTfBreakReloading = true;
		return;
	}
	Vector aim;
	if( !PickAimPoint( t, aim ))
	{
		m_flTfBreakNoAim += 0.1f;
		if( m_flTfBreakNoAim > 1.5f )
		{
			EndBreak( "gaveup", true );
			TaskFail();
		}
		return;
	}
	m_flTfBreakNoAim = 0.0f;
	MakeIdealYaw( aim );
	ChangeYaw( pev->yaw_speed );
	int guard = 0;
	while( fabsf( FlYawDiff()) <= 10.0f && m_iTfClip > 0 && now >= m_flTfNextShot && guard++ < 3 )
	{
		TF_FireAt( aim, MaxAccuracy());
		m_iTfBreakShots++;
		m_tfBreakGiveUp.shots++;
	}
}
