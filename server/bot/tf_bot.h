/*
tf_bot.h - Tactical Force P15o: CTfBot, the controller of one bot player (phase A: roaming, phase B: perception, tasks and combat)
A bot is a CBasePlayer edict made by pfnCreateFakeClient; this object decides what its user command says every frame. It is not a CBasePlayer subclass
(no save layout or class factory change). The brain (tf_bot_brain.cpp) never reads another entity: it reads the Memory and the Percept that
tf_bot_perception fills from the sources a human in the bot's seat has (design 5), the waypoint graph and its own player state.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "bot/tf_bot_types.h"
#include "bot/tf_bot_roam.h"
#include "bot/tf_bot_profile.h"
#include "nav/tf_nav_follow.h"
#include "bot/tf_bot_knowledge.h"
#include "bot/tf_bot_tasks.h"
#include "bot/tf_bot_loadout.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_melee.h"
#include "bot/tf_bot_vip.h"
#include "bot/tf_bot_blind.h"
#include "bot/tf_bot_grenade.h"
#include "bot/tf_bot_shield.h"
#include "bot/tf_bot_react.h"
#include "bot/tf_bot_aim.h"
#include "bot/tf_bot_spacing.h"
#include "bot/tf_bot_cover.h"
#include "bot/tf_bot_weapon_tactics.h"
#include "bot/tf_bot_fire_hold.h"
#include "bot/tf_bot_ghost.h"
#include "bot/tf_bot_ghost_sneak.h"
#include "bot/tf_bot_zombie.h"
#include "bot/tf_bot_reroute.h"
#include "bot/tf_bot_learn.h"
#include "bot/tf_bot_hostage.h"
#include "nav/tf_nav_climb.h"
#include "nav/tf_nav_blockers.h"

class CBasePlayer;
class CBasePlayerWeapon;

class CTfBot
{
public:
	CTfBot( edict_t *e, tf_bot::Difficulty d, tf_bot::Personality p );

	edict_t *Edict( void ) const { return m_edict; }
	int Index( void ) const { return m_index; }
	tf_bot::Difficulty Difficulty( void ) const { return m_difficulty; }
	tf_bot::Personality Personality( void ) const { return m_personality; }
	float RouteCostTo( CBasePlayer *pl, const Vector &point ) { return PathCostTo( pl, point ); }	// P15cq.1: the way to a point in u (99999 = no route); the perception measures a weapon's route with it
	bool HostagePickupRole( void ) const { return m_role == tf_bot::Role::None || m_role == tf_bot::Role::GuardHostages || m_role == tf_bot::Role::HoldZone || m_role == tf_bot::Role::Ambush; }	// P15cq.1 (D1.8); P15cx.3: an ambusher may leave its spot for a stronger weapon within 15 m (H141 kept): the roles that may leave to take a weapon
	const char *TaskName( void ) const;
	int GoalNode( void ) const { return m_goalNode; }
	int CampArrivedNode( void ) const { return ( m_campNode >= 0 && m_campArrived == m_campNode ) ? m_campNode : -1; }		// P15cb.3: the camp node the bot stands at, or -1
	void OnNavChanged( void );		// P15cb.4: a new graph: the path, the goal and the claimed nodes belong to the old one
	bool InHold( void ) const { return m_state == Roam::Hold; }
#ifdef TF_DEV_TESTS
	void DevLink( const int *nodes, int count );
	void DevGoto( int node );		// P15cb.6 test: walk to this node now (the roam picks nothing else until it is there)
#endif
	bool RoamWalking( void ) const;		// P15bc.2 tests: the Normal task walks to its roam destination
	int RoamGoal( void ) const;		// P15bc.2 (D5): the destination of the roam walk or pause (Normal task, walking or pausing), -1 otherwise

	void Frame( void );					// once per server frame: decide and run the user command
	// what perception hands the brain (never an entity pointer): fresh sightings with the facts the target scoring needs, and one weapon lying in view
	struct SeenInfo { int ent; float dist; bool facingMe, shooting, carriesC4; int shieldCarry = 0; bool frontal = false; bool primaryInHand = false, primaryOnBack = false; };	// P15bb.1: shieldCarry 0 none, 1 in hand, 2 on back; frontal: his yaw within kShieldFrontalDeg of the line to the bot
	struct ItemInfo { bool valid; int ent; Vector pos; int weaponClass; bool hostagePick; float route; int weaponId; };	// P15cq.1: hostagePick = a Rebel bot of a hostage round chose it (route known, not gated by tf_bot_pickup_weapons)
	// P15ba.8 (D3): a Seen enemy that carries a shield: the box, and which body parts are damageable and visible past it (bit per tf_bot::BodyPart) with the point to aim at
	struct ShieldView
	{
		int ent = 0;
		tf_bot::ShieldCarry carry = tf_bot::ShieldCarry::None;
		int reduction = 0;
		Vector boxCentre = Vector( 0, 0, 0 );
		unsigned exposedMask = 0;
		Vector partPoint[7] = {};
		bool meleeOpen = false;
		float facingYaw = 0.0f, at = -100.0f;
	};
	struct Percept { SeenInfo seen[8]; int seenCount; ItemInfo item; bool preAim; Vector preAimPos; ShieldView shield[2]; int shieldCount; int unknownEnt = 0; };		// unknownEnt: the target whose sight trace the shared budget refused this think (P15ct.1)
	float ViewYaw( void ) const { return m_viewYaw; }
	int TargetEntNow( void ) const { return m_targetEnt; }		// P15ct.1: perception checks the current target first
	tf_bot::Memory &Mem( void ) { return m_mem; }
	Percept &Pc( void ) { return m_pc; }
	void NoteHit( const Vector &from, float now );
	// P15bb.2: a bot answers an attack fast (tf_bot_react.h; tf_bot_react_run.cpp)
	struct HitReact
	{
		tf_bot::ReactPhase phase = tf_bot::ReactPhase::Idle;
		int attacker = -1;
		Vector point = Vector( 0, 0, 0 );
		float startAt = -100.0f, facedUnseenAt = -1.0f, switchAt = -100.0f, lastSeenAt = -100.0f, hitAt = -100.0f;
		bool newHit = false, answered = true, kindBlast = false, covered = false, attackerDied = false;
		float firstShot = -1.0f;		// seconds from the first hit to the first aimed shot at the attacker (-1: none yet)
		float logAt = 0.0f;
		int attacks = 0;			// attack decisions (at anyone) since the first hit, while the answer window is open
		struct Recent { int ent; float dmg; float at; } recent[4] = { { -1, 0, -100 }, { -1, 0, -100 }, { -1, 0, -100 }, { -1, 0, -100 } };
	};
	void OnHit( int attacker, tf_bot::HitKind k, const Vector &point, float dmg, float now );	// TakeDamage: a hit with a known attacker (never the world, a teammate or himself)
	void LogHitIgnored( const char *why, float now );
	float ReactionFor( int ent, float now ) const;		// ReactionNow, shortened while this enemy is the attacker of a running reaction
	const HitReact &ReactNow( void ) const { return m_react; }
	bool ReactActive( void ) const { return m_react.phase != tf_bot::ReactPhase::Idle; }
	float NextPerception( void ) const { return m_nextPerception; }
	void SchedulePerception( float t ) { m_nextPerception = t; }
	void ClearKnowledge( void );
	int BombSource( void ) const { return m_bombSrc; }
	void SetBombSource( int s ) { m_bombSrc = s; }
	bool OrderGoto( int node );			// test build: walk to this node now (then roam on)
	bool Paused( void ) const { return m_paused; }
	bool Kicking( void ) const { return m_kicking; }
	void SetKicking( void ) { m_kicking = true; }
	void SetPaused( bool p ) { m_paused = p; }
	void SetDuck( bool d ) { m_forceDuck = d; }
	void SetViewPitch( float pitch ) { m_viewPitch = pitch; }	// test build (P15cc.6): the pitch a paused bot looks at
	void SetView( float yaw ) { m_viewYaw = yaw; m_viewPitch = 0.0f; m_viewInit = true; }	// test build: turn it to this yaw now
#ifdef TF_DEV_TESTS
	// P15ct.7 (test build): the real player movement of a leader the stage drives: toward `point` at a run (cap 0), a walk (cap = tf_speed::kMinMaxSpeed) or a crouch, no teleport; jumps when it is stuck
	void DevDrive( const Vector &point, float cap, bool duck, bool direct = false ) { m_devDriveOn = true; m_devDrivePt = point; m_devDriveCap = cap; m_devDriveDuck = duck; m_devDriveDirect = direct; }
	void DevDriveStop( void ) { m_devDriveOn = false; m_moveCap = 0.0f; }
	bool DevDriveOn( void ) const { return m_devDriveOn; }
	void DevDriveStep( CBasePlayer *pl, float dt );
#endif
	// phase D: class, preference, the round primary, the unlimited reserve
	tf_bot::BotClass Class( void ) const { return m_class; }
	float Preference( void ) const { return m_pref; }
	void SetClass( tf_bot::BotClass c, float pref ) { m_class = c; m_pref = pref; }
	void GivePrimaryById( CBasePlayer *pl, int weaponId, const char *why, float rollPref, bool preferred );	// P15cx.2: the removal of the old primary, the give, the select and the log of the roll
	bool GiveRolePrimary( CBasePlayer *pl, bool longRifle );	// P15cx.2 (H152): the plan's role weapon of an attacker (a sniper / marksman rifle or a rifle)
	void GiveRolledPrimary( CBasePlayer *pl, const char *why );	// strip the old primary, roll a new one by class and preference, give and select it (tf_bot_loadout_run.cpp)
	void GiveRolledSecondary( CBasePlayer *pl, const char *why );	// P15bn.1: roll the secondary ({ HK USP, TMP }, the TMP 25 %), swap the HUD-slot-2 item without a drop when it differs, active weapon unchanged (tf_bot_loadout_run.cpp)
	void GiveShieldKit( CBasePlayer *pl, const char *why );		// P15bb.6: this bot carries the ballistic shield instead of a rolled primary (tf_bot_loadout_run.cpp)
	void LogGhostEquip( CBasePlayer *pl, const char *why );		// P15cj.1, P15cu.3: "TFGHOST bot-equip slot= flash= armour=<kind> trait= why="
	bool ShieldCarrier( void ) const;				// P15bb.6: the bot holds a ballistic shield now (in hand or on its back): the mission leads with it, the shield posture applies
	void RefillReserve( bool enabled );	// P15t, after pfnRunPlayerMove: 1 or 2 magazines of reserve at spawn and each time a reserve reaches 0 (tf_bot_unlimited_ammo); replaces the P15o top-up
	void ResetLife( void );			// death: the per-life ammo and last-seen state
	void ResetWeaponState( void );			// P15cz.4 (D4.3): a Gun game re-equip: the per-weapon state of the removed gun is dropped
	bool GunGameRush( void ) const { return m_ggRush; }
	int GunGameTarget( void ) const { return m_ggTarget; }
	int AmmoActionNow( void ) const { return (int)m_ammoAction; }
	bool IsVipBot( void ) const { return m_isVip; }		// P15ba.6: this bot is the VIP of the round (no pickups; P15ba.8: he raises the shield while he moves and lowers it to fight)
	const char *RoleLogName( void ) const { return tf_bot::RoleName( m_role ); }
	bool KnowsBombDropped( void ) const { return m_mem.Bomb() == tf_bot::BombKind::Dropped; }		// P15co.6: the bot knows the C4 lies dropped
	tf_bot::Role MissionRole( void ) const { return m_role; }		// P15cf.1: the tests read it
	// P15cm.6 (the tests and the evidence read them)
	tf_bot::HostageTask HostageTaskNow( void ) const { return m_hostageTask; }
	int HostageEnt( void ) const { return m_hostageEnt; }
	tf_bot::RebelGoal RebelGoalNow( void ) const { return m_rebelGoal; }		// P15cv.5: a Rebel bot's goal (hunter: shoot a hostage, known group, hunt SF; holder: shoot a hostage in sight)
	int RebelGoalEnt( void ) const { return m_huntHostage; }		// P15cv.5: the hostage it shoots
	bool HuntNoRoute( void ) const { return m_huntNoRoute; }
	const Vector &HuntGroupTarget( void ) const { return m_huntTarget; }	// P15cv.5: the place of the known group a hunter walks to
	int HuntGroupSource( void ) const { return m_huntSource; }
	float LiveAge( void ) const { return m_hostageLiveAt >= 0.0f ? gpGlobals->time - m_hostageLiveAt : -1.0f; }		// P15ct.4b: seconds since the round went live for this bot (-1 not live yet)
	int SeenSfLeader( Vector &pos );		// P15cx.3 (H143): the index of a Special Force player this bot sees now (its own sight) who leads at least one hostage (its position in pos), else 0
	float FightAgo( void ) const { return gpGlobals->time - ( m_lastSeenAt > m_hitAt ? m_lastSeenAt : m_hitAt ); }		// P15cx.3: seconds since this bot saw an enemy or was hit
	bool FireGateOn( void ) const { return m_fireGate; }		// P15cx.3 (H155): an ambusher (or an answerer of an alarm) holds the shot beyond its weapon's useful range
	int HoldZoneNow( void ) const { return m_role == tf_bot::Role::HoldZone ? m_hostageGroup : -1; }		// P15ct.4: the zone a holder holds
	int AimPickNow( void ) const { return m_aimPick; }		// P15ct.4 (R5): see m_aimPick
	int FlankHopNow( void ) const { return m_flankHop; }		// P15cm.7 (the tests read it)
	bool FlankControlled( void ) const { return m_flankCtl; }
	int HostageFollowers( void ) const { return m_followers; }
	bool RescueNoHunt( void ) const { return m_rescueLeash || m_role == tf_bot::Role::GuardRescue; }		// a leashed rescuer or a guard never hunts
	bool RescuerStrayed( void ) const { return m_rescuerStrayed; }		// P15cx.7 (H181)
	int StallCalls( void ) const { return m_stallCalls; }		// P15cx.6 (fix 2): the calls made from where a stalled walk stood
	int ThroughCount( void ) const { return m_throughCount; }		// P15cx.6 (fix 3): the walks through a small zone
	bool LeadWalking( void ) const { return m_leadWalking; }
	float LeadLag( void ) const { return m_leadLag; }
	bool PlanIsHostage( void ) const { return m_planHostage; }
	tf_nav::AbilityMask PlanMask( void ) const { return m_planMask; }
	int RefusedCount( void ) const { return m_refusedBy.n; }
	// P15ct.5 (H110 to H112): the Special Force escort of a hostage round (tf_bot_hostage_run.cpp)
	bool Refuses( int ent ) const { return m_refusedBy.Has( ent ); }		// this bot learned that hostage `ent` refuses him
	int LeadPathPoints( float ( *out )[3], int cap ) const;			// the leader's path to the zone: his feet, then the floor points of the nodes left (count written, 0 when he has no path)
	bool LeadStopped( void ) const { return m_role == tf_bot::Role::LeadOut && gpGlobals->time - m_leadStoppedAt < 0.7f; }	// he waits for a straggler, goes back for it, or stands in the zone
	void HostageEscortStep( CBasePlayer *pl, float dt );					// an escort walks ahead of the leader, a flanker walks its route, a caller waits for his group, a cover bot stays by a running hostage
	void LeadFightMove( CBasePlayer *pl, const tf_bot::Entry &te, unsigned short buttons, bool fire, float dist, float dt );	// H111: a leader keeps walking his route while he fights
	bool FightWhileLeading( void ) const;
#ifdef TF_DEV_TESTS
	float EscortAheadU( void ) const { return m_escortAhead; }		// the tests: how far ahead of his leader this escort walks (u, negative = behind)
	float LeadStopMaxS( void ) const { return m_leadStopMax; }		// H111: the longest continuous stop of this leader while he fought since the last reset
	float LeadOffMaxU( void ) const { return m_leadOffMax; }		// H111: the farthest he was from the path he had when the fight began (u)
	int LeadFightTicks( void ) const { return m_leadFightTicks; }		// H111: the frames he fought while leading
	void LeadFightReset( void ) { m_leadStopMax = m_leadOffMax = m_leadStopRun = 0.0f; m_leadFightTicks = 0; }
#endif					// H111: this bot leads hostages and keeps walking his route while he fights
	void EscortFlankerStep( CBasePlayer *pl, float dt, int group, int route );
	void EscortCoverStep( CBasePlayer *pl, float dt, int ent );
	bool ToBomb( void ) const { return m_toBomb; }
	int GuardNode( void ) const { return m_guardNode; }
	bool GuardArrived( void ) const { return m_guardNode >= 0 && m_guardArrived == m_guardNode; }
	// P15ba.9: flashbang blindness and the retreat (tf_bot_blind.cpp)
	void OnFlashed( float img, float tin, float effectTime, const Vector &blast );	// the server's strength for this bot (the human rule); a longer flash replaces a running one
	tf_bot::Sight SightNow( float now ) const;	// Blind: no new sightings; Dazzled: reaction x 2; Clear
	bool DeafNow( float now ) const { return tf_bot::DeafAt( now, m_muffleEnd ); }
	const char *ShotNewsAction( void ) const;	// P15by.1: what a heard shot makes this bot do now: "fighting", "mission" (turns only) or "hunt" (tf_bot_brain.cpp)
	float ReactionNow( float now ) const;		// the difficulty's reaction time, x kDazzleReactionScale while Dazzled
	void BeginRetreat( CBasePlayer *pl, const Vector &threat, int threatEnt, const char *why );	// the Retreat task's goal: public for the other brain parts (P15ba.8 calls it with why=shield)
	void EndRetreat( const char *why );
	bool Retreating( void ) const { return m_retreat.active; }
	bool BlindFireOn( void ) const { return m_blindFire; }
	int BurstCount( void ) const { return m_bursts; }
	float FlashImg( void ) const { return m_flashImg; }
	const char *LastRetreatEnd( void ) const { return m_retreatEnd; }
	float FlashAt( void ) const { return m_flashAt; }
	// P15ba.10: grenades (tf_bot_grenade_run.cpp)
	void GiveRoundGrenades( CBasePlayer *pl, const char *why );	// the round give: the M61 and the flashbang topped up to their max carry (the as_ ban, melee-only maps, the VIP kit)
	// plan a throw of this kind at this landing (the aim solved against the real flight, the ThrowGrenade task pushed); public: P15ba.8 calls it with Opportunity::Shield
	bool PlanThrow( CBasePlayer *pl, tf_bot::GrenadeKind k, const Vector &landing, int targetEnt, tf_bot::Opportunity why );
	void AbortThrow( const char *why );
	bool Throwing( void ) const { return m_throw.active; }
	float PushUntil( void ) const { return m_pushUntil; }
#ifdef TF_DEV_TESTS
	bool TestNoteEnemyAheadOnRoute( float ahead );	// test build: a team report of an enemy on the bot's own path about `ahead` u from here (the route opportunity); false when it walks no path
#endif
	int GrenadeCount( CBasePlayer *pl, tf_bot::GrenadeKind k ) const;
	// P15bb.5: hard and expert bots keep apart in a fight (tf_bot_spacing_run.cpp)
	bool SpacingExempt( int otherEnt ) const;		// P15bb.7 (D8): true for the shield holder this bot follows and, on a holder bot, for his follower: the one exception (tf_bot_cover_run.cpp)
	// P15bb.7: shield cover (tf_bot_cover_run.cpp)
	struct FollowStat { int holder = 0; float startAt = 0.0f, inSlot = 0.0f, total = 0.0f; int samples = 0, good = 0, flips = 0, evals = 0, bothBlocked = 0; };
	int FollowingHolder( void ) const { return m_followHolder; }
	const FollowStat &FollowStats( void ) const { return m_fs; }
	float FollowReleasedAt( void ) const { return m_followReleasedAt; }
	bool FollowCandidate( CBasePlayer *pl, CBasePlayer *holder, float now, tf_bot::FollowCand &out );		// the board's candidate record (D2); false: not a candidate at all
	void StartFollow( CBasePlayer *pl, CBasePlayer *holder, float now );
	void EndFollow( const char *why, float now );
	bool SpacingOn( void ) const { return m_spacingOn; }
	bool SpacingHolding( void ) const { return gpGlobals->time - m_spaceWaitAt < 0.3f; }		// it is waiting on a teammate now
	void TestForceKnown( bool on ) { m_testKnown = on; }
	bool SpacingWould( void ) const { return m_spaceWould; }		// the rule would apply (the baseline run switches it off with tf_dev_bot_spacing 0)
#ifdef TF_DEV_TESTS
	void TestPushTask( tf_bot::TaskId id ) { m_tasks.Push( tf_bot::TaskStack::Make( id, 0, gpGlobals->time + 5.0f, false )); }
#endif
	int FiredFor( void ) const { return m_firedFor; }
#ifdef TF_DEV_TESTS
	void TestNoteTeamEnemy( int ent, const Vector &pos ) { m_mem.Note( ent, tf_bot::KnowSource::Team, tf_bot::Vec3{ pos.x, pos.y, pos.z }, gpGlobals->time ); }	// test build: a team report of an enemy
#endif
	float SpacingRadiusNow( void ) const { return m_spaceRadius; }
	// P15cf.4: bots fight by the weapon they hold (tf_bot_tactics_run.cpp); the tests read it
	struct TacticsNow
	{
		tf_bot::WeaponKind kind = tf_bot::WeaponKind::Other;
		tf_bot::Band band = tf_bot::Band::None;
		tf_bot::Approach move = tf_bot::Approach::None;
		const char *moveName = "hold";		// hold | cover | rush | stuck
		int wantMode = 0, curMode = 0, zoomWant = -1, shortBurst = 0, presses = 0, switches = 0, gaveUp = 0, hops = 0, rushTicks = 0, coverTicks = 0, stuckEnts = 0;
		float distM = 0.0f, at = -100.0f;
		int fires = 0, firesZoomed = 0, firesUnzoomed = 0, firesSemi = 0, firesAuto = 0, firesBurst = 0;		// attack decisions by the state at the time (the tests count them)
	};
	const TacticsNow &Tactics( void ) const { return m_tac; }
#ifdef TF_DEV_TESTS
	void TestResetTactics( void ) { m_tac = TacticsNow(); m_tacKey = -1; m_stuckEnt = -1; m_closing = false; m_hopNode = -1; m_bestCloseAt = 0.0f; m_modeSw = tf_bot::ModeSwitchState(); }
#endif
	// P15cf.9: Special Force bots hunt ghosts by shooting to check (tf_bot_ghost_run.cpp; the pure rules are in game_shared/bot/tf_bot_ghost.h)
	struct GhostSense
	{
		tf_bot::CheckState check;
		tf_bot::Cue cues[6];
		int cueCount = 0;
		float cueAt[33], hitAt[33], noticedAt[33], noticeLogAt[33], hitPosX[33], hitPosY[33], hitPosZ[33], focusAt[33];		// P15cl.3: focusAt = a Focus notice (the normal fight has him)
		bool hitCued[33];
		int clip = -1, shotsTotal = 0, shotsDone = 0;
		float pressAt = -100.0f, checkStart = 0.0f, aimLogAt = 0.0f, shotRoll = 0.0f;
		bool pressed = false;
		GhostSense()
		{
			for( int i = 0; i < 33; i++ )
			{
				cueAt[i] = hitAt[i] = noticedAt[i] = noticeLogAt[i] = focusAt[i] = -100.0f;
				hitPosX[i] = hitPosY[i] = hitPosZ[i] = 0.0f;
				hitCued[i] = true;
			}
		}
	};
	// P15cl.3: the probing fire, the guess fire and the evidence of ghosts (server/bot/tf_bot_ghost_probe.cpp; the pure rules are in game_shared/bot/tf_bot_ghost_probe.h)
	struct GhostProbe
	{
		float nextProbeAt = -1.0f;			// < 0: the first gap is not drawn yet
		tf_bot::Vec3 ring[4];				// the last probe points (kProbeRepeatS)
		float ringAt[4] = { -100.0f, -100.0f, -100.0f, -100.0f };
		int ringNext = 0;
		float evidenceAt = -100.0f;			// the newest sign of a ghost this bot got (a cue, a notice, a hit)
		tf_bot::Vec3 evidence = {};
		float knownAt = -100.0f;			// the Attack: when the last known position (check.point) was learned
		tf_bot::Vec3 guess = {};			// the Attack: the point of the burst in progress
		int burstLeft = 0, atkClip = -1;
		float nextBurstAt = 0.0f, guessLogAt = -100.0f, reloadAt = -100.0f, lastProbeDist = 0.0f, lastProbeScore = 0.0f;
		bool lastProbeBehind = false, lastProbeEvidence = false, lastProbeNarrow = false;
		int probes = 0, probeShots = 0, guesses = 0, guessRounds = 0, teamCues = 0, glimpses = 0, shotsDone = 0, shotsTotal = 0;
		tf_bot::Vec3 lastPoint = {}, lastGuessPoint = {}, prevGuessPoint = {};
		float lastGuessRadius = 0.0f;
	};
	const GhostProbe &GhostProbeNow( void ) const { return m_gp; }
	bool GhostFocused( int ghost, float now ) const;	// P15cl.3: a Focus notice within the last perception ticks (the normal fight has him)
	void NoteGhostFocus( int ghost, float now );
	void OnGhostGlimpse( int ghost, const Vector &at, float distU, float now );	// P15cl.3 (D1): a walking ghost in sight (or brushing past): a cue, never a lock
	void OnGhostTeamCue( int fromSlot, int ghost, const Vector &at, float now );	// P15cl.3 (D5): a teammate's shot hurt a ghost there
	bool GhostCheckStep( CBasePlayer *pl, float dt );	// D9.7 / D9.8: true when the check or the attack took this frame's command
	void NoteGhostCue( const tf_bot::Cue &c );		// D9.5: a ghost's footsteps heard
	void NoteGhostHitBy( int ghost, const Vector &at, float now );	// D9.3 / D9.6: a ghost hit this bot (the attacker's position at the hit)
	float SinceHitByGhost( int ghost, float now ) const;	// seconds since that ghost hit this bot, -1 never
	void NoteGhostNoticed( int ghost, float now, tf_bot::NoticeWhy why, float distU );	// D9.3: perception noticed him this tick (logs the change)
	bool GhostNoticed( int ghost, float now ) const;		// noticed within the last perception ticks (D9.10)
	void OnGhostDamaged( int ghost, const Vector &at, float now );	// D9.8: this bot's bullet hurt that ghost
	const GhostSense &GhostNow( void ) const { return m_ghs; }
#ifdef TF_DEV_TESTS
	void TestGhostReset( void ) { m_ghs = GhostSense(); m_gp = GhostProbe(); m_gsShotsTotal = m_gsChecks = m_gsAttacks = m_gsModes = 0; m_gsLastUntil = 0.0f; m_gsLastHitAt = m_gsLastEnd = -100.0f; }
	int GhostShotsFired( void ) const { return m_gsShotsTotal; }
	int GhostChecksStarted( void ) const { return m_gsChecks; }
	int GhostAttacksStarted( void ) const { return m_gsAttacks; }
	float GhostLastAttackUntil( void ) const { return m_gsLastUntil; }
	float GhostLastHitAt( void ) const { return m_gsLastHitAt; }
	float GhostLastAttackEnd( void ) const { return m_gsLastEnd; }
	int GhostModeMask( void ) const { return m_gsModes; }
#endif
	// P15cf.10: Rebel bots play as ghosts: walk unless safe, stalk, strike when safe, flee a lost fight (tf_bot_ghost_run.cpp; the pure rules are in game_shared/bot/tf_bot_ghost.h)
	struct GhostRebel
	{
		bool on = false, stillNow = false, atkSafe = false, fightBack = false, chargeWant = false, inView = false, runNow = false, rush = false;
		int mode = -1, flee = 0;		// mode: the last logged one (0 walk, 1 run, 2 still); flee: 0 none, 1 on the way to the spot, 2 at the spot
		char why[16] = "";
		float walkUntil = 0.0f, lastSenseAt = -100.0f, lastResume = -100.0f, nearestU = 1e9f;
		int fleeNode = -1, knownCount = 0, fleeTries = 0;
		float fleeStartAt = 0.0f, fleePathU = 0.0f, noSpotUntil = 0.0f, fleeLogAt = -100.0f;
		int atkTarget = 0, circleDir = 1, thrownBase = 0;
		float atkLatchUntil = 0.0f, circleUntil = 0.0f, circleWaitUntil = 0.0f, flashWaitUntil = 0.0f, atkDist = 0.0f, atkLogAt = -100.0f;
		bool stalking = false;
		int fleesTotal = 0, resumesTotal = 0, chargesTotal = 0, flashesTotal = 0, noSpotTotal = 0;
		float lastResumeAt = -100.0f, lastFleeAt = -100.0f, lastQuiet = 0.0f, arrivedAt = -100.0f;
		int rejected[8] = {}, nRejected = 0;		// flee spots the bot could not get nearer to (a link it cannot pass): not picked again this life
		float bestSpotU = 1e9f, bestSpotAt = 0.0f, repickUntil = 0.0f, chargeStartAt = -100.0f, flashNextAt = 0.0f, fleeSkipAt = 0.0f;
		int fleeSkip = 0;		// the candidates of the spot search already searched (the path budget of a frame is small)		// the nearest the bot has been to the spot and when
		// P15cj.1 (D8, D11): the approach step and the forced flashbang (P15cu.3: no shield styles any more)
		tf_bot::GhostApproachStep step = tf_bot::GhostApproachStep::Stalk;
		bool flashDone = false, flashAsk = false;	// flashDone: thrown (or given up) for this target; flashAsk: the planner is asked for a forced throw
		float flashAskAt = 0.0f, stepLogAt = -100.0f;	// flashAskAt: when the ask began
		int flashTarget = 0, loggedTarget = 0;
		bool backHeld = false;		// the target is held (not seen now: a guessed-blind or a push target the bot runs to)
		tf_bot::GhostApproachStep loggedStep = tf_bot::GhostApproachStep::Stalk;
		// P15cl.4: the guess of who a flashbang blinded (what the bot knows, never the real state): the time each Special Force player is guessed blind until
		float blindGuessUntil[33] = {};
		int lastBurstId = 0, guessesTotal = 0, flashChargesTotal = 0;
		bool guessing = false;		// the current attack target is a guessed-blind one
		float guessLeft = 0.0f;
		// P15cl.5: the ghost group (rebuilt twice a second by tf_ghost_bot::Frame), the target this bot took in the group charge of burst groupPickBurst, and whether it holds a flashbang
		int groupShared = 0, groupPick = 0, groupPickBurst = 0, groupFlashSkips = 0, groupCharges = 0;
		bool hasFlashNow = false;
		Vector guessPos = Vector( 0, 0, 0 );		// where the guessed-blind target was last known (own memory or a mate's)
		// P15cl.6: the wounded ghost's group decision. A group order (orderKind 1 flee, 2 push) posted by a mate is read at the next step; revengePos = where the Special Force players were when the group fled
		int orderKind = 0, orderFrom = 0, orderTarget = 0, nOrderPos = 0, orderTeam = 0, orderEnemies = 0;
		float orderAt = -100.0f;
		Vector orderPos[3];
		Vector revengePos[3], revengeGoal = Vector( 0, 0, 0 );
		int nRevenge = 0, pushTarget = 0, pushTeam = 0, pushEnemies = 0;
		float pushUntil = 0.0f, lowOrderedUntil = 0.0f;
		Vector pushPos = Vector( 0, 0, 0 );		// where the push target was last known (seen now, own memory, or a mate's)
		bool pushing = false;		// the current attack target is the low-health push target (the unaware-or-busy test is skipped)
		int lowFlees = 0, lowPushes = 0, groupFlees = 0, groupPushes = 0, revengeGoals = 0;
		// P15cu.6: sneak, mission, side, wait, flank, ambush (all reset with the struct)
		bool sneak = false, waiting = false, sneakApproach = false, paceCrouch = false, frozenLeave = false, flankPending = false, flankRoute = false;
		int preferEnt = 0, sneakTarget = 0, watchersWay = 0, heldCount = 0, ambushHits = 0, approachesStarted = 0, approachesBlocked = 0, freezes = 0, flankThrows = 0;
		tf_bot::GhostTargetWhy sneakWhy = tf_bot::GhostTargetWhy::None;
		tf_bot::AttackSide side = tf_bot::AttackSide::Back;
		tf_bot::ShieldCarry carry = tf_bot::ShieldCarry::None;
		tf_bot::SneakPace pace = tf_bot::SneakPace::Walk;
		float waitSince = -100.0f, waitLogAt = -100.0f, frontSince = -100.0f, flankUntil = 0.0f, sidePtAt = -100.0f, approachLogAt = -100.0f, targetLogAt = -100.0f, avoidUntil[33] = {}, heldSince[33] = {};
		float offBot = 0.0f;
		Vector heldAt[33];
		Vector sidePt = Vector( 0, 0, 0 );
		int loggedSneakTarget = 0, loggedSide = -1, loggedPace = -1;
		// the hold spot: 1 = an ambush spot on a Special Force route (no mission), 2 = the plant cover near the bomb site
		int spotKind = 0, spotNode = -1;
		bool spotArrived = false;
		float spotSince = 0.0f, spotArrivedAt = 0.0f, spotLogAt = -100.0f;
		Vector spotPos = Vector( 0, 0, 0 ), spotLook = Vector( 0, 0, 0 );
		int spotRound = -1, viewCount = 0, sneakKeepEnt = 0;
		bool inApproach = false, targetBlindBusy = false;
		int spotWant = 0;
		tf_bot::GhostMission mission = tf_bot::GhostMission::None;
		// P15cu.6b: the led hostage (hunted by the HunterPick rule), the circle to a blind or busy target's back, the ambusher's intercept
		int hostEnt = 0, hostHunts = 0, hostHits = 0, hostWatchers = 0;
		bool hostWaiting = false, arcRun = false;
		float hostSeenAt = -100.0f, hostSince = -100.0f, hostPauseUntil = 0.0f, hostWaitSince = -100.0f, hostLogAt = -100.0f, hostSwingAt = -100.0f;
		Vector hostPos = Vector( 0, 0, 0 ), hostBackPt = Vector( 0, 0, 0 );
		float hostYaw = 0.0f, hostZoneU = 1e9f;
		bool hostLast = false;
		// P15cx.4 (H157): the near hostage: the route check cache (one search per 0.5 s), the hostages that are near now (a near-event each) and what happened to each
		int routeEnt = 0;
		float routeAt = -100.0f, routeU = -1.0f, routeBudgetAt = 0.0f;
		int nearEnt[8] = {};
		unsigned char nearState[8] = {};		// bit 0 went, bit 1 held logged
		int nearCount = 0;
		float nearLogAt = -100.0f;
		int nearLogEnt = 0;			// the hostage whose 'target' line was logged last (the line is not repeated while the go is held)
		bool nearWent = false, nearHeld = false;	// this near episode (the set was empty before): went / held was counted
		bool spotRoute = false;				// the hold spot is a route spot of the team (H142): no 45 s repick, no 'seen' leave
		int arcWaits = 0;
		float arcLogAt = -100.0f;
		Vector interceptPt = Vector( 0, 0, 0 );
		bool intercepting = false;
	};
	void GhostGroupOrder( int kind, int fromEnt, float now, const Vector *pos, int n, int target, int teammates, int enemies );		// P15cl.6: a mate's order (1 flee, 2 push); read at this bot's next step
	int GhostEnemiesNear( CBasePlayer *pl, float now, int *entOut, Vector *posOut, float *distOut, int maxOut ) const;		// P15cl.6: the Special Force players this bot and its group know (fresh, within kLowHealthEnemyM), nearest first
	bool GhostKnownSf( int sf, float &timeOut, Vector &posOut ) const;		// P15cl.5: this bot's newest Seen / LastSeen / Heard entry of a Special Force player (the group query reads it; nothing is written)
	const GhostRebel &RebelNow( void ) const { return m_gr; }
	float MoveCapNow( void ) const { return m_moveCap; }
	int GhostSneakPick( CBasePlayer *pl, float now, const int *ents, const float *distU, int n, int &watchersOut );		// P15cu.6 (D6.1): the mission target among the known Special Force players (0 none), reason in m_gr.sneakWhy
	bool GhostSneakMove( CBasePlayer *pl, const Vector &tpos, float dt );		// P15cu.6: the wait, the walk to the side point (pace, crouch), the flank entry; true when it took the command
	void GhostSpotUpdate( CBasePlayer *pl, float now, bool ambushOk );		// P15cu.6 (D6.6, D6.1 cover): the hold spot choice (tf_bot_ghost_ambush.cpp)
	int GhostNearHostagePick( CBasePlayer *pl, float now, int watchers );		// P15cx.4 (H157): the living hostage within 10 m, a clear line and a route of at most 15 m (0 none); counts the near-events
	int GhostHostagePick( CBasePlayer *pl, float now, int sneakEnt, int sneakWatchers );		// P15cu.6b (D7.1): the led hostage the HunterPick rule says to hit (its entity index, 0 none); (tf_bot_ghost_run.cpp)
	bool GhostHostageMove( CBasePlayer *pl, float dt );		// P15cu.6b: the sneak to the hostage's back and the knife swings at it (only while Special Force leads it); true when it took the command
	bool GhostSpotMove( CBasePlayer *pl, float dt );		// P15cu.6: the walk to the hold spot and the crouched hold; true when it took the command
	void GhostRebelStep( CBasePlayer *pl, float now );		// D10.3 - D10.9, 10 Hz (after the brain): run / walk / still, the attack test, the flee state
	void GhostNoticeBursts( CBasePlayer *pl, float now );		// P15cl.4 (D3): the guess of who a flashbang blinded
	int GhostGuessTarget( CBasePlayer *pl, float now, float &leftOut );
	bool GhostGroupHolds( CBasePlayer *pl, float now );		// P15cl.5 (D4): another member throws the group's flash, this one waits for the burst
	void GhostShareGuesses( CBasePlayer *pl, float now );		// P15cl.5 (D2): the guesses of the ghosts of this bot's group are its own too	// P15cl.4 (D4): the nearest guessed-blind player worth the run, 0 = none
	bool GhostRebelMove( CBasePlayer *pl, float dt );		// every frame: true when the flee, the wait, the circle or the stalk took this frame's command
#ifdef TF_DEV_TESTS
	void TestRebelReset( void ) { m_gr = GhostRebel(); m_moveCap = 0.0f; }
	void TestRebelSetResume( float t ) { m_gr.lastResume = t; }
	void TestSetPersonality( tf_bot::Personality p ) { m_personality = p; }		// P15cj.1 (tf_test_ghostrebel trait)
#endif
	// P15ci.5: the human-side bots of a Zombie match (tf_bot_zombie_run.cpp; the pure rules are game_shared/bot/tf_bot_zombie.h): groups and camp spots in the countdown, hunt or hold, back away, fire mode
	bool ZombieHuman( void ) const;		// a Zombie match is on and this bot is on the Human side (an infected bot is no longer one: P15ci.6 drives it)
	bool ZombieHolder( void ) const { return m_zHasHold && m_zRole != tf_bot::HumanRole::Hunter && ZombieHuman(); }		// holds a place: the countdown (no role yet) and a holder
	void ZombieHumanThink( CBasePlayer *pl, float now );		// 10 Hz, before the brain's tasks: the round sync (drift), the role, the hunt
	bool ZombieHumanMove( CBasePlayer *pl, float dt );		// every frame: true when the walk to the camp spot or the hold took this frame's command
	bool ZombieBackAway( CBasePlayer *pl, unsigned short buttons, float dt );	// FightStep: true when the bot stepped back from a zombie closer than 8 m (the buttons, a shot included, are sent)
	void ZombieNoteInfected( int serial );		// the zombie infection of this bot in round `serial` (counted once per round)
	tf_bot::HumanRole ZombieRole( void ) const { return m_zRole; }
	int ZombieGroup( void ) const { return m_zGroup; }
	int ZombieInfectedRounds( void ) const { return m_zInfectedRounds; }
	bool ZombieGrouped( void ) const { return m_zGrouped; }
	int ZombieBackSteps( void ) const { return m_zBackSteps; }
	bool ZombieArrived( void ) const { return m_zArrived; }
	float ZombieContactAt( void ) const;		// P15ci.5c (D6): the newest time this bot saw, heard or was hit by a living zombie (m_mem: Seen / LastSeen of a zombie, a Heard / Hit entry near one; the server's Server entries never count), -1 none
	float ZombieSeenAt( void ) const;		// the newest Seen / LastSeen of a living zombie (-1 none)
	float ZombieQuietS( float now ) const;		// the quiet time of this bot's group (its own clock when it has no group)
	// P15cp.3: a zombie bot's failed jump link is tried again soon (the fail ring is per bot, 8 entries)
	bool ZombieJumpLink( int from, int to ) const;		// a zombie bot and the link is a jump / crouch-jump link (the retry rule, never a map-wide report)
	float ZombieAvoidS( int from, int to, float todayS );	// the avoid of a failed link in seconds: records the fail; todayS for anything but a zombie bot's jump link
	struct ZLinkFail { int from = -1, to = -1; float at = -1000.0f; };
	ZLinkFail m_zLinkFail[8];
	int m_zLinkFailNext = 0;
	bool ClimbCareful( void ) const;		// P15ci.5c (D9): the careful climb of the balcony route (land on the ledge, slow approach, 4 s stuck window, no strafe on a jump link): a zombie bot or a human bot of a Zombie match
	float ZombieHuntStartAt( void ) const { return m_zHuntStartAt; }
	// P15ci.5d: a careful climber on a tight jump link takes off from the planned run-up (tf_bot_climb_run.cpp) and the human bots learn their high-ground trips (B5, C3)
	struct ClimbRun
	{
		int from = -1, to = -1, state = 0, tries = 0, triesFrom = -1, triesTo = -1;		// state: 0 none, 1 approach / queue, 2 align, 3 run, 4 air, 5 back
		float startedAt = -1.0f, stateAt = -1.0f, takeoffAt = -1.0f, activeS = 0.0f, lastAt = -1.0f, linkFirstAt = -1.0f, triesAt = -100.0f, takeAlong = 0.0f, takeLat = 0.0f, takeSpeed = 0.0f, queuedAt = -1.0f, logAt = -100.0f, byFollowerAt = -1.0f;
		bool queued = false, tookOff = false, claimed = false, byFollower = false;
	};
	struct HighTrip
	{
		bool active = false;
		int dest = -1, triesMax = 0;
		tf_bot_learn::TripKey key = {};
		float startedAt = 0.0f, T80 = 0.0f, P = 0.0f, routeU = 0.0f, climbS = 0.0f;
	};
	const ClimbRun &ClimbNow( void ) const { return m_climb; }
	const HighTrip &TripNow( void ) const { return m_zTrip; }
	void ZombieTripBegin( CBasePlayer *pl, int dest, const tf_bot_learn::TripKey &key, float T80, float P, float routeU, float now );
	void ZombieTripEnd( CBasePlayer *pl, tf_bot_learn::TripResult r, const char *why );
	void ZombieGiveUpCheck( CBasePlayer *pl, float now );		// C3, 10 Hz
	void ZombieUpgradeTo( CBasePlayer *pl, int node, const Vector &pos, bool countdown );		// C2: the group's new place
#ifdef TF_DEV_TESTS
	void TestZombieGoto( int node );		// P15ci.5c: the bot holds this node from now on (a scene)
	void TestZombieSetTrait( tf_bot::Personality p ) { m_basePersonality = p; m_personality = p; }		// P15ci.5c: the scene sets the trait (the drift base too)
#endif
	void ZombieLateLog( CBasePlayer *pl ) const;		// P15ci.5b: the countdown ended and this member is not at its place: why
	tf_bot::Personality BasePersonality( void ) const { return m_basePersonality; }
	float ZombieHoldDistM( CBasePlayer *pl ) const;		// metres from the hold position (0 = none)
	// P15ci.6: the zombie bots (tf_bot_zombie_ai_run.cpp; the pure rules game_shared/bot/tf_bot_zombie.h, the team tf_bot_zombie_team.cpp)
	struct ZombieAi
	{
		bool on = false, arrivedFlee = false, pathRejected = false, searching = false, swarmRush = false, wayBlocked = false, lsLogged = false;
		tf_bot::ZombieState state = tf_bot::ZombieState::Roam, prev = tf_bot::ZombieState::Roam;
		tf_bot::LastStandWhy why = tf_bot::LastStandWhy::None;
		int target = 0, planFails = 0, dodgeGren = 0, dodgeAct = 0, sprints = 0, fleeTries = 0;
		Vector planPos = Vector( 0, 0, 0 );
		float since = 0.0f, targetAt = -100.0f, huntAt = -100.0f, nearestU = 1e9f, targetU = 1e9f, fleeRetryAt = 0.0f, spotCheckAt = 0.0f, planAt = -100.0f, stuckSince = -1.0f;
		float dodgeUntil = 0.0f, dodgeYaw = 0.0f, logAt = -100.0f, noHiddenUntil = 0.0f, healStartAt = 0.0f, fleeStartAt = 0.0f;
		bool seenAny = false, seenByTarget = false, runNow = false, rushSwarm = false, allBlocked = false;
		int comp = -1, stalkFrames = 0, hitBy = 0, straights = 0;		// stalkFrames / stalkMaxSpeed: the frames of the stalk within 20 m and the fastest step there (the stalkrun stage); hitBy (P15cp.2 D2.5): the last human that hit this bot, at hitByAt
		float compAt = -100.0f, stalkMaxSpeed = 0.0f, stalkLogAt = -100.0f, hitByAt = -100.0f, pauseSince = -1.0f, pauseLogAt = -100.0f, pauseMax = 0.0f, pauseSum = 0.0f, stillSince = -1.0f, straightUntil = 0.0f, onAt = 0.0f;		// onAt: the time this zombie's plan first ran (the swarmrush stage skips bots infected after the pick)		// noHiddenUntil (D2.4): a stalk with no path rushes until then; pauseSince: the test build's pause metric
		int nemLogged = 0;		// P15cs.4: the last target a nemesis bot logged
		int hvEnt = 0, hvLogged = 0; float hvSeenAt = -100.0f, hvTakenAt = 0.0f; tf_bot::VisibleKit hvKit = tf_bot::VisibleKit::Light;		// P15cp.5: the lone human taken as high-value, when last seen, what he showed
		char why2[16] = "";		// the words of the last state change
		int stateChanges = 0, rushes = 0, flees = 0, heals = 0, resumes = 0, lastStands = 0, dodges = 0;
	};
	const ZombieAi &ZombieNow( void ) const { return m_za; }
	void ZombieThink( CBasePlayer *pl, float now );		// 10 Hz in BrainDecide: the state of a zombie bot (P15cp.2: last stand > flee / heal > engage / rush > stalk > roam) and the skill
	bool ZombieMove( CBasePlayer *pl, float dt );		// every frame: true when the dodge, the flee, the heal, the blocked approach or the stalk took this frame's command
#ifdef TF_DEV_TESTS
	void TestZombiePauseReset( void ) { m_za.pauseMax = 0.0f; m_za.pauseSum = 0.0f; m_za.pauseSince = -1.0f; }
	bool HasTask( tf_bot::TaskId id ) const { return m_tasks.Has( id ); }
	void TestZombieAiReset( void ) { m_za = ZombieAi(); m_gr = GhostRebel(); }
	void TestZombieForceState( tf_bot::ZombieState s ) { m_za.state = s; m_za.since = gpGlobals->time; }
	void TestClearAvoids( void ) { m_blacklist.Clear(); for( int i = 0; i < 8; i++ ) m_zLinkFail[i] = ZLinkFail(); }	// P15cp.3 (tf_test_zreach): every trial starts with no avoided link
	void TestZombieHoldHere( CBasePlayer *pl );		// P15cp.3 (tf_test_zreach holder=bot): a human bot holds where it stands, as a holder, for the whole trial
#endif
#ifdef TF_DEV_TESTS
	void TestZombieReset( void ) { m_zBackSteps = 0; }
	void TestZombieApplyDrift( int serial );		// the round-start drift for the infected rounds counted so far
#endif
	void SetShuttle( int m ) { m_devShuttle = m; }	// P15ct.9 test build: 1 = run forward and back along its view yaw, 2 = the same ducked (crouch-walk); 0 = off
	void DevSetView( float yaw ) { m_viewYaw = yaw; m_viewPitch = 0.0f; }	// test build (P15cx.3): the bot looks along this yaw now
	void SetStand( bool s ) { m_stand = s; }	// test build: it sees, aims and fires but never walks	// test build: stand or crouch while paused

private:
	enum class Roam : unsigned char { Dead, NeedGoal, Walking, Pausing, Hold };

	CBasePlayer *Player( void ) const;
	void RunDead( CBasePlayer *pl, float dt );
	void RunAlive( CBasePlayer *pl, float dt );
	void RunHold( CBasePlayer *pl, float dt );
	bool PlanTo( CBasePlayer *pl, int goal );
	// P15cg.1: the same search, its result returned; Found starts the follower. ignoreLearned = a fresh attempt past the map-wide blocks (the Retry step)
	tf_nav::SearchResult PlanToResult( CBasePlayer *pl, int goal, bool ignoreLearned );
	// P15cg.1: no progress on a walk (tf_bot_reroute.h): the watch is fed by StepWalk, the failed stretch is avoided for the round, then the ladder
	void NoteWalkProgress( CBasePlayer *pl, const tf_nav::Steer &s, float fwd, float side );
	tf_bot_reroute::LinkRef m_rrFail[2];
	int m_rrNFail = 0;
	tf_bot_reroute::WalkKind m_rrKind = tf_bot_reroute::WalkKind::Roam;
	void OnNoProgress( CBasePlayer *pl, bool again );
	tf_bot_reroute::WalkKind CurrentWalkKind( void ) const;
	bool OtherTarget( tf_bot_reroute::WalkKind k, bool apply );	// the D1.6 table: another target of the same mission (apply = take it); false = none
	bool OtherSite( bool apply );
	bool OtherVipZone( bool apply );
	bool OtherRoam( bool apply );
	bool OtherEscape( bool apply );
	bool OtherFlee( bool apply );
	void ClearRerouteRound( void );		// a new round, a spawn, a new graph: the round's avoids, the vetoes and the watch are gone
	bool RerouteWaiting( void ) const { return tf_bot_reroute::Waiting( m_rrLadder, gpGlobals->time ); }
	bool PickGoal( CBasePlayer *pl );
	bool Replan( CBasePlayer *pl );
	void HandleStuck( CBasePlayer *pl, const tf_nav::Steer &s );
	void StepWalk( CBasePlayer *pl, float dt );
	// phase B (tf_bot_brain.cpp)
	void BrainDecide( CBasePlayer *pl, float now );
	int ReactForcedTarget( void ) const;		// P15bb.2: the attacker while he is in view during a reaction, else -1
	void ReactTick( CBasePlayer *pl, float now, bool haveSeen );	// P15bb.2: the reaction state machine (after the target pick)
	void AnswerStep( CBasePlayer *pl, float dt );		// P15bb.2: the AnswerHit task: stand, turn toward the shot
	void ReactAnswerLog( float now, int target );		// the first aimed shot at the attacker
	void RunTask( CBasePlayer *pl, float dt );
	void FightStep( CBasePlayer *pl, float dt );
	// P15cf.4 (tf_bot_tactics_run.cpp)
	bool WantTriggerMode( CBasePlayer *pl, int mode, float now, bool targetInSight );		// P15ct.1 (R1): always true (the bot never holds fire for a switch); the switch runs between contacts (tf_bot::StepModeSwitch)
	void ModeUpkeep( CBasePlayer *pl, float now );		// P15ct.1 (R1): the 10 Hz tick with no enemy Seen: the fire mode the weapon wants for the last contact's band
	bool CloseInStep( CBasePlayer *pl, const tf_bot::Entry &te, float dist, float dt, unsigned short buttons );	// D4.6: true when it moved this tick
	int PickCoverHop( CBasePlayer *pl, const Vector &enemyEye, float distToEnemy );
	void TacticsLog( CBasePlayer *pl, float now );
	// P15cf.5 (tf_bot_tactics_run.cpp): hard / expert bots crouch to fire at medium and long range and stand up and take cover when outmatched
	bool CrouchWanted( CBasePlayer *pl, const Vector &aimPoint, bool firing, bool reloading, tf_bot::WeaponKind kind, tf_bot::Approach ap, float now );	// the final stand-and-shoot Send: true = hold the duck button
	void CrouchSet( bool on, const char *why );
	bool CheckOutmatched( CBasePlayer *pl, float now );	// a crouched bot hit by its target: true = it stood up and began the retreat (this tick is spent)
	// P15cf.9 (tf_bot_ghost_run.cpp)
	GhostSense m_ghs;
	GhostProbe m_gp;
	bool GhostProbeStart( CBasePlayer *pl, float now, CBasePlayerWeapon *w, int wclass, int clip );	// P15cl.3 (D3): the gap is over: pick a point; true = the Probe phase began
	void GhostProbeEnd( CBasePlayer *pl, float now, const char *why );	// back to Listen, the next probe one gap later
	bool GhostEvidenceNear( CBasePlayer *pl, float now, Vector &at );	// a sign of a ghost near (own, fresh) or a Special Force player killed by one within kEvidenceNearM
	void GhostEvidence( const Vector &at, float now );
	int m_gsShotsTotal = 0, m_gsChecks = 0, m_gsAttacks = 0, m_gsModes = 0;
	float m_gsLastUntil = 0.0f, m_gsLastHitAt = -100.0f, m_gsLastEnd = -100.0f;
	void GhostEndAttack( const char *why, float now );
	// P15cf.10 (tf_bot_ghost_run.cpp)
	GhostRebel m_gr;
	float m_moveCap = 0.0f;		// > 0: Send caps the horizontal command (D10.3: the walk)
	bool m_capFree = false;		// this command is a jump, a ladder or a swim step: no cap
	int PickFleeSpot( CBasePlayer *pl );		// D10.8: 1 chosen (m_gr.fleeNode), 0 none, -1 the path budget of this frame is spent (ask again)
	void GhostRebelResume( float now, const char *why );
	bool GhostAttackFire( CBasePlayer *pl, float dt, float now );	// D9.8: the fight at the attack point
	// P15bb.3: the aimed shot's direction: the accuracy of the difficulty and the weapon in hand as a hit share at 20 m (tf_bot_aim.h); acc and cone are returned for the log
	tf_bot::Vec3 AimShot( CBasePlayer *pl, int targetEnt, const tf_bot::Vec3 &axis, float distU, float timeOnTarget, float rollA, float rollB, float &acc, float &cone );
	void MeleeFightStep( CBasePlayer *pl, const tf_bot::Entry &te, float dt );		// P15as.4: the knife in hand: approach into reach, then slash; P15cz.8 (G20): or stab when one stab kills (tf_bot_melee.h)
	// P15cz.8 (tf_bot_stab_run.cpp): the stab state, the one-hit judgement of a target and the buttons of a melee weapon in hand (attack and / or attack2)
	struct StabState
	{
		bool on = false, running = false;		// running: attack2 is held this frame (the wind-up, the hold, or a stab about to start)
		int target = -1;
		float startedAt = 0.0f, holdSince = -1.0f, predicted = 0.0f, strike = 0.0f, callAt = -10.0f;
		int logTarget = -1, logDecision = -1;
		tf_bot_melee::Step lastStep = tf_bot_melee::Step::None;
		tf_bot_melee::OneHitIn lastIn = {};
		tf_bot_melee::OneHitOut lastOut = { false, 0.0f, tf_bot_melee::StabWhy::TooHealthy };
	};
	StabState m_stab;
	tf_bot_melee::OneHitOut JudgeStabFor( CBasePlayer *pl, CBaseEntity *target, float reachDist );
	unsigned short MeleeButtons( CBasePlayer *pl, CBaseEntity *target, const tf_bot::MeleeFireInput &in, const tf_bot::MeleeFireOutput &fire, float now );
	void LogStabDecision( CBasePlayer *pl, int targetIdx, bool stab, float dist );
	// P15cj (tf_bot_climb.h): a zombie chases a target on higher ground: the goal node it can walk to, the last leg (a jump or a crouch-jump up a ledge) and the hop under a target out of reach
	int ApproachNode( const Vector &point, bool loose );
	bool ClimbStep( CBasePlayer *pl, const Vector &targetFeet, bool crouchJump, float dt );
	void HopUnderStep( CBasePlayer *pl, const Vector &targetFeet, float dt );
	bool FindLedge( CBasePlayer *pl, const Vector &targetFeet, Vector &landing );		// the best ledge within 2.4 m to climb toward a target out of reach
	float m_climbRef = 0.0f, m_climbRefAt = -1.0f, m_climbLastAt = -10.0f, m_climbOffUntil = 0.0f, m_hopAt = 0.0f, m_climbLogAt = 0.0f;
	int m_climbs = 0, m_climbGiveUps = 0, m_hops = 0, m_ledges = 0;
	Vector m_ledgeAt = Vector( 0, 0, 0 );
	float m_ledgeFoundAt = -10.0f;
	bool m_ledgeOk = false;
	void HuntStep( CBasePlayer *pl, float dt );
	void CoverStep( CBasePlayer *pl, float dt );
	void RetreatStep( CBasePlayer *pl, float dt );		// P15ba.9 (tf_bot_retreat.cpp)
	int PickRetreat( CBasePlayer *pl );		// 1 chosen, 0 none, -1 ask again next frame
	void BackAway( CBasePlayer *pl, float dt );
	void BlindFireStep( CBasePlayer *pl, float now, const Vector &threat, bool &attack );
	void BlindCheck( CBasePlayer *pl, float now );		// the 10 Hz sight edge (called by BrainDecide)
	// P15ba.10 (tf_bot_grenade_run.cpp)
	void NoteKnown( float now );				// the last non-Server position of every enemy the bot knows (a Server note must never aim a grenade)
	void GrenadeStep( CBasePlayer *pl, float now, bool haveSeen );	// the 2 Hz opportunity check
	void ThrowStep( CBasePlayer *pl, float dt );		// the ThrowGrenade task
	void PickupStep( CBasePlayer *pl, float dt );
	// phase D (tf_bot_ammo.cpp)
	void AmmoStep( CBasePlayer *pl, float now, bool haveSeen, float nearest );
	bool LowAmmoPickup( CBasePlayer *pl, float now, CBasePlayerItem *low );	// the human's rule: find the nearest weapon in reach; true = the PickupItem task was pushed
	bool LastSeenStep( CBasePlayer *pl, float dt );		// FightStep without a sighting: fire through breakables at an enemy lost a moment ago; true = it acted
	float PathCostTo( CBasePlayer *pl, const Vector &point );
	void WeaponStep( CBasePlayer *pl, float now, bool enemyKnown, float dist );
	// phase C (tf_bot_mission_run.cpp)
	void MissionStep( CBasePlayer *pl, float now );
	void VipMissionStep( CBasePlayer *pl, float now, const tf_bot::MissionFacts &f );	// P15ba.6: the VIP round (tf_bot_mission_run.cpp)
	void VipMoveStep( CBasePlayer *pl, float dt );
	// P15cm.6: the hostage rescue round (tf_bot_hostage_run.cpp)
	void HostageMissionStep( CBasePlayer *pl, float now, const tf_bot::MissionFacts &f );	// the 10 Hz decision: the Special Force task (tf_bot::DecideHostageTask) or the Rebel guard
	void HostageMoveStep( CBasePlayer *pl, float dt );					// the MoveToPosition task of a Rescue / LeadOut bot: go to, call, go back for, lead out
	void HostageCallStep( CBasePlayer *pl, float dt );					// aim at the hostage, press Use (the same call as a human's)
	void HostageLeadStep( CBasePlayer *pl, float dt );					// walk to the nearest rescue zone on the hostage's links, walk when the followers lag
	void SetPlanMode( bool hostage );							// the ability mask and link cost the next plans use (the hostage's, or the player's)
	bool HostageRolePushed( void ) const { return m_hostageActive; }
	// P15cm.7: the Special Force flank / distract plan (tf_bot_flank_run.cpp): true while this bot's walk is the plan's (a flanker's hops, a distractor's hold, the second wave's wait)
	bool FlankStep( CBasePlayer *pl, float dt );
	CTfBot *CoverLeader( void );					// P15cm.7: the teammate leading followers that this bot covers when it has nothing to rescue
	void HostageCoverStep( CBasePlayer *pl, float dt );
	// P15cx.2 (H135 to H138, H154): the Special Force attacker and the rescuer of a hostage round (tf_bot_attack_run.cpp)
	void AttackDecide( CBasePlayer *pl, float now );					// the 10 Hz phase of an attacker (sweep, sweep back, hold the zone, hunt) and its role
	void AttackStep( CBasePlayer *pl, float dt );						// the walk of the Attack role: its route, the zone entrances, the long hall holds of a long-rifle attacker
	bool AttackChaseBlocked( const Vector &target ) const;				// the attacker may not chase a target that far off its route (H137)
	bool GroupAttackerStep( CBasePlayer *pl, float dt );				// P15cx.11: a member of a rescuer's group (gathers, guides, walks point, or holds its ring sector)
	bool GroupRescuerStep( CBasePlayer *pl, const float ( *pts )[3], int n, float myAlong, float dt );	// P15cx.11: the rescuer of a group walks last
	void GroupWalkAlong( CBasePlayer *pl, const float ( *pts )[3], int n, float myAlong, float targetAlong, float dt );	// P15cx.11 (H193): the route walk with the stuck fix
	void GroupStuckTick( CBasePlayer *pl, const Vector &feet, float myAlong );	// P15cx.11 (H193): the stuck watchdog of a group walk
	bool GhostPaceGate( CBasePlayer *pl, float dt );				// P15cx.11 (H196 G5): true = hold this tick
	bool RescueRouteStep( CBasePlayer *pl, float dt );					// a rescuer leading along the route the plan chose; false = no route walk (the zone logic goes on)
	// P15cx.6 (H173 to H175, fixes 1 to 3): the guard, the rescuer's leash, the call from a stall, the walk through a small zone (tf_bot_attack_run.cpp, tf_bot_hostage_run.cpp)
	void GuardDecide( CBasePlayer *pl, float now );						// the 10 Hz role of a guard (tf_bot_flank_run: Role::Guard)
	void GuardStep( CBasePlayer *pl, float dt );						// the walk of a guard: cover the group while the rescuer collects, 5 m ahead of him on the lead
	bool RoleAllowsTarget( const Vector &enemyPos, float distToMe );			// H173 / H175: may this leashed rescuer or guard engage an enemy there (false: watched, not engaged)
	bool RoleMayThrowAt( const Vector &at );						// H173 / H175: a leashed rescuer throws nothing, a guard only at an enemy within 20 m of the group
	bool LeadThroughStep( CBasePlayer *pl, float dt, int followers );			// fix 3: in a zone too small for his file of followers the leader walks through it and on; true = this tick's move is decided
	bool m_rescueLeash = false;				// P15cx.6: a bot rescuer before he leads (new rules)
	float m_firstFollowAt = -1.0f;				// fix 1: when his first follower came (this lead)
	bool m_collectEndLogged = false;
	int m_collectLogKeep = -1, m_collectLogTask = -1;
	float m_collectLogAt = -100.0f;
	int m_ringEnt[16] = {};					// fix 1: the hostages that were in the collect ring at the last think
	int m_ringN = 0;
	struct GotoProgress { int ent = 0; float best = 0.0f, stalledS = 0.0f, lastAt = -100.0f; };
	GotoProgress m_gotoProgress[16];			// fix 1: the give-up clock per hostage (a target switch never restarts it)
	float m_stallRefLeft = -1.0f, m_stallRefAt = -100.0f;	// fix 2: the way left 2 s ago
	int m_stallRefEnt = 0;
	float m_stallRefStraight = 0.0f, m_stallBanUntil = 0.0f;
	int m_stallBanEnt = 0;
	int m_stallCalls = 0, m_throughCount = 0;
	Vector m_zoneEntry = Vector( 0, 0, 0 );		// fix 3: where the leader came into the zone
	bool m_zoneEntryValid = false;
	bool LeadThroughBegin( CBasePlayer *pl, int followers );	// fix 3: start the walk through the zone when the file does not fit (or a follower is still outside after 3 s)
	bool NewRescueRules( void ) const;					// P15cx.6: the plan is the rescue plan and the new rules are on (not tf_dev_rescue_old 1)
	bool m_stallCall = false;				// fix 2: the next call is made from where he stands
	float m_stallCallUntil = 0.0f;
	int m_guardMove = -1;					// H175: the last logged guard move
	float m_guardLogAt = 0.0f, m_guardFightLogAt = 0.0f;
	int m_throughTurns = 0;					// fix 3: the walk-through: the crossings made
	float m_throughSince = -1.0f, m_throughWaitAt = -1.0f, m_throughLogAt = 0.0f;
	bool m_through = false;
	Vector m_guardSpot = Vector( 0, 0, 0 ), m_guardSpotAnchor = Vector( 0, 0, 0 );		// H175: the cover spot a guard holds and the group place it was chosen for
	bool m_guardSpotValid = false;
	Vector m_throughTarget = Vector( 0, 0, 0 ), m_throughDir = Vector( 1, 0, 0 );
	int AttackPhaseNow( void ) const { return m_attackPhase; }
	unsigned char m_attackPhase = 0;							// tf_bot_escort::AttackPhase
	bool m_attackHeadZone = false;
	int m_attackPlan = -1, m_attackRoute = -1, m_attackGroup = -1;
	float m_attackBest = -1.0f, m_attackBestAt = 0.0f, m_attackLastAt = -100.0f;
	float m_rescueBest = -1.0f, m_rescueBestAt = 0.0f, m_rescueLastAt = -100.0f;		// P15cx.6: the rescuer's progress along his route (the walk aims further ahead while it stalls, as the attacker's does)
	float m_attackLogAt = 0.0f, m_hallZoomAt = -100.0f, m_hallHeldSince = -1.0f, m_rescueLogAt = 0.0f, m_rescueWaitStart = -1.0f;
	unsigned int m_hallDone = 0;
	int m_attackLastPhaseLogged = -1;
	// P15cq.9: the Rebel defence of a hostage round (tf_bot_hostage_run.cpp)
	bool GuardRole( void ) const { return m_role == tf_bot::Role::GuardHostages || m_role == tf_bot::Role::HoldZone || m_flankerPush || m_role == tf_bot::Role::GuardRescue || m_rescueLeash; }	// P15ct.4: the roles with a guard area (a post, a leash)
	void HostageHunterStep( CBasePlayer *pl, float dt );					// a hunter walks to the Special Force leader of a rescue, or shoots his hostage when the pick says so
	bool HostageShootStep( CBasePlayer *pl, float dt );					// the hunter aims at the led hostage and fires (true = this tick's move and fire are decided)
	void HunterDecide( CBasePlayer *pl, float now );					// P15cv.5: the 10 Hz goal of a Rebel hunter or holder (tf_bot::RebelHunterGoal, RebelShootsHostage)
	bool RebelHostageFire( CBasePlayer *pl, float dt );				// P15cv.5: a Rebel bot shoots the hostage its goal names (true = this tick is decided)
	bool ChooseKnownGroup( CBasePlayer *pl, float now );			// P15cv.5: the nearest known hostage group it can reach (m_huntTarget); false = none reachable
	int GuardLeashStep( CBasePlayer *pl, const tf_bot::Entry &te, float dt );		// D9.3: 0 = the guard may chase / fire from its post, 1 = handled (a knife stands), 2 = it must walk back (GuardLeashMove, after the fire decision)
	void GuardLeashMove( CBasePlayer *pl, const tf_bot::Entry &te, unsigned short buttons, bool attack, float dist, float dt );		// P15ct.1 (R4): the walk back to the post, the shot fired on the way
	int PickGuardPost( CBasePlayer *pl, const Vector &centre );				// D9.2: a cover / camp node within 15 m of the group that sees an entrance, not taken by a teammate
	void RemoveMissionTasks( void );
	void MoveStep( CBasePlayer *pl, float dt );
	void CampStep( CBasePlayer *pl, float dt );
	void AmbushCampStep( CBasePlayer *pl, float dt );					// P15cx.3: walk to the ambush spot, then watch the route toward where Special Force come from
	void DropGuardStep( CBasePlayer *pl, float dt );		// P15cf.1: stand in cover with a line of sight to the dropped C4 (tf_bot_mission_run.cpp)
	int PickGuardSpot( CBasePlayer *pl, const Vector &bomb, bool &los, bool &cover, int &traced );
	void PlantStep( CBasePlayer *pl, float dt );
	void DefuseStep( CBasePlayer *pl, float dt );
	void EscapeStep( CBasePlayer *pl, float dt );
	void BreakStep( CBasePlayer *pl, float dt );
	void HandleObstacle( CBasePlayer *pl, const tf_nav::Steer &s );
	int PickCamp( CBasePlayer *pl, const Vector &centre );
	bool HasC4( CBasePlayer *pl );
	bool SelectC4( CBasePlayer *pl );
	void Look( CBasePlayer *pl, const Vector &point, float dt, float rateScale = 1.0f );
	bool WalkTo( CBasePlayer *pl, const Vector &point, float dt, bool direct, bool loose = false );		// loose (P15cf.1): a point the hull probe does not reach walks to the nearest node within 300 u
	void Send( CBasePlayer *pl, float forward, float side, float up, unsigned short buttons, float dt );
	float Avoid( CBasePlayer *pl, float moveYaw ) const;
	int SpacingMates( CBasePlayer *pl, tf_bot::Mate *out, int max ) const;		// P15bb.5: the living teammates (humans included) as spacing mates
	void SpacingTick( CBasePlayer *pl, float now );		// 10 Hz, called by BrainDecide: the state, the radius, the logs
	void SpacingWalkInput( CBasePlayer *pl, float moveYaw, float speed, float dt, float &fwd, float &side );	// a walking bot waits for or steps aside from a teammate
	bool SpacingSlideStep( CBasePlayer *pl, const Vector &aim, bool attacking, bool burstWait, float dt );	// a fighting, standing bot slides apart between shots; true = it moved
	bool SpacingNodeTaken( CBasePlayer *pl, const Vector &floor ) const;	// a node within the radius of a teammate (D6)
	bool SpacingStepClear( CBasePlayer *pl, float yaw ) const;
	// P15bb.7: shield cover (tf_bot_cover_run.cpp)
	void FollowTick( CBasePlayer *pl, float now );		// 10 Hz from BrainDecide: the end checks, the task, the stats
	void FollowStep( CBasePlayer *pl, float dt );		// the FollowShield task: walk to the slot, face the cover direction
	bool FollowSlotNow( CBasePlayer *pl, Vector &slot, Vector &faceAt );	// the slot behind the holder (D4), cached 0.2 s; false: no holder
	bool FollowActiveNow( CBasePlayer *pl, CBasePlayer *holder, float now ) const;		// D3 inputs for this bot and this holder
	bool FollowMissionTask( CBasePlayer *pl );
	bool FollowKeepSlot( CBasePlayer *pl, unsigned short buttons, const Vector &targetPos, int targetEnt, float dt );	// FightStep: stay within kFollowFightTol of the slot while aiming; true = it moved
	void FollowFlipSide( float now, const char *why );

	edict_t *m_edict;
	int m_index;
	tf_bot::Difficulty m_difficulty;
	tf_bot::Personality m_personality;
	tf_bot::Personality m_basePersonality = tf_bot::Personality::Normal;		// P15ci.5 (D5.3): the trait the bot was made with; m_personality drifts in a Zombie match
	tf_bot::HumanRole m_zRole = tf_bot::HumanRole::None;
	int m_zGroup = -1, m_zInfectedRounds = 0, m_zInfectedSerial = -1, m_zSerial = -1, m_zRoleSerial = -1, m_zBackSteps = 0, m_zHoldNode = -1, m_zHuntEnt = 0;
	int m_zPlanFails = 0, m_zSlotRev = 0;		// P15ci.5d: the group place revision this bot has taken (an upgrade raises it)
	float m_zBlockedSince = -1.0f;		// P15ci.5b: since when this bot has been held up near its place (-1 none)
	bool m_zLateOk = false, m_zHuntFought = false, m_zPathDone = false, m_zGrouped = false, m_zArrived = false, m_zHasHold = false, m_zCrouch = false, m_zWasHuman = false;
	Vector m_zHoldPos = Vector( 0, 0, 0 );
	float m_zOwnContactAt = -1.0f, m_zHuntStartAt = -1.0f, m_zLastZombieSeenAt = -1.0f;		// P15ci.5c: the quiet clock of a bot with no group, the start of the hunt, the last zombie it saw
	float m_zBackLogAt = -100.0f, m_zModeLogAt = -100.0f, m_zHuntLogAt = -100.0f, m_zHuntAt = -100.0f;
	int m_zLogMode = -1;
	void ZombieSetHold( CBasePlayer *pl, const Vector &pos, int node );
	ClimbRun m_climb;		// P15ci.5d (A2, A3)
	int m_climbHoldFrom = -1, m_climbHoldTo = -1;		// the link this bot landed from and still holds shut until it has left the far floor (the next climber would land on it)
	float m_climbHoldUntil = 0.0f, m_climbLandedAt = -100.0f;
	HighTrip m_zTrip;		// P15ci.5d (B5, C3)
	bool ClimbStep( CBasePlayer *pl, float dt );		// A2: true when the climb executor drove this frame
	void ClimbEnd( CBasePlayer *pl, bool keepTries );
	void ClimbMove( CBasePlayer *pl, const Vector &target, float speed, float lookYaw, bool back, unsigned short buttons, float dt );
	void ClimbMoveImpl( CBasePlayer *pl, const Vector &target, float speed, float lookYaw, unsigned short buttons, float dt );
	bool HighSpotRouteExists( CBasePlayer *pl, int node );		// A5: a route to the node exists even past the learned closures and this bot's own avoids
	ZombieAi m_za;		// P15ci.6
	const tf_nav::ILinkCost *m_planCost = nullptr;		// P15ci.6: a plan made now uses this link cost (the stalk's view cost) instead of the break cost
	void ZombieSetState( tf_bot::ZombieState s, const char *why, float now );
	void ZombieHunt( CBasePlayer *pl, int ent, float now );		// the HuntEnemy task toward a human (refreshed every half second)
	void GunGameStep( CBasePlayer *pl, float now );		// P15cz.4 (D4.4): the knife-stage rush (10 Hz, after BrainDecide)
	bool ZombieDodgeFrag( CBasePlayer *pl, float now, bool exempt );
	Roam m_state = Roam::Dead;
	bool m_paused = false;
	bool m_kicking = false;
	bool m_forceDuck = false;
	bool m_devDriveOn = false, m_devDriveDuck = false, m_devDriveDirect = false;		// P15ct.7 (test build): DevDrive
	Vector m_devDrivePt, m_devDriveGoal;
	float m_devDriveCap = 0.0f, m_devDriveStuckAt = 0.0f;
	Vector m_devDriveLast;
	bool m_stand = false;
	int m_devShuttle = 0;	// P15ct.9 test build
	bool m_pressLogged = false;
	float m_respawnAt = 0.0f;
	float m_pauseUntil = 0.0f;
	float m_retryAt = 0.0f;
	tf_bot::RoamProgress m_roamProgress;	// P15bc.2: the bot walks its roam destination but stays on the spot
	void AbandonRoamGoal( const char *why );	// P15bc.2: drop the roam destination (avoided for a while), pick another
	tf_bot::RoamStuckCount m_roamStuck;		// P15bc.2: stuck re-plans on the current roam destination
	int m_avoidGoal = -1;					// P15bc.2: a roam destination dropped for being stuck on it, skipped until m_avoidUntil
	float m_avoidUntil = 0.0f;
	float m_holdTurnAt = 0.0f;
	float m_holdYaw = 0.0f;
	float m_viewYaw = 0.0f, m_viewPitch = 0.0f;
	bool m_viewInit = false;
	int m_goalNode = -1;
	int m_devGoal = -1;						// P15cb.6 test: a node the evidence sends this bot to
	int m_stuckSteps = 0;
	float m_jumpAt = 0.0f;
	float m_unstuckSide = 1.0f, m_nudgeUntil = 0.0f;		// bot-stuck-crouch-jump: the side of the first nudge; the running nudge
	bool m_nudgeAirDuck = false, m_nudgeDuck = false;
	float m_strafeUntil = 0.0f, m_strafeDir = 1.0f;
	float m_lastFrameTime = 0.0f;
	tf_nav::PathFollower m_follower;
	tf_nav::EdgeBlacklist m_blacklist{ tf_nav::kMaxBlacklist };		// P15cg.1: 16 entries: the 30 s ones of the short stuck rule and the round's no-progress avoids
	// P15cg.1: the no-progress rule
	tf_bot_reroute::Watch m_rrWatch;
	tf_bot_reroute::Ladder m_rrLadder;
	float m_rrNextTick = 0.0f, m_rrLastAt = 0.0f, m_stuckAt = -100.0f;
	bool m_rrPending = false;			// a no-progress decision waits for a free search slot
	bool m_rrWaitActive = false;		// the 5 s wait of the ladder runs
	tf_bot_reroute::WalkKind m_walkKind = tf_bot_reroute::WalkKind::Count;		// set by a walker just before WalkTo; Count = derive from the task
	int m_walkSite = -1;				// the site the Site walk of this frame goes to
	unsigned m_siteVeto = 0, m_vipZoneVeto = 0;		// the sites / VIP escape zones given up for the round (a bit each)
#ifdef TF_DEV_TESTS
	bool m_rrHeld = false;				// tf_dev_bot_hold_move: this frame's walk command is dropped
public:
	int RerouteCount( int what ) const;		// tests: 0 no-progress events, 1 reroute, 2 other-target, 3 retry, 4 wait
	const tf_nav::EdgeBlacklist &Blacklist( void ) const { return m_blacklist; }
	const tf_bot_reroute::Ladder &RerouteLadder( void ) const { return m_rrLadder; }
	unsigned SiteVeto( void ) const { return m_siteVeto; }
	int FollowNode( void ) const { return m_follower.CurrentNode(); }
	int FollowPrev( void ) const { return m_follower.PrevNode(); }
private:
	int m_rrCount[5] = {};
#endif
	// phase B
	tf_bot::Memory m_mem;
	tf_bot::TaskStack m_tasks;
	Percept m_pc = {};
	float m_nextPerception = 0.0f, m_nextBrain = 0.0f, m_nextWeapon = 0.0f, m_nextReload = 0.0f;
	int m_targetEnt = -1;
	float m_targetSince = 0.0f, m_targetLostAt = 0.0f, m_hitAt = -100.0f;
	HitReact m_react;		// P15bb.2
	float m_hitIgnoredAt = -100.0f;
	bool m_triggerDown = false;
	Vector m_huntPos = Vector( 0, 0, 0 );
	float m_huntUntil = 0.0f;
	Vector m_itemPos = Vector( 0, 0, 0 );
	int m_itemEnt = -1;
	float m_itemUntil = 0.0f;
	float m_coverUntil = 0.0f;
	float m_replanAt = 0.0f;
	int m_lastWalkGoal = -1;		// bot-roam-loop-fix: the goal node of the last WalkTo search and its time (tf_bot_replan.h)
	float m_lastWalkAt = -100.0f;
	float m_aimRollAt = 0.0f, m_aimRollA = 0.5f, m_aimRollB = 0.0f;
	int m_lastTask = -1;
	int m_firedFor = -1;
	int m_lastStyle = -1;
	// P15bb.5
	bool m_spacingOn = false, m_spacingBase = false;		// on = the rule applies now; base = on ignoring an exempt task (the node choice)
	float m_spaceRadius = tf_bot::kSpacingDist, m_spaceWait[33] = {}, m_slideAt = -100.0f, m_slideLeft = 0.0f, m_slideYaw = 0.0f;
	float m_spaceWidth = 999.0f, m_spaceLogAt = -100.0f, m_spaceNarrowAt = -100.0f;
	const char *m_spaceWhy = "calm";
	bool m_slideUrgent = false, m_spaceWould = false, m_testKnown = false;
	int m_spaceLink = 0;
	float m_spaceLinkAt = -100.0f, m_spaceHoldAt = -100.0f, m_spaceWaitAt = -100.0f, m_campRepickAt = -100.0f;
	// P15bb.7
	int m_followHolder = 0, m_followSide = 1;
	float m_followFlipAt = -100.0f, m_followReleasedAt = -100.0f, m_followSlotAt = -100.0f, m_followGapLogAt = 0.0f, m_followSideLogAt = -100.0f, m_followTickAt = 0.0f;
	Vector m_followSlot = Vector( 0, 0, 0 ), m_followFace = Vector( 0, 0, 0 ), m_followPlan = Vector( 0, 0, 0 );
	int m_followSideNow = 1;		// the side the slot is on now (1 right, -1 left, 0 behind, 2 loose)
	FollowStat m_fs;
	float m_holdLogAt = 0.0f, m_shotLogAt = 0.0f, m_huntDoneAt = 0.0f, m_meleeLogAt = 0.0f;
	float m_shotNewsAt = -100.0f;	// P15by.1: the time of the heard-shot news the hunt was last aimed at
	// phase C
	int m_round = -1;
	tf_bot::Role m_role = tf_bot::Role::None;
	int m_missionSite = -1;
	bool m_toBomb = false;			// P15cf.1: the Escort order goes to the dropped C4, not to the plan site
	int m_guardNode = -1, m_guardSeq = -1, m_guardArrived = -1;	// P15cf.1: the drop guard's spot, the drop it was picked for, the node the "arrived" line was logged for
	float m_guardRepickAt = 0.0f;
	bool m_wantC4 = false;
	int m_campNode = -1;
	int m_campArrived = -1;			// P15cb.3: the camp node the "TFBOT camp arrived" line was last logged for
	float m_campUntil = 0.0f, m_scanAt = 0.0f, m_scanYaw = 0.0f;
	Vector m_campLook = Vector( 0, 0, 0 );
	int m_searchK = 0, m_escapeNode = -1;
	float m_directUntil = 0.0f;
	bool m_plantLogged = false, m_defuseLogged = false;
	float m_plantStartAt = 0.0f, m_defuseStartAt = 0.0f;
	tf_nav::Blocker m_breakBlk = { -1, 0 };
	float m_breakUntil = 0.0f;
	Vector m_bombPos = Vector( 0, 0, 0 );
	float m_escapeTime = 999.0f;
	int m_defuseTarget = 0;
	int m_bombSrc = -1;
	float m_scanUntil = 0.0f;
	int m_scanNode = -1;
	int m_plantAborts = 0, m_relocK = 0, m_huntEnt = -1;
	bool m_ggRush = false;	// P15cz.4: the knife-stage rush is running
	int m_ggTarget = -1;
	float m_ggNextPick = 0.0f, m_ggLogAt = 0.0f, m_ggProgAt = 0.0f;

	bool m_relocate = false;
	bool m_arrived = false, m_headAim = false, m_hasFire = false, m_wantReload = false;
	float m_fireYaw = 0.0f, m_firePitch = 0.0f, m_lastSwitch = 0.0f;
	int m_wantedWeapon = 0;
	float m_wantUnzoomAt = 0.0f;
	// P15cm.6: the hostage rescue round
	struct EntSet { int e[16]; int n = 0; bool Has( int v ) const { for( int i = 0; i < n; i++ ) if( e[i] == v ) return true; return false; } void Add( int v ) { if( !Has( v ) && n < 16 ) e[n++] = v; } void Clear( void ) { n = 0; } };
	bool m_hostageActive = false;
	bool m_flankCtl = false;			// P15cm.7: the bomb mission step handed this bot's walk to the flank plan
	int m_flankPlan = -1, m_flankHop = 0;		// the plan this bot walks (a new plan restarts the hops) and its next hop
	float m_flankHopAt = 0.0f, m_flankLogAt = 0.0f, m_flankLastAt = -100.0f, m_flankBest = 1e9f;	// P15cq.10: m_flankBest = the nearest the bot has been to its hop (the no-progress clock restarts when it gets 96 u nearer)
	tf_bot::HostageTask m_hostageTask = tf_bot::HostageTask::None;
	int m_hostageEnt = 0, m_hostageGroup = -1, m_followers = 0;
	float m_callAimSince = -1.0f, m_lastUse = -100.0f, m_callJudgeAt = 0.0f, m_hostageLogAt = 0.0f, m_leadLag = 0.0f, m_zoneChosenAt = -100.0f, m_hostagePathAt = -100.0f, m_leadWaitAt = -100.0f;
	int m_callEnt = 0, m_callFails = 0, m_leadZone = -1, m_followerEnt[8] = {}, m_gotoEnt = 0;
	// P15ct.5: the escort plan of a hostage round
	Vector m_leadFightFrom = Vector( 0, 0, 0 );		// P15cx.7: where the leader's fight began (the metres walked during it are logged)
	bool m_rescuerStrayed = false;
	float m_stkRefX = 0.0f, m_stkRefY = 0.0f, m_stkRefAt = -1.0f, m_stkLastAt = -100.0f, m_grpDirectUntil = 0.0f, m_stopSince = -1.0f, m_skipU = 0.0f, m_skipFrom = 0.0f;	// P15cx.11: the stuck watchdog of a group walk
	int m_stkAct = 0;
	float m_ghostEscortAt = -100.0f;
	bool m_clearHolding = false;				// P15cx.8: a clearer holds (more than 30 m ahead of the rescuer)
	float m_followHoldSince = -1.0f, m_followLogAt = 0.0f, m_clearLogAt = 0.0f, m_gateCoverSince = -1.0f, m_gateLogAt = 0.0f;
	int m_followMove = -1;
	void RescuerTaskGate( void );				// P15cx.8: a rescuer in his mission role is not pulled away by hunt / answer / cover tasks			// P15cx.7 (H181): since Live this rescuer hunted, chased or fought beyond the leash
	float m_at30Gain[2] = {};				// P15cx.7: his group distance 5 s before the at30 check
	float m_leadStoppedAt = -100.0f, m_leadFightSince = -1.0f, m_leadFightSeenAt = -100.0f, m_leadLogAt = 0.0f, m_escortLogAt = 0.0f, m_flankWaitSince = -1.0f, m_flankPaceLogAt = 0.0f, m_escortStandAt = -100.0f;
	bool m_flankerPush = false;
	float m_flankWaited = 0.0f, m_leadFightPath[24][3] = {}, m_escortAhead = 0.0f, m_leadStopRun = 0.0f, m_leadStopMax = 0.0f, m_leadOffMax = 0.0f;
	int m_leadFightTicks = 0;
	int m_flankPaceState = -1, m_escortFetchLog = 0, m_leadFightPathN = 0;
	float m_gotoBest = 0.0f, m_gotoBestAt = 0.0f, m_gotoLastAt = 0.0f, m_callHoldUntil = 0.0f, m_hostageTaskAt = -100.0f, m_hostageLiveAt = -1.0f, m_hostageGoAt = 0.0f;
	bool m_leadWalking = false, m_planHostage = false, m_leadBack = false;
	Vector m_leadBackPos = Vector( 0, 0, 0 );
	int m_leadBackTrips = 0, m_leadGoalNode = -1;		// P15cm.7c (H50): the turn-backs of this escort; the nav node of the rescue spot the leader walks to
	float m_leadWaitSince = -1.0f, m_leadCalmSince = -1.0f, m_leadRouteAt = -100.0f, m_leadBackAt = 0.0f;
	bool m_leadRouteBack = true, m_leadByNode = false;
	bool m_leadApproach = false, m_leadAppReached = false;		// P15cm.7d (H51): the spot is an approach node near a zone with no waypoint inside, then a walk off the graph; whether the leader stands at the node
	Vector m_leadAppFloor = Vector( 0, 0, 0 );
	int m_leadAppBan = -1;
	float m_leadAppBanUntil = 0.0f, m_leadAppAt = 0.0f;
	Vector m_leadPoint = Vector( 0, 0, 0 ), m_hostageCentre = Vector( 0, 0, 0 );
	Vector m_ambushPos = Vector( 0, 0, 0 ), m_ambushLook = Vector( 0, 0, 0 );		// P15cx.3: the ambush spot (feet) and the point watched
	bool m_fireGate = false;		// P15cx.3: the fire gate of an ambusher applies this think
	int m_gateShotEnt = -1;			// P15cx.3: the target whose first shot from the spot was logged
	EntSet m_mine, m_refusedBy, m_unreachable;
	// P15cq.9: the Rebel defence
	int m_huntHostage = 0;
	tf_bot::RebelGoal m_rebelGoal = tf_bot::RebelGoal::None;
	Vector m_huntTarget = Vector( 0, 0, 0 );		// the known group centre a hunter walks to
	int m_huntSource = 0;						// 0 start place, 1 seen, 2 heard
	int m_huntGroupKey = -1;					// the group (by its first hostage) being walked to
	bool m_huntNoRoute = false;
	float m_huntRoutedAt = -100.0f, m_huntSfAt = -100.0f, m_goalLogAt = -100.0f;
	Vector m_noRoutePos[4];					// known groups this bot found no route to (this round)
	int m_noRouteN = 0;
	Vector m_huntSfPos = Vector( 0, 0, 0 );
	float m_huntTargetAt = 0.0f, m_leashLogAt = 0.0f, m_huntMoveAt = -100.0f;
	bool m_huntTrigger = false, m_guardWatchValid = false;
	float m_leashEvalAt = 0.0f;
	int m_aimPick = -2;			// P15ct.4 (R5): the aim point of the last shot decision in a hostage round (0 first choice, 1 .. 3 another, -1 every point blocked, -2 no hostage rule)
	Vector m_guardWatch = Vector( 0, 0, 0 );
	struct HostagePath { int ent; float len; float at; } m_hostagePath[16] = {};
	tf_nav::AbilityMask m_planMask = tf_nav::kAbilityPlayerLike;	// the ability mask a plan is made with (SetPlanMode)
	// P15ba.6: the VIP round
	bool m_vipActive = false, m_isVip = false;
	bool m_itemShield = false;		// P15bb.6: the PickupItem target is a shield: the bot walks on until it touches it (the weapon pick-up stops 40 u short)
	bool m_hadShield = false;		// P15bb.6: the bot held a ballistic shield at the last brain tick (a new one not given by the kit is a pick-up)
	tf_bot::VipOrder::Goal m_vipGoal = tf_bot::VipOrder::Goal::None;
	int m_vipEnt = 0;
	int m_vipZone = -1;		// P15bb.4: the escape zone a Rebel guard holds (-1 none)
	Vector m_vipSeenPos = Vector( 0, 0, 0 ), m_vipPlanPos = Vector( 0, 0, 0 );
	float m_vipFightSince = 0.0f, m_vipEnemyAt = -100.0f, m_vipSeenAt = -100.0f, m_vipMoveAt = -100.0f, m_vipLogAt = 0.0f, m_vipHuntPushAt = 0.0f;
	// phase D
	tf_bot::BotClass m_class = tf_bot::BotClass::Rifleman;
	float m_pref = 55.0f;
	int m_loadoutRound = -1;
	tf_bot::AmmoAction m_ammoAction = tf_bot::AmmoAction::None;
	bool m_lowOccur = false, m_lowRolled = false, m_lowWon = false, m_coverReload = false;
	char m_lowWeapon[32] = "";
	float m_lowSeenAt = -100.0f, m_ammoNoSwitchUntil = 0.0f, m_ammoLogAt = 0.0f;
	// the low-ammo pickup (human 2026-12-03)
	bool m_lpActive = false, m_lpDropped = false;
	int m_lpSlot = -1;
	float m_lpDropAt = 0.0f;
	char m_lpDropClass[32] = "", m_lpTargetClass[32] = "";
	// last-seen fire (6.9.2)
	float m_lsLostFor = -1.0f;		// the m_targetLostAt of the sighting this state belongs to
	bool m_lsDone = false, m_lsFiring = false;
	int m_lsRounds = 0, m_lsClip = -1;
	int m_ammoLogged[8] = {};
	int m_ammoLoggedN = 0;
	unsigned long long m_reserveInit = 0;	// P15t: the ammo types whose spawn reserve was set this life (bit per ammo index); reset in ResetLife
	float m_coverHold = 0.0f;
	// P15ba.9: the flash a bot is under, the retreat and the blind fire
	float m_flashAt = -100.0f, m_flashImg = 0.0f, m_flashT = 0.0f, m_muffleEnd = 0.0f;
	Vector m_flashFrom = Vector( 0, 0, 0 );
	Vector m_lastSeenPos = Vector( 0, 0, 0 );		// the nearest enemy in view at the last brain tick that saw one (the Server notes overwrite a stale sighting in the memory)
	int m_lastSeenEnt = 0;
	bool m_backupSaid = false;		// P15co.6: "need backup" was said for this spell (said on the false -> true change only)
	float m_lastSeenAt = -100.0f;
	int m_sightLogged = -1;
	bool m_blindFire = false;
	int m_burstRounds = 0, m_burstSize = 0, m_bursts = 0, m_burstClipPrev = -1;
	int m_fbRounds = 0, m_fbClip = -1, m_fbBursts = 0;		// P15bb.3a: rounds of the current full-auto run, the clip last seen, bursts ended
	bool m_fbWait = false;
	float m_fbWaitAt = 0.0f, m_fbShotAt = -100.0f;
	float m_burstPhaseAt = 0.0f, m_burstPause = 0.0f;
	unsigned short m_extraButtons = 0;
	// P15cf.4
	TacticsNow m_tac;
	tf_bot::Band m_band = tf_bot::Band::None;
	int m_tacKey = -1, m_bandEnt = -1, m_stuckEnt = -1, m_hopNode = -1;
	bool m_closing = false;
	tf_bot::ModeSwitchState m_modeSw;		// P15ct.1 (R1)
	tf_bot::ContactLog m_contact, m_contactHist[3];		// P15ct.1: the contact whose first shot is logged
	int m_contactHistAt = 0;		// the last contacts left (a bot that flips between two enemies keeps one log per sighting)
	int m_firstSightEnt = -1, m_fbWid = 0;
	void ContactEnd( float now );		// P15ct.1: the contact ended: a shot-less one is logged
	void ContactShotLog( CBasePlayer *pl, float now, float firstSeen, float distU, bool moving, tf_bot::WeaponKind kind );
	float m_lastEnemySeenAt = -100.0f, m_firstSightAng = 180.0f, m_contactHoldAt = 0.0f;
	float m_hopPauseUntil = 0.0f, m_bestCloseDist = 99999.0f, m_bestCloseAt = 0.0f, m_shortRoll = 0.3f, m_tacLogAt = 0.0f, m_hopPickAt = 0.0f, m_hopStart = 0.0f;
	int m_hopBad[8] = {}, m_nHopBad = 0;
	void WalkAtEnemy( CBasePlayer *pl, const Vector &enemy, float dt );
	char m_retreatEnd[8] = "";
	// P15cf.5
	bool m_crouchOn = false, m_crouchSeen = false, m_crouchLos = true;
	const char *m_crouchWhy = "band";
	float m_crouchLosAt = -100.0f, m_outmatchedAt = -100.0f, m_lastHitAt = -100.0f, m_outChecked = -100.0f;
	int m_lastHitEnt = -1;
public:
	bool Crouching( void ) const { return m_crouchOn; }
	float OutmatchedAt( void ) const { return m_outmatchedAt; }
	int CrouchCount( void ) const { return m_crouchCount; }
	int OutmatchedCount( void ) const { return m_outmatchedCount; }
#ifdef TF_DEV_TESTS
	void TestResetCrouch( void ) { m_crouchCount = 0; m_outmatchedCount = 0; m_crouchTicks = 0; }
	int CrouchTicks( void ) const { return m_crouchTicks; }
#endif
private:
	int m_crouchCount = 0, m_outmatchedCount = 0, m_crouchTicks = 0;
public:
	// P15ba.10: what the bot knows about the enemies, the throw in progress and the push after it
	struct KnownEnemy { int ent = 0; tf_bot::KnowSource src = tf_bot::KnowSource::Seen; Vector pos = Vector( 0, 0, 0 ); float time = -100.0f; };
	struct ThrowState
	{
		enum Phase { Draw = 0, Aim, Pull, Release, Wait };
		bool active = false;
		tf_bot::GrenadeKind kind = tf_bot::GrenadeKind::None;
		tf_bot::Opportunity why = tf_bot::Opportunity::None;
		int phase = Draw, targetEnt = 0, countStart = 0;
		Vector land = Vector( 0, 0, 0 ), enemyPos = Vector( 0, 0, 0 );
		float yaw = 0.0f, pitch = 0.0f, err = 0.0f, startAt = 0.0f, selectAt = 0.0f, phaseAt = 0.0f, burstAt = 0.0f;
	};
	const ThrowState &ThrowNow( void ) const { return m_throw; }
	float LastThrowAt( tf_bot::GrenadeKind k ) const { return m_throwAt[k == tf_bot::GrenadeKind::Flash ? 1 : 0]; }
	int ThrownTotal( void ) const { return m_thrown; }
	// P15ba.8: the shield tactics (tf_bot_shield_run.cpp)
	struct ShieldNow { tf_bot::ShieldTactic tactic = tf_bot::ShieldTactic::None; int part = -1, target = 0, switchTo = 0, ticksNothing = 0; bool flank = false; float at = -100.0f; };
	const ShieldNow &ShieldTacticNow( void ) const { return m_vs; }
	bool ShieldUp( void ) const { return m_shieldUp; }		// the posture wants the shield in hand
	float FlankUntil( void ) const { return m_flankUntil; }
#ifdef TF_DEV_TESTS
	struct AdvanceWatch { int threat = 0; int samples = 0, up = 0, faced = 0, afterFirst = 0; float startAt = 0.0f; int moveSamples = 0, moveUp = 0, fightSamples = 0, fightLowered = 0; };	// P15bb.6: the last four split the samples by task (moving / holding vs fighting or throwing)
	AdvanceWatch &Advance( void ) { return m_adv; }
	const tf_bot::ContactLog &Contact( void ) const { return m_contact; }	// test build: the P15ct.1 reaction stage reads it
	void TestResetContact( void ) { m_firstSightEnt = -1; m_contact.Begin( -1, 0.0f ); }
	int TestTargetEnt( void ) const { return m_targetEnt; }		// P15bb.1 test stages
	int TestDemotes( void ) const { return m_demoteCount; }
	int TestSidesteps( void ) const { return m_sidestepCount; }
	void TestSetTarget( int ent, float since ) { m_targetEnt = ent; m_targetSince = since; }
	void TestForceGhostAim( bool on ) { m_testGhostAim = on; }	// P15cl.2 test stage: AimShot treats the target as a ghost of a Ghost match and this bot as Special Force
	bool m_testGhostAim = false;
	tf_bot::Vec3 TestAimShot( CBasePlayer *pl, int targetEnt, const tf_bot::Vec3 &axis, float distU, float timeOnTarget, float rollA, float rollB, float &acc, float &cone ) { return AimShot( pl, targetEnt, axis, distU, timeOnTarget, rollA, rollB, acc, cone ); }
	void TestForceDuel( int ent, float lostAgo, float duelTime );	// P15bb.1 grace stage: a duel of duelTime s on the last target that ended lostAgo s ago (the Duel opportunity of GrenadeStep)
#endif
private:
	KnownEnemy m_known[8];
	int m_nKnown = 0;
	ThrowState m_throw;
	float m_throwAt[2] = { -100.0f, -100.0f };	// the last throw per type: frag, flash
	float m_entryNextAt = 0.0f;		// P15ba.11: the next entry roll
	bool m_entryWon = false;
	float m_nextGrenade = 0.0f, m_grenFailUntil = 0.0f, m_oppAt = -100.0f, m_pushUntil = 0.0f, m_skipLogAt = 0.0f;
	int m_oppKey = -1, m_thrown = 0;
	bool m_oppWon = false;
public:
	// P15ba.11: where the opportunities die (counts since the last round give, logged by GiveRoundGrenades)
	struct GrenStats { int evals = 0, seen = 0, huntTask = 0, huntKnown = 0, missionMove = 0, routeKnown = 0, duel = 0, formed[9] = {}, visibleOut = 0, rollWon = 0, rollLost = 0, failWait = 0, cooldown = 0, fragOk = 0, fragNo = 0, flashOk = 0, flashNo = 0, planned = 0, knownAny = 0;
		int fr[8] = {}, fl[10] = {}, sa[8] = {}, immune = 0, ghostForced = 0; };		// P15cj.1: immune = a flash not thrown because the target is a living ghost; ghostForced = forced ghost-charge throws planned		// sa: SolveAim failures (range no-impact not-flat entity error)		// fr: frag rejects (water self-blast team-blast no-aim no-blast-line blocked-roll short-impact), fl: flash candidates rejected (unreach enemy-blind team bot-sees aim impact roll)
	GrenStats m_gs;
private:
	struct AimCache { bool valid = false; tf_bot::GrenadeKind kind = tf_bot::GrenadeKind::None; Vector land = Vector( 0, 0, 0 ); float yaw = 0.0f, pitch = 0.0f, err = 0.0f, at = -100.0f; Vector impact = Vector( 0, 0, 0 ); };
	AimCache m_aim;
	bool SolveAim( CBasePlayer *pl, tf_bot::GrenadeKind k, const Vector &landing, float &yaw, float &pitch, float &err, Vector *impact = nullptr );	// impact: where the traced flight first meets the floor
	bool ThrowSafe( CBasePlayer *pl, tf_bot::GrenadeKind k, const Vector &landing, const char *&why ) const;
public:
	bool HostageInFragBlast( CBasePlayer *pl, const Vector &landing, int &nh ) const;	// P15cv.2 (H133): a hostage within the frag's blast radius + margin of the landing point (nh = the hostages that count)
	bool FragLandingFor( CBasePlayer *pl, const Vector &enemyPos, Vector &landing, const char *&why );	// D4: a safe, reachable frag landing on the enemy's position
	bool FlashLandingFor( CBasePlayer *pl, const Vector &enemyPos, Vector &landing, int &candidates );	// D3: a flash landing that blinds him and neither the bot nor a teammate
private:
	void StartPush( CBasePlayer *pl, float now );
public:
	bool FragLandingAt( CBasePlayer *pl, const Vector &enemyPos, const Vector &landing, const char *&why );	// P15ba.8: FragLandingFor with the landing chosen by the caller
	struct Face { bool on = false; int ent = 0; Vector pos = Vector( 0, 0, 0 ); bool away = false; };	// the view stays on this point while the path drives the walk (D4); P15cj.1 (D10): away = the back to it (yaw + 180)
	struct RetreatState
	{
		bool active = false, planned = false, arrived = false, cover = false, backing = false;
		Vector threat = Vector( 0, 0, 0 );
		int threatEnt = 0, node = -1, planFails = 0, nRejected = 0, rejected[16] = {};
		float sampleAt = 0.0f, startAt = 0.0f, until = 0.0f, maxBack = 0.0f, awayAt = 0.0f, awayYaw = 0.0f;
		char why[16] = "";
	};
	const Face &FaceNow( void ) const { return m_face; }
	void SetFace( bool on, int ent, const Vector &pos, bool away = false ) { m_face.on = on; m_face.ent = ent; m_face.pos = pos; m_face.away = on && away; }
	const RetreatState &RetreatNow( void ) const { return m_retreat; }
private:
	Face m_face;
	RetreatState m_retreat;
	// P15ba.8: the shield tactics (tf_bot_shield_run.cpp)
	void ShieldPostureStep( CBasePlayer *pl, float now );	// D1, D2: raise the shield while moving, lower it to fight, face the threat while it is up
	void VsShieldStep( CBasePlayer *pl, float now );	// D5: the tactic against the target when it carries a shield
	void ShieldGrenadeCheck( CBasePlayer *pl, float now, const ShieldView &sv, const Vector &holderPos, const Vector &holderFeet );	// the 2 Hz grenade facts of DecideVsShield
	bool FlankStep( CBasePlayer *pl, float dt, const ShieldView *sv, const Vector &holderPos, bool press );	// D5 rule 4 / 5, D11: walk round to his side (or straight at him), the view on him
	const ShieldView *ShieldViewOf( int ent ) const;
public:
	// P15bb.1 D1: a Seen enemy that carries a shield and that nothing the bot holds hurts now (no exposed part, no gun through the shield, no knife reach); no view: the shield in hand faces the bot
	bool ShieldBlocked( CBasePlayer *pl, const SeenInfo &s ) const;
	// P15bb.1 D3 / D4: a Seen enemy (not exceptEnt) the bot can shoot now: not shield-blocked, aimable after its reaction, within kGunTargetRange
	bool GunTargetInView( CBasePlayer *pl, float now, int exceptEnt ) const;
	bool ShootingGunTarget( CBasePlayer *pl, float now ) const;	// P15bb.1a: already firing at a gun target
private:
	int m_demoteEnt = 0;			// P15bb.1 D3: the holder forced out of the target choice until m_demoteUntil
	float m_demoteUntil = 0.0f, m_targetLogAt = 0.0f, m_gunSkipLogAt = 0.0f;
	float m_lineHeldSince = -1.0f, m_sidestepUntil = 0.0f, m_sidestepYaw = 0.0f, m_sidestepLogAt = 0.0f, m_sidestepAt = -100.0f;	// P15bb.1 D5
	int m_lineHeldEnt = 0;
	int m_demoteCount = 0, m_sidestepCount = 0;
	ShieldNow m_vs;
	bool m_shieldUp = false, m_shieldFaceOn = false, m_vsFaceOn = false;
	float m_postureAt = -100.0f, m_shieldFaceLogAt = 0.0f, m_vsLogAt = 0.0f, m_flankUntil = 0.0f, m_flankPickAt = 0.0f, m_lastHolderAt = -100.0f, m_shGrenAt = 0.0f, m_shGrenFailUntil = 0.0f, m_shSwitchAt = -100.0f;
	int m_flankPlanFails = 0, m_flankNode = -1, m_nFlankRejected = 0, m_flankRejected[16] = {};
	bool m_shFragReady = false, m_shFragTooClose = false, m_shFlashReady = false, m_shTooFar = false;
	Vector m_shFragLand = Vector( 0, 0, 0 ), m_shFlashLand = Vector( 0, 0, 0 );
	int m_shGrenEnt = 0;
#ifdef TF_DEV_TESTS
	AdvanceWatch m_adv;
#endif
};

// P15ct.1: the pre-change fire rules for the before / after evidence, and the perception timing (test build only; both are 0 / false in the real game)
#ifdef TF_DEV_TESTS
struct TfStabEvent { float time; int slot, target, kind; bool stab; int why, step; float pred, mult, hp, armour, dist; bool shield; };	// P15cz.8: kind 0 = decision, 1 = step (the tf_test_botstab checks)
int TF_BotStabEventTotal( void );
const TfStabEvent *TF_BotStabEventAt( int n );
void TF_BotStabEventReset( void );
void TF_BotStabEventAdd( const TfStabEvent &e );
bool TF_BotStabAllowed( void );		// P15cz.8: tf_dev_bot_stab (1 default; 0 = the old slash-only bot)
bool TF_BotStabForce( void );		// P15cz.8: tf_dev_bot_stab_force 1: stab whenever a stab is allowed
bool TF_BotFireOld( void );			// tf_dev_botfire_old 1
bool TF_BotPerceptionTime( void );	// tf_dev_bot_perception_time 1
#else
inline bool TF_BotStabAllowed( void ) { return true; }
inline bool TF_BotStabForce( void ) { return false; }
inline bool TF_BotFireOld( void ) { return false; }
inline bool TF_BotPerceptionTime( void ) { return false; }
#endif
