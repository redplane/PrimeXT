/*
npc_base_ai.cpp - Tactical Force P14q: the shared schedules, tasks, missions, hearing and info line of every NPC type (moved from CNpcHuman, see npc_base.h)
The rules are pure (tf_npc_mission, tf_npc_break); this is the engine side. What depends on a weapon is a hook of the type.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_base.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_team.h"
#include "soundent.h"
#include "weapons.h"
#include "player.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

using namespace tf_nav;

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
		bits_COND_NEW_ENEMY | bits_COND_ENEMY_DEAD | bits_COND_CAN_RANGE_ATTACK1 | bits_COND_CAN_MELEE_ATTACK1 | bits_COND_NO_AMMO_LOADED | bits_COND_HEAVY_DAMAGE,		// P14r: a melee type stops at its attack distance (the gunman never sets the melee bit)
		0,
		"TfChase"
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

// P14q Idle: stand and turn to a new random direction every 3 to 6 s (TASK_TF_IDLE_LOOK completes after one direction, the schedule is chosen again)
static Task_t tlTfIdle[] =
{
	{ TASK_STOP_MOVING,		0 },
	{ TASK_SET_ACTIVITY,		(float)ACT_IDLE },
	{ TASK_TF_IDLE_LOOK,		0 },
};

static Schedule_t slTfIdle[] =
{
	{
		tlTfIdle,
		ARRAYSIZE( tlTfIdle ),
		bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE | bits_COND_NEW_ENEMY | bits_COND_SEE_ENEMY | bits_COND_HEAR_SOUND,
		bits_SOUND_COMBAT | bits_SOUND_DANGER,
		"TfIdle"
	},
};

// P14q Idle: the walk back to the idle spot (the same tasks as TfReturn); unlike TfReturn a new enemy or a heard shot interrupts it, so it charges what it sees on the way
static Schedule_t slTfIdleReturn[] =
{
	{
		tlTfReturn,
		ARRAYSIZE( tlTfReturn ),
		bits_COND_CAN_RANGE_ATTACK1 | bits_COND_HEAVY_DAMAGE | bits_COND_NEW_ENEMY | bits_COND_HEAR_SOUND,
		bits_SOUND_COMBAT | bits_SOUND_DANGER,
		"TfIdleReturn"
	},
};

DEFINE_CUSTOM_SCHEDULES( CNpcBase )
{
	slTfPatrol,
	slTfChase,
	slTfSearch,
	slTfInvestigate,
	slTfHunt,
	slTfWander,
	slTfGuard,
	slTfGuardTurn,
	slTfReturn,
	slTfBreak,
	slTfIdle,
	slTfIdleReturn,
};

IMPLEMENT_CUSTOM_SCHEDULES( CNpcBase, CBaseMonster );

//=========================================================
// Hooks: the defaults of a type with no gun and no attack
//=========================================================
AbilityMask CNpcBase::DefaultAbilities( void ) const { return kAbilityFootOnly; }
Schedule_t *CNpcBase::FlinchSchedule( void ) { return GetScheduleOfType( SCHED_SMALL_FLINCH ); }
Schedule_t *CNpcBase::IdleTopUpSchedule( void ) { return nullptr; }
float CNpcBase::WantedSpeed( bool run ) const { return run ? tf_npc::RunSpeed( 0.0f ) : tf_npc::WalkSpeed( 0.0f ); }
float CNpcBase::BreakDps( void ) const { return 0.0f; }
void CNpcBase::BreakFacePose( void ) {}
void CNpcBase::BreakAttackStart( void ) {}
void CNpcBase::BreakAttackStep( CBaseEntity *target, float now )
{
	EndBreak( "gaveup", true );		// a type with no way to hurt an obstacle gives up (MakeBreakContext allows no break for it either)
	TaskFail();
}
void CNpcBase::TypeThinkEarly( float dt ) {}
void CNpcBase::TypeThink( float dt )
{
	if( m_hEnemy != nullptr && HasConditions( bits_COND_SEE_ENEMY ))
	{
		m_flTfLastSeen = gpGlobals->time;
		NoteContact();		// P14f: an enemy in sight
	}
}
bool CNpcBase::FacesUnreachable( void ) const { return false; }
int CNpcBase::Faction( void ) const { return tf_npc_team::kFactionNone; }
const tf_npc_mission::NameTable &CNpcBase::MissionNames( void ) const { return tf_npc_mission::DefaultNames(); }
bool CNpcBase::ExecuteStyle( const tf_nav::Steer &s, float interval ) { return false; }
void CNpcBase::ChaseRefresh( void ) {}
float CNpcBase::BreakReach( void ) const { return tf_npc_break::kReachBreakDist; }
void CNpcBase::InfoGun( const char *&weapon, int &clip, int &reserve ) const
{
	weapon = "none";
	clip = -1;
	reserve = -1;
}

//=========================================================
// Schedules and tasks
//=========================================================
Schedule_t *CNpcBase::GetSchedule( void )
{
	if( m_MonsterState == MONSTERSTATE_DEAD || m_MonsterState == MONSTERSTATE_SCRIPT )
		return BaseClass::GetSchedule();

	if( HasConditions( bits_COND_NEW_ENEMY ))
	{
		m_bTfIdleHere = 0;		// P14q: after the next fight an Idle NPC tries to walk back to its spot again
		m_iTfReturnFails = 0;
	}

	if( HasConditions( bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE ) && gpGlobals->time >= m_flNextFlinch )
	{
		m_flNextFlinch = gpGlobals->time + 1.0f;	// a small flinch at most once per second
		Schedule_t *flinch = FlinchSchedule();
		if( flinch )
			return flinch;
	}

	// P14f: a Defend NPC beyond its leash walks back, unless it can hit an enemy from where it stands
	if( BeyondLeash() && !( m_MonsterState == MONSTERSTATE_COMBAT && HasConditions( bits_COND_SEE_ENEMY ) && CanHitFromHere()))
		return GetScheduleOfType( SCHED_TF_RETURN );

	// P14g: an obstacle on the way is shot, unless an enemy it can fire at comes first (Q7)
	if( BreakWanted())
	{
		if( HasConditions( bits_COND_SEE_ENEMY ) && CanHitFromHere())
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
		return CombatSchedule( m_hEnemy );

	// idle and alert: a heard combat sound or a hit from an unseen attacker is investigated; the type may top up (a half-empty magazine)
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
		if( m_bTfInvestigate && CanFight())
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
		Schedule_t *topUp = IdleTopUpSchedule();
		if( topUp )
			return topUp;
		if( m_MonsterState == MONSTERSTATE_ALERT )
			SetState( MONSTERSTATE_IDLE );
	}
	return IdleSchedule();
}

// P14q: no path to the enemy (or to the sound): an Idle NPC, and a type that cannot reach what it sees, faces it for 3 s instead of trying again at once
void CNpcBase::NoteChaseFailed( void )
{
	if(( m_iTfMission & tf_npc_mission::kIdle ) || FacesUnreachable())
	{
		m_flTfChaseBlockedUntil = gpGlobals->time + 3.0f;
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC chase idx=%d no path: facing it for 3 s\n", entindex());
	}
}

void CNpcBase::NoteSchedule( int Type )
{
	if( tf_npc_spawner::DebugLevel() >= 1 && Type >= SCHED_TF_PATROL && Type < LAST_TF_NPC_SCHEDULE && Type != m_iTfLoggedSched )
	{
		static const char *names[] = { "patrol", "chase", "engage", "reload", "search", "investigate", "hunt", "wander", "guard", "guard_turn", "return", "break", "idle", "idle_return" };
		CBaseEntity *pEnemy = m_hEnemy;
		ALERT( at_console, "TFNPC sched idx=%d %s state=%d enemy=%s dist=%.0f see=%d\n", entindex(), names[Type - SCHED_TF_PATROL], (int)m_MonsterState,
			pEnemy ? STRING( pEnemy->pev->classname ) : "none", pEnemy ? ( pEnemy->GetAbsOrigin() - GetAbsOrigin()).Length() : 0.0f, HasConditions( bits_COND_SEE_ENEMY ) ? 1 : 0 );
	}
	if( Type >= SCHED_TF_PATROL && Type < LAST_TF_NPC_SCHEDULE )
		m_iTfLoggedSched = Type;
}

Schedule_t *CNpcBase::GetScheduleOfType( int Type )
{
	NoteSchedule( Type );
	if( Type == SCHED_FAIL && ( m_iTfMission & tf_npc_mission::kIdle ) && !m_bTfIdleHere && ( m_pSchedule == &slTfIdleReturn[0] || m_pSchedule == &slTfReturn[0] ))
	{
		// P14q: the walk back to the idle spot failed (no path, a blocked link); the second failure in a row ends the tries: it idles where it stands
		if( ++m_iTfReturnFails >= 2 )
		{
			m_bTfIdleHere = 1;
			ALERT( at_console, "TFNPC idle idx=%d return failed: idling here dist=%.0f\n", entindex(), DistToAnchor());
		}
	}
	switch( Type )
	{
	case SCHED_TF_PATROL: return &slTfPatrol[0];
	case SCHED_TF_CHASE: return &slTfChase[0];
	case SCHED_TF_SEARCH: return &slTfSearch[0];
	case SCHED_TF_INVESTIGATE: return &slTfInvestigate[0];
	case SCHED_TF_HUNT: return &slTfHunt[0];
	case SCHED_TF_WANDER: return &slTfWander[0];
	case SCHED_TF_GUARD: return &slTfGuard[0];
	case SCHED_TF_GUARD_TURN: return &slTfGuardTurn[0];
	case SCHED_TF_RETURN: return &slTfReturn[0];
	case SCHED_TF_BREAK: return &slTfBreak[0];
	case SCHED_TF_IDLE: return &slTfIdle[0];
	case SCHED_TF_IDLE_RETURN: return &slTfIdleReturn[0];
	case SCHED_FAIL: return &slTfFail[0];
	default: return BaseClass::GetScheduleOfType( Type );
	}
}

void CNpcBase::StartTask( Task_t *pTask )
{
	switch( pTask->iTask )
	{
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
		BreakFacePose();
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
		BreakAttackStart();
		break;
	}
	case TASK_TF_LOOK_AROUND:
		m_flWaitFinished = gpGlobals->time + pTask->flData;
		m_flTfLookNext = gpGlobals->time;
		m_IdealActivity = ACT_IDLE;
		break;
	case TASK_TF_IDLE_LOOK:
	{
		// P14q: a new random direction (45 to 180 degrees to either side) held for 3 to 6 s; now and then the type's idle sound
		const float delay = tf_npc_mission::IdleLookDelay( RANDOM_FLOAT( 0.0f, 1.0f ));
		pev->ideal_yaw = tf_npc_mission::IdleLookYaw( GetAbsAngles().y, RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ));
		m_flTfIdleLookEnd = gpGlobals->time + delay;
		m_IdealActivity = ACT_IDLE;
		if( RANDOM_LONG( 0, 2 ) == 0 )
			IdleSound();
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC idlelook idx=%d yaw=%.0f next=%.1f\n", entindex(), pev->ideal_yaw, delay );
		break;
	}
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
					NoteChaseFailed();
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
		{
			NoteChaseFailed();
			TaskFail();
		}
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
		const int from = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() ) : -1;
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
		const int start = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() );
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

void CNpcBase::RunTask( Task_t *pTask )
{
	switch( pTask->iTask )
	{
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
		BreakAttackStep( t, now );
		break;
	}
	case TASK_TF_IDLE_LOOK:
		ChangeYaw( pev->yaw_speed );
		if( gpGlobals->time >= m_flTfIdleLookEnd )
			TaskComplete();
		break;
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
	// P14h / P14o: TASK_DIE sets DEAD_DEAD and clears the think when the death animation ends: the body is settled on the floor and the removal count starts here
	if( pTask->iTask == TASK_DIE && pev->deadflag == DEAD_DEAD && !m_bTfSettled )
		SettleCorpse( true, 0.0f );		// P14o: the body ends on the floor, standing or crouched, whatever the hull rested on
	if( pTask->iTask == TASK_DIE && pev->deadflag == DEAD_DEAD && m_iTfCorpse == 1 )
		ArmCorpseTimer( gpGlobals->time );
}

//=========================================================
// Hearing
//=========================================================
int CNpcBase::IgnoreConditions( void )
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

//=========================================================
// The think before the schedule: speed measure, the type's think, the hunt check, the mission drawing
//=========================================================
void CNpcBase::PrescheduleThink( void )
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
	TypeThinkEarly( dt );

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
	if( !HasConditions( bits_COND_SEE_ENEMY ))
		ClearConditions( bits_COND_CAN_RANGE_ATTACK1 | bits_COND_CAN_RANGE_ATTACK2 | bits_COND_CAN_MELEE_ATTACK1 );	// CheckAttacks only runs while the enemy is in sight

	TypeThink( dt );
	ChaseRefresh();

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

void CNpcBase::LogInfo( void )
{
	char abil[64];
	FormatAbilities( m_ability, abil, sizeof( abil ));
	const char *gunCode;
	int clip, reserve;
	InfoGun( gunCode, clip, reserve );
	const int node = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() ) : -1;
	static const char *states[] = { "none", "idle", "combat", "alert", "hunt", "prone", "script", "playdead", "dead" };
	const int st = (int)m_MonsterState;
	char missionText[64];
	tf_npc_mission::Format( m_iTfMission, MissionNames(), missionText, sizeof( missionText ));
	ALERT( at_console, "TFNPC info idx=%d type=%s weapon=%s ability=%s health=%g/%g team=%d dead=%d patrolling=%d node=%d goal=%d state=%s sched=%s clip=%d reserve=%d origin=%.0f %.0f %.0f mission=%s idlegoal=%s target=%d anchor=%.0f,%.0f,%.0f r=%.0f since=%.1f\n", entindex(), STRING( pev->classname ),
		gunCode, abil, pev->health, pev->max_health, m_iTfTeam, pev->deadflag != DEAD_NO ? 1 : 0, m_navFollower.Active() ? 1 : 0, node, m_navFollower.GoalNode(),
		( st >= 0 && st < 9 ) ? states[st] : "?", m_pSchedule ? m_pSchedule->pName : "none", clip, reserve, GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z,
		missionText, IdleGoalText(), HuntTargetIndex(), m_vecTfAnchor.x, m_vecTfAnchor.y, m_vecTfAnchor.z, m_flTfDefendRadius, SinceContact());
}

//=========================================================
// Mission (P14f): the rules are pure (tf_npc_mission); this is the engine side
//=========================================================
const char *CNpcBase::IdleGoalText( void ) const
{
	if( m_iTfIdleGoal < 0 )
		return "none";
	if( m_iTfIdleGoal == tf_npc_mission::kIdleGoalReturn )
		return "return";
	return tf_npc_mission::IdleGoalName( (tf_npc_mission::IdleGoal)m_iTfIdleGoal );
}

int CNpcBase::HuntTargetIndex( void ) const
{
	CBaseEntity *t = const_cast<EHANDLE &>( m_hTfHuntTarget );
	return ( t && gpGlobals->time < m_flTfHuntUntil ) ? t->entindex() : 0;
}

float CNpcBase::DistToAnchor( void ) const
{
	return ( GetAbsOrigin() - m_vecTfAnchor ).Make2D().Length();
}

bool CNpcBase::BeyondLeash( void ) const
{
	if( !Defends())
		return false;
	return !tf_npc_mission::InsideArea( tf_nav_world::FromVector( m_vecTfAnchor ), tf_npc_mission::LeashRadius( m_iTfMission, DefendRadius()), tf_nav_world::FromVector( FeetPos()));
}

bool CNpcBase::IsHuntable( CBaseEntity *e )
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

int CNpcBase::HuntEnemies( CBaseEntity **out, int max ) const
{
	if( max > tf_npc_mission::kHuntCandidates )
		max = tf_npc_mission::kHuntCandidates;
	float dist[tf_npc_mission::kHuntCandidates];
	int n = 0;
	CNpcBase *self = const_cast<CNpcBase *>( this );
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
int CNpcBase::TryPickHunt( void )
{
	if( !tf_nav_world::Loaded())
		return -1;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() );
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
		const SearchResult r = tf_nav_world::FindPath( from, toNodes[i], m_ability, &m_navBlacklist, gpGlobals->time, *path, useBreak ? &bcost : nullptr, tf_nav_danger::kNoDanger );		// P15cb.9: NPCs ignore the learned danger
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

tf_npc_mission::IdleGoal CNpcBase::EvalIdleGoal( float *sinceOut )
{
	tf_npc_mission::Inputs in = {};
	in.mask = m_iTfMission;
	in.sinceContact = SinceContact();
	in.huntAfter = HuntAfter();
	if(( m_iTfMission & tf_npc_mission::kHunt ) && tf_nav_world::Loaded() && gpGlobals->time >= m_flTfHuntNone && CanFight())
	{
		CBaseEntity *list[1];
		in.huntTargetAvailable = HuntEnemies( list, 1 ) > 0;
		in.huntTargetInArea = in.huntTargetAvailable;		// with Defend the list is already limited to the area
	}
	if( sinceOut )
		*sinceOut = in.sinceContact;
	return tf_npc_mission::ChooseIdleGoal( in );
}

Schedule_t *CNpcBase::IdleSchedule( void )
{
	float since = 0.0f;
	const tf_npc_mission::IdleGoal goal = EvalIdleGoal( &since );
	m_iTfIdleGoal = (int)goal;
	if( tf_npc_spawner::DebugLevel() >= 1 && (int)goal != m_iTfLoggedGoal )
	{
		char text[64];
		tf_npc_mission::Format( m_iTfMission, MissionNames(), text, sizeof( text ));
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
			m_iTfIdleGoal = tf_npc_mission::kIdleGoalReturn;
			return GetScheduleOfType( SCHED_TF_RETURN );		// a guard that was moved or pushed goes back to its post
		}
		return GetScheduleOfType( SCHED_TF_GUARD );
	case tf_npc_mission::IdleGoal::Idle:
		// P14q: stand at the spot (the anchor: the spawn point, or the Defend anchor) and look around; farther than 96 u it walks back first
		if( tf_npc_mission::IdleWantsReturn( DistToAnchor(), m_bTfIdleHere != 0 ))
		{
			m_iTfIdleGoal = tf_npc_mission::kIdleGoalReturn;
			return GetScheduleOfType( SCHED_TF_IDLE_RETURN );
		}
		if( DistToAnchor() <= tf_npc_mission::kIdleReturnDist )
			m_iTfReturnFails = 0;		// it is back at its spot
		return GetScheduleOfType( SCHED_TF_IDLE );
	default: return GetScheduleOfType( SCHED_TF_PATROL );
	}
}

void CNpcBase::ApplyMission( tf_npc_mission::MissionMask m )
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
	m_bTfIdleHere = 0;
	m_iTfReturnFails = 0;
	m_flTfChaseBlockedUntil = 0.0f;
	m_navFollower.Clear();
	Stop();
	ClearSchedule();
	char text[64];
	tf_npc_mission::Format( m, MissionNames(), text, sizeof( text ));
	ALERT( at_console, "TFNPC mission set idx=%d mission=%s anchor=%.0f %.0f %.0f r=%.0f hunt_after=%.0f\n", entindex(), text, m_vecTfAnchor.x, m_vecTfAnchor.y, m_vecTfAnchor.z, m_flTfDefendRadius, m_flTfHuntAfter );
}

void CNpcBase::DrawMission( void )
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

tf_npc_break::GoalKind CNpcBase::GoalKindNow( void ) const
{
	if( m_pSchedule == &slTfHunt[0] ) return tf_npc_break::GoalKind::Hunt;
	if( m_pSchedule == &slTfSearch[0] ) return tf_npc_break::GoalKind::Search;
	if( m_pSchedule == &slTfInvestigate[0] ) return tf_npc_break::GoalKind::Investigate;
	if( m_pSchedule == &slTfReturn[0] || m_pSchedule == &slTfIdleReturn[0] ) return tf_npc_break::GoalKind::Return;
	if( m_pSchedule == &slTfPatrol[0] ) return tf_npc_break::GoalKind::Patrol;
	if( m_pSchedule == &slTfWander[0] ) return tf_npc_break::GoalKind::Wander;
	return tf_npc_break::GoalKind::Chase;
}
