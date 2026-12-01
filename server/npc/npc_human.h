/*
npc_human.h - Tactical Force P14c / P14d: CNpcHuman, a human NPC that walks the map along tf_nav waypoint paths and fights with its gun (server)
An ability bit mask (walk, run, jump, swim, ...) decides what it may traverse: every path it plans or follows passes that mask, nothing
else decides. It holds one weapon (shown with that weapon's p_ model) and drops it in a weaponbox when it dies. It never uses the Half-Life
node graph: BuildRoute and FRefreshRoute feed the standard monster movement from the P14b path.
P14d: it sees and hears enemies (players and NPCs of another team), chases along waypoints, stops to fire its one weapon with the weapon's
own damage and accuracy model (the sustained-fire rule included, on top of its own aim error), reloads from a reserve and searches for a
lost target. A grenade attack is an extension point (CheckRangeAttack2 returns FALSE).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "npc/npc_base.h"
#include "schedule.h"
#include "nav/tf_nav_world.h"
#include "npc/tf_npc_types.h"
#include "npc/tf_npc_anim_rate.h"
#include "npc/tf_npc_loadout.h"
#include "npc/tf_npc_weapon.h"
#include "weapons/tf_accuracy.h"
#include "npc/tf_npc_break.h"
#include "npc/tf_npc_break_server.h"

enum
{
	SCHED_TF_PATROL = LAST_COMMON_SCHEDULE + 1,
	SCHED_TF_CHASE,
	SCHED_TF_ENGAGE,
	SCHED_TF_RELOAD,
	SCHED_TF_SEARCH,
	SCHED_TF_INVESTIGATE,
	SCHED_TF_HUNT,		// P14f: run along the waypoints toward an enemy it has not seen (re-planned every 5 s)
	SCHED_TF_WANDER,	// P14f: short walks inside the defend area
	SCHED_TF_GUARD,		// P14f: stand at the anchor and look around
	SCHED_TF_GUARD_TURN,	// P14f: turn to the last position (a sound, an enemy it will not chase)
	SCHED_TF_RETURN,	// P14f: walk back to the anchor
	SCHED_TF_BREAK,		// P14g: stop, face a destroyable obstacle in the way and shoot it until it breaks
	LAST_TF_NPC_SCHEDULE
};

enum
{
	TASK_TF_PICK_PATROL_GOAL = LAST_COMMON_TASK + 1,
	TASK_TF_BUILD_PATH,
	TASK_TF_AIM,
	TASK_TF_FIRE_BURST,
	TASK_TF_RELOAD,
	TASK_TF_LOOK_AROUND,
	TASK_TF_FORGET_ENEMY,
	TASK_TF_PICK_INVESTIGATE_GOAL,
	TASK_TF_PICK_HUNT_GOAL,		// P14f: choose the enemy by path cost, blur its position, set the move goal
	TASK_TF_HUNT_MOVE,		// P14f: wait for the movement, but at most the re-plan time
	TASK_TF_PICK_WANDER_GOAL,
	TASK_TF_PICK_RETURN_GOAL,
	TASK_TF_FACE_OBSTACLE,		// P14g: turn to an aim point of the obstacle
	TASK_TF_SHOOT_OBSTACLE,		// P14g: fire at it until it breaks (reloads, gives up)
	LAST_TF_NPC_TASK
};

class CNpcHuman : public CNpcBase
{
	DECLARE_CLASS( CNpcHuman, CNpcBase );
public:
	float SmgChance( void ) const { return m_flTfSmgChance; }
	void SetSmgChance( float percent ) { m_flTfSmgChance = tf_npc::ClampChance( percent ); }
	tf_nav::AbilityMask Ability( void ) const { return m_ability; }
	bool HasAbility( tf_nav::Ability a ) const { return ( m_ability & (tf_nav::AbilityMask)a ) != 0; }
	void SetAbility( tf_nav::AbilityMask m ) { m_ability = m; }
	int TfWeaponId( void ) const { return m_iTfWeaponId; }
	void ForceWeapon( const tf_weapon_registry::WeaponEntry *entry ) { m_pForcedWeapon = entry; }	// before Spawn only
	bool IsPatrolling( void ) const { return m_navFollower.Active(); }

	// P14d Q7 / Q8: the aim error range (percent, 100 = straight at the target, 0 = up to 45 degrees off) and the reserve ammunition (-1 = unlimited).
	float MinAccuracy( void ) const { return m_flTfMinAccuracy; }
	float MaxAccuracy( void ) const { return m_flTfMaxAccuracy; }
	void SetAccuracyRange( float minPercent, float maxPercent );
	int ReserveAmmo( void ) const { return m_iTfReserve; }
	void SetReserveAmmo( int rounds ) { m_iTfReserve = rounds < tf_npc_weapon::kUnlimitedReserve ? 0 : rounds; }
	int Clip( void ) const { return m_iTfClip; }
	float CurrentAccuracy( void ) const;				// percent now (the aim-in time applied)

	void KeyValue( KeyValueData *pkvd ) override;			// "ability", "weapon" (code), "smg_chance", "min_accuracy", "max_accuracy", "reserve_ammo"; else CNpcBase
	void Spawn( void ) override;
	void Precache( void ) override;
	int Classify( void ) override { return CLASS_HUMAN_MILITARY; }
	void SetYawSpeed( void ) override { pev->yaw_speed = 150; }
	int IRelationship( CBaseEntity *pTarget ) override;		// no attack when out of ammunition or tf_npc_attack 0 (test build): the hostile ones become R_NO
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType ) override;
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType ) override;
	void Killed( entvars_t *pevAttacker, int iGib ) override;
	BOOL BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget ) override;
	BOOL FRefreshRoute( void ) override;
	void Move( float flInterval ) override;
	void MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval ) override;
	void SetActivity( Activity NewActivity ) override;		// the speed-matching playback rate on top of the base
	Schedule_t *GetSchedule( void ) override;
	Schedule_t *GetScheduleOfType( int Type ) override;
	void StartTask( Task_t *pTask ) override;
	void RunTask( Task_t *pTask ) override;
	void HandleAnimEvent( MonsterEvent_t *pEvent ) override;	// ignores the Half-Life grunt shoot events 4 / 5 / 6 and the muzzle flash 5001
	BOOL CheckRangeAttack1( float flDot, float flDist ) override;
	BOOL CheckRangeAttack2( float flDot, float flDist ) override;	// FALSE: the grenade extension point (a later task)
	void CheckAmmo( void ) override;				// bits_COND_NO_AMMO_LOADED when the magazine is empty
	int IgnoreConditions( void ) override;				// a heard sound counts only when it is combat or danger
	void PrescheduleThink( void ) override;				// accuracy recovery, aim-in time, reaction timers
	Vector GetGunPosition( void ) override;				// attachment 0 of the model

	void LogInfo( void );						// one tf_npc_info line

	// P14f mission
	const char *IdleGoalText( void ) const;				// the last idle goal chosen: guard, wander, patrol, patrol_area, hunt, return
	int HuntTargetIndex( void ) const;				// entity index of the hunted enemy, 0 = none
	bool BeyondLeash( void ) const;					// Defend only: outside the area and its leash
	Vector FeetPos( void ) const { return Vector( GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z + pev->mins.z ); }
	void TfLegsForCurrentSequence( void );					// P14n test aid (tf_npc_anim): the legs layer for the sequence the NPC plays now (standing aim or reload -> legs, else none)
	void ApplyMission( tf_npc_mission::MissionMask m );		// test command: a new mission, anchored where the NPC stands now, the contact timer restarted, the schedule dropped
	void DrawMission( void );					// test build: the defend area and the hunt line (to the host)

	DECLARE_DATADESC();
	CUSTOM_SCHEDULES;

protected:
	virtual const tf_npc::NpcType &Type( void ) const = 0;
	void TF_DropNpcWeapon( void );
	BOOL FillRouteFromFollower( int flags );
	void HandleStuck( const tf_nav::Steer &steer );

	// P14g obstacles (the rules are pure, tf_npc_break; the engine side is tf_npc_break_server)
	float WeaponDps( void ) const;						// damage per second of the current weapon on a still target
	void MakeBreakContext( tf_npc_break_server::Context &c ) const;
	tf_npc_break::GoalKind GoalKindNow( void ) const;			// from the schedule that asked for the path
	tf_nav::SearchResult PlanPath( int from, int to, tf_nav::Path &out );	// the clear search, the break search and tf_npc_break::Decide
	bool Replan( void );							// a new path to the goal of the follower; false = none (the task fails)
	void HandleObstacle( const tf_nav::Steer &steer );			// the follower stopped in front of a breakable link
	void CheckBreakAhead( void );						// a breakable link ahead within reach with a clear line: start shooting
	bool StartBreak( CBaseEntity *e, int from, int to );
	void EndBreak( const char *result, bool avoid );
	bool BreakWanted( void );
	bool PickAimPoint( CBaseEntity *e, Vector &out ) const;
	void TF_FireAt( const Vector &target, float accuracyOverride );	// one round at a point (accuracyOverride < 0 = CurrentAccuracy)
	float WantedSpeed( bool run ) const;
	float RateFor( bool run ) const;		// P14n: tf_npc::LocomotionRate on the type row (run floor, walk cap)

	// P14d combat
	const tf_npc_weapon::Spec *Spec( void ) const { return tf_npc_weapon::SpecFor( m_iTfWeaponId ); }
	const tf_npc_weapon::CombatStyle &Style( void ) const;
	tf_npc::WeaponPose Pose( void ) const;
	bool HasAmmoLeft( void ) const;					// a round in the magazine or in the reserve
	bool NeedsReload( void ) const;					// empty magazine with rounds in the reserve
	bool Crouched( void ) const { return m_bTfCrouched != 0; }
	void PlayPose( tf_npc::AnimAction action, Activity act, bool hold );	// the model sequence by name; hold = frozen on its first frame (the aiming pose)
	void UpdateAimPitch( void );					// P14n: the pitch blend and the head controller toward the enemy while aiming, firing or reloading (else centred)
	void ApplyFireLegs( tf_npc::AnimAction action );	// P14n: gaitsequence = the row's straight legs for a standing aim, fire or reload; 0 for every other action
	void TF_FireOnce( CBaseEntity *pEnemy );
	tf_accuracy::Movement TF_Movement( void ) const;
	tf_accuracy::State LoadAccuracy( void ) const;
	void StoreAccuracy( const tf_accuracy::State &s );
	void FinishReload( void );
	float EnemyDot( CBaseEntity *pEnemy ) const;

	// P14f mission
	bool GuardMode( void ) const { return ( m_iTfMission & tf_npc_mission::kKnown ) == 0; }
	bool Defends( void ) const { return ( m_iTfMission & tf_npc_mission::kDefend ) != 0; }
	tf_npc_mission::IdleGoal EvalIdleGoal( float *sinceOut = nullptr );	// the pure rules on the current state (no side effects)
	Schedule_t *IdleSchedule( void );				// asks tf_npc_mission::ChooseIdleGoal and maps the goal to a schedule
	int HuntEnemies( CBaseEntity **out, int max ) const;		// living enemies nearest in a straight line (inside the area with Defend), nearest first
	bool IsHuntable( CBaseEntity *e );				// a living enemy (and, with Defend, inside the area and its leash)
	int TryPickHunt( void );					// 1 = goal set, 0 = search budget busy (retry), -1 = nothing to hunt
	float DistToAnchor( void ) const;
	void ClampedLkp( void );					// Defend: m_vecEnemyLKP pulled inside the area for a chase, search or investigate path

	tf_nav::AbilityMask m_ability = tf_nav::kAbilityFootOnly;
	int m_iTfWeaponId = 0;
	int m_iTfClip = -1;			// rounds in the magazine; -1 = a full magazine (resolved when the weapon is known)
	int m_iTfHead = 0;
	float m_flTfSmgChance = 50.0f;
	float m_flNextFlinch = 0.0f;
	const tf_weapon_registry::WeaponEntry *m_pForcedWeapon = nullptr;	// not saved
	tf_nav::PathFollower m_navFollower;		// not saved
	tf_nav::EdgeBlacklist m_navBlacklist;		// not saved

	// P14d combat state (the accuracy state split into saved scalars)
	float m_flTfAccuracy = 1.0f;		// tf_accuracy::State
	int m_iTfShots = 0;
	float m_flTfAge = tf_accuracy::kAgeCap;
	float m_flTfSustained = 100.0f;
	float m_flTfMinAccuracy = -1.0f;	// < 0 until Spawn takes the type row default
	float m_flTfMaxAccuracy = -1.0f;
	int m_iTfReserve = -2;			// -1 unlimited; -2 until Spawn takes the type row default
	float m_flTfAimTime = 0.0f;		// Q16: seconds the enemy has been in view while the NPC stood still
	float m_flTfNextShot = 0.0f;
	float m_flTfReactionUntil = 0.0f;
	float m_flTfReloadDone = 0.0f;
	float m_flTfLastSeen = -100.0f;		// time the enemy was last in sight
	float m_flTfLastThink = 0.0f;
	float m_flTfSpeed = 0.0f;		// measured ground speed (u/s)
	float m_flTfLastShotTime = -100.0f;
	float m_flTfLookNext = 0.0f;
	int m_iTfBurstLeft = 0;
	int m_bTfCrouched = 0;
	float m_flTfLastPitchLog = 0.0f;					// P14n: debug only
	int m_bTfInvestigate = 0;
	Vector m_vecTfInvestigate;
	Vector m_vecTfLastOrigin;
	EHANDLE m_hTfAimEnemy;
	float m_flTfAnimLog = 0.0f;		// not saved: the next TFNPC anim line (debug 3)
	int m_iTfLoggedSched = 0;		// not saved: the last TFNPC sched line

	// P14f hunt state (the mission itself is in CNpcBase)
	EHANDLE m_hTfHuntTarget;
	float m_flTfHuntUntil = 0.0f;		// the chosen enemy is kept until then
	float m_flTfHuntNone = 0.0f;		// no hunt before this time (nothing to hunt, or no path)
	float m_flTfHuntReplanAt = 0.0f;
	int m_iTfIdleGoal = -1;			// not saved: tf_npc_mission::IdleGoal, 5 = return, -1 = none yet
	int m_iTfLoggedGoal = -1;		// not saved
	int m_iTfHuntPending = 0;		// not saved: the pick waits for the search budget
	float m_flTfHuntPickStart = 0.0f;	// not saved
	float m_flTfDrawNext = 0.0f;
	float m_flTfGroundLog = 0.0f;
	// P14g obstacle breaking (none of it is saved: a load re-plans, the breakable keeps its own state)
	EHANDLE m_hTfBreakTarget;
	tf_nav::Blocker m_tfBreakBlocker = { -1, 0 };
	int m_iTfBreakFrom = -1, m_iTfBreakTo = -1;
	float m_flTfBreakWant = 0.0f;		// the break is wanted until this time (a path that goes through the obstacle was planned or walked)
	tf_npc_break::GiveUp m_tfBreakGiveUp = {};
	float m_flTfBreakStarted = 0.0f;	// > 0 while a break is in progress (survives an enemy interruption)
	float m_flTfBreakLastRun = 0.0f;
	float m_flTfBreakNoAim = 0.0f;
	bool m_bTfBreakReloading = false;
	bool m_bTfBreakIntLogged = false;
	int m_iTfBreakShots = 0;
	int m_iTfBreakShortcut = 0;		// 1 = chosen by the roll (a detour existed), 0 = the only way
	tf_npc_break::RollMemo m_tfRollMemo;
	float m_flTfMissionCheck = 0.0f;	// not saved: the next check whether a patrol or wander walk should become a hunt		// not saved		// not saved
};
