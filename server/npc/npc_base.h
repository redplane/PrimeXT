/*
npc_base.h - Tactical Force P14c / P14q: CNpcBase, the common base of every Tactical Force NPC (server)
A team (an integer, -1 = no team; P14d: the team decides who fights whom, see tf_npc_team) and a max-health property. The anti-wallhack never culls
an NPC: this class does not override TF_OcclusionClass (it stays 0, always sent; P14c Q12).
P14q: everything a non-gun NPC shares lives here, in one copy: the ability mask, the waypoint path following (BuildRoute, FRefreshRoute, Move, stuck
handling) and its grounding, the obstacle breaking plan (the shots at the obstacle are the type's: BreakAttackStep), the mission behaviour (idle goals,
hunt, leash, Idle), hearing, the shared schedules and tasks, the Idle mission, the player hit-group damage and the dead body on the floor. A type derives from it,
fills the hooks below (what it needs of a gun, a melee attack, a speed) and gets the rest. CNpcHuman (the gunman) is the first type.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "schedule.h"
#include "nav/tf_nav_world.h"
#include "npc/tf_npc_mission.h"
#include "npc/tf_npc_team.h"
#include "npc/tf_npc_types.h"
#include "npc/tf_npc_break.h"
#include "npc/tf_npc_break_server.h"
#include "npc/tf_npc_move.h"

constexpr int TF_NPC_NO_TEAM = tf_team::kNone;

// The schedules and tasks of the shared behaviour. SCHED_TF_ENGAGE / SCHED_TF_RELOAD and TASK_TF_AIM / FIRE_BURST / RELOAD belong to the gunman (CNpcHuman) but keep
// their place in the numbering (the values never changed since P14c). P14q appends SCHED_TF_IDLE and TASK_TF_IDLE_LOOK.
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
	SCHED_TF_IDLE,		// P14q: the Idle mission: stand, turn to a new random direction every 3 to 6 s
	SCHED_TF_IDLE_RETURN,	// P14q: the walk back to the idle spot; a new enemy or a heard shot interrupts it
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
	TASK_TF_SHOOT_OBSTACLE,		// P14g: attack it until it breaks (the type's BreakAttackStep: shots, reloads; gives up)
	TASK_TF_IDLE_LOOK,		// P14q: face a new random direction for 3 to 6 s
	LAST_TF_NPC_TASK
};

class CNpcBase : public CBaseMonster
{
	DECLARE_CLASS( CNpcBase, CBaseMonster );
	// P15cm.3b: the shared link-style execution reaches the follower, the route refill and the stuck handler (protected here)
	friend bool tf_npc_move::ExecuteStyle( tf_npc_move::Agent &a, const tf_nav::Steer &s, float interval );
public:
	int Team( void ) const { return m_iTfTeam; }			// -1 = no team
	void SetTeam( int team ) { m_iTfTeam = team < TF_NPC_NO_TEAM ? TF_NPC_NO_TEAM : team; m_bTfTeamSet = 1; }
	bool TeamWasSet( void ) const { return m_bTfTeamSet != 0; }		// a map keyvalue or the spawner chose it (-1 included): the type row default does not replace it
	float MaxHealth( void ) const { return pev->max_health; }
	void SetMaxHealth( float value );				// > 0; the current health never exceeds it
	void KeyValue( KeyValueData *pkvd ) override;			// "team", "max_health", "mission", "defend_radius", "hunt_after", "ability"; else CBaseMonster
	int IRelationship( CBaseEntity *pTarget ) override;		// P14d: tf_npc_team::Relationship for players and NPCs, the Half-Life table for the rest
	static int TeamOf( CBaseEntity *pEntity );			// the NPC team of an entity: an NPC's team, -1 for a player (P14d Q15: the one place a later player-team task changes)
	BOOL TF_MonsterAllowed( void ) override;				// the tf_npc server setting, not mp_allowmonsters (TakeHealth is capped at max_health by CBaseMonster)

	// P14q: the ability mask (what the waypoint paths may traverse); the default of a type is DefaultAbilities()
	tf_nav::AbilityMask Ability( void ) const { return m_ability; }
	bool HasAbility( tf_nav::Ability a ) const { return ( m_ability & (tf_nav::AbilityMask)a ) != 0; }
	void SetAbility( tf_nav::AbilityMask m ) { m_ability = m; }
	bool IsPatrolling( void ) const { return m_navFollower.Active(); }
	float TfFeetDepth( void ) const { return m_flTfFeetDepth; }		// P14r: -mins.z of the living hull, recorded at death
	Vector FeetPos( void ) const { return Vector( GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z + pev->mins.z ); }	// the origin height of the box bottom: every nav query takes this

	// P14f: the mission, a bit mask (tf_npc_mission: Hunt, Patrol, Defend, Idle) that decides the goal with no enemy and how far combat may take the NPC.
	// Set by a map keyvalue or the spawner, else the type row default (the TeamWasSet pattern). Unknown bits are kept and ignored by the rules.
	tf_npc_mission::MissionMask Mission( void ) const { return m_iTfMission; }
	void SetMission( tf_npc_mission::MissionMask m ) { m_iTfMission = m; m_bTfMissionSet = 1; }
	bool MissionWasSet( void ) const { return m_bTfMissionSet != 0; }
	float DefendRadius( void ) const { return m_flTfDefendRadius; }		// < 0 until Spawn takes the tf_npc_defend_radius setting
	void SetDefendRadius( float r ) { m_flTfDefendRadius = tf_npc_mission::ClampRadius( r ); }
	float HuntAfter( void ) const { return m_flTfHuntAfter; }			// < 0 until Spawn takes the tf_npc_hunt_after setting
	void SetHuntAfter( float s ) { m_flTfHuntAfter = tf_npc_mission::ClampHuntAfter( s ); }
	const Vector &Anchor( void ) const { return m_vecTfAnchor; }			// the floor point the defend area is centred on (the spawn point by default)
	void SetAnchor( const Vector &floorPoint ) { m_vecTfAnchor = floorPoint; m_bTfAnchorSet = 1; }
	bool AnchorWasSet( void ) const { return m_bTfAnchorSet != 0; }
	void NoteContact( void ) { m_flTfLastContact = gpGlobals->time; }		// an enemy seen, damage taken or dealt
	float SinceContact( void ) const { return gpGlobals->time - m_flTfLastContact; }
	float LastContact( void ) const { return m_flTfLastContact; }
	const char *IdleGoalText( void ) const;				// the last idle goal chosen: guard, wander, patrol, patrol_area, hunt, return
	int HuntTargetIndex( void ) const;				// entity index of the hunted enemy, 0 = none
	bool BeyondLeash( void ) const;					// Defend only: outside the area and its leash
	void ApplyMission( tf_npc_mission::MissionMask m );		// test command: a new mission, anchored where the NPC stands now, the contact timer restarted, the schedule dropped
	void DrawMission( void );					// test build: the defend area and the hunt line (to the host)
	void LogInfo( void );						// one tf_npc_info line

	// P14h: the corpse is removed tf_npc_corpse_time seconds after the death animation ends (tf_npc_corpse)
	void Killed( entvars_t *pevAttacker, int iGib ) override;
	void RunTask( Task_t *pTask ) override;
	void MonsterThink( void ) override;
	Activity GetDeathActivity( void ) override;		// P14o: a test build can force the death sequence (tf_npc_force_death)
	void CorpseThink( void );
	bool CorpseArmed( void ) const { return m_iTfCorpse == 2 && m_flTfCorpseRemoveAt > 0.0f; }

	// P14q: moved from CNpcHuman (the shared, non-gun behaviour)
	int Restore( CRestore &restore ) override;			// an old save (before P14q) keeps no ability mask here: DefaultAbilities()
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType ) override;	// P14c Q9: the player hit-group multipliers
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType ) override;
	BOOL BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget ) override;
	BOOL FRefreshRoute( void ) override;
	void Move( float flInterval ) override;
	Schedule_t *GetSchedule( void ) override;
	Schedule_t *GetScheduleOfType( int Type ) override;
	void StartTask( Task_t *pTask ) override;
	int IgnoreConditions( void ) override;				// a heard sound counts only when it is combat or danger
	void PrescheduleThink( void ) override;				// speed measure, the type's think, the hunt check, the mission drawing

	DECLARE_DATADESC();
	CUSTOM_SCHEDULES;

protected:
	// P14q hooks: what a type decides (the base default in brackets)
	virtual tf_nav::AbilityMask DefaultAbilities( void ) const;	// [kAbilityFootOnly]
	virtual bool CanFight( void ) const = 0;				// it may attack at all now (a gun with rounds left, and the tf_npc_attack setting)
	virtual bool CanHitFromHere( void ) = 0;				// an attack condition holds (range or melee) against the enemy in sight
	virtual Schedule_t *CombatSchedule( CBaseEntity *pEnemy ) = 0;	// the schedule while in the combat state with an enemy that is not dead
	virtual Schedule_t *FlinchSchedule( void );			// [SCHED_SMALL_FLINCH], at most once a second; nullptr = no flinch
	virtual Schedule_t *IdleTopUpSchedule( void );			// [nullptr] idle or alert, nothing to investigate: e.g. a reload
	virtual float WantedSpeed( bool run ) const;			// [tf_npc::RunSpeed( 0 ) / WalkSpeed( 0 )]
	virtual float BreakDps( void ) const;				// [0: it never breaks an obstacle] damage per second on an obstacle
	virtual void BreakFacePose( void );				// [nothing] TASK_TF_FACE_OBSTACLE started: the pose while it turns to the obstacle
	virtual void BreakAttackStart( void );				// [nothing] TASK_TF_SHOOT_OBSTACLE started (after the bookkeeping)
	virtual void BreakAttackStep( CBaseEntity *target, float now );	// [give up] the per-think attack, after the target-gone and give-up checks
	virtual void TypeThinkEarly( float dt );			// [nothing] PrescheduleThink, right after the speed measure (the gunman: aim pitch and legs)
	virtual void TypeThink( float dt );				// [note the enemy seen] PrescheduleThink, where the type's own timers run (the gunman: muzzle flash, accuracy, aim-in)
	virtual void InfoGun( const char *&weapon, int &clip, int &reserve ) const;	// ["none", -1, -1] the gun fields of the tf_npc_info line
	virtual bool FacesUnreachable( void ) const;			// [false] an enemy it cannot path to is faced, not chased, for 3 s (always with the Idle bit)
	// P14r hooks
	virtual int Faction( void ) const;				// [tf_npc_team::kFactionNone] NPCs of the same non-zero faction are allies whatever their teams
	virtual const tf_npc_mission::NameTable &MissionNames( void ) const;	// [tf_npc_mission::DefaultNames()] the names the keyvalue and tf_npc_info use
	virtual bool ExecuteStyle( const tf_nav::Steer &s, float interval );	// [false] Move: the type moves the NPC itself for this steer (jump, drop, swim); true = BaseClass::Move is skipped
	virtual float BreakReach( void ) const;				// [tf_npc_break::kReachBreakDist] how close to a breakable the NPC starts attacking it (a melee type walks up to it)
	virtual void ChaseRefresh( void );				// [nothing] PrescheduleThink: a chaser refreshes its route to a moving enemy
	virtual void OnBodyInTheWay( CBaseEntity *body, const tf_nav::Steer &s ) {}	// P15cm.3b [nothing] HandleStuck found a monster or player body on the blocked link (crowding, not a wall; nothing is learned): the type may act on it
	virtual const tf_nav::ILinkCost *PathLinkCost( void ) const { return nullptr; }	// P15cm.3 [nullptr] a per-type link view for the clear search (the hostage avoids kNodeNoHostage nodes); it must also close the links a breakable blocks
	int BoneScanCount( void );					// P14r: min( kCorpseBoneScan, the model's bone count )

	void ArmCorpseTimer( float animEndTime );
	void SettleCorpse( bool instant, float dt );	// P14o: lower (or raise) a dead body onto the floor under it; instant = the final settle at the end of the death animation
	float BodyRestClearance( void );			// P14o: lowest body point above the floor under its own position (0 = touching)

	// P14f mission
	bool GuardMode( void ) const { return ( m_iTfMission & tf_npc_mission::kAllKnown ) == 0; }
	bool Defends( void ) const { return ( m_iTfMission & tf_npc_mission::kDefend ) != 0; }
	bool ChaseBlocked( void ) const { return gpGlobals->time < m_flTfChaseBlockedUntil; }	// P14q: the last path to an enemy failed (Idle bit or FacesUnreachable): face it instead of chasing
	tf_npc_mission::IdleGoal EvalIdleGoal( float *sinceOut = nullptr );	// the pure rules on the current state (no side effects)
	Schedule_t *IdleSchedule( void );				// asks tf_npc_mission::ChooseIdleGoal and maps the goal to a schedule
	int HuntEnemies( CBaseEntity **out, int max ) const;		// living enemies nearest in a straight line (inside the area with Defend), nearest first
	bool IsHuntable( CBaseEntity *e );				// a living enemy (and, with Defend, inside the area and its leash)
	int TryPickHunt( void );					// 1 = goal set, 0 = search budget busy (retry), -1 = nothing to hunt
	float DistToAnchor( void ) const;
	void ClampedLkp( void );					// Defend: m_vecEnemyLKP pulled inside the area for a chase, search or investigate path
	void NoteChaseFailed( void );
	void NoteSchedule( int type );					// the TFNPC sched log line (debug 1) and the last schedule type

	// the navigation adapter and the obstacle pipeline (npc_base_nav.cpp)
	BOOL FillRouteFromFollower( int flags );
	void HandleStuck( const tf_nav::Steer &steer );
	void MakeBreakContext( tf_npc_break_server::Context &c ) const;
	tf_npc_break::GoalKind GoalKindNow( void ) const;			// from the schedule that asked for the path
	tf_nav::SearchResult PlanPath( int from, int to, tf_nav::Path &out );	// the clear search, the break search and tf_npc_break::Decide
	CBaseEntity *BodyInTheWay( const Vector &toward );
	virtual bool WideBodyScan( void ) const { return false; }	// P15cm.3b [false] a body beside a door frame the hull trace met first still counts as in the way (the hostage)
	CBaseEntity *BodyAhead( const Vector &centre, const Vector &dir );
	void FreeNavAroundBody( const char *why );			// P14r fix: this NPC died: the links learned blocked near it are forgotten, by the map and by every NPC
	int ForgetNavNodes( const int *nodes, int count ) { return m_navBlacklist.ForgetTouching( nodes, count ); }			// a monster or player body (alive, dying or dead) the current hull meets within 48 u toward the point (crowding, not a wall); null = none
	bool Replan( void );							// a new path to the goal of the follower; false = none (the task fails)
	void HandleObstacle( const tf_nav::Steer &steer );			// the follower stopped in front of a breakable link
	void CheckBreakAhead( void );						// a breakable link ahead within reach with a clear line: start attacking
	bool StartBreak( CBaseEntity *e, int from, int to );
	void EndBreak( const char *result, bool avoid );
	bool BreakWanted( void );
	bool PickAimPoint( CBaseEntity *e, Vector &out ) const;

	int m_iTfTeam = TF_NPC_NO_TEAM;
	int m_bTfTeamSet = 0;

	// P14q: moved from CNpcHuman (saved under the same names)
	tf_nav::AbilityMask m_ability = tf_nav::kAbilityFootOnly;
	float m_flNextFlinch = 0.0f;
	float m_flTfLastSeen = -100.0f;		// time the enemy was last in sight
	float m_flTfLastThink = 0.0f;
	float m_flTfSpeed = 0.0f;		// measured ground speed (u/s)
	float m_flTfLookNext = 0.0f;
	int m_bTfInvestigate = 0;
	Vector m_vecTfInvestigate;
	Vector m_vecTfLastOrigin;
	EHANDLE m_hTfHuntTarget;
	float m_flTfHuntUntil = 0.0f;		// the chosen enemy is kept until then
	float m_flTfHuntNone = 0.0f;		// no hunt before this time (nothing to hunt, or no path)
	float m_flTfHuntReplanAt = 0.0f;
	// not saved
	tf_nav::PathFollower m_navFollower;
	tf_nav::EdgeBlacklist m_navBlacklist;
	bool m_bRouteBusy = false;		// P15cm.6b: the last BuildRoute found no route only because this frame's search budget was spent (not "no route": ask again)
	int m_bTfNavFreed = 0;			// not saved: the links were freed again once the body lay flat
	float m_flTfAnimLog = 0.0f;		// the next TFNPC anim line (debug 3)
	int m_iTfLoggedSched = 0;		// the last TFNPC sched line
	int m_iTfIdleGoal = -1;			// tf_npc_mission::IdleGoal, kIdleGoalReturn = the walk back, -1 = none yet
	int m_iTfLoggedGoal = -1;
	int m_iTfHuntPending = 0;		// the pick waits for the search budget
	float m_flTfHuntPickStart = 0.0f;
	float m_flTfDrawNext = 0.0f;
	float m_flTfGroundLog = 0.0f;
	float m_flTfMissionCheck = 0.0f;	// the next check whether a patrol or wander walk should become a hunt
	int m_bTfIdleHere = 0;			// P14q: the walk back to the idle spot failed twice: idle where it stands until a new enemy
	int m_iTfReturnFails = 0;
	float m_flTfChaseBlockedUntil = 0.0f;
	float m_flTfIdleLookEnd = 0.0f;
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

	// P14f mission
	uint32_t m_iTfMission = tf_npc_mission::kPatrol;	// saved as a 32 bit integer
	int m_bTfMissionSet = 0;
	float m_flTfDefendRadius = -1.0f;
	float m_flTfHuntAfter = -1.0f;
	float m_flTfLastContact = 0.0f;
	Vector m_vecTfAnchor;
	int m_bTfAnchorSet = 0;

	// P14h corpse: 0 = alive or gibbed, 1 = dead, waiting for the end of the death animation (failsafe pending), 2 = decided (a removal time, or kept).
	// Plain states, because FIELD_TIME values are shifted on a load and so cannot hold a 0 or -1 marker.
	int m_iTfCorpse = 0;
	int m_bTfSettled = 0;			// P14o: the final settle ran
	float m_flTfFallSpeed = 0.0f;
	float m_flTfFeetDepth = 0.0f;		// P14r: -mins.z of the living hull at death (0 = feet origin, 36 / 18 = centred origin, standing / crouched); the settle puts the origin at floor + this
	float m_flTfLastDeadThink = 0.0f;
	float m_flTfCorpseFailsafeAt = 0.0f;	// FIELD_TIME, valid in state 1
	float m_flTfCorpseStart = 0.0f;	// FIELD_TIME, the end of the death animation (state 2)
	float m_flTfCorpseRemoveAt = 0.0f;	// FIELD_TIME, the removal time (state 2; 0 when the corpse is kept)
};
