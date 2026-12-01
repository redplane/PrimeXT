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
	DEFINE_FIELD( m_ability, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfWeaponId, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfClip, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfHead, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfSmgChance, FIELD_FLOAT ),
	DEFINE_FIELD( m_flNextFlinch, FIELD_TIME ),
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
	DEFINE_FIELD( m_flTfLastSeen, FIELD_TIME ),
	DEFINE_FIELD( m_flTfLastThink, FIELD_TIME ),
	DEFINE_FIELD( m_flTfLastShotTime, FIELD_TIME ),
	DEFINE_FIELD( m_flTfLookNext, FIELD_TIME ),
	DEFINE_FIELD( m_flTfSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_iTfBurstLeft, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfCrouched, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfInvestigate, FIELD_INTEGER ),
	DEFINE_FIELD( m_vecTfInvestigate, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_vecTfLastOrigin, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_hTfAimEnemy, FIELD_EHANDLE ),
	DEFINE_FIELD( m_hTfHuntTarget, FIELD_EHANDLE ),
	DEFINE_FIELD( m_flTfHuntUntil, FIELD_TIME ),
	DEFINE_FIELD( m_flTfHuntNone, FIELD_TIME ),
	DEFINE_FIELD( m_flTfHuntReplanAt, FIELD_TIME ),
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
		bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE | bits_COND_NEW_ENEMY | bits_COND_HEAR_SOUND,
		bits_SOUND_COMBAT | bits_SOUND_DANGER,
		"TfPatrol"
	},
};

// P14d: run along the waypoints to the last known position of the enemy; the attack interrupts it as soon as it can fire
static Task_t tlTfChase[] =
{
	{ TASK_GET_PATH_TO_ENEMY_LKP,	0 },
	{ TASK_RUN_PATH,		0 },
	{ TASK_WAIT_FOR_MOVEMENT,	0 },
};

static Schedule_t slTfChase[] =
{
	{
		tlTfChase,
		ARRAYSIZE( tlTfChase ),
		bits_COND_NEW_ENEMY | bits_COND_ENEMY_DEAD | bits_COND_CAN_RANGE_ATTACK1 | bits_COND_NO_AMMO_LOADED | bits_COND_HEAVY_DAMAGE,
		0,
		"TfChase"
	},
};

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

// P14d Q11: run to the last known position, look around 5 s, forget the enemy (then the state returns to patrol)
static Task_t tlTfSearch[] =
{
	{ TASK_GET_PATH_TO_ENEMY_LKP,	0 },
	{ TASK_RUN_PATH,		0 },
	{ TASK_WAIT_FOR_MOVEMENT,	0 },
	{ TASK_STOP_MOVING,		0 },
	{ TASK_TF_LOOK_AROUND,		(float)5 },
	{ TASK_TF_FORGET_ENEMY,		0 },
	{ TASK_SUGGEST_STATE,		(float)MONSTERSTATE_IDLE },
};

static Schedule_t slTfSearch[] =
{
	{
		tlTfSearch,
		ARRAYSIZE( tlTfSearch ),
		bits_COND_NEW_ENEMY | bits_COND_ENEMY_DEAD | bits_COND_SEE_ENEMY,
		0,
		"TfSearch"
	},
};

// P14d: a combat sound or a hit from an unseen attacker: face it, walk there, look around
static Task_t tlTfInvestigate[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_TF_PICK_INVESTIGATE_GOAL,0 },
	{ TASK_FACE_LASTPOSITION,	0 },
	{ TASK_GET_PATH_TO_ENEMY_LKP,	0 },
	{ TASK_WALK_PATH,		0 },
	{ TASK_WAIT_FOR_MOVEMENT,	0 },
	{ TASK_STOP_MOVING,		0 },
	{ TASK_TF_LOOK_AROUND,		(float)3 },
	{ TASK_SUGGEST_STATE,		(float)MONSTERSTATE_IDLE },
};

static Schedule_t slTfInvestigate[] =
{
	{
		tlTfInvestigate,
		ARRAYSIZE( tlTfInvestigate ),
		bits_COND_NEW_ENEMY | bits_COND_HEAVY_DAMAGE,
		0,
		"TfInvestigate"
	},
};

// P14f: run along the waypoints toward an enemy it has not seen; re-planned every 5 s (TASK_TF_HUNT_MOVE completes then)
static Task_t tlTfHunt[] =
{
	{ TASK_TF_PICK_HUNT_GOAL,	0 },
	{ TASK_TF_BUILD_PATH,		0 },
	{ TASK_RUN_PATH,		0 },
	{ TASK_TF_HUNT_MOVE,		0 },
};

static Schedule_t slTfHunt[] =
{
	{
		tlTfHunt,
		ARRAYSIZE( tlTfHunt ),
		bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE | bits_COND_NEW_ENEMY | bits_COND_SEE_ENEMY | bits_COND_HEAR_SOUND,
		bits_SOUND_COMBAT | bits_SOUND_DANGER,
		"TfHunt"
	},
};

// P14f: a short walk to a random node inside the defend area, then a wait of 3 to 8 s
static Task_t tlTfWander[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_SET_ACTIVITY,		(float)ACT_IDLE },
	{ TASK_WAIT,			(float)3 },
	{ TASK_WAIT_RANDOM,		(float)5 },
	{ TASK_TF_PICK_WANDER_GOAL,	0 },
	{ TASK_TF_BUILD_PATH,		0 },
	{ TASK_WALK_PATH,		0 },
	{ TASK_WAIT_FOR_MOVEMENT,	0 },
};

static Schedule_t slTfWander[] =
{
	{
		tlTfWander,
		ARRAYSIZE( tlTfWander ),
		bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE | bits_COND_NEW_ENEMY | bits_COND_HEAR_SOUND,
		bits_SOUND_COMBAT | bits_SOUND_DANGER,
		"TfWander"
	},
};

// P14f: Guard (mission 0): stand at the anchor, look around, forget a lost enemy
static Task_t tlTfGuard[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_SET_ACTIVITY,		(float)ACT_IDLE },
	{ TASK_TF_LOOK_AROUND,		(float)3 },
	{ TASK_TF_FORGET_ENEMY,		0 },
	{ TASK_SUGGEST_STATE,		(float)MONSTERSTATE_IDLE },
};

static Schedule_t slTfGuard[] =
{
	{
		tlTfGuard,
		ARRAYSIZE( tlTfGuard ),
		bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE | bits_COND_NEW_ENEMY | bits_COND_HEAR_SOUND,
		bits_SOUND_COMBAT | bits_SOUND_DANGER,
		"TfGuard"
	},
};

// P14f: a guard turns to a sound or to an enemy it will not chase (m_vecLastPosition is set by GetSchedule)
static Task_t tlTfGuardTurn[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_SET_ACTIVITY,		(float)ACT_IDLE },
	{ TASK_FACE_LASTPOSITION,	0 },
};

static Schedule_t slTfGuardTurn[] =
{
	{
		tlTfGuardTurn,
		ARRAYSIZE( tlTfGuardTurn ),
		bits_COND_NEW_ENEMY | bits_COND_HEAVY_DAMAGE,
		0,
		"TfGuardTurn"
	},
};

// P14f: walk back to the anchor (Defend beyond its leash; a guard away from its post); firing at an enemy it can hit interrupts it
static Task_t tlTfReturn[] =
{
	{ TASK_TF_PICK_RETURN_GOAL,	0 },
	{ TASK_TF_BUILD_PATH,		0 },
	{ TASK_WALK_PATH,		0 },
	{ TASK_WAIT_FOR_MOVEMENT,	0 },
};

static Schedule_t slTfReturn[] =
{
	{
		tlTfReturn,
		ARRAYSIZE( tlTfReturn ),
		bits_COND_CAN_RANGE_ATTACK1 | bits_COND_HEAVY_DAMAGE,
		0,
		"TfReturn"
	},
};

// P14g: stop, turn to the obstacle, shoot it until it breaks; an enemy it can fire at, or a heavy hit, interrupts it (GetSchedule resumes it later)
static Task_t tlTfBreak[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_TF_FACE_OBSTACLE,	0 },
	{ TASK_TF_SHOOT_OBSTACLE,	0 },
};

static Schedule_t slTfBreak[] =
{
	{
		tlTfBreak,
		ARRAYSIZE( tlTfBreak ),
		bits_COND_NEW_ENEMY | bits_COND_CAN_RANGE_ATTACK1 | bits_COND_HEAVY_DAMAGE,
		0,
		"TfBreak"
	},
};

// P14f: the Half-Life failure schedule ends in TASK_WAIT_PVS: an NPC whose task failed (a blocked path, a busy search) stood still until a player came into its
// PVS, so a patrol or hunt that failed far from every player never resumed. Ours waits one second and goes on.
static Task_t tlTfFail[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_SET_ACTIVITY,		(float)ACT_IDLE },
	{ TASK_WAIT,			(float)1 },
};

static Schedule_t slTfFail[] =
{
	{
		tlTfFail,
		ARRAYSIZE( tlTfFail ),
		bits_COND_HEAVY_DAMAGE | bits_COND_NEW_ENEMY | bits_COND_HEAR_SOUND,
		bits_SOUND_COMBAT | bits_SOUND_DANGER,
		"TfFail"
	},
};

DEFINE_CUSTOM_SCHEDULES( CNpcHuman )
{
	slTfPatrol,
	slTfChase,
	slTfEngage,
	slTfReload,
	slTfSearch,
	slTfInvestigate,
	slTfHunt,
	slTfWander,
	slTfGuard,
	slTfGuardTurn,
	slTfReturn,
	slTfBreak,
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
	const SearchResult r = PlanPath( from, to, *path );		// P14g: the clear route, or through a breakable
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
		if( tf_nav_world::ReportStuck( m_ability, steer.blockedFrom, steer.blockedTo ))
		{
			// P14g: a breakable stands in the way (the nav layer recorded it; it is not a walkability failure)
			Blocker b;
			if( tf_nav_world::LinkBreakable( steer.blockedFrom, steer.blockedTo, b ))
			{
				tf_npc_break_server::Context ctx;
				MakeBreakContext( ctx );
				CBaseEntity *e = tf_npc_break_server::Resolve( b );
				if( e && tf_npc_break_server::MayBreak( ctx, e ) && StartBreak( e, steer.blockedFrom, steer.blockedTo ))
					return;
			}
		}
		m_navBlacklist.Add( steer.blockedFrom, steer.blockedTo, gpGlobals->time + 30.0f );
	}
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC stuck idx=%d link %d -> %d, re-planning\n", entindex(), steer.blockedFrom, steer.blockedTo );

	if( Replan())
		m_navFollower.NoteReplan( true );
	else
	{
		m_navFollower.NoteReplan( false );
		m_navFollower.Clear();
		Stop();
		TaskFail();
	}
}

bool CNpcHuman::Replan( void )
{
	const int goalNode = m_navFollower.GoalNode();
	const Vector goal = tf_nav_world::ToVector( m_navFollower.FinalGoal() );
	const int from = tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() );
	Path *path = new Path();
	bool ok = false;
	if( from >= 0 && goalNode >= 0 && PlanPath( from, goalNode, *path ) == SearchResult::Found && path->count > 0 )
	{
		m_navFollower.Start( tf_nav_world::Graph(), *path, m_ability, tf_nav_world::FromVector( goal ), gpGlobals->time, (unsigned)RANDOM_LONG( 1, 0x7fffffff ));
		ok = FillRouteFromFollower( bits_MF_TO_LOCATION ) != FALSE;
	}
	delete path;
	return ok;
}

void CNpcHuman::Move( float flInterval )
{
	if( m_navFollower.Active() && tf_nav_world::Loaded() && m_movementGoal == MOVEGOAL_LOCATION )
	{
		const AgentState as = { tf_nav_world::FromVector( GetAbsOrigin() ), tf_nav_world::FromVector( GetAbsVelocity() ), FBitSet( pev->flags, FL_ONGROUND ) != 0, gpGlobals->time };
		FollowParams prm;
		if( tf_npc_spawner::BreakEnabled())
			prm.blockers = &tf_nav_world::Blockers();
		const Steer s = m_navFollower.Update( tf_nav_world::Graph(), as, &tf_nav_world::HullProbe( edict() ), prm );
		if( s.status == Steer::Status::Obstacle )
		{
			HandleObstacle( s );
			return;
		}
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
		if( prm.blockers && prm.blockers->Count() > 0 )
		{
			CheckBreakAhead();
			if( !m_navFollower.Active())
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

	// P14f: a Defend NPC beyond its leash walks back, unless it can hit an enemy from where it stands
	if( BeyondLeash() && !( m_MonsterState == MONSTERSTATE_COMBAT && HasConditions( bits_COND_SEE_ENEMY ) && HasConditions( bits_COND_CAN_RANGE_ATTACK1 )))
		return GetScheduleOfType( SCHED_TF_RETURN );

	// P14g: an obstacle on the way is shot, unless an enemy it can fire at comes first (Q7)
	if( BreakWanted())
	{
		if( HasConditions( bits_COND_SEE_ENEMY ) && HasConditions( bits_COND_CAN_RANGE_ATTACK1 ))
		{
			if( !m_bTfBreakIntLogged && tf_npc_spawner::DebugLevel() >= 1 )
				ALERT( at_console, "TFNPC break idx=%d obstacle=%d result=interrupted\n", entindex(), m_tfBreakBlocker.entIndex );
			m_bTfBreakIntLogged = true;
		}
		else
			return GetScheduleOfType( SCHED_TF_BREAK );
	}

	if( m_MonsterState == MONSTERSTATE_COMBAT )
	{
		if( HasConditions( bits_COND_ENEMY_DEAD ))
		{
			m_hEnemy = nullptr;			// the dead one is gone: another remembered enemy, or the alert state
			if( GetEnemy())
				ClearConditions( bits_COND_ENEMY_DEAD );
			else
				SetState( MONSTERSTATE_ALERT );
		}
		else if( m_hEnemy == nullptr )
			SetState( MONSTERSTATE_ALERT );
	}

	if( m_MonsterState == MONSTERSTATE_COMBAT )
	{
		CBaseEntity *pEnemy = m_hEnemy;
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
			if( GuardMode())
			{
				m_vecLastPosition = pEnemy->GetAbsOrigin();		// P14f: a guard never leaves its post: it turns to the enemy and fires when it can
				return GetScheduleOfType( SCHED_TF_GUARD_TURN );
			}
			return GetScheduleOfType( SCHED_TF_CHASE );			// too far, or no clear line from the gun
		}
		if( !HasConditions( bits_COND_ENEMY_OCCLUDED ))
		{
			if( GuardMode())
			{
				m_vecLastPosition = pEnemy->GetAbsOrigin();
				return GetScheduleOfType( SCHED_TF_GUARD_TURN );
			}
			return GetScheduleOfType( FInViewCone( pEnemy ) ? SCHED_TF_CHASE : SCHED_COMBAT_FACE );	// in the open but not yet seen: close in; behind or beside: turn to it
		}
		return GetScheduleOfType( GuardMode() ? SCHED_TF_GUARD : SCHED_TF_SEARCH );	// hidden: run to the last known position, look around, forget (a guard only looks around)
	}

	// idle and alert: a heard combat sound or a hit from an unseen attacker is investigated; a half-empty magazine is topped up
	if( m_MonsterState == MONSTERSTATE_IDLE || m_MonsterState == MONSTERSTATE_ALERT )
	{
		if( HasConditions( bits_COND_HEAR_SOUND ))
		{
			CSound *pSound = PBestSound();
			if( pSound )
			{
				m_vecTfInvestigate = pSound->m_vecOrigin;
				m_bTfInvestigate = 1;
			}
		}
		if( m_bTfInvestigate && Spec() && HasAmmoLeft() && tf_npc_spawner::AttackEnabled())
		{
			if( GuardMode())
			{
				m_vecLastPosition = m_vecTfInvestigate;		// P14f: a guard only turns to the sound
				m_bTfInvestigate = 0;
				return GetScheduleOfType( SCHED_TF_GUARD_TURN );
			}
			return GetScheduleOfType( SCHED_TF_INVESTIGATE );
		}
		m_bTfInvestigate = 0;
		const tf_npc_weapon::Spec *spec = Spec();
		if( spec && m_iTfReserve != 0 && m_iTfClip < spec->clip / 2 && gpGlobals->time - m_flTfLastSeen >= 3.0f )
			return GetScheduleOfType( SCHED_TF_RELOAD );		// Q8: no enemy for 3 s and the magazine below half
		if( m_MonsterState == MONSTERSTATE_ALERT )
			SetState( MONSTERSTATE_IDLE );
	}
	return IdleSchedule();
}

Schedule_t *CNpcHuman::GetScheduleOfType( int Type )
{
	if( tf_npc_spawner::DebugLevel() >= 1 && Type >= SCHED_TF_PATROL && Type < LAST_TF_NPC_SCHEDULE && Type != m_iTfLoggedSched )
	{
		static const char *names[] = { "patrol", "chase", "engage", "reload", "search", "investigate", "hunt", "wander", "guard", "guard_turn", "return", "break" };
		CBaseEntity *pEnemy = m_hEnemy;
		ALERT( at_console, "TFNPC sched idx=%d %s state=%d enemy=%s dist=%.0f see=%d\n", entindex(), names[Type - SCHED_TF_PATROL], (int)m_MonsterState,
			pEnemy ? STRING( pEnemy->pev->classname ) : "none", pEnemy ? ( pEnemy->GetAbsOrigin() - GetAbsOrigin()).Length() : 0.0f, HasConditions( bits_COND_SEE_ENEMY ) ? 1 : 0 );
	}
	if( Type >= SCHED_TF_PATROL && Type < LAST_TF_NPC_SCHEDULE )
		m_iTfLoggedSched = Type;
	switch( Type )
	{
	case SCHED_TF_PATROL: return &slTfPatrol[0];
	case SCHED_TF_CHASE: return &slTfChase[0];
	case SCHED_TF_ENGAGE: return &slTfEngage[0];
	case SCHED_TF_RELOAD: return &slTfReload[0];
	case SCHED_TF_SEARCH: return &slTfSearch[0];
	case SCHED_TF_INVESTIGATE: return &slTfInvestigate[0];
	case SCHED_TF_HUNT: return &slTfHunt[0];
	case SCHED_TF_WANDER: return &slTfWander[0];
	case SCHED_TF_GUARD: return &slTfGuard[0];
	case SCHED_TF_GUARD_TURN: return &slTfGuardTurn[0];
	case SCHED_TF_RETURN: return &slTfReturn[0];
	case SCHED_TF_BREAK: return &slTfBreak[0];
	case SCHED_FAIL: return &slTfFail[0];
	default: return BaseClass::GetScheduleOfType( Type );
	}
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
	case TASK_TF_FACE_OBSTACLE:
	{
		CBaseEntity *t = m_hTfBreakTarget;
		if( !t || tf_npc_break_server::Gone( m_tfBreakBlocker ))
		{
			EndBreak( "broken", false );
			TaskComplete();
			break;
		}
		m_flTfBreakNoAim = 0.0f;
		PlayPose( tf_npc::AnimAction::AimStand, ACT_RANGE_ATTACK1, true );
		break;
	}
	case TASK_TF_SHOOT_OBSTACLE:
	{
		CBaseEntity *t = m_hTfBreakTarget;
		if( !t )
		{
			TaskComplete();
			break;
		}
		const float now = gpGlobals->time;
		if( m_flTfBreakStarted <= 0.0f )
		{
			m_flTfBreakStarted = now;
			m_iTfBreakShots = 0;
			m_tfBreakGiveUp.started = now;
			m_tfBreakGiveUp.shots = 0;
			m_tfBreakGiveUp.magazines = 0;
			m_tfBreakGiveUp.healthAtStart = t->pev->health;
		}
		else
			m_tfBreakGiveUp.started += now - m_flTfBreakLastRun;		// the time spent fighting an enemy in between does not count against the break
		m_flTfBreakLastRun = now;
		m_bTfBreakReloading = false;
		m_bTfBreakIntLogged = false;
		pev->animtime = now;			// the shooting sequence plays (it loops) instead of the frozen aiming pose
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
	case TASK_TF_LOOK_AROUND:
		m_flWaitFinished = gpGlobals->time + pTask->flData;
		m_flTfLookNext = gpGlobals->time;
		m_IdealActivity = ACT_IDLE;
		break;
	case TASK_TF_FORGET_ENEMY:
		m_hEnemy = nullptr;
		TaskComplete();
		break;
	case TASK_TF_PICK_INVESTIGATE_GOAL:
		m_vecEnemyLKP = m_vecTfInvestigate;
		m_vecLastPosition = m_vecTfInvestigate;
		m_bTfInvestigate = 0;
		TaskComplete();
		break;
	case TASK_WALK_PATH:
		BaseClass::StartTask( pTask );
		if( tf_npc_spawner::PatrolRun() && LookupActivity( ACT_RUN ) >= 0 )
			m_movementActivity = ACT_RUN;		// test build: watch the run animation without an enemy
		break;
	case TASK_GET_PATH_TO_ENEMY_LKP:
	{
		// P14f: a Defend NPC never chases, searches or investigates outside its area: the goal is the area node nearest to the position
		Vector goal = m_vecEnemyLKP;
		if( Defends() && tf_nav_world::Loaded())
		{
			const tf_nav::Vec3 anchor = tf_nav_world::FromVector( m_vecTfAnchor );
			const tf_nav::Vec3 lkpFeet = tf_nav_world::FromVector( Vector( goal.x, goal.y, goal.z + pev->mins.z ));
			if( !tf_npc_mission::InsideArea( anchor, DefendRadius(), lkpFeet ))
			{
				const tf_nav::Graph &g = tf_nav_world::Graph();
				const int want = tf_nav_world::NearestReachableNode( goal, m_ability, edict() );
				const int n = tf_npc_mission::ClampGoal( g, anchor, DefendRadius(), want, m_ability );
				if( n < 0 )
				{
					TaskFail();
					break;
				}
				goal = tf_nav_world::ToVector( g.At( n ).floor );
				if( tf_npc_spawner::DebugLevel() >= 2 )
					ALERT( at_console, "TFNPC leash idx=%d goal clamped to node %d\n", entindex(), n );
			}
		}
		if( BuildRoute( goal, bits_MF_TO_LOCATION, nullptr ))
			TaskComplete();
		else
			TaskFail();
		break;
	}
	case TASK_TF_PICK_HUNT_GOAL:
	{
		m_iTfHuntPending = 0;
		const int r = TryPickHunt();
		if( r > 0 )
			TaskComplete();
		else if( r < 0 )
		{
			m_flTfHuntNone = gpGlobals->time + tf_npc_mission::kHuntReplan;
			if( tf_npc_spawner::DebugLevel() >= 1 )
				ALERT( at_console, "TFNPC hunt idx=%d none: no reachable enemy, patrol for %.0f s\n", entindex(), tf_npc_mission::kHuntReplan );
			TaskFail();
		}
		else
		{
			m_iTfHuntPending = 1;
			m_flTfHuntPickStart = gpGlobals->time;
		}
		break;
	}
	case TASK_TF_HUNT_MOVE:
		m_flTfHuntReplanAt = gpGlobals->time + tf_npc_mission::kHuntReplan;
		break;
	case TASK_TF_PICK_WANDER_GOAL:
	{
		const int from = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() ) : -1;
		const int goal = from < 0 ? -1 : tf_npc_mission::PickWanderNode( tf_nav_world::Graph(), from, m_ability, tf_nav_world::FromVector( m_vecTfAnchor ), DefendRadius(),
			64.0f, 256.0f, RANDOM_FLOAT( 0.0f, 0.9999f ));
		if( goal < 0 )
		{
			TaskFail();
			break;
		}
		m_vecMoveGoal = tf_nav_world::ToVector( tf_nav_world::Graph().At( goal ).floor );
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC wander idx=%d from=%d goal=%d\n", entindex(), from, goal );
		TaskComplete();
		break;
	}
	case TASK_TF_PICK_RETURN_GOAL:
		m_vecMoveGoal = m_vecTfAnchor;
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC return idx=%d dist=%.0f anchor=%.0f %.0f %.0f\n", entindex(), DistToAnchor(), m_vecTfAnchor.x, m_vecTfAnchor.y, m_vecTfAnchor.z );
		TaskComplete();
		break;
	case TASK_TF_PICK_PATROL_GOAL:
	{
		if( !tf_nav_world::Loaded())
		{
			TaskFail();
			break;
		}
		const int start = tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() );
		int goal = -1;
		if( start >= 0 && Defends())
			goal = tf_npc_mission::PickWanderNode( tf_nav_world::Graph(), start, m_ability, tf_nav_world::FromVector( m_vecTfAnchor ), DefendRadius(), DefendRadius() * 0.5f, DefendRadius() * 2.0f, RANDOM_FLOAT( 0.0f, 0.9999f ));	// P14f: patrol inside the area
		else if( start >= 0 )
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
	case TASK_TF_PICK_HUNT_GOAL:
		if( m_iTfHuntPending )
		{
			const int r = TryPickHunt();
			if( r > 0 )
			{
				m_iTfHuntPending = 0;
				TaskComplete();
			}
			else if( r < 0 || gpGlobals->time - m_flTfHuntPickStart > 1.0f )
			{
				m_iTfHuntPending = 0;
				m_flTfHuntNone = gpGlobals->time + tf_npc_mission::kHuntReplan;
				TaskFail();
			}
		}
		break;
	case TASK_TF_HUNT_MOVE:
		if( gpGlobals->time >= m_flTfHuntReplanAt )
			TaskComplete();		// the target moved: pick again (the movement goes on until the new path replaces it)
		else if( MovementIsComplete())
		{
			TaskComplete();
			RouteClear();
		}
		break;
	case TASK_TF_RELOAD:
		if( gpGlobals->time >= m_flTfReloadDone )
		{
			FinishReload();
			TaskComplete();
		}
		break;
	case TASK_TF_FACE_OBSTACLE:
	{
		CBaseEntity *t = m_hTfBreakTarget;
		if( !t || tf_npc_break_server::Gone( m_tfBreakBlocker ))
		{
			EndBreak( "broken", false );
			TaskComplete();
			break;
		}
		Vector aim;
		if( !PickAimPoint( t, aim ))
		{
			m_flTfBreakNoAim += gpGlobals->frametime > 0.0f ? gpGlobals->frametime : 0.1f;
			if( m_flTfBreakNoAim > 1.5f )
			{
				EndBreak( "gaveup", true );
				TaskFail();
			}
			break;
		}
		m_flTfBreakNoAim = 0.0f;
		MakeIdealYaw( aim );
		ChangeYaw( pev->yaw_speed );
		if( fabsf( FlYawDiff()) <= 10.0f )
			TaskComplete();
		break;
	}
	case TASK_TF_SHOOT_OBSTACLE:
	{
		CBaseEntity *t = m_hTfBreakTarget;
		const float now = gpGlobals->time;
		m_flTfBreakLastRun = now;
		m_flTfBreakWant = now + 10.0f;
		if( !t || tf_npc_break_server::Gone( m_tfBreakBlocker ))
		{
			EndBreak( "broken", false );
			TaskComplete();
			break;
		}
		const float healthNow = t->pev->health;
		if( tf_npc_break::ShouldGiveUp( m_tfBreakGiveUp, now, tf_npc_spawner::BreakGiveUp(), healthNow ))
		{
			EndBreak( "gaveup", true );
			TaskFail();
			break;
		}
		const tf_npc_weapon::Spec *spec = Spec();
		if( !spec )
		{
			EndBreak( "gaveup", true );
			TaskFail();
			break;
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
			break;
		}
		if( m_iTfClip <= 0 )
		{
			tf_npc_break::NoteMagazine( m_tfBreakGiveUp, healthNow );
			if( m_iTfReserve == 0 )
			{
				EndBreak( "gaveup", true );		// out of ammunition
				TaskFail();
				break;
			}
			PlayPose( tf_npc::AnimAction::Reload, ACT_RELOAD, false );
			m_flTfReloadDone = now + spec->reloadTime;
			m_bTfBreakReloading = true;
			break;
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
			break;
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
		break;
	}
	case TASK_TF_LOOK_AROUND:
		if( gpGlobals->time >= m_flWaitFinished )
		{
			TaskComplete();
			break;
		}
		if( gpGlobals->time >= m_flTfLookNext )
		{
			m_flTfLookNext = gpGlobals->time + RANDOM_FLOAT( 1.0f, 1.8f );
			pev->ideal_yaw = UTIL_AngleMod( pev->ideal_yaw + RANDOM_FLOAT( -110.0f, 110.0f ));
		}
		ChangeYaw( pev->yaw_speed );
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

int CNpcHuman::IgnoreConditions( void )
{
	int ignore = BaseClass::IgnoreConditions();
	if( HasConditions( bits_COND_HEAR_SOUND ))
	{
		CSound *pSound = PBestSound();
		// combat and danger sounds, and a player's gunfire (a player sound as loud as a shot: his steps stay well below 400); footsteps and the like do not interrupt a patrol
		const bool shot = pSound && ( pSound->m_iType & ( bits_SOUND_COMBAT | bits_SOUND_DANGER )) != 0;
		const bool playerShot = pSound && ( pSound->m_iType & bits_SOUND_PLAYER ) != 0 && pSound->m_iVolume >= 400;
		if( !shot && !playerShot )
			ignore |= bits_COND_HEAR_SOUND;
	}
	return ignore;
}

int CNpcHuman::IRelationship( CBaseEntity *pTarget )
{
	const int r = BaseClass::IRelationship( pTarget );
	if( r == R_HT && ( !Spec() || tf_npc_weapon::OutOfAmmo( m_iTfClip, m_iTfReserve ) || !tf_npc_spawner::AttackEnabled()))
		return R_NO;		// Q17: out of ammunition (and tf_npc_attack 0 in the test build) it makes no enemies
	return r;
}

int CNpcHuman::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	const int took = BaseClass::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );
	if( took )
		NoteContact();		// P14f: damage taken
	if( took && pev->deadflag == DEAD_NO && m_hEnemy == nullptr && !FNullEnt( pevAttacker ) && ( pevAttacker->flags & ( FL_CLIENT | FL_MONSTER )))
	{
		CBaseEntity *pAttacker = CBaseEntity::Instance( pevAttacker );
		if( pAttacker && IRelationship( pAttacker ) == R_HT )
		{
			m_vecTfInvestigate = m_vecEnemyLKP;		// hurt by someone it has not seen: look in the direction of the hit
			m_bTfInvestigate = 1;
		}
	}
	return took;
}

Vector CNpcHuman::GetGunPosition( void )
{
	Vector origin, angles;
	GetAttachment( 0, origin, angles );
	if( origin == g_vecZero || ( origin - GetAbsOrigin()).Length() > 96.0f )
		return GetAbsOrigin() + pev->view_ofs;
	return origin;
}

void CNpcHuman::PrescheduleThink( void )
{
	const float now = gpGlobals->time;
	float dt = now - m_flTfLastThink;
	if( m_flTfLastThink <= 0.0f || dt < 0.0f || dt > 0.5f )
		dt = 0.0f;
	m_flTfLastThink = now;

	if( dt > 0.0f )
	{
		Vector moved = GetAbsOrigin() - m_vecTfLastOrigin;
		moved.z = 0.0f;
		m_flTfSpeed = moved.Length() / dt;
	}
	m_vecTfLastOrigin = GetAbsOrigin();
	UpdateAimPitch();						// P14n

	if( pev->gaitsequence != 0 && ( m_bTfCrouched || ( m_Activity != ACT_RANGE_ATTACK1 && m_Activity != ACT_RELOAD )))
		ApplyFireLegs( tf_npc::AnimAction::Idle );	// P14n: the legs layer only belongs to the standing aim, fire and reload

	if( tf_npc_spawner::DebugLevel() >= 3 && now >= m_flTfAnimLog )
	{
		m_flTfAnimLog = now + 0.2f;
		ALERT( at_console, "TFNPC anim idx=%d act=%d ideal=%d seq=%d frame=%.1f framerate=%.2f groundspeed=%.1f speed=%.0f loops=%d\n", entindex(), (int)m_Activity, (int)m_IdealActivity,
			pev->sequence, pev->frame, pev->framerate, m_flGroundSpeed, m_flTfSpeed, m_fSequenceLoops ? 1 : 0 );
	}

	if( tf_npc_spawner::DebugLevel() >= 1 && now >= m_flTfGroundLog && pev->deadflag == DEAD_NO )
	{
		// P14f: how far the NPC origin (its feet) is above the floor straight below it (test build log, every 0.5 s)
		m_flTfGroundLog = now + 0.5f;
		TraceResult trg;
		UTIL_TraceLine( GetAbsOrigin() + Vector( 0, 0, 8 ), GetAbsOrigin() - Vector( 0, 0, 256 ), ignore_monsters, edict(), &trg );
		float lowFoot = 9999.0f;		// the lowest of the four foot bones (massn.mdl: L foot 4, L toe 5, R foot 8, R toe 9) above the floor under the NPC
		for( int bone : { 4, 5, 8, 9 } )
		{
			Vector bo, ba;
			GetBonePosition( bone, bo, ba );
			if( bo.z - trg.vecEndPos.z < lowFoot )
				lowFoot = bo.z - trg.vecEndPos.z;
		}
		ALERT( at_console, "TFNPC ground idx=%d t=%.1f lowfoot=%.1f gap=%.1f originz=%.1f floorz=%.1f absminz=%.1f minsz=%.1f onground=%d speed=%.0f act=%d seq=%d\n", entindex(), now, lowFoot, GetAbsOrigin().z - trg.vecEndPos.z, GetAbsOrigin().z, trg.vecEndPos.z,
			pev->absmin.z, pev->mins.z, FBitSet( pev->flags, FL_ONGROUND ) ? 1 : 0, m_flTfSpeed, (int)m_Activity, pev->sequence );
	}
	if( now - m_flTfLastShotTime > 0.15f )
		pev->effects &= ~EF_MUZZLEFLASH;			// the muzzle light is one flash per shot
	if( !HasConditions( bits_COND_SEE_ENEMY ))
		ClearConditions( bits_COND_CAN_RANGE_ATTACK1 | bits_COND_CAN_RANGE_ATTACK2 );	// CheckAttacks only runs while the enemy is in sight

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

	// P14f: a patrol or wander walk ends only when it arrives; a Hunt mission must not wait for that (Patrol|Hunt after hunt_after seconds, or an enemy that appeared)
	if(( m_iTfMission & tf_npc_mission::kHunt ) && now >= m_flTfMissionCheck && m_MonsterState != MONSTERSTATE_DEAD && m_MonsterState != MONSTERSTATE_COMBAT
		&& ( m_pSchedule == &slTfPatrol[0] || m_pSchedule == &slTfWander[0] ))
	{
		m_flTfMissionCheck = now + 0.5f;
		if( EvalIdleGoal() == tf_npc_mission::IdleGoal::Hunt )
		{
			if( tf_npc_spawner::DebugLevel() >= 1 )
				ALERT( at_console, "TFNPC mission idx=%d patrol or wander ends: hunt starts (since=%.1f)\n", entindex(), SinceContact());
			ClearSchedule();
		}
	}

	DrawMission();
	BaseClass::PrescheduleThink();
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

void CNpcHuman::LogInfo( void )
{
	char abil[64];
	FormatAbilities( m_ability, abil, sizeof( abil ));
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfWeaponId );
	const int node = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() ) : -1;
	static const char *states[] = { "none", "idle", "combat", "alert", "hunt", "prone", "script", "playdead", "dead" };
	const int st = (int)m_MonsterState;
	char missionText[64];
	tf_npc_mission::Format( m_iTfMission, missionText, sizeof( missionText ));
	ALERT( at_console, "TFNPC info idx=%d type=%s weapon=%s ability=%s health=%g/%g team=%d dead=%d patrolling=%d node=%d goal=%d state=%s sched=%s clip=%d reserve=%d origin=%.0f %.0f %.0f mission=%s idlegoal=%s target=%d anchor=%.0f,%.0f,%.0f r=%.0f since=%.1f\n", entindex(), STRING( pev->classname ),
		e ? e->code : "none", abil, pev->health, pev->max_health, m_iTfTeam, pev->deadflag != DEAD_NO ? 1 : 0, m_navFollower.Active() ? 1 : 0, node, m_navFollower.GoalNode(),
		( st >= 0 && st < 9 ) ? states[st] : "?", m_pSchedule ? m_pSchedule->pName : "none", m_iTfClip, m_iTfReserve, GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z,
		missionText, IdleGoalText(), HuntTargetIndex(), m_vecTfAnchor.x, m_vecTfAnchor.y, m_vecTfAnchor.z, m_flTfDefendRadius, SinceContact());
}

//=========================================================
// Mission (P14f): the rules are pure (tf_npc_mission); this is the engine side
//=========================================================
const char *CNpcHuman::IdleGoalText( void ) const
{
	if( m_iTfIdleGoal < 0 )
		return "none";
	if( m_iTfIdleGoal == 5 )
		return "return";
	return tf_npc_mission::IdleGoalName( (tf_npc_mission::IdleGoal)m_iTfIdleGoal );
}

int CNpcHuman::HuntTargetIndex( void ) const
{
	CBaseEntity *t = const_cast<EHANDLE &>( m_hTfHuntTarget );
	return ( t && gpGlobals->time < m_flTfHuntUntil ) ? t->entindex() : 0;
}

float CNpcHuman::DistToAnchor( void ) const
{
	return ( GetAbsOrigin() - m_vecTfAnchor ).Make2D().Length();
}

bool CNpcHuman::BeyondLeash( void ) const
{
	if( !Defends())
		return false;
	return !tf_npc_mission::InsideArea( tf_nav_world::FromVector( m_vecTfAnchor ), tf_npc_mission::LeashRadius( m_iTfMission, DefendRadius()), tf_nav_world::FromVector( FeetPos()));
}

bool CNpcHuman::IsHuntable( CBaseEntity *e )
{
	if( !e || e == this || !e->IsAlive())
		return false;
	if( !e->IsPlayer() && dynamic_cast<CNpcBase *>( e ) == nullptr )
		return false;
	if( IRelationship( e ) != R_HT )
		return false;
	if( Defends())
	{
		const Vector feet( e->GetAbsOrigin().x, e->GetAbsOrigin().y, e->GetAbsOrigin().z + e->pev->mins.z );
		return tf_npc_mission::InsideArea( tf_nav_world::FromVector( m_vecTfAnchor ), tf_npc_mission::LeashRadius( m_iTfMission, DefendRadius()), tf_nav_world::FromVector( feet ));
	}
	return true;
}

int CNpcHuman::HuntEnemies( CBaseEntity **out, int max ) const
{
	if( max > tf_npc_mission::kHuntCandidates )
		max = tf_npc_mission::kHuntCandidates;
	float dist[tf_npc_mission::kHuntCandidates];
	int n = 0;
	CNpcHuman *self = const_cast<CNpcHuman *>( this );
	for( int i = 1; i < gpGlobals->maxEntities; i++ )
	{
		edict_t *ed = INDEXENT( i );
		if( FNullEnt( ed ) || ed->free || !( ed->v.flags & ( FL_CLIENT | FL_MONSTER )))
			continue;
		CBaseEntity *e = CBaseEntity::Instance( ed );
		if( !self->IsHuntable( e ))
			continue;
		const float d = ( e->GetAbsOrigin() - GetAbsOrigin()).Length();
		int at = n;
		while( at > 0 && dist[at - 1] > d )
			at--;
		if( at >= max )
			continue;
		const int last = n < max ? n : max - 1;
		for( int k = last; k > at; k-- )
		{
			dist[k] = dist[k - 1];
			out[k] = out[k - 1];
		}
		dist[at] = d;
		out[at] = e;
		if( n < max )
			n++;
	}
	return n;
}

// 1 = m_vecMoveGoal set, 0 = the search budget is busy this frame (retry), -1 = nothing to hunt
int CNpcHuman::TryPickHunt( void )
{
	if( !tf_nav_world::Loaded())
		return -1;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int from = tf_nav_world::NearestReachableNode( GetAbsOrigin(), m_ability, edict() );
	if( from < 0 )
		return -1;

	tf_npc_break_server::Context bctx;
	MakeBreakContext( bctx );
	const tf_npc_break_server::NpcLinkCost bcost( bctx );
	const bool useBreak = bctx.allowBreak && tf_nav_world::Blockers().Count() > 0;	// P14g: an enemy behind a breakable is reachable

	CBaseEntity *list[tf_npc_mission::kHuntCandidates];
	int n = 0;
	CBaseEntity *held = m_hTfHuntTarget;
	const bool useHeld = held && gpGlobals->time < m_flTfHuntUntil && IsHuntable( held );
	if( useHeld )
		list[n++] = held;				// Q4: the chosen enemy is kept for 15 s
	else
		n = HuntEnemies( list, tf_npc_mission::kHuntCandidates );
	if( n == 0 )
		return -1;

	tf_npc_mission::HuntCandidate cands[tf_npc_mission::kHuntCandidates];
	int toNodes[tf_npc_mission::kHuntCandidates];
	Path *path = new Path();
	for( int i = 0; i < n; i++ )
	{
		toNodes[i] = tf_nav_world::NearestReachableNode( list[i]->GetAbsOrigin(), m_ability, edict() );
		cands[i].entIndex = list[i]->entindex();
		cands[i].pathCost = 0.0f;
		cands[i].reachable = false;
		cands[i].inArea = true;				// the list is already limited to the area with Defend
		if( toNodes[i] < 0 )
			continue;
		const SearchResult r = tf_nav_world::FindPath( from, toNodes[i], m_ability, &m_navBlacklist, gpGlobals->time, *path, useBreak ? &bcost : nullptr );
		if( r == SearchResult::Busy )
		{
			delete path;
			return 0;
		}
		if( r == SearchResult::Found )
		{
			cands[i].reachable = true;
			cands[i].pathCost = path->cost;
		}
	}
	delete path;

	const int pick = tf_npc_mission::ChooseHuntTarget( cands, n, Defends());
	if( pick < 0 )
		return -1;
	int goal = tf_npc_mission::BlurNode( g, toNodes[pick], m_ability, tf_npc_mission::kBlurRadius, RANDOM_FLOAT( 0.0f, 0.9999f ));	// Q3: the position is blurred
	if( goal >= 0 && Defends())
		goal = tf_npc_mission::ClampGoal( g, tf_nav_world::FromVector( m_vecTfAnchor ), DefendRadius(), goal, m_ability );
	if( goal < 0 )
		return -1;

	if( !useHeld )
	{
		m_hTfHuntTarget = list[pick];
		m_flTfHuntUntil = gpGlobals->time + tf_npc_mission::kHuntHold;
	}
	m_vecMoveGoal = tf_nav_world::ToVector( g.At( goal ).floor );
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC hunt idx=%d target=%d%s cost=%.0f from=%d node=%d goal=%d dist=%.0f\n", entindex(), list[pick]->entindex(), useHeld ? " (held)" : "", cands[pick].pathCost,
			from, toNodes[pick], goal, ( list[pick]->GetAbsOrigin() - GetAbsOrigin()).Length());
	return 1;
}

tf_npc_mission::IdleGoal CNpcHuman::EvalIdleGoal( float *sinceOut )
{
	tf_npc_mission::Inputs in = {};
	in.mask = m_iTfMission;
	in.sinceContact = SinceContact();
	in.huntAfter = HuntAfter();
	if(( m_iTfMission & tf_npc_mission::kHunt ) && tf_nav_world::Loaded() && gpGlobals->time >= m_flTfHuntNone && Spec() && HasAmmoLeft() && tf_npc_spawner::AttackEnabled())
	{
		CBaseEntity *list[1];
		in.huntTargetAvailable = HuntEnemies( list, 1 ) > 0;
		in.huntTargetInArea = in.huntTargetAvailable;		// with Defend the list is already limited to the area
	}
	if( sinceOut )
		*sinceOut = in.sinceContact;
	return tf_npc_mission::ChooseIdleGoal( in );
}

Schedule_t *CNpcHuman::IdleSchedule( void )
{
	float since = 0.0f;
	const tf_npc_mission::IdleGoal goal = EvalIdleGoal( &since );
	m_iTfIdleGoal = (int)goal;
	if( tf_npc_spawner::DebugLevel() >= 1 && (int)goal != m_iTfLoggedGoal )
	{
		char text[64];
		tf_npc_mission::Format( m_iTfMission, text, sizeof( text ));
		ALERT( at_console, "TFNPC mission idx=%d mission=%s goal=%s since=%.1f\n", entindex(), text, tf_npc_mission::IdleGoalName( goal ), since );
	}
	m_iTfLoggedGoal = (int)goal;
	switch( goal )
	{
	case tf_npc_mission::IdleGoal::Hunt: return GetScheduleOfType( SCHED_TF_HUNT );
	case tf_npc_mission::IdleGoal::Wander: return GetScheduleOfType( SCHED_TF_WANDER );
	case tf_npc_mission::IdleGoal::Guard:
		if( DistToAnchor() > 96.0f )
		{
			m_iTfIdleGoal = 5;
			return GetScheduleOfType( SCHED_TF_RETURN );		// a guard that was moved or pushed goes back to its post
		}
		return GetScheduleOfType( SCHED_TF_GUARD );
	default: return GetScheduleOfType( SCHED_TF_PATROL );
	}
}

void CNpcHuman::ApplyMission( tf_npc_mission::MissionMask m )
{
	SetMission( m );
	TraceResult tr;
	const Vector o = GetAbsOrigin();
	UTIL_TraceLine( o + Vector( 0, 0, 8 ), o - Vector( 0, 0, 300 ), ignore_monsters, edict(), &tr );
	SetAnchor( tr.fStartSolid ? o : tr.vecEndPos );
	NoteContact();
	m_hTfHuntTarget = nullptr;
	m_flTfHuntUntil = 0.0f;
	m_flTfHuntNone = 0.0f;
	m_iTfLoggedGoal = -1;
	m_bTfInvestigate = 0;
	m_navFollower.Clear();
	Stop();
	ClearSchedule();
	char text[64];
	tf_npc_mission::Format( m, text, sizeof( text ));
	ALERT( at_console, "TFNPC mission set idx=%d mission=%s anchor=%.0f %.0f %.0f r=%.0f hunt_after=%.0f\n", entindex(), text, m_vecTfAnchor.x, m_vecTfAnchor.y, m_vecTfAnchor.z, m_flTfDefendRadius, m_flTfHuntAfter );
}

void CNpcHuman::DrawMission( void )
{
#ifdef TF_DEV_TESTS
	if( !tf_npc_spawner::ShowMission() || gpGlobals->time < m_flTfDrawNext || pev->deadflag != DEAD_NO )
		return;
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ) || !( host->v.flags & FL_CLIENT ))
		return;
	m_flTfDrawNext = gpGlobals->time + 1.0f;
	auto beam = [&]( const Vector &a, const Vector &b, int r, int gr, int bl, int width )
	{
		MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, nullptr, host );
			WRITE_BYTE( TE_BEAMPOINTS );
			WRITE_COORD( a.x ); WRITE_COORD( a.y ); WRITE_COORD( a.z );
			WRITE_COORD( b.x ); WRITE_COORD( b.y ); WRITE_COORD( b.z );
			WRITE_SHORT( g_sModelIndexLaser );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 10 );
			WRITE_BYTE( 12 );
			WRITE_BYTE( width );
			WRITE_BYTE( 0 );
			WRITE_BYTE( r ); WRITE_BYTE( gr ); WRITE_BYTE( bl );
			WRITE_BYTE( 200 );
			WRITE_BYTE( 10 );
		MESSAGE_END();
	};
	if( Defends())
	{
		const float radii[2] = { DefendRadius(), tf_npc_mission::LeashRadius( m_iTfMission, DefendRadius()) };
		for( int ring = 0; ring < 2; ring++ )
		{
			const int segs = 16;
			for( int i = 0; i < segs; i++ )
			{
				const float a0 = 6.2831853f * (float)i / (float)segs, a1 = 6.2831853f * (float)( i + 1 ) / (float)segs;
				const Vector p0 = m_vecTfAnchor + Vector( cosf( a0 ) * radii[ring], sinf( a0 ) * radii[ring], 8.0f );
				const Vector p1 = m_vecTfAnchor + Vector( cosf( a1 ) * radii[ring], sinf( a1 ) * radii[ring], 8.0f );
				if( ring == 0 ) beam( p0, p1, 60, 255, 60, 8 );
				else beam( p0, p1, 255, 140, 0, 4 );
			}
		}
	}
	CBaseEntity *target = m_hTfHuntTarget;
	if( target && gpGlobals->time < m_flTfHuntUntil && ( m_iTfMission & tf_npc_mission::kHunt ) && m_iTfIdleGoal == (int)tf_npc_mission::IdleGoal::Hunt )
		beam( GetAbsOrigin(), target->GetAbsOrigin(), 255, 255, 0, 6 );
#endif
}

//=========================================================
// Obstacles (P14g): the rules are pure (tf_npc_break); this is the engine side
//=========================================================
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

void CNpcHuman::MakeBreakContext( tf_npc_break_server::Context &c ) const
{
	c.pos = FeetPos();
	c.defends = Defends();
	c.anchor = tf_nav_world::FromVector( m_vecTfAnchor );
	c.leash = tf_npc_mission::LeashRadius( m_iTfMission, DefendRadius());
	c.dps = WeaponDps();
	c.runSpeed = WantedSpeed( true );
	c.maxHealth = tf_npc_spawner::BreakMaxHealth();
	c.allowBreak = tf_npc_spawner::BreakEnabled() && Spec() != nullptr && HasAmmoLeft() && tf_npc_spawner::AttackEnabled();
	c.allyCount = 0;
	if( !c.allowBreak )
		return;
	for( int i = 1; i < gpGlobals->maxEntities && c.allyCount < tf_npc_break_server::kMaxAllies; i++ )
	{
		edict_t *ed = INDEXENT( i );
		if( FNullEnt( ed ) || ed->free || !( ed->v.flags & FL_MONSTER ) || ed == const_cast<CNpcHuman *>( this )->edict())
			continue;
		CBaseEntity *e = CBaseEntity::Instance( ed );
		CNpcBase *npc = e ? dynamic_cast<CNpcBase *>( e ) : nullptr;
		if( !npc || !npc->IsAlive() || !tf_npc_team::SameTeam( m_iTfTeam, npc->Team()))
			continue;
		c.allies[c.allyCount++] = tf_nav_world::FromVector( Vector( npc->GetAbsOrigin().x, npc->GetAbsOrigin().y, npc->GetAbsOrigin().z + npc->pev->mins.z ));
	}
}

tf_npc_break::GoalKind CNpcHuman::GoalKindNow( void ) const
{
	if( m_pSchedule == &slTfHunt[0] ) return tf_npc_break::GoalKind::Hunt;
	if( m_pSchedule == &slTfSearch[0] ) return tf_npc_break::GoalKind::Search;
	if( m_pSchedule == &slTfInvestigate[0] ) return tf_npc_break::GoalKind::Investigate;
	if( m_pSchedule == &slTfReturn[0] ) return tf_npc_break::GoalKind::Return;
	if( m_pSchedule == &slTfPatrol[0] ) return tf_npc_break::GoalKind::Patrol;
	if( m_pSchedule == &slTfWander[0] ) return tf_npc_break::GoalKind::Wander;
	return tf_npc_break::GoalKind::Chase;
}

// The clear search (the breakable links closed), and when a breakable is known the break search (its links open, the time to break them added as
// walking distance); tf_npc_break::Decide chooses (Q2, Q3, Q9). The roll is kept per (breakable, goal) for 30 s.
SearchResult CNpcHuman::PlanPath( int from, int to, Path &out )
{
	SearchResult rc = tf_nav_world::FindPath( from, to, m_ability, &m_navBlacklist, gpGlobals->time, out );
	if( rc == SearchResult::Busy || !tf_npc_spawner::BreakEnabled() || tf_nav_world::Blockers().Count() == 0 )
		return rc;
	tf_npc_break_server::Context ctx;
	MakeBreakContext( ctx );
	if( !ctx.allowBreak )
		return rc;
	const tf_npc_break_server::NpcLinkCost cost( ctx );
	Path *bp = new Path();
	const SearchResult rb = tf_nav_world::FindPath( from, to, m_ability, &m_navBlacklist, gpGlobals->time, *bp, &cost );
	Blocker bl = { -1, 0 };
	int bf = -1, bt = -1;
	tf_npc_break::SearchOutcome co = { rc == SearchResult::Found, out.cost, false };
	tf_npc_break::SearchOutcome bo = { rb == SearchResult::Found, bp->cost, false };
	bo.usesBreakable = bo.found && tf_npc_break_server::FirstBreakable( *bp, bl, bf, bt );
	bool memo = false, memoBroke = false;
	float roll = 0.0f;
	const bool needRoll = tf_npc_break::NeedsRoll( co, bo );
	const int key = bl.entIndex + bl.serial * 4096;
	if( needRoll )
	{
		if( m_tfRollMemo.Lookup( key, to, gpGlobals->time, memoBroke ))
		{
			memo = true;
			roll = memoBroke ? -1.0f : 101.0f;
		}
		else
			roll = RANDOM_FLOAT( 0.0f, 99.999f );
	}
	const tf_npc_break::Choice ch = tf_npc_break::Decide( co, bo, GoalKindNow(), roll, tf_npc_spawner::BreakChance());
	if( needRoll && !memo )
	{
		m_tfRollMemo.Store( key, to, gpGlobals->time, ch == tf_npc_break::Choice::Break );
		tf_npc_break_server::NoteDecision( ch == tf_npc_break::Choice::Break );
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC break idx=%d roll obstacle=%d clearcost=%.0f breakcost=%.0f chance=%.0f roll=%.1f result=%s\n", entindex(), bl.entIndex, co.cost, bo.cost,
				tf_npc_spawner::BreakChance(), roll, ch == tf_npc_break::Choice::Break ? "break" : "detour" );
	}
	if( ch == tf_npc_break::Choice::Break )
	{
		out = *bp;
		rc = SearchResult::Found;
		m_iTfBreakShortcut = co.found ? 1 : 0;
	}
	else if( ch == tf_npc_break::Choice::NoPath )
	{
		out.count = 0;
		rc = SearchResult::NoPath;
	}
	delete bp;
	return rc;
}

void CNpcHuman::HandleObstacle( const Steer &steer )
{
	const Blocker b = steer.obstacle;
	CBaseEntity *e = tf_npc_break_server::Resolve( b );
	if( !e || tf_npc_break_server::Gone( b ))
	{
		tf_nav_world::OpenBreakable( b );		// broken already: the link is open for everyone, the walk goes on
		return;
	}
	tf_npc_break_server::Context ctx;
	MakeBreakContext( ctx );
	if( tf_npc_break_server::MayBreak( ctx, e ) && StartBreak( e, steer.blockedFrom, steer.blockedTo ))
		return;
	m_navBlacklist.Add( steer.blockedFrom, steer.blockedTo, gpGlobals->time + tf_npc_break::kAvoidSeconds );		// not for this NPC now (explosive, area, no ammunition)
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC break idx=%d obstacle=%d result=avoided link=%d->%d\n", entindex(), b.entIndex, steer.blockedFrom, steer.blockedTo );
	if( !Replan())
	{
		m_navFollower.Clear();
		Stop();
		TaskFail();
	}
}

void CNpcHuman::CheckBreakAhead( void )
{
	int nodes[6];
	const int n = m_navFollower.RemainingWindow( nodes, 6 );
	const tf_nav::Graph &g = tf_nav_world::Graph();
	Blocker b = { -1, 0 };
	int from = -1, to = -1;
	for( int i = 0; i + 1 < n && from < 0; i++ )
	{
		if( !g.Valid( nodes[i] ))
			continue;
		const Node &nd = g.At( nodes[i] );
		for( int s = 0; s < nd.linkCount; s++ )
			if( nd.links[s].to == nodes[i + 1] && tf_nav_world::Blockers().Get( nodes[i], s, b ))
			{
				from = nodes[i];
				to = nodes[i + 1];
				break;
			}
	}
	if( from < 0 )
		return;
	CBaseEntity *e = tf_npc_break_server::Resolve( b );
	if( !e || tf_npc_break_server::Gone( b ))
		return;
	tf_npc_break_server::Context ctx;
	MakeBreakContext( ctx );
	if( !tf_npc_break_server::MayBreak( ctx, e ))
		return;
	const Vector centre = ( e->pev->absmin + e->pev->absmax ) * 0.5f;
	const Vector half = ( e->pev->absmax - e->pev->absmin ) * 0.5f;
	const Vector d = centre - GetAbsOrigin();
	const Vector out( fmaxf( fabsf( d.x ) - half.x, 0.0f ), fmaxf( fabsf( d.y ) - half.y, 0.0f ), fmaxf( fabsf( d.z ) - half.z, 0.0f ));
	if( out.Length() > tf_npc_break::kReachBreakDist )
		return;
	Vector aim;
	if( !PickAimPoint( e, aim ))
		return;
	StartBreak( e, from, to );
}

bool CNpcHuman::StartBreak( CBaseEntity *e, int from, int to )
{
	if( !e )
		return false;
	const Blocker b = tf_npc_break_server::BlockerOf( e );
	if( b.entIndex != m_tfBreakBlocker.entIndex || b.serial != m_tfBreakBlocker.serial )
		m_flTfBreakStarted = 0.0f;
	m_hTfBreakTarget = e;
	m_tfBreakBlocker = b;
	m_iTfBreakFrom = from;
	m_iTfBreakTo = to;
	m_flTfBreakWant = gpGlobals->time + 10.0f;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC break idx=%d obstacle=%d class=%s health=%.0f reason=%s result=start dist=%.0f\n", entindex(), b.entIndex, STRING( e->pev->classname ), e->pev->health,
			m_iTfBreakShortcut ? "shortcut" : "onlyway", ( e->Center() - GetAbsOrigin()).Length());
	m_navFollower.Clear();
	Stop();
	ChangeSchedule( GetScheduleOfType( SCHED_TF_BREAK ));
	return true;
}

void CNpcHuman::EndBreak( const char *result, bool avoid )
{
	if( tf_npc_spawner::DebugLevel() >= 1 )
	{
		CBaseEntity *t = m_hTfBreakTarget;
		ALERT( at_console, "TFNPC break idx=%d obstacle=%d reason=%s health=%.0f shots=%d result=%s\n", entindex(), m_tfBreakBlocker.entIndex, m_iTfBreakShortcut ? "shortcut" : "onlyway",
			t ? t->pev->health : 0.0f, m_iTfBreakShots, result );
	}
	if( avoid && m_iTfBreakFrom >= 0 )
		m_navBlacklist.Add( m_iTfBreakFrom, m_iTfBreakTo, gpGlobals->time + tf_npc_break::kAvoidSeconds );
	m_hTfBreakTarget = nullptr;
	m_flTfBreakStarted = 0.0f;
	m_flTfBreakWant = 0.0f;
	m_bTfBreakReloading = false;
}

bool CNpcHuman::BreakWanted( void )
{
	if( m_flTfBreakWant <= 0.0f )
		return false;					// nothing was started (or it ended)
	CBaseEntity *t = m_hTfBreakTarget;		// null as well when the broken entity was removed at once
	if( !t || tf_npc_break_server::Gone( m_tfBreakBlocker ))
	{
		EndBreak( "broken", false );
		return false;
	}
	if( gpGlobals->time > m_flTfBreakWant )
	{
		m_hTfBreakTarget = nullptr;
		m_flTfBreakStarted = 0.0f;
		m_flTfBreakWant = 0.0f;
		return false;
	}
	return true;
}

bool CNpcHuman::PickAimPoint( CBaseEntity *e, Vector &out ) const
{
	tf_nav::Vec3 pts[9];
	tf_npc_break::AimPoints( tf_nav::MakeVec3( e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z ), tf_nav::MakeVec3( e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z ), pts );
	const Vector src = GetAbsOrigin() + Vector( 0, 0, 26 );
	for( int i = 0; i < 9; i++ )
	{
		const Vector p( pts[i].x, pts[i].y, pts[i].z );
		TraceResult tr;
		UTIL_TraceLine( src, p, dont_ignore_monsters, const_cast<CNpcHuman *>( this )->edict(), &tr );
		if( tr.flFraction >= 1.0f || tr.pHit == e->edict())
		{
			out = p;
			return true;
		}
	}
	return false;
}
