/*
npc_hostage.h - Tactical Force P15cm.1 / P15cm.2 / P15cm.3: CNpcHostage, the hostage of a hostage rescue round (classname hostage_entity)
P15cm.1 is the shell: the model, 100 HP, damage from every kind (no team check), the death (the shared NPC corpse that settles on the floor), the rescue (a hostage that follows a
leader and enters a rescue zone is removed and counts for the round) and the put-back at every round start (tf_hostage_server).
P15cm.2 gives it the Counter-Strike behaviour: its characteristic (coward / neutral / brave, hidden), the voice, the yield to Special Force (turn, wave, a line), the fear of Rebels and of
a gun pointed at it, the blinded pose after a flashbang, the pain and death lines.
P15cm.3 gives it the Use call (15 m with a line of sight, the characteristic rolls, the 2 m rule, the 5 s lock), the gunfight reactions (a coward flees to cover and cowers, a following neutral
pauses), following the leader on the navigation (waypoints win, kNodeNoHostage nodes avoided), the doorway step-aside and the rescue with the leader's +1 frag. It never moves on its own.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "npc/npc_base.h"
#include "tf_hostage_rules.h"
#include "tf_hostage_memory.h"
#include "tf_hostage_control.h"
#include "tf_hostage_lost.h"
#include "tf_hostage_follow.h"

class CNpcHostage : public CNpcBase
{
	DECLARE_CLASS( CNpcHostage, CNpcBase );
public:
	void Spawn( void ) override;
	void Precache( void ) override;
	void KeyValue( KeyValueData *pkvd ) override;			// "trait" (coward / neutral / brave / random); "skin", "body" and "model" are the engine's own fields
	int Classify( void ) override { return CLASS_NONE; }		// nothing fights it by class
	int IRelationship( CBaseEntity *pTarget ) override { return R_NO; }	// it fights nobody
	BOOL TF_MonsterAllowed( void ) override { return TRUE; }	// a hostage is part of the map, whatever the tf_npc setting says
	void SetYawSpeed( void ) override { pev->yaw_speed = 120; }
	Schedule_t *GetSchedule( void ) override;			// stands still while alive
	Activity GetDeathActivity( void ) override;			// P15cq.2 (D2.9): picks the death role by hit group (DeathRoleFor); SetActivity then plays that sequence by name
	void SetActivity( Activity NewActivity ) override;
	void Killed( entvars_t *pevAttacker, int iGib ) override;	// every damage kills it the same; then the mode learns it
	void MonsterThink( void ) override;				// the rescue check every 0.1 s while it follows a leader; then the pose (found by sequence name)
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType ) override;	// P15cm.2 (H12, H13): every kind, every attacker; the pain line; a concussion blinds
	int ObjectCaps( void ) override;				// FCAP_IMPULSE_USE
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value ) override;	// P15cm.3: the short Use search (H15) reaches it: Call( player, false )
	int TF_OcclusionClass( void ) override;				// P15cm.3 (H24): following or paused: culled like a player (CullClass::Npc); otherwise always sent
	void MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval ) override;	// the walk and run speed of tf_speed whatever the model's own ground speed
	BOOL BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget ) override;	// a goal whose nearest waypoint is flagged kNodeNoHostage moves to the nearest allowed one
	Schedule_t *GetScheduleOfType( int Type ) override;		// a failed route (SCHED_FAIL while it was told to move) is noted: FollowStep then waits when the leader is far

	// P15cm.3: the call (H15 to H19). fromCrosshair = the 15 m crosshair trace found it; false = the short Use search did
	static CNpcHostage *UnderCrosshair( CBasePlayer *pl );		// the living hostage the player's crosshair hits within kCallRange, else null
	void Call( CBasePlayer *pl, bool fromCrosshair );		// builds the CallFacts, decides, applies the result and logs one TFHOSTAGE call line
	void StopFollowing( const char *why );				// "called-off", "leader-dead", "leader-left", "leader-team", "gunfight", "rescued", "round"
	bool Following( void ) const { return m_bFollowing != 0; }
	// P15cq.3 (H57, H75 to H77): who controls it (one pure state, tf_hostage_control), its hold spot and the event entry the other rules use
	tf_hostage_control::Control ControlNow( void ) const { return m_control.now; }
	const tf_hostage_control::ControlState &ControlRecord( void ) const { return m_control; }
	Vector HoldSpot( void ) const { return m_holdSpot; }
	void RaiseControl( tf_hostage_control::Event e, int leader = 0 );	// applies the event, logs one TFHOSTAGE control line when the state or the leader changed
	float NoRouteFor( float now ) const { return m_noRouteSince >= 0.0f ? now - m_noRouteSince : 0.0f; }	// P15cm.6b: how long it has had no route to its leader
	float LeaderDist( void );					// P15cm.6b: its feet to its leader's feet (0 with no leader)
	// P15ct.7 (H96 to H104): the strict follow. TrailLag = how far behind its place it is along its rescuer's trail (u, 0 when not following or ahead of its place); FileOrderNow = its place in the file (0 = first)
	float TrailLag( void ) const { return m_bFollowing && m_followLag > 0.0f ? m_followLag : 0.0f; }
	bool FollowSettled( void ) const { return m_bFollowing && m_followSettled != 0; }	// P15ct.10: it has been within 1.5 m of its place since it started (a hostage still walking up to the file does not set his pace)
	tf_hostage_follow::Mode FollowMode( void ) const { return m_followMode; }
	int FileOrderNow( void );
	double FollowKey( void ) const { return m_followKey; }
	bool StrictRescuer( void ) const;				// H97, H98: it follows its Special Force rescuer and the strict follow is on
	bool TryHandover( float now, const char *why );		// H104: the rescuer died, left or changed team: the nearest other living Special Force member within 10 m in sight takes it at once (true = handed over)
	bool RequestYield( CBaseEntity *from );				// P15cm.6b: a hostage that blocks this one asks it to step aside (the tie-break: tf_hostage_rules::YieldsTo)
	tf_hostage_control::Control ControlAtDeath( void ) const { return m_deathControl; }	// P15cq.4 (D4.1): the control state and the leader (entity index) at the moment it was killed, taken before any state change
	int LeaderAtDeath( void ) const { return m_deathLeader; }
	bool WasFollowing( void ) const { return m_bWasFollowing != 0; }	// P15cm.4 (H33): it died while it followed a leader (set in Killed, before the follow state is cleared)
	// P15cm.4 (H32): the Special Force players it refuses this round (rolled at the round start by tf_hostage_server::RoundStartRolls)
	void ClearRefused( void ) { m_nRefused = 0; m_backUntil = m_nextBack = 0.0f; m_backTries = 0; m_backSettled = false; m_backLastNear = 0.0f; }
	void AddRefused( const tf_hostage_memory::PlayerKey &k ) { if( m_nRefused < tf_hostage_memory::kMaxKillers ) m_refused[m_nRefused++] = k; }
	bool Refuses( const CBasePlayer *pl ) const;
	int RefusedCount( void ) const { return m_nRefused; }
	bool BackingAway( void ) const { return gpGlobals->time < m_backUntil; }
	bool PausedByFight( void ) const { return m_bPaused != 0; }
	bool Cowering( void ) const { return m_bCowering != 0; }
	static constexpr int kRouteSamples = 64;
	struct ZonePlan { int zone = -1, node = -1, n = 0; bool inside = true, anyNear = false, busy = false, ok = false; float len = -1.0f; Vector goal, point, pts[kRouteSamples]; };	// a hostage route to a zone: the zone, its goal node, the route as floor points every 2 m
	bool LockedFor( int callerIndex ) const { return callerIndex > 0 && callerIndex < 33 && gpGlobals->time < m_lockUntil[callerIndex]; }	// P15cm.6: the 5 s lock of a failed far call is running for this caller (a player sees the hostage ignore him)
	bool CoverPending( void ) const { return m_coverPhase == 1; }
	tf_hostage_rules::FollowMove CurrentMove( void ) const { return m_curMove; }
	Vector CoverGoal( void ) const { return m_coverGoal; }
	bool HasCoverGoal( void ) const { return m_bHasCover != 0; }

	// P15cm.2: what it is doing (Following, Cowering and Paused: P15cm.3)
	enum class State : unsigned char { Idle = 0, Yielding, Scared, Blinded, Following, Cowering, Paused };
	State GetState( void ) const { return m_state; }
	static const char *StateName( State s );
	int StateOf( void ) const { return (int)m_state; }

	void SetLeader( CBaseEntity *leader );				// a player called it (Follow), or a test sets it: it follows him
	CBaseEntity *Leader( void ) { return m_hLeader; }
	bool Rescued( void ) const { return m_bRescued != 0; }
	bool Dying( void ) const { return m_bDying != 0; }		// Killed ran: dead for the round count at once (pev->deadflag follows in a later frame)
	tf_hostage_rules::Trait TraitOf( void ) const { return m_trait; }

	DECLARE_DATADESC();

	// P15cm.3b (H42): a hostage ducks for a crouch link (the 36 u hull), jumps and drops like a person
	bool SetDucked( bool duck );					// the hull 36 u high; standing again only when the standing hull fits (false = it did not)
	bool Ducked( void ) const { return m_bDucked != 0; }
	void Move( float flInterval ) override;				// the route window is filled from the follower first (as CBaseNpcPlayer::Move)

protected:
	const tf_nav::ILinkCost *PathLinkCost( void ) const override;	// H23, H42: tf_hostage_server::HostageLinkCost: no kNodeNoHostage node, no breakable link, only the links a person takes
	tf_nav::AbilityMask DefaultAbilities( void ) const override { return tf_hostage_rules::kAbilityHostage; }	// H42: walk, run, crouch, jump, drop (never ladder or swim)
	bool ExecuteStyle( const tf_nav::Steer &s, float interval ) override;	// H42: tf_npc_move::ExecuteStyle (the zombie NPC's jump, drop, crouch and sliding walk), no swim
	void OnBodyInTheWay( CBaseEntity *body, const tf_nav::Steer &s ) override;
	bool WideBodyScan( void ) const override { return true; }		// H43: a body beside a door frame blocks it too	// H43: a body that is not its leader: slide past, re-route (the link avoided 5 s) or wait
	bool CanFight( void ) const override { return false; }
	bool CanHitFromHere( void ) override { return false; }
	Schedule_t *CombatSchedule( CBaseEntity *pEnemy ) override;	// never in combat: the idle stand
	void TypeThink( float dt ) override;				// every think: SenseTick, then the state
	float WantedSpeed( bool run ) const override;			// tf_speed: run kBaseMaxSpeed, walk kMinMaxSpeed

private:
	void Rescue( void );
	void SenseTick( float now );					// every living player: distance, line of sight (eye to eye), held kind, off-axis angle; the announcements and the aim timers
	void ApplyPose( float now );					// the sequence of the state, by name (re-asserted after the idle schedule)
	void PlayRole( tf_hostage_rules::Seq role, int variant = -1 );	// a present variant of the role (random unless variant >= 0)
	bool InRole( tf_hostage_rules::Seq role ) const;		// the current sequence is one of the role's
	void Gesture( tf_hostage_rules::Seq role );			// P15cq.2: yes / no / wave, once
	void KeepLeaderCrouch( void );				// P15cq.2 (H69, D2.8): it ducks while its leader ducks			// LookupSequence by name over the alternatives, resolved once at spawn; a miss logs TFHOSTAGE seq-missing once
	bool Say( tf_hostage_rules::Voice v, bool force = false );	// a random existing file of the group(s), CHAN_VOICE, gated by VoiceAllowed (force: the reply to a call); true = it played
	// P15cm.3
	void ServiceLeader( float now );				// the leader died, left or changed team: LeaderDied / LeaderLeft (a Special Force leader's hostage is Lost and stays, a Rebel's goes home)
	void ServiceHome( float now );					// P15cq.3 (H77): a Rebel-led hostage that is back within 3 m of its hold spot is Held again
	void ServiceGoHome( float now );				// P15cq.3: a going-home hostage walks to its hold spot, Held on arrival
	void ServiceFight( float now );					// the gunfight window: a coward flees to cover, a following neutral pauses, then resumes after 3 s of quiet (P15ct.7, H98: none while it follows its Special Force rescuer)
	// P15ct.7: the strict follow
	bool DoorwayStep( float now, CBaseEntity *l, const Vector &lf, const Vector &me );	// the leader walks into it from within 1 m: it steps 32 u aside (true = a side walk is running)
	void ServiceStrict( float now, CBaseEntity *l, const Vector &lf, const Vector &me );	// the strict follow of this think: stand, walk straight or along the trail, or the graph fallback
	void NoteTrail( float now, CBaseEntity *l, const Vector &lf );	// every think while it follows: the rescuer's position into the trail, his speed, the lag statistics
	bool StraightClear( const Vector &to, bool allowLeap = false );	// a straight walk to `to` the hull takes: nothing in the way, floor under the line (steps up to 18 u); allowLeap: `to` may lie up to 210 u below the edge it walks to (it steps off) or up to 46 u above a step it hops onto
	void ProbeStuck( const Vector &lf );				// P15ct.10 (debug level 1): what stands around a hostage whose ladder has reached its last rung
	bool TryRejoin( float now, int placeIdx, const Vector &me, const char *why );		// P15ct.10: the last rung of the stuck ladder: back to the nearest trail point further on that a straight walk (a leap included) reaches
	bool TrailLeap( const Vector &to );				// the trail goes down a ledge or up a step the walk cannot take: it steps off or hops onto it toward the landing point (the walk of a hostage stops at an edge)
	void DriveTrail( float now, float dt, float speed, int placeIdx, bool direct );	// walks along the trail (or straight to its place point) toward its place at `speed`
	void BeginFollowStats( float now );
	void EndFollowStats( const char *why );
	void TrailGait( void );						// the walk or run animation follows the pace
	void GraphMoveStrict( float now, CBaseEntity *l, const Vector &lf, const Vector &me, const Vector &goal, float speed );	// the graph fallback (today's route walk, goal = the rejoin point)
	void ServiceMove( float now );					// what to do about the leader: FollowStep, the doorway step-aside, the cover run
	void ServiceCues( float now );					// the voice cues: a rescue zone near, a grenade near
	void StartFlee( const Vector &fightPos );
	// P15cq.5 (H70 to H72, H76): a hostage whose Special Force leader died or left (Lost) acts by its trait
	void BeginLost( void );						// the plan of the trait: the cover candidates near the death spot, or the first random run
	void ServiceLost( float now );					// the coward's random runs and cower, the brave's and neutral's cover and hold
	int CanReturnFrom( int node, float now );			// 1 a hostage route leads from the waypoint back to its hold spot, 0 none, -1 the search budget is used
	bool PickRunGoal( float now );					// a coward: a random reachable node 8 to 20 m of path away (at most 8 tries per think)
	void SendHome( const char *why );				// a Rebel sent it home (near, seen, aim): the hiding and the plan end, GoingHome
	bool LostRunning( void ) const { return m_control.now == tf_hostage_control::Control::Lost && m_lostActive && m_lostPlan == tf_hostage_lost::LostPlan::RandomRuns && !m_bCowering; }
	bool LostSneaking( void ) const { return m_control.now == tf_hostage_control::Control::Lost && m_lostActive && m_lostPlan == tf_hostage_lost::LostPlan::CoverNearDeath && m_coverPhase == 2; }
	// P15cq.6 (H73, H74): a hostage that follows nobody runs to a rescue zone it sees; a gunfight near the run sends it to cover (brave, neutral) or scattering (coward)
	enum class ZrPhase : unsigned char { Off = 0, Run, CoverPick, CoverGo, CoverHold, Scatter };
	bool ZoneRunning( void ) const { return m_zrPhase != ZrPhase::Off && m_control.now == tf_hostage_control::Control::EscapingAlone; }
	bool ServiceZoneRun( float now );				// true = the zone run handled the movement of this think
	bool TryStartZoneRun( float now );				// P15ct.8 (H105 to H109): eligible (Held or Lost, cowering too, not following, not blinded), safe, a hostage route to a zone within its reach: starts (ZoneRunStart)
	bool PlanZoneRoute( const Vector &feet, float now, float maxStraight, ZonePlan &out );	// the shortest hostage route from feet to the goal of a zone within maxStraight (a straight line to its box); true = found (out.ok, out.len in u)
	bool RebelsWatch( const Vector *pts, int n, float radius, int maxTraces ) const;	// H107 (c), (d): a living Rebel (ghosts too) within radius of one of the points with a line of sight to it (more than maxTraces to make: true)
	float NearestRebelDist( Vector &pos ) const;			// H107 (b): the nearest living Rebel (ghosts too), feet to feet; 1e9 and pos unchanged with none
	void BuildRoute( const tf_nav::Path &p, const Vector &feet, ZonePlan &out );	// the hostage route as points every 2 m; out.len = its length
	bool RouteHeld( float now );					// H107 (c), (d) over the rest of the route and the zone goal (cached 0.5 s)
	void ZoneHold( const char *why, float len, float now );
	void DriveDirect( float now, const Vector &tgt );		// P15ct.8: the last stretch of a run to an approach node: a straight walk
	float m_zrDriveAt = 0.0f, m_zrDriveLog = -100.0f, m_zrWalkAt = 0.0f, m_zrWalkBest = 0.0f;
	bool m_zrWalkIn = false;						// the run reached its goal waypoint and walks on to the zone directly
	int m_zrBad[6] = {}, m_zrBadN = 0;				// goal nodes whose last stretch it walked in vain this round (not picked again)		// logs "zone-run ... hold why=" at most once per 10 s
	void EndZoneRun( const char *why, float retryIn );		// ZoneRunEnd: back to Held or Lost; no new run for retryIn seconds
	bool GatherScatter( float now );				// a coward: a few reachable nodes 5 to 10 m of path away (at most 8 tries per think); true = it has enough
	bool ZoneSneaking( void ) const { return ZoneRunning() && m_zrPhase == ZrPhase::CoverGo; }
	bool ZoneHolding( void ) const { return ZoneRunning() && m_zrPhase == ZrPhase::CoverHold; }
	bool LostHolding( void ) const { return m_control.now == tf_hostage_control::Control::Lost && m_lostActive && m_lostPlan == tf_hostage_lost::LostPlan::CoverNearDeath && m_coverPhase == 3; }
	void BuildCoverCandidates( const Vector &fightPos, const Vector &centre, float radius );	// the waypoints within radius of centre, hostage-allowed, out of sight of the fight, nearest to its feet first (StepCoverPick evaluates them)
	bool ServiceBodyYield( float now );				// P15cm.6b: stepping aside for a body that blocked it (the tie-break), then holding
	bool WaitForTurn( float now );					// P15cm.7d (H51): true = it waits for its turn at a narrow link (one hostage at a time, the others a short distance back)
	void EndTurn( void );						// P15cm.7d: its ticket (or its place in the queue) of the link is given back
	bool StartBodyYield( CBaseEntity *from, float now, const char *why );
	bool ResolveBlock( CBaseEntity *body, float now, float blockedFor );	// P15cm.6b: who steps aside (YieldsTo): this one, or the hostage that blocks it is asked to
	bool HopToward( const Vector &lf, float now );			// P15cm.6b: no route to the leader: a straight walk of up to 160 u toward him (nothing in the way, floor under it)
	bool ServiceBackAway( float now );				// P15cm.4 (H32): a refused Special Force player within 5 m: it walks 3 m away from him along the navigation (not to cover), at most every 2 s, never while it follows
	void StepCoverPick( float now );				// the cover spot: at most 4 path searches per think, over several thinks
	void MoveTo( tf_hostage_rules::FollowMove mv, const Vector &goal, bool follow = false );	// Stand: stop; Walk / Run: the route schedule to the goal (re-planned when it moved 5 m or every 10 s; follow: 1 m, and every 0.5 s while the walk ended short of it)
	bool FightNearNow( Vector &markPos, float window = tf_hostage_rules::kGunfightWindow ) const;
	void StartFollowing( CBasePlayer *leader, bool takeover );
	void ResetFollowState( CBaseEntity *leader, float now );		// P15ct.7: the trail, the file key and the statistics of a new follow
	void FaceTowards( const Vector &p );
	bool Blinded( void ) const { return gpGlobals->time < m_blindUntil; }
	bool MovingNow( void ) const;					// a route is being walked
	void ResolveSequences( void );
	tf_npc_move::Agent MoveAgent( void );				// what tf_npc_move needs of a hostage
	static bool DuckThunk( CNpcBase *npc, bool duck );
	static void LaunchThunk( CNpcBase *npc, const tf_nav::Steer &s, bool hop );
	void UpdateGaitRate( void );					// the playback rate of the walk or run sequence follows the speed of tf_speed (MoveExecute and ExecuteStyle)
	void NoteLink( const tf_nav::Steer &s );			// one TFHOSTAGE link line per crouch, jump or drop link entered
	bool SequenceGroupsPresent( const char *model );		// the engine loads <model>NN.mdl for a sequence group and stops the game when it is missing: refuse the model instead
	void SetState( State s );
	static void PrecacheVoices( void );
	EHANDLE m_hYieldTo;
	tf_hostage_rules::AimTimer m_aim[33];
	float m_lastSeenSay[33] = {};
	float m_lastVoice = -100.0f, m_blindUntil = 0.0f, m_yieldUntil = 0.0f, m_rebelScaredUntil = 0.0f, m_flinchUntil = 0.0f, m_nextSense = 0.0f;
	bool m_aimScared = false, m_waveDone = true;
	State m_state = State::Idle;
	int m_seqIdx[(int)tf_hostage_rules::Seq::Count] = {};
	int m_curRole = -1;
	int m_seqVar[(int)tf_hostage_rules::Seq::Count][8] = {};	// P15cq.2: every present sequence of a role (numbered variants)
	int m_seqVarN[(int)tf_hostage_rules::Seq::Count] = {};
	int m_cowerN = 0, m_gesture = -1, m_flinchRole = 0, m_deathRole = -1, m_bLeaderDuck = 0, m_modelVariant = 0;
	float m_gestureUntil = 0.0f;
	int m_devRole = -1;						// test build: DevHoldRole
	float m_devUntil = 0.0f;
	bool m_devLeaderFlag = false;
	int m_voiceCount = 0;
	char m_lastVoiceFile[64] = {};
	EHANDLE m_hLeader;
	tf_hostage_control::ControlState m_control;			// P15cq.3 (not saved: a hostage is created again at every round start, a load keeps it Held)
	EHANDLE m_hCtlLeader;						// the player the control state names (it outlives a stop of a Special Force leader, H59)
	Vector m_holdSpot;						// where the map placed it (D3.7)
	bool m_homeArmed = false;					// a Rebel-led hostage counts as home only after it has been farther than 3 m from its spot
	float m_nextHomeLog = 0.0f;
	int m_bFollowing = 0, m_bPaused = 0, m_bCowering = 0, m_bHasCover = 0;
	// P15ct.7 (not saved): the strict follow
	tf_hostage_follow::Trail m_trail;
	double m_followKey = 0.0;					// its place in the file: the order it started following (a hand-over keeps the old order)
	float m_followStart = 0.0f;
	int m_trailIdx = 0;
	tf_hostage_follow::Mode m_followMode = tf_hostage_follow::Mode::Stand;
	float m_followDt = 0.1f, m_followLag = 0.0f, m_leaderSpeed = 0.0f, m_followSpeed = 0.0f, m_lastFollowThink = 0.0f, m_trailMovedAt = -100.0f;
	Vector m_leaderPrev, m_progressPos;
	float m_progressAt = 0.0f, m_graphAheadUntil = 0.0f, m_nextShortcut = 0.0f, m_directVetoUntil = 0.0f, m_graphSince = -1.0f, m_linkHoldUntil = 0.0f, m_progressD = 0.0f, m_leaderMovedAt = -100.0f;
	int m_catchUp = 0, m_recoverLogged = 0, m_trailDuck = 0, m_trailRun = 0, m_followSettled = 0;
	int m_stuckRound = 0, m_rejoinIdx = -1, m_fsRejoin = 0;		// P15ct.10 (not saved): the rounds of the stuck ladder since it last made progress, the trail point it last rejoined at, the rejoins of this follow
	float m_rejoinBanUntil = 0.0f, m_forceTrailUntil = 0.0f;
	Vector m_graphGoalHold;
	float m_handoverUntil = 0.0f;
	int m_handoverFrom = 0;
	// the statistics of one follow (the TFHOSTAGE follow-stats line)
	tf_hostage_follow::LagStats m_fsLag;
	float m_fsStart = 0.0f, m_fsStandBehind = 0.0f, m_fsStandRun = 0.0f, m_fsStandRunMax = 0.0f, m_fsMode[4] = {};
	int m_fsStalls = 0, m_fsRecover[4] = {}, m_fsLeader = 0, m_fsOn = 0;
	// P15cq.5 (not saved): the Lost plan
	bool m_lostActive = false, m_lostGoalSet = false, m_lostCoverFound = false, m_lostSpotSet = false;
	tf_hostage_lost::LostPlan m_lostPlan = tf_hostage_lost::LostPlan::CoverNearDeath;
	Vector m_leaderDeathSpot, m_lostGoal;
	int m_lostRuns = 0;
	float m_lostPickStart = 0.0f, m_lostRunStart = 0.0f;
	// P15cq.6 (not saved): the zone run
	ZrPhase m_zrPhase = ZrPhase::Off;
	int m_zrZone = -1, m_zrCandN = 0, m_zrLastN = 0, m_zrCand[6] = {}, m_zrDeepNode = -1;
	Vector m_zrGoal, m_zrPoint, m_zrFight, m_zrScatterGoal, m_zrShooter, m_zrLast[6];
	bool m_zrInside = true, m_zrScatterSet = false, m_zrToward = false;
	// P15ct.8 (not saved): what it saw, and the route of the run
	float m_lastRebelSeen = -1000.0f, m_lastRebelSeenNear = -1000.0f, m_lastSfNear = -1000.0f, m_zrNextSearch = 0.0f, m_zrHoldLog = -1000.0f, m_zrWatchAt = -1000.0f, m_zrHoldStart = 0.0f;
	bool m_zrWatched = false;
	mutable int m_zrWatcher = 0;
	mutable float m_zrWatcherDist = 0.0f;			// the Rebel RebelsWatch found last (player index, his distance to the point), for the hold log
	ZonePlan m_zrPlan;							// the route found by the last search (cached 2 s while the hostage stays), and the route of the run
	Vector m_zrPlanFeet;
	int m_zrRouteAt = 0;
	const char *m_zrHoldWhy = "";					// the last reason it did not run (test aid and the log)
	float m_zrNextCheck = 0.0f, m_zrNoRoute = -1.0f, m_zrBestDist = 1e9f, m_zrBestAt = 0.0f, m_zrScatterStart = 0.0f, m_zrScatterRunStart = 0.0f, m_zrStart = 0.0f;
	float m_lockUntil[33] = {};					// per caller: the 5 s lock after a failed roll (H16)
	float m_nextTrack = 0.0f, m_lastPathFail = -100.0f, m_lastFightSeen = -100.0f, m_nextReplan = 0.0f, m_nextSideStep = 0.0f, m_sideUntil = 0.0f, m_moveSince = 0.0f, m_nextGrenadeCheck = 0.0f, m_noPathLogged = -100.0f;
	Vector m_fightPos, m_fleeFrom, m_coverGoal, m_moveGoal, m_sideGoal;
	float m_calmedAt = -100.0f;					// a coward called out of his hiding place: the fight marks made before this time no longer scare him
	tf_hostage_rules::FollowMove m_curMove = tf_hostage_rules::FollowMove::Stand, m_lastFollow = tf_hostage_rules::FollowMove::Stand;
	int m_coverPhase = 0;						// 0 none, 1 searching, 2 running to the spot (or cowering where it stands)
	float m_coverStart = 0.0f;
	bool m_nearZoneSaid = false, m_grenadeSaid = false;
	tf_hostage_rules::CoverCand m_cand[24];
	int m_candNode[24] = {};
	int m_candCount = 0, m_candCursor = 0, m_candEvaluated = 0;
	int m_bRescued = 0;
	int m_bWasFollowing = 0;
	tf_hostage_control::Control m_deathControl = tf_hostage_control::Control::Held;
	int m_deathLeader = 0;
	tf_hostage_memory::PlayerKey m_refused[tf_hostage_memory::kMaxKillers];
	int m_nRefused = 0;
	float m_backUntil = 0.0f, m_nextBack = 0.0f;
	int m_backTries = 0;					// P15cm.9: back-away walks of this episode
	bool m_backSettled = false;				// P15cm.9: it gave up (it stays where it is until the episode ends)
	float m_backLastNear = 0.0f;			// P15cm.9: the last time a refused player was within 5 m
	float m_noRouteSince = -1.0f, m_nextHop = 0.0f, m_bodyYieldUntil = 0.0f, m_bodyYieldStart = 0.0f;	// P15cm.6b (not saved)
	Vector m_bodyYieldGoal;
	int m_nBlockYields = 0, m_nHops = 0;
	float m_nextYieldLog = 0.0f;
	// P15cm.7d (H51): the crowd rule at a narrow link (not saved): the link it holds or waits for, since when, whether it is on the link yet
	enum class TurnState : unsigned char { None = 0, Waiting, Granted };
	TurnState m_turnState = TurnState::None;
	int m_turnFrom = -1, m_turnTo = -1, m_nTurnWaits = 0;
	bool m_turnOnLink = false, m_turnAnnounced = false;
	float m_turnSince = 0.0f, m_turnGrantedAt = 0.0f, m_turnGoalUntil = 0.0f;
	Vector m_turnGoal;
	Vector m_backGoal;
	int m_bDying = 0;
	// P15cm.3b (not saved: a load re-plans)
	int m_bDucked = 0, m_bAir = 0, m_bAirJump = 0, m_iLaunchNode = -1, m_iLaunches = 0, m_iLinkLogNode = -1, m_iBlockTo = -1;
	int m_nBlocked = 0, m_nWait = 0;
	float m_flMovingAt = 0.0f, m_flLastLaunch = 0.0f, m_blockStart = 0.0f, m_blockLast = -100.0f, m_blockWaitUntil = 0.0f;
	char m_lastCall[16] = {};					// the result name of the last call (tests)
	tf_hostage_rules::Trait m_trait = tf_hostage_rules::Trait::Neutral;
	char m_traitText[12] = {};					// the mapper's "trait" key as written, kept for the round records
	float m_flTfNextRescueCheck = 0.0f;
	const char *m_szModelInUse = "";				// the model Precache chose (not saved: a map load runs Spawn again)
#ifdef TF_DEV_TESTS
public:
	Vector DevFightPos( void ) const { return m_fleeFrom; }	// the fight position the cover was picked against
	const tf_nav::ILinkCost *DevLinkCost( void ) const { return PathLinkCost(); }
	const char *DevLastCall( void ) const { return m_lastCall; }
	void DevResetCall( void )		// a clean slate between the steps of a test: no leader, no hiding, no lock, no yield
	{
		StopFollowing( "test" );
		m_control = tf_hostage_control::ControlState();
		m_hCtlLeader = nullptr;
		m_homeArmed = false;
		m_lostActive = m_lostSpotSet = false;
		m_bFollowing = m_bPaused = m_bCowering = m_bHasCover = 0;
		m_coverPhase = 0;
		for( int i = 0; i < 33; i++ )
			m_lockUntil[i] = 0.0f;
		m_calmedAt = -100.0f;
		m_lastCall[0] = 0;
		m_yieldUntil = m_rebelScaredUntil = m_lastFightSeen = 0.0f;
		m_lastPathFail = -100.0f;
	}
	float DevLockLeft( int callerIndex ) const { return callerIndex > 0 && callerIndex < 33 && m_lockUntil[callerIndex] > gpGlobals->time ? m_lockUntil[callerIndex] - gpGlobals->time : 0.0f; }
	void DevSetTrait( tf_hostage_rules::Trait t ) { m_trait = t; }
	void DevBlind( float seconds ) { m_blindUntil = gpGlobals->time + seconds; }
	void DevRaise( tf_hostage_control::Event e, int leader = 0 ) { RaiseControl( e, leader ); }		// P15ct.5: the rescue-first stage puts a hostage into the escaping-alone state
	Vector DevBackGoal( void ) const { return m_backGoal; }
	int DevBackTries( void ) const { return m_backTries; }
	bool DevBackSettled( void ) const { return m_backSettled; }
	int DevVoiceCount( void ) const { return m_voiceCount; }
	const char *DevLastVoice( void ) const { return m_lastVoiceFile; }
	int DevSeqIndex( tf_hostage_rules::Seq r ) const { return m_seqIdx[(int)r]; }
	int DevCurrentRole( void ) const { return m_curRole; }
	int DevModelVariant( void ) const { return m_modelVariant; }
	int DevDeathRole( void ) const { return m_deathRole; }
	const char *DevModelInUse( void ) const { return m_szModelInUse; }
	int DevSeqVariantCount( tf_hostage_rules::Seq r ) const { return m_seqVarN[(int)r]; }
	int DevZonePhase( void ) const { return (int)m_zrPhase; }		// P15cq.6: 0 off, 1 run, 2 cover pick, 3 cover go, 4 cover hold, 5 scatter
	bool DevZoneRunning( void ) const { return ZoneRunning(); }
	const char *DevHoldWhy( void ) const { return m_zrHoldWhy; }	// P15ct.8: the last "hold why=" reason ("" none)
	void DevHoldClear( void ) { m_zrHoldWhy = ""; m_zrPlan.ok = false; m_zrNextSearch = 0.0f; m_zrHoldLog = -1000.0f; m_lastRebelSeen = m_lastRebelSeenNear = m_lastSfNear = -1000.0f; }	// a test put it somewhere else: nothing it saw before counts
	bool DevPlanRoute( const Vector &feet, ZonePlan &out ) { return PlanZoneRoute( feet, gpGlobals->time, 1e9f, out ); }
	bool DevRouteHeld( void ) { m_zrWatchAt = -1000.0f; return RouteHeld( gpGlobals->time ); }
	float DevLastRebelSeenAgo( void ) const { return gpGlobals->time - m_lastRebelSeen; }
	Vector DevZoneGoal( void ) const { return m_zrGoal; }
	void DevZoneReset( void ) { m_zrPhase = ZrPhase::Off; m_zrNextCheck = 0.0f; DevHoldClear(); }
	// the scatter pick rule over the candidates of the last pick: picks rolls (the engine's random), how many leaned toward the shooter, how many chose the candidate nearest to his direction
	void DevScatterStats( int picks, int &leaned, int &nearest, int &cands );
	int DevLostRuns( void ) const { return m_lostRuns; }
	bool DevLostActive( void ) const { return m_lostActive; }
	Vector DevLostGoal( void ) const { return m_lostGoal; }
	Vector DevDeathSpot( void ) const { return m_leaderDeathSpot; }
	int DevCoverPhase( void ) const { return m_coverPhase; }
	bool DevLostCoverFound( void ) const { return m_lostCoverFound; }
	bool DevLeaderDuck( void ) const { return m_bLeaderDuck != 0; }
	bool DevHoldRole( tf_hostage_rules::Seq r, float seconds )		// P15cq.2 evidence: plays a role (a present variant) for a while, whatever the state says; true = the sequence is one of the role's
	{
		PlayRole( r );
		m_devRole = (int)r;
		m_devUntil = gpGlobals->time + seconds;
		return InRole( r );
	}
	bool DevInRole( tf_hostage_rules::Seq r ) const { return InRole( r ); }
	void DevNoLeaderDuckCheck( bool on ) { m_devLeaderFlag = on; }
	float DevBlindLeft( void ) const { return m_blindUntil > gpGlobals->time ? m_blindUntil - gpGlobals->time : 0.0f; }
	static void DevIgnoreHost( bool on ) { s_devIgnoreHost = on; }	// the evidence camera: a hostage does not notice the (non-bot) host while it is on
	static bool s_devIgnoreHost;
	float DevRestClearance( void ) { return BodyRestClearance(); }
	bool DevAirborne( void ) const { return m_bAir && !FBitSet( pev->flags, FL_ONGROUND ); }	// P15cm.3b: in the air on a jump, a drop or a fall
	int DevYieldCount( void ) const { return m_nBlockYields; }				// P15cm.6b: the body yields it did
	int DevHopCount( void ) const { return m_nHops; }					// P15cm.6b: the straight hops toward its leader
	int DevBlockedCount( void ) const { return m_nBlocked; }				// OnBodyInTheWay calls (a body that is not its leader blocked it)
	int DevWaitCount( void ) const { return m_nWait; }					// the thinks it waited with no route
	bool DevBlockWaiting( void ) const { return gpGlobals->time < m_blockWaitUntil; }
	int DevTrailCount( void ) const { return m_trail.Count(); }	// P15ct.7
	int DevStallCount( void ) const { return m_fsStalls; }
	int DevRecoverCount( tf_hostage_follow::Recover r ) const { return m_fsRecover[(int)r]; }
	float DevModeTime( tf_hostage_follow::Mode m ) const { return m_fsMode[(int)m]; }
	float DevStandRunMax( void ) const { return m_fsStandRunMax; }	// the longest time it stood still while 1 m or more behind its place (not blinded)
	const tf_hostage_follow::LagStats &DevLag( void ) const { return m_fsLag; }
	float DevFollowSpeed( void ) const { return m_followSpeed; }
	float DevLeaderSpeed( void ) const { return m_leaderSpeed; }
	bool DevTrailMoving( void ) const { return gpGlobals->time - m_trailMovedAt < 0.25f; }
	void DevHandoverReset( void ) { m_handoverUntil = 0.0f; }
	void DevTrailResync( void ) { const Vector me = GetAbsOrigin(); const int k = m_trail.Nearest( &me.x, 0, 400.0f ); if( k >= 0 ) m_trailIdx = k; m_progressAt = gpGlobals->time; m_progressPos = me; m_recoverLogged = 0; }	// a test moved it: the trail point it heads for is the nearest one
	void DevLagReset( void ) { m_fsLag.Clear(); m_fsStandRun = m_fsStandRunMax = 0.0f; }
	void DevSettleAgain( void ) { DevLagReset(); m_followSettled = 0; }	// a test moved the rescuer far (the trail restarts): the statistics count again from the next time it is in its place	// the statistics of the next stretch only
	float DevFightSeenAt( void ) const { return m_lastFightSeen; }
	int DevTrailIdx( void ) const { return m_trailIdx; }
	bool DevTrailAt( int i, Vector &out ) const { if( i < 0 || i >= m_trail.Count()) return false; const tf_hostage_follow::TrailPoint &p = m_trail.At( i ); out = Vector( p.pos[0], p.pos[1], p.pos[2] ); return true; }
	int DevFileOrder( void ) { return FileOrderNow(); }
	float DevStandBehind( void ) const { return m_fsStandBehind; }
	bool DevLostPlanRuns( void ) const { return m_lostPlan == tf_hostage_lost::LostPlan::RandomRuns; }
	void DevForgetAnnounced( void ) { for( int i = 0; i < 33; i++ ) m_lastSeenSay[i] = -100.0f; m_lastVoice = -100.0f; if( m_backUntil > 0.0f ) MoveTo( tf_hostage_rules::FollowMove::Stand, GetAbsOrigin()); m_backTries = 0; m_backSettled = false; m_backLastNear = 0.0f; m_backUntil = m_nextBack = 0.0f; }	// P15cm.9: a staged back-away starts a new episode
#endif
};
