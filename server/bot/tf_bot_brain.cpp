/*
tf_bot_brain.cpp - Tactical Force P15o phase B: the bot's task stack, combat and weapon handling (CTfBot members)
Reads only the Memory and the Percept that tf_bot_perception fills (design 5), the waypoint graph and the bot's own player state. It never looks at
another entity. Fires the real weapon through the user command, so every rule of a player (freeze, sustained-fire accuracy, friendly fire, the
empty-weapon policy of P15k) applies to the bot.
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/basecode.cpp (RunTask, SetConditions, RateGroundWeapon) and combat.cpp
(LookupEnemy, FireWeapon, SelectBestWeapon, CheckReload) @4c364fb. SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by
HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team. MIT notice: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"
#include "bot/tf_bot_weapon_tactics.h"
#include "bot/tf_bot_route_ambush.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_roam.h"
#include "bot/tf_bot_roam_run.h"
#include "bot/tf_bot_replan.h"
#include "bot/tf_bot_climb.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_perception.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_accuracy.h"
#include "weapons/tf_melee.h"
#include "npc/tf_npc_melee.h"
#include "tf_ghost_server.h"
#include "tf_teams.h"
#include "bot/tf_bot_ghost.h"
#include "npc/tf_npc_aim.h"
#include "tf_zombie_server.h"
#include "bot/tf_bot_gungame.h"
#include <math.h>

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_ghost_b_cvar;
static bool SneakBHostageOn( void ) { return tf_dev_ghost_b_cvar.value > 0.0f; }		// P15cu.6b: 0 = the knife of tf-base-460 (the evidence's baseline)
#else
static bool SneakBHostageOn( void ) { return true; }
#endif

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

const char *TaskLogName( TaskId id )
{
	static const char *const n[] = { "normal", "pause", "move", "pickup", "camp", "plant", "defuse", "fight", "hunt", "cover", "escape", "break", "retreat", "throw", "answer", "follow" };
	const int i = (int)id;
	return ( i >= 0 && i < (int)( sizeof( n ) / sizeof( n[0] ))) ? n[i] : "?";
}

// the registry class of an item (-1 when unknown)
int ClassOf( CBasePlayerItem *it )
{
	if( !it )
		return -1;
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( it->iWeaponID());
	return we ? (int)we->weaponClass : -1;
}
}

void CTfBot::NoteHit( const Vector &from, float now )
{
	tf_bot::Vec3 p = { from.x, from.y, from.z };
	m_mem.Note( -1, KnowSource::Hit, p, now );
	m_hitAt = now;
}

void CTfBot::ClearKnowledge( void )
{
	EndFollow( "reset", gpGlobals->time );		// P15bb.7: a new life or round ends a follow
	m_mem.Reset();
	m_tasks.Reset();
	m_pc = Percept();
	m_targetEnt = -1;
	m_triggerDown = false;
	m_lastTask = -1;
	m_hasFire = false;
	m_bombSrc = -1;
	m_retreat = RetreatState();		// P15ba.9: a new life / round starts unblinded
	m_face = Face();
	m_react = HitReact();		// P15bb.2: no reaction survives a death or a round
	if( m_ghs.check.phase == CheckPhase::Attack )
		GhostEndAttack( "dead", gpGlobals->time );
	m_gr = GhostRebel();		// P15cf.10: no flee, wait or charge survives a death or a round
	m_za = ZombieAi();		// P15ci.6
	m_planCost = nullptr;
	m_moveCap = 0.0f;
	m_ghs = GhostSense();		// P15cf.9: no cue, hit or notice survives a death or a round
	m_crouchOn = false;		// P15cf.5
	m_crouchSeen = false;
	m_crouchLos = true;
	m_crouchLosAt = -100.0f;
	m_outmatchedAt = -100.0f;
	m_lastHitAt = -100.0f;
	m_outChecked = -100.0f;
	m_lastHitEnt = -1;
	m_flashAt = -100.0f;
	m_flashImg = 0.0f;
	m_muffleEnd = 0.0f;
	m_blindFire = false;
	m_sightLogged = -1;
	m_lastSeenAt = -100.0f;
	m_throw = ThrowState();		// P15ba.10: no throw, no push, nothing known survives a death or a round
	m_nKnown = 0;
	m_oppKey = -1;
	m_oppWon = false;
	m_pushUntil = 0.0f;
	m_aim = AimCache();
	m_grenFailUntil = 0.0f;
	m_spacingOn = false;		// P15bb.5
	m_spacingBase = false;
	m_slideLeft = 0.0f;
	memset( m_spaceWait, 0, sizeof( m_spaceWait ));
}

// ---- turn the view toward a point (the eye to the point), at the difficulty's turn rate ----
void CTfBot::Look( CBasePlayer *pl, const Vector &point, float dt, float rateScale )
{
	const Vector d = point - pl->EyePosition();
	const float h = sqrtf( d.x * d.x + d.y * d.y );
	if( h < 1.0f && fabsf( d.z ) < 1.0f )
		return;
	const float yaw = atan2f( d.y, d.x ) * kRad2Deg;
	const float pitch = atan2f( -d.z, h < 1.0f ? 1.0f : h ) * kRad2Deg;
	const float rate = RowFor( m_difficulty ).turnRate * rateScale;
	m_viewYaw = TurnToward( m_viewYaw, yaw, rate, dt );
	m_viewPitch = TurnToward( m_viewPitch, pitch, rate, dt );
}

// ---- walk to a point: the waypoint path to the nearest reachable node, or straight when `direct` (the last steps to an item) ----
bool CTfBot::WalkTo( CBasePlayer *pl, const Vector &point, float dt, bool direct, bool loose )
{
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	if( direct || !tf_bot_nav::Available())
	{
		Vector d = point - feet;
		d.z = 0.0f;
		const float dist = d.Length();
		if( dist < 24.0f )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return true;
		}
		const float moveYaw = atan2f( d.y, d.x ) * kRad2Deg;
		const float lookYaw = FacedLookYaw( m_face.on, true, atan2f( m_face.pos.y - pl->pev->origin.y, m_face.pos.x - pl->pev->origin.x ) * kRad2Deg + ( m_face.away ? 180.0f : 0.0f ), moveYaw );		// P15ba.9 (D4); P15cj.1 (D10): away
		m_viewYaw = TurnToward( m_viewYaw, lookYaw, RowFor( m_difficulty ).turnRate * 1.5f, dt );
		m_viewPitch = TurnToward( m_viewPitch, 0.0f, RowFor( m_difficulty ).turnRate, dt );
		float fwd, side;
		const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
		MoveFromDirection( m_viewYaw, moveYaw, speed, fwd, side );
		Send( pl, fwd, side, 0.0f, 0, dt );
		return false;
	}
	if( !m_follower.Active())
	{
		if( gpGlobals->time < m_replanAt )
		{
			if( m_hostageActive && tf_bot_flank_server::GroupOn())
				return WalkTo( pl, point, dt, true );		// P15cx.11 (H194): a Special Force bot of a group round never stands in a spawn pocket the graph has no way out of: a straight walk while the plan waits
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return false;
		}
		const int node = ApproachNode( point, loose );
		// bot-roam-loop-fix: the goal node is the one under the bot (or was searched a moment ago): no search, straight at the point (a one-node path ends at once and the bot stood still, re-planning every frame)
		if( node >= 0 && tf_bot::PlanForWalk( tf_nav_world::NearestReachableNode( feet, m_planMask, m_edict ), node, m_lastWalkGoal, m_lastWalkAt, gpGlobals->time ) == tf_bot::WalkPlan::Straight )
			return WalkTo( pl, point, dt, true );
		m_lastWalkGoal = node;
		m_lastWalkAt = gpGlobals->time;
		if( node < 0 || !PlanTo( pl, node ))
		{
			m_replanAt = gpGlobals->time + 1.0f;
			if( m_hostageActive && tf_bot_flank_server::GroupOn())
				return WalkTo( pl, point, dt, true );
			return true;		// no path: give the task up
		}
	}
	m_arrived = false;
	StepWalk( pl, dt );
	return m_arrived;
}

// P15cj: the goal node of a walk to `point`. The nearest node the straight probe reaches, as before, unless a zombie cannot use it: it lies in a part of the graph the bot cannot walk to (the island
// node of a balcony the waypoint file never linked) or far below a target on higher ground; the nearest node the zombie can walk to (and, for higher ground, one within the climb reach below
// the target) is taken then (tf_bot_climb::PickApproachNode). Other bots keep the old choice.
int CTfBot::ApproachNode( const Vector &point, bool loose )
{
	const int old = loose ? tf_bot_nav::NodeNearPoint( point, 300.0f, m_edict ) : tf_nav_world::NearestReachableNode( point, m_planMask, m_edict );
	CBasePlayer *pl = Player();
	if( !m_za.on || tf_bot_climb::Legacy() || !pl || !tf_bot_nav::Available())
		return old;
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const int own = tf_bot_nav::Component( tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict ));
	const float targetZ = point.z - 36.0f;		// the point is a player's centre (a floor point is 36 u lower than a player's feet there: the window only widens)
	const bool unwalkable = old < 0 || !tf_bot_zombie_server::ComponentReaches( own, tf_bot_nav::Component( old ));
	const bool tooLow = old >= 0 && gr.At( old ).floor.z < targetZ - tf_bot_climb::kClimbCrouchMaxU;
	if( !unwalkable && !tooLow )
		return old;
	int cand[32];
	tf_bot_climb::NodeCand nc[32];
	const tf_nav::Vec3 at = tf_nav_world::FromVector( Vector( point.x, point.y, targetZ ));
	const int n = gr.NearestCandidates( at, tf_bot_nav::kMask, tf_bot_climb::kApproachMaxU, cand, 32 );
	for( int i = 0; i < n; i++ )
	{
		const tf_nav::Node &nd = gr.At( cand[i] );
		nc[i] = { tf_nav::Dist2( at, nd.floor ), nd.floor.z, tf_nav::Dist3( at, nd.floor ), tf_bot_zombie_server::ComponentReaches( own, tf_bot_nav::Component( cand[i] )) };
	}
	const int pick = tf_bot_climb::PickApproachNode( nc, n, targetZ );
	const int node = pick >= 0 ? cand[pick] : old;
	if( node != old && gpGlobals->time >= m_climbLogAt )
	{
		m_climbLogAt = gpGlobals->time + 2.0f;
		ALERT( at_console, "TFBOTZ approach bot=%d goal=%d old=%d why=%s target-z=%.0f node-z=%.0f\n", m_index, node, old, unwalkable ? "unwalkable-part" : "below-the-target", targetZ, node >= 0 ? gr.At( node ).floor.z : 0.0f );
	}
	return node;
}

// P15cj: the last leg up a ledge: walk straight at the target; at the ledge (tf_nav_world::TakeoffReady, as on a jump link) jump, and duck in the air for a crouch-jump. A climb that has not
// raised the feet by kClimbGainU in kClimbGiveUpS is dropped for kClimbPauseS (the normal chase goes on).
bool CTfBot::ClimbStep( CBasePlayer *pl, const Vector &targetFeet, bool crouchJump, float dt )
{
	const float now = gpGlobals->time;
	if( now < m_climbOffUntil )
		return false;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const bool onGround = FBitSet( pl->pev->flags, FL_ONGROUND ) != 0;
	if( m_climbRefAt < 0.0f || now - m_climbLastAt > 1.0f )
	{
		m_climbRef = feet.z;
		m_climbRefAt = now;
		m_climbs++;
		ALERT( at_console, "TFBOTZ climb bot=%d start kind=%s rise=%.0f flat=%.0f\n", m_index, crouchJump ? "crouch-jump" : "jump", targetFeet.z - feet.z, ( targetFeet - feet ).Length2D());
	}
	m_climbLastAt = now;
	if( onGround && feet.z >= m_climbRef + tf_bot_climb::kClimbGainU )
	{
		m_climbRef = feet.z;
		m_climbRefAt = now;
	}
	else if( now - m_climbRefAt > tf_bot_climb::kClimbGiveUpS )
	{
		m_climbOffUntil = now + tf_bot_climb::kClimbPauseS;
		m_climbRefAt = -1.0f;
		m_climbGiveUps++;
		ALERT( at_console, "TFBOTZ climb bot=%d give-up rise=%.0f flat=%.0f (it chases on the normal way for %.0f s)\n", m_index, targetFeet.z - feet.z, ( targetFeet - feet ).Length2D(), tf_bot_climb::kClimbPauseS );
		return false;
	}
	Vector d = targetFeet - feet;
	d.z = 0.0f;
	const float moveYaw = d.Length() > 2.0f ? atan2f( d.y, d.x ) * kRad2Deg : m_viewYaw;
	float fwd, side;
	const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	MoveFromDirection( m_viewYaw, moveYaw, speed, fwd, side );
	int navStyle = crouchJump ? 7 : 3;
	if( onGround && !tf_nav_world::TakeoffReady( pl->edict(), feet, targetFeet, crouchJump, true, pl->pev->velocity.Length2D()))
		navStyle = 0;		// not at the ledge yet: walk on, the jump comes at the ledge
	m_capFree = true;
	Send( pl, fwd, side, 0.0f, ButtonsFor( navStyle, onGround, false, false, false, false ), dt );
	return true;
}

// P15cj: a stack of crates, steps or balconies the waypoint file never linked: the floors 20 to 62 u above the feet within 2.4 m, on the target's side, are probed (a trace down, the standing hull
// clear on it); the one that brings the zombie nearest the target is the next ledge (tf_bot_climb::PickLedge). Looked for at 5 Hz.
bool CTfBot::FindLedge( CBasePlayer *pl, const Vector &targetFeet, Vector &landing )
{
	const float now = gpGlobals->time;
	if( now - m_ledgeFoundAt < 0.2f )
	{
		landing = m_ledgeAt;
		return m_ledgeOk;
	}
	m_ledgeFoundAt = now;
	m_ledgeOk = false;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const float base = atan2f( targetFeet.y - feet.y, targetFeet.x - feet.x );
	static const float kOff[] = { 0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 80.0f, -80.0f, 110.0f, -110.0f };
	static const float kDist[] = { 40.0f, 64.0f, 96.0f };
	tf_bot_climb::LedgeCand lc[27];
	Vector at[27];
	int n = 0;
	const float cur = ( targetFeet - feet ).Length();
	for( float off : kOff )
		for( float d : kDist )
		{
			const float a = base + off / kRad2Deg;
			const Vector p( feet.x + cosf( a ) * d, feet.y + sinf( a ) * d, feet.z );
			TraceResult tr;
			UTIL_TraceLine( Vector( p.x, p.y, feet.z + tf_bot_climb::kClimbCrouchMaxU + 8.0f ), Vector( p.x, p.y, feet.z + tf_bot_climb::kClimbMinU - 4.0f ), ignore_monsters, pl->edict(), &tr );
			if( tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f )
				continue;
			const Vector floor = tr.vecEndPos;
			TraceResult hull;
			UTIL_TraceHull( floor + Vector( 0, 0, 37.0f ), floor + Vector( 0, 0, 38.0f ), ignore_monsters, human_hull, pl->edict(), &hull );
			lc[n] = { floor.z - feet.z, ( targetFeet - floor ).Length(), !hull.fStartSolid && !hull.fAllSolid && hull.flFraction >= 1.0f };
			at[n] = floor;
			n++;
		}
	const int pick = tf_bot_climb::PickLedge( lc, n, cur );
	if( pick >= 0 )
	{
		m_ledgeAt = at[pick];
		m_ledgeOk = true;
		landing = at[pick];
	}
	return m_ledgeOk;
}

// P15cj: right under a target higher than any jump reaches and with no way on the graph: the zombie faces it and hops (a rounded ledge height, or a crate the waypoint file never linked), it never stands idle.
void CTfBot::HopUnderStep( CBasePlayer *pl, const Vector &targetFeet, float dt )
{
	const float now = gpGlobals->time;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	Vector d = targetFeet - feet;
	d.z = 0.0f;
	const float len = d.Length();
	const float moveYaw = len > 2.0f ? atan2f( d.y, d.x ) * kRad2Deg : m_viewYaw;
	float fwd = 0.0f, side = 0.0f;
	if( len > 24.0f )
		MoveFromDirection( m_viewYaw, moveYaw, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed, fwd, side );
	const bool onGround = FBitSet( pl->pev->flags, FL_ONGROUND ) != 0;
	unsigned short buttons = 0;
	if( onGround && now - m_hopAt > 1.2f )
	{
		m_hopAt = now;
		m_hops++;
		buttons |= kBtnJump;
	}
	else if( !onGround )
		buttons |= kBtnDuck;
	m_capFree = true;
	Send( pl, fwd, side, 0.0f, buttons, dt );
}

// ---- the 10 Hz decision: target, tasks, weapon ----
void CTfBot::BrainDecide( CBasePlayer *pl, float now )
{
	m_mem.Age( now );
	BlindCheck( pl, now );		// P15ba.9: the flash state: the sight edge and the Retreat task
	MissionStep( pl, now );		// phase C: the bomb-defuse mission (nothing in classic or outside a live round)
	SpacingTick( pl, now );		// P15bb.5: hard and expert bots keep apart in a fight (state and radius)
	ZombieHumanThink( pl, now );		// P15ci.5: the human bots of a Zombie match: the round sync, the role, the hunt
	ZombieThink( pl, now );		// P15ci.6: the zombie bots of a Zombie match: the phase plan, the flee, the last stand, the skill
	FollowTick( pl, now );		// P15bb.7: the end checks of a shield follower and its task
	const DifficultyRow &row = RowFor( m_difficulty );

	// the target: the best of what is in view now (P15ba.6: the VIP of a VIP round counts double)
	const int vipEnt = tf_mode::Active() ? tf_mode::Active()->VipIndex() : 0;
	TargetInfo ti[8];
	int n = 0;
	float nearest = 99999.0f;
	// P15bb.1 D2: the enemy the bot can hurt comes first; the only enemy shooting at the bot is the "only shooter" exception
	int shootersFacing = 0;
	for( int i = 0; i < m_pc.seenCount && i < 8; i++ )
		if( m_pc.seen[i].shooting && m_pc.seen[i].facingMe )
			shootersFacing++;
	for( int i = 0; i < m_pc.seenCount && n < 8; i++ )
	{
		const SeenInfo &s = m_pc.seen[i];
		if( m_rescueLeash || m_role == Role::GuardRescue )
		{
			// P15cx.6 (H173, H175): a rescuer before he leads and a guard fight only what is near them or the hostages (or what just hit them)
			const Entry *le = m_mem.LastKnown( s.ent );
			if( le && !RoleAllowsTarget( Vector( le->pos.x, le->pos.y, le->pos.z ), s.dist ))
				continue;
		}
		ti[n] = TargetInfo{ s.ent, s.dist, s.facingMe, s.shooting, s.carriesC4, false, vipEnt > 0 && s.ent == vipEnt };
		if( s.shieldCarry != 0 )
		{
			ti[n].shieldBlocked = ShieldBlocked( pl, s );
			ti[n].shieldException = s.dist <= kShieldPreferCloseDist || ( s.shooting && s.facingMe && shootersFacing == 1 );
			ti[n].demoted = s.ent == m_demoteEnt && now < m_demoteUntil;
		}
		n++;
		if( s.dist < nearest ) nearest = s.dist;
	}
	int pick = PickTarget( ti, n );
	const int forcedTarget = ReactForcedTarget();		// P15bb.2: a reaction in progress fights its attacker as soon as he is in view
	if( forcedTarget > 0 )
		pick = forcedTarget;
	else if( m_gr.on && m_gr.preferEnt > 0 )		// P15cu.6 (D6.1): a ghost bot fights its mission target when he is in view
		for( int i = 0; i < n; i++ )
			if( ti[i].ent == m_gr.preferEnt )
				pick = m_gr.preferEnt;
	if( pick > 0 && now >= m_targetLogAt )
	{
		// log a pick that the shield preference changed (what the plain P15o score would have taken)
		TargetInfo plain[8];
		bool skipped = false;
		for( int i = 0; i < n; i++ )
		{
			plain[i] = ti[i];
			plain[i].shieldBlocked = false;
			plain[i].shieldException = false;
			plain[i].demoted = false;
			if( TargetDemoted( ti[i] ))
				skipped = true;
		}
		const int plainPick = PickTarget( plain, n );
		if( skipped && plainPick != pick )
		{
			m_targetLogAt = now + 1.0f;
			char list[48] = "";
			for( int i = 0; i < n; i++ )
				if( TargetDemoted( ti[i] ))
					snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%d", list[0] ? "," : "", ti[i].ent );
			ALERT( at_console, "TFBOT target slot=%d pick=%d skipped-shield=%s why=prefer-hurtable\n", m_index, pick, list );
		}
	}
	if( pick != m_targetEnt )
	{
		if( pick > 0 && pick == vipEnt && n > 1 )
		{
			// P15ba.6 (D6): the VIP was chosen although others are in view: how many, and how near the nearest other one is
			float other = 99999.0f, vd = 0.0f;
			for( int i = 0; i < n; i++ )
				if( ti[i].ent == vipEnt ) vd = ti[i].dist;
				else if( ti[i].dist < other ) other = ti[i].dist;
			ALERT( at_console, "TFBOT target slot=%d vip=%d dist=%.0f others=%d nearest-other=%.0f\n", m_index, vipEnt, vd, n - 1, other );
		}
		m_firedFor = -1;
		if( pick >= 0 )
			m_targetSince = now;
		else if( m_targetEnt >= 0 )
		{
			m_targetLostAt = now;
			const Entry *old = m_mem.LastKnown( m_targetEnt );
			if( old )
			{
				m_huntPos = Vector( old->pos.x, old->pos.y, old->pos.z );
				m_huntUntil = now + 10.0f;
				m_huntEnt = m_targetEnt;		// Q-B12: the hunt follows his current Server position
			}
		}
		m_targetEnt = pick;
	}
	// P15co.6: team plan lines: "enemy spotted" (the count and a landmark or "near me") after 8 s without seeing one, and "need backup" on the false -> true change
	{
		const int seenN = m_pc.seenCount < 8 ? m_pc.seenCount : 8;
		Vector sum = g_vecZero;
		int known = 0;
		for( int i = 0; i < seenN; i++ )
			if( const Entry *se2 = m_mem.LastKnown( m_pc.seen[i].ent ))
			{
				sum = sum + Vector( se2->pos.x, se2->pos.y, se2->pos.z );
				known++;
			}
		if( seenN > 0 && known > 0 && tf_bot_chat::SpotEdge( seenN, m_lastSeenAt, now ))
		{
			tf_bot_chat_server::PlanDetail pd;
			pd.count = seenN;
			pd.place = tf_bot_chat_server::PlaceFor( pl, sum * ( 1.0f / (float)known ));
			pd.why = "spotted";
			ALERT( at_console, "TFBOT spotted slot=%d count=%d place=\"%s\"\n", m_index, seenN, pd.place );		// the decision line of the plan line
			tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanSpotted, pd );
		}
		bool need = false;
		if( seenN >= tf_bot_chat::kBackupMinEnemies && (int)pl->pev->health <= tf_bot_chat::kBackupMaxHealthPct )
		{
			int mates = 0;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *m = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( m && m != pl && m->IsPlayer() && m->IsAlive() && m->m_tfTeam == pl->m_tfTeam && ( m->pev->origin - pl->pev->origin ).Length() <= tf_bot_chat::kBackupMateRadius )
					mates++;
			}
			need = tf_bot_chat::NeedsBackup( seenN, mates, (int)pl->pev->health );
		}
		if( need && !m_backupSaid && known > 0 )
		{
			tf_bot_chat_server::PlanDetail pd;
			pd.count = seenN;
			pd.place = tf_bot_chat_server::PlaceFor( pl, sum * ( 1.0f / (float)known ));
			pd.why = "backup";
			ALERT( at_console, "TFBOT backup slot=%d enemies=%d health=%.0f place=\"%s\"\n", m_index, seenN, pl->pev->health, pd.place );		// the decision line of the plan line
			tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanBackup, pd );
		}
		m_backupSaid = need;
	}
	const bool haveSeen = pick >= 0;
	if( haveSeen )
	{
		const Entry *se = m_mem.LastKnown( pick );		// P15ba.9: the nearest seen enemy is the threat of a flash that follows
		if( se )
		{
			m_lastSeenPos = Vector( se->pos.x, se->pos.y, se->pos.z );
			m_lastSeenEnt = pick;
			m_lastSeenAt = now;
		}
	}
	const float health = pl->pev->health;
	if( haveSeen && m_lsFiring && !m_lsDone )
	{
		m_lsDone = true;
		ALERT( at_console, "TFBOT lastseen stop slot=%d why=seen rounds=%d\n", m_index, m_lsRounds );
	}

	if( haveSeen )
	{
#ifdef TF_DEV_TESTS
		if( !m_tasks.Has( TaskId::FightEnemy ))
			TF_Bot_RoamNoteFight( m_index, pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z );
#endif
		Task t = TaskStack::Make( TaskId::FightEnemy, pick );
		t.desire = ( now - m_hitAt < 1.0f ) ? 90.0f : ( health < 30.0f ? 70.0f : 85.0f );
		m_tasks.Push( t );
		m_tasks.Remove( TaskId::HuntEnemy );
		if( health < 30.0f && now >= m_coverUntil && !m_za.on && !m_ggRush && !m_tasks.Has( TaskId::SeekCover ))		// P15cp.2 D2.5: a zombie bot never seeks cover
			m_tasks.Push( TaskStack::Make( TaskId::SeekCover ));
	}
	else
	{
		if( m_tasks.Has( TaskId::FightEnemy ) && now - m_targetLostAt > fmaxf( row.reaction * 3.0f, LastSeenWindow( m_difficulty )))
		{
			m_tasks.Remove( TaskId::FightEnemy );		// lost for 3 x reaction: hunt the last known position
			if( m_huntUntil > now && !ZombieHolder() && !RescueNoHunt())		// P15ci.5: a holder returns to its spot; P15cx.6: a leashed rescuer or a guard never hunts
				m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
		}
		// a bot on a mission task does not wander off after every noise (the carrier, the escort, the defuser, the searcher)
		const bool onMission = m_role == Role::Carry || m_role == Role::Rush || m_role == Role::Fetch || m_role == Role::Escort || m_role == Role::Guard
			|| m_role == Role::Escape || m_role == Role::Defuse || m_role == Role::Cover || m_role == Role::Search || m_role == Role::VipEscape
			|| tf_bot::IsHostageRole( m_role )		// P15cm.6: a bot that guards, calls or leads hostages does not wander off after every noise
			|| ZombieHolder();		// P15ci.5: a holder of a Zombie match does not wander off after a noise
		// P15by.1 (D18 b, c): a shot heard within 25 m (the minimap rule) is fresh news: the hunt goes to the firing position, also in the roam modes, with no wait after the
		// last hunt, and it re-targets a hunt that runs for an older one. A bot on a mission or fighting only turns toward it (the pre-aim in perception).
		bool shotApplied = false;
		if( const Entry *shot = FreshShotNews( m_mem, now, m_huntDoneAt ))
		{
			if( !onMission && !m_tasks.Has( TaskId::FightEnemy ) && shot->time > m_shotNewsAt )
			{
				m_shotNewsAt = shot->time;
				shotApplied = true;
				m_huntPos = Vector( shot->pos.x, shot->pos.y, shot->pos.z );
				m_huntUntil = now + 8.0f;
				m_huntEnt = shot->ent;
				m_follower.Clear();
				if( !m_tasks.Has( TaskId::HuntEnemy ))
					m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
			}
		}
		if( !shotApplied && !onMission && !m_tasks.Has( TaskId::FightEnemy ) && !m_tasks.Has( TaskId::HuntEnemy ))
		{
			// news without a sighting: a shot, a footstep, a hit, a radar dot -> walk there (never aim at it unseen)
			const bool roam = tf_bot_roam_server::Active();		// P15bc.2 (D2): in the roam modes an unseen enemy's server position never starts a hunt
			const Entry *best = m_mem.Best( now, !roam );
			if( best && NewsStartsHunt( best->src, m_role == Role::None, roam ) && best->time > m_huntDoneAt && now - m_huntDoneAt > ( ShieldCarrier() ? 2.0f : 4.0f ))		// P15bb.6 (D6): a shield carrier re-arms its hunt every 2 s so it keeps pushing		// only news newer than the last hunt, and not right after one (a heard shot is walked to once)
			{
				m_huntPos = Vector( best->pos.x, best->pos.y, best->pos.z );
				m_huntUntil = now + 8.0f;
				m_huntEnt = best->ent;
#ifdef TF_DEV_TESTS
				TF_Bot_RoamNoteHunt( m_index, (int)best->src );
#endif
				m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
			}
		}
	}

	// a better weapon lying in view
	const bool shieldItem = m_pc.item.valid && m_pc.item.weaponClass == kClassShield;		// P15bb.6: a shield offered by perception passed the pick-up rule (and is not gated by tf_bot_pickup_weapons)
	const bool hostageItem = m_pc.item.valid && m_pc.item.hostagePick;		// P15cq.1 (D1.8): a Rebel bot of a hostage round chose it (route measured, not gated by tf_bot_pickup_weapons); the post-holding role may leave for it
	const bool roleFree = m_role == Role::None || ( hostageItem && HostagePickupRole()) || ( shieldItem && m_role != Role::Carry && m_role != Role::Rush && m_role != Role::Fetch && m_role != Role::Escape && m_role != Role::Defuse && m_role != Role::VipEscape );
	if( !haveSeen && roleFree && m_pc.item.valid && ( shieldItem || hostageItem || tf_bot_perception::PickupEnabled()) && !m_tasks.Has( TaskId::PickupItem ) && ( shieldItem || hostageItem || !m_tasks.Has( TaskId::HuntEnemy )))		// P15cq.1: a hostage Rebel bot leaves a walk to unseen news for a stronger weapon (an enemy in sight still wins)
	{
		CBasePlayerItem *primary = pl->m_rgpPlayerItems[0];
		if( hostageItem || m_pc.item.weaponClass == kClassShield || ShouldPickUp( ClassOf( primary ), m_pc.item.weaponClass, m_difficulty, m_personality, false ))		// P15bb.6 (D7): a shield perception offered passed the pick-up rule
		{
			m_itemPos = m_pc.item.pos;
			m_itemEnt = m_pc.item.ent;
			m_itemShield = shieldItem;
			if( hostageItem )
			{
				ALERT( at_console, "TFBOTH pickup slot=%d item=%d class=%d route=%.0f\n", m_index, m_itemEnt, m_pc.item.weaponClass, m_pc.item.route );
				// a slot holds one weapon: with a primary in hand the bot drops it at the weapon and takes the new one (the low-ammo flow of tf_bot_ammo.cpp)
				const int wid = m_pc.item.weaponId;
				const int tslot = ( wid > 0 && wid < MAX_WEAPONS ) ? CBaseWeaponContext::ItemInfoArray[wid].iSlot : -1;
				const tf_weapon_registry::WeaponEntry *twe = tf_weapon_registry::FindById( wid );
				CBasePlayerItem *own = nullptr;
				for( int t = 0; t < MAX_ITEM_TYPES && tslot >= 0; t++ )
					for( CBasePlayerItem *oi = pl->m_rgpPlayerItems[t]; oi; oi = oi->m_pNext )
						if( !oi->TF_IsBomb() && oi->iWeaponID() > 0 && oi->iWeaponID() < MAX_WEAPONS && CBaseWeaponContext::ItemInfoArray[oi->iWeaponID()].iSlot == tslot )
							own = oi;
				if( own && twe )
				{
					m_lpActive = true;
					m_lpDropped = false;
					m_lpSlot = tslot;
					strncpy( m_lpDropClass, STRING( own->pev->classname ), sizeof( m_lpDropClass ) - 1 );
					strncpy( m_lpTargetClass, twe->classname, sizeof( m_lpTargetClass ) - 1 );
					m_follower.Clear();
					m_ammoAction = AmmoAction::Pickup;
				}
			}
			m_itemUntil = now + 12.0f;
			m_tasks.Push( TaskStack::Make( TaskId::PickupItem ));
		}
	}

	ReactTick( pl, now, haveSeen );		// P15bb.2: the answer to a hit: turn, fight, or cover
	VsShieldStep( pl, now );		// P15ba.8: the tactic against a shield holder (D5, D11), then the bot's own shield posture (D1, D2)
	ShieldPostureStep( pl, now );
	{	// P15bb.6: a shield the bot did not get from the kit (a pick-up)
		const bool held = ShieldCarrier();
		if( held && !m_hadShield )
		{
			m_hadShield = true;
			if( !m_isVip )		// the VIP's kit is not a pick-up
			ALERT( at_console, "TFBOT shield-carrier slot=%d team=%s why=pickup\n", m_index, pl->m_szTeamName[0] ? pl->m_szTeamName : "none" );
		}
		else if( !held )
			m_hadShield = false;
	}
	NoteKnown( now );		// P15ba.10: what the bot knows about the enemies, then the grenade check
	if( m_throw.active && m_tasks.Current().id != TaskId::ThrowGrenade )
		AbortThrow( "preempted" );		// a higher task (a fight while hit, the bomb, the blind retreat) took over: the pin goes back in
	GrenadeStep( pl, now, haveSeen );
	if( !m_throw.active )
		AmmoStep( pl, now, haveSeen, nearest );		// phase D: low magazine, the low-ammo pickup
	WeaponStep( pl, now, haveSeen, haveSeen ? nearest : 500.0f );
}

// ---- weapon: the best class for the distance, reload when idle ----
void CTfBot::WeaponStep( CBasePlayer *pl, float now, bool enemyKnown, float dist )
{
	if( now >= m_nextWeapon && !m_wantC4 && !m_throw.active && !m_shieldUp && m_vs.tactic != ShieldTactic::ShootThrough && !( tf_ghost_server::IsGhost( pl ) && ShieldCarrier()))		// P15cj.1: a ghost bot with the shield has its own weapon step (the approach owns the shield and the knife)		// a bot that is about to plant keeps the C4 in hand; a throw keeps the grenade in hand; P15ba.8: a raised shield and a shoot-through gun stay in hand
	{
		m_nextWeapon = now + 0.5f;
		CBasePlayerItem *active = pl->m_pActiveItem;
		CBasePlayerItem *best = nullptr, *melee = nullptr;
		float bestScore = -1.0f, activeScore = -1.0f;
		const int activeClass = ClassOf( active );
		bool carriesMelee = false;
		for( int s = 0; s < MAX_ITEM_TYPES; s++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
				if( ClassOf( it ) == kClassMelee )
				{
					carriesMelee = true;
					if( !melee && it->CanDeploy())
						melee = it;
				}
		for( int s = 0; s < MAX_ITEM_TYPES; s++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			{
				const int c = ClassOf( it );
				if( c < 0 || c == kClassEquipment || c == kClassGrenade || c == kClassMelee || !it->CanDeploy())
					continue;
				{
					// P15as.4: a gun with no rounds at all is not a weapon while the bot carries a knife
					CBasePlayerWeapon *g = (CBasePlayerWeapon *)it->GetWeaponPtr();
					const int maxClip = g ? g->iMaxClip() : 0;
					const int clip = ( g && g->m_pWeaponContext ) ? g->m_pWeaponContext->m_iClip : 0;
					const int ai = g ? g->PrimaryAmmoIndex() : -1;
					const int reserve = ai >= 0 ? pl->m_rgAmmo[ai] : 0;
					if( !tf_bot::WeaponUsable( c, clip, maxClip, reserve, carriesMelee ))
						continue;
				}
				if( m_ammoAction == AmmoAction::Switch && it != active )
				{
					CBasePlayerWeapon *g = (CBasePlayerWeapon *)it->GetWeaponPtr();
					if( g && g->m_pWeaponContext && g->iMaxClip() > 0 && g->m_pWeaponContext->m_iClip <= 0 )
						continue;		// phase D: never swap to an empty weapon while the low-magazine rule has the bot on its other weapon
				}
				if( m_ammoAction == AmmoAction::Switch && it == active )
					continue;		// the low weapon in hand does not count against the other one
				const float r = RateWeapon( c, dist, m_difficulty, m_personality );
				if( it == active ) activeScore = r;
				if( r > bestScore ) { bestScore = r; best = it; }
			}
		if( best && best != active && ( activeClass == kClassGrenade || activeClass == kClassShield || tf_bot::ShouldSwitchWeapon( activeClass, activeScore, ClassOf( best ), bestScore )) && now - m_lastSwitch > 1.5f )
		{
			m_lastSwitch = now;
			pl->SelectItem( STRING( best->pev->classname ));
		}
		else if( !best && melee && melee != active && now - m_lastSwitch > 1.5f )
		{
			m_lastSwitch = now;		// P15as.4: no usable gun left: the knife is the weapon
			pl->SelectItem( STRING( melee->pev->classname ));
		}
	}
	if( !enemyKnown && now >= m_nextReload && !m_retreat.active && !m_throw.active )		// P15ba.9: no reload while blind
	{
		m_nextReload = now + 2.0f;
		CBasePlayerItem *a = pl->m_pActiveItem;
		CBasePlayerWeapon *w = a ? (CBasePlayerWeapon *)a->GetWeaponPtr() : nullptr;
		if( w && w->m_pWeaponContext && w->iMaxClip() > 0 && !w->m_pWeaponContext->m_fInReload && w->m_pWeaponContext->m_iClip * 3 < w->iMaxClip())
			m_wantReload = true;
	}
}

// ---- the task being run this frame ----
void CTfBot::RunTask( CBasePlayer *pl, float dt )
{
	RescuerTaskGate();		// P15cx.8
	if( m_crouchOn && m_tasks.Current().id != TaskId::FightEnemy )
		CrouchSet( false, "fight-end" );		// P15cf.5
	// P15cv.5 (H127): a Rebel holder or hunter that sees a hostage (and has no Special Force player on it) shoots the hostage before any other task
	if( m_hostageActive && ( m_role == Role::HuntRescue || m_role == Role::HoldZone || m_role == Role::Ambush ) && RebelHostageFire( pl, dt ))
		return;
	switch( m_tasks.Current().id )
	{
	case TaskId::FightEnemy:
		m_crouchSeen = false;
		FightStep( pl, dt );
		if( m_crouchOn && !m_crouchSeen )
			CrouchSet( false, "moving" );		// P15cf.5: any fight branch that is not the stand-and-shoot one stands
		break;
	case TaskId::HuntEnemy: HuntStep( pl, dt ); break;
	case TaskId::SeekCover: CoverStep( pl, dt ); break;
	case TaskId::PickupItem: PickupStep( pl, dt ); break;
	case TaskId::MoveToPosition: MoveStep( pl, dt ); break;
	case TaskId::Camp: CampStep( pl, dt ); break;
	case TaskId::PlantBomb: PlantStep( pl, dt ); break;
	case TaskId::DefuseBomb: DefuseStep( pl, dt ); break;
	case TaskId::EscapeFromBomb: EscapeStep( pl, dt ); break;
	case TaskId::DestroyBreakable: BreakStep( pl, dt ); break;
	case TaskId::Retreat: RetreatStep( pl, dt ); break;
	case TaskId::ThrowGrenade: ThrowStep( pl, dt ); break;
	case TaskId::AnswerHit: AnswerStep( pl, dt ); break;
	case TaskId::FollowShield: FollowStep( pl, dt ); break;
	default: Send( pl, 0.0f, 0.0f, 0.0f, 0, dt ); break;
	}
}

constexpr float kFriendLineSidestep = 0.8f, kSidestepDist = 64.0f;		// P15bb.1 D5 (a teammate in the line); a hostage in the line: tf_bot::kHostageSidestepAfter / kHostageSidestepDist (P15ct.4)

tf_bot::Vec3 CTfBot::AimShot( CBasePlayer *pl, int targetEnt, const tf_bot::Vec3 &axis, float distU, float timeOnTarget, float rollA, float rollB, float &acc, float &cone )
{
	// P15bb.3: accuracy = the share of aim rays that land on the body at 20 m; the weapon's cone and the sustained-fire drop apply on top when the shot leaves the gun
	const int wid = pl->m_pActiveItem ? pl->m_pActiveItem->iWeaponID() : 0;
	edict_t *tgt = ( targetEnt > 0 && targetEnt <= gpGlobals->maxEntities ) ? INDEXENT( targetEnt ) : nullptr;
	const bool crouched = tgt && !FNullEnt( tgt ) && ( tgt->v.flags & FL_DUCKING );
	acc = BotAimAccuracy( m_difficulty, wid, timeOnTarget );
	// P15cf.9 (D9.4): a ghost's shimmer is far harder to hold the sight on: half the hit share
	bool ghostTarget = false;
	if( tf_ghost_server::MatchOn() && tgt && !FNullEnt( tgt ) && tgt->v.flags & FL_CLIENT )
	{
		CBaseEntity *tp = CBaseEntity::Instance( tgt );
		if( tp && tp->IsPlayer() && tf_ghost_server::IsGhost( (CBasePlayer *)tp ))
			ghostTarget = true;
	}
#ifdef TF_DEV_TESTS
	if( m_testGhostAim )
		ghostTarget = true;
#endif
	if( ghostTarget )
		acc = GhostAimAccuracy( acc );
	// P15cl.2 (human 2026-12-25): a Special Force bot lands 30 % fewer aimed shots on a ghost, at the real distance of the shot, on top of the half above
	bool sfCut = ghostTarget && ( pl->m_tfTeam == tf_teams::Team::SpecialForce
#ifdef TF_DEV_TESTS
		|| m_testGhostAim
#endif
		);
#ifdef TF_DEV_TESTS
	if( sfCut && CVAR_GET_FLOAT( "tf_dev_ghost_hitcut" ) == 0.0f )
		sfCut = false;
#endif
	if( sfCut )
	{
		cone = GhostSfAimConeDeg( acc, distU, crouched );
#ifdef TF_DEV_TESTS
		ALERT( at_console, "TFBOT ghostcut slot=%d dist=%.0f cut=%.2f accuracy=%.0f%% cone0=%.2fdeg cone=%.2fdeg\n", m_index, distU, kGhostSfHitCut, acc, BotAimConeDeg( acc, crouched ), cone );
#endif
		return tf_npc_aim::DeviateByCone( axis, cone, rollA, rollB );
	}
	cone = BotAimConeDeg( acc, crouched );
	return BotAimDirection( axis, acc, crouched, rollA, rollB );
}

void CTfBot::FightStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	const DifficultyRow &row = RowFor( m_difficulty );
	const Entry *te = m_targetEnt >= 0 ? m_mem.LastKnown( m_targetEnt ) : nullptr;
	if( !te )
	{
		ContactEnd( now );		// P15ct.1: the contact ended (the next sighting of him is a new contact with a new first turn)
		// the target is out of view: the last-seen fire (6.9.2) may shoot at him through breakables for a moment, else keep looking where it was (never fire)
		if( LastSeenStep( pl, dt ))
			return;
		if( m_huntUntil > now )
			Look( pl, m_huntPos, dt, 1.0f );
		m_triggerDown = false;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( m_crouchOn && CheckOutmatched( pl, now ))
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// P15cf.5: stood up, the retreat to cover runs from the next tick
		return;
	}
	// P15cq.9: a hunter with the led hostage as its pick shoots it (H78); a guard does not follow a seen enemy beyond its leash (D9.3)
	int leash = 0;
	if( GuardRole())
	{
		leash = GuardLeashStep( pl, *te, dt );
		if( leash == 1 )
			return;
	}
	// P15ba.8: the tactic against a shield holder this tick (the target must be the holder it was decided for)
	const ShieldTactic vsTactic = ( m_vs.target > 0 && m_vs.target == m_targetEnt && now - m_vs.at < 0.5f ) ? m_vs.tactic : ShieldTactic::None;
	const ShieldView *vsView = vsTactic != ShieldTactic::None ? ShieldViewOf( m_targetEnt ) : nullptr;
	// a head shot is tried now and then (the difficulty's headshot %): the point is decided every 0.7 s
	if( now >= m_aimRollAt )
	{
		m_aimRollAt = now + 0.7f;
		m_aimRollA = RANDOM_FLOAT( 0.0f, 1.0f );
		m_aimRollB = RANDOM_FLOAT( 0.0f, 1.0f );
		m_headAim = RANDOM_FLOAT( 0.0f, 100.0f ) < row.headshot;
	}
	Vector point( te->pos.x, te->pos.y, te->pos.z + ( m_headAim ? 18.0f : 0.0f ));
	if( vsView )
	{
		// D6: the open part's point; through-the-shield and pressing shots go at the middle of the box (a shot may be stopped, but it presses him)
		if( vsTactic == ShieldTactic::AimExposed && m_vs.part >= 0 )
			point = vsView->partPoint[m_vs.part];
		else if( vsTactic == ShieldTactic::ShootThrough || vsTactic == ShieldTactic::Press )
			point = vsView->boxCentre;
	}
	const Vector eye = pl->EyePosition();
	// P15ct.4 (R5): a hostage round: the shot goes to the first of head, chest or a shoulder whose line (and its stretch past him inside the bot's real aim cone) clears every protected hostage
	int aimPick = -2;
	if( !vsView )
	{
		const Vector chest( te->pos.x, te->pos.y, te->pos.z );
		Vector toT = chest - eye;
		Vector side = CrossProduct( toT.Length() > 1.0f ? toT.Normalize() : Vector( 1, 0, 0 ), Vector( 0, 0, 1 ));
		side = side.Length() < 0.01f ? Vector( 1, 0, 0 ) : side.Normalize();
		const Vector head = chest + Vector( 0, 0, 18.0f ), lsh = chest - side * 10.0f + Vector( 0, 0, 8.0f ), rsh = chest + side * 10.0f + Vector( 0, 0, 8.0f );
		Vector cand[4];
		if( m_headAim )
		{
			cand[0] = head;
			cand[1] = chest;
		}
		else
		{
			cand[0] = chest;
			cand[1] = head;
		}
		cand[2] = lsh;
		cand[3] = rsh;
		edict_t *tgtE = m_targetEnt > 0 && m_targetEnt <= gpGlobals->maxEntities ? INDEXENT( m_targetEnt ) : nullptr;
		const bool tCrouched = tgtE && !FNullEnt( tgtE ) && ( tgtE->v.flags & FL_DUCKING );
		const float coneDeg = tf_bot_perception::AimConeFor( pl, ( chest - eye ).Length(), now - m_targetSince, tCrouched );
		aimPick = tf_bot_perception::HostageClearAimPoint( pl, cand, 4, coneDeg );
		if( aimPick >= 0 )
			point = cand[aimPick];
		m_aimPick = aimPick;
	}
	Vector axis = point - eye;
	const float dist = axis.Length();
	float lookScale = 1.0f;
	if( m_react.phase != ReactPhase::Idle && m_targetEnt == m_react.attacker )		// P15bb.2: a man snaps round when shot
		lookScale = fmaxf( 1.0f, HitRowFor( m_difficulty ).turnRate / row.turnRate );
	if( dist > 1.0f )
		axis = axis * ( 1.0f / dist );
	// P15ct.1 (R6): a new contact: the angle from where the bot looks to the target (latched) and a fresh hold log; hard and expert bots turn to a target within 30 degrees at their answer-a-hit rate
	if( m_firstSightEnt != m_targetEnt || m_contact.firstSeen != te->firstSeen )		// a new target, or the same enemy seen again after he was lost (a new sighting: the reaction delay restarts)
	{
		const float yr0 = m_viewYaw / kRad2Deg, pr0 = m_viewPitch / kRad2Deg;
		const Vector view0( cosf( pr0 ) * cosf( yr0 ), cosf( pr0 ) * sinf( yr0 ), -sinf( pr0 ));
		// the contact of the target we leave goes to a small history, so a bot that flips between two enemies keeps one log per sighting (and the angle of the first sighting)
		if( m_firstSightEnt >= 0 )
			m_contactHist[m_contactHistAt++ % 3] = m_contact;
		m_firstSightEnt = m_targetEnt;
		if( !TF_BotFireOld())
		{
			m_fbWait = false;		// a new target: no burst pause left over from the last one (the pause is for the weapon's accuracy against shots at the last target)
			m_fbRounds = 0;
		}
		bool restored = false;
		for( int h = 0; h < 3 && !restored; h++ )
			if( m_contactHist[h].target == m_targetEnt && m_contactHist[h].firstSeen == te->firstSeen )
			{
				m_contact = m_contactHist[h];
				m_contactHist[h].target = -1;
				restored = true;
			}
		if( !restored )
		{
			m_contact.Begin( m_targetEnt, te->firstSeen );
			m_contact.angle = acosf( bound( -1.0f, DotProduct( view0, axis ), 1.0f )) * kRad2Deg;
		}
		m_firstSightAng = m_contact.angle;
	}
	if( !TF_BotFireOld())
		lookScale = fmaxf( lookScale, FirstSightTurnScale( m_difficulty, m_firstSightAng, now - te->firstSeen, m_contact.firstShot >= 0.0f ));
	Look( pl, point, dt, lookScale );

	// the angle between where the bot looks and where the target is
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	const float cosAng = DotProduct( view, axis );
	const float maxAng = fmaxf( 4.0f, atanf( 20.0f / fmaxf( dist, 50.0f )) * kRad2Deg * 1.5f );
	const bool inCone = acosf( bound( -1.0f, cosAng, 1.0f )) * kRad2Deg <= maxAng;

	CBasePlayerItem *act = pl->m_pActiveItem;
	const int wclass = ClassOf( act );
	CBasePlayerWeapon *w = act ? (CBasePlayerWeapon *)act->GetWeaponPtr() : nullptr;
	if( wclass == kClassMelee )
	{
		MeleeFightStep( pl, *te, dt );		// P15as.4: the knife (replaces the P15as.3 guard that kept a melee weapon out of the gun path)
		return;
	}
	FireInput in = {};
	in.canAim = m_mem.CanAimAt( m_targetEnt, now, ReactionFor( m_targetEnt, now )) && w && wclass != kClassEquipment && wclass != kClassGrenade && wclass != kClassMelee && wclass != kClassShield && wclass >= 0;
	if( vsTactic == ShieldTactic::CloseIn || vsTactic == ShieldTactic::FallBack || vsTactic == ShieldTactic::ThrowFrag || vsTactic == ShieldTactic::ThrowFlash )
		in.canAim = false;		// P15ba.8: nothing it holds hurts him now: no shots into the shield while it closes in, flanks or waits for a throw
	if( m_targetEnt == m_demoteEnt && now < m_demoteUntil )
		in.canAim = false;		// P15bb.1 D3: a holder just demoted: no shot into his shield while the next brain tick picks the gun target
	in.inCone = inCone;
	in.friendInLine = in.canAim && ( aimPick == -1 || ( aimPick == -2 ? tf_bot_perception::FriendInLine( pl, view, dist ) : tf_bot_perception::TeammateInLine( pl, view, dist )));		// P15ct.4: a hostage the aim point clears is no longer in the line
	in.frozen = tf_mode::RoundFrozen();
	in.semi = wclass == kClassPistol || wclass == kClassShotgun || wclass == kClassMarksman || wclass == kClassSniper;
	in.burst = false;
	const CBasePlayerGun *gunCtx = ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->AsGun() : nullptr;
	const bool mountScope = gunCtx && gunCtx->MountedScope() != nullptr;	// P15db.5 (R5): a gun with an ACOG zooms like the AUG A3
	in.scoped = gunCtx && gunCtx->CanZoomNow();	// P15dd.3: a Default AWP has no zoom: it never waits for one (the snipers and marksman rifles have a row, an ACOG gun a mount)
	in.zoomed = pl->m_iFOV > 0 && pl->m_iFOV < 90;
	in.dist = dist;	// P15az.4: a non-gun keeps its accuracy (100)
	in.weaponAccuracy = gunCtx ? gunCtx->AccuracyRecoveredPercent() : 100.0f;	// P15dg.2: the percent of the stance's range recovered (100 = as accurate as it gets standing or crouched)
	in.tapAccuracy = row.tapAccuracy;
	in.triggerWasDown = m_triggerDown;
	// P15cf.4: the range band, the weapon kind, the fire mode and the zoom this weapon wants at this range
	const WeaponKind kind = KindOf( wclass );
	if( m_bandEnt != m_targetEnt )
	{
		m_band = Band::None;		// a new target: plain band boundaries, no hysteresis memory, a fresh approach
		m_bandEnt = m_targetEnt;
		m_bestCloseAt = 0.0f;
		m_closing = false;
		m_hopNode = -1;
		m_nHopBad = 0;
	}
	if( m_stuckEnt != m_targetEnt )
		m_stuckEnt = -1;
	m_band = BandFor( dist, m_band );
	m_tac.kind = kind;
	m_tac.band = m_band;
	m_tac.distM = dist / kUnitsPerMeter;
	m_tac.move = Approach::None;
	m_tac.moveName = "hold";
	m_tac.at = now;
	ModeWant want = { 0, 0 };
	bool modeOk = true;
	m_tac.wantMode = 0;
	m_tac.shortBurst = 0;
	if( gunCtx )
		m_tac.curMode = (int)gunCtx->GetTriggerMode();
	const bool zombieKind = ZombieHuman() && ( kind == WeaponKind::Rifle || kind == WeaponKind::Smg );		// P15ci.5 (D5.7): grouped or alone decides, not the range band
	if(( kind == WeaponKind::Rifle || kind == WeaponKind::Marksman || zombieKind ) && gunCtx )
	{
		want = zombieKind ? ZombieModeWant( kind, m_zGrouped, gunCtx->TriggerModeDef().supported, m_shortRoll ) : WantedMode( kind, m_band, gunCtx->TriggerModeDef().supported, m_shortRoll );
		if( zombieKind && ( want.mode != m_zLogMode || now - m_zModeLogAt > 5.0f ))
		{
			m_zLogMode = want.mode;
			m_zModeLogAt = now;
			ALERT( at_console, "TFBOTZ mode bot=%d weapon=%s grouped=%d want=%d short=%d current=%d role=%s\n", m_index, KindName( kind ), m_zGrouped ? 1 : 0, want.mode, want.shortBurst, (int)gunCtx->GetTriggerMode(), HumanRoleName( m_zRole ));
		}
		in.semi = gunCtx->GetTriggerMode() == tf_trigger::kSemi;		// the shot rules follow the mode the weapon is really in
		in.burst = gunCtx->GetTriggerMode() == tf_trigger::kBurst;
		m_tac.shortBurst = want.shortBurst;
		modeOk = WantTriggerMode( pl, want.mode, now, in.canAim );		// P15ct.1 (R1): never holds the trigger (modeOk is only false with tf_dev_botfire_old 1)
	}
	else if( m_modeSw.active )
		WantTriggerMode( pl, 0, now, in.canAim );		// not a rifle any more: a switch in progress ends
	in.zoomWant = (signed char)ZoomWant( mountScope ? WeaponKind::Marksman : kind, m_band );	// P15db.5: the AUG A3's (marksman) zoom band rule for an ACOG gun; every other choice keeps the gun's own kind
	m_tac.zoomWant = in.zoomWant;
	// close in: a shotgun / SMG bot on a Seen target (the shield tactics, the VIP, a follower and the mission roles that must stand keep their own movement)
	const bool closeEligible = ( kind == WeaponKind::Shotgun || kind == WeaponKind::Smg ) && vsTactic == ShieldTactic::None && !m_isVip && !m_followHolder && !m_stand && !ZombieHuman()
		&& !( m_role == Role::Defuse || m_role == Role::Cover || m_role == Role::Defend || m_role == Role::Guard || m_role == Role::DropGuard || tf_bot::IsHostageRole( m_role ));		// P15cx.3: an ambusher stands and shoots from its spot (it does not close in)
	// P15bb.3a: burst control of a full-auto gun (rounds counted from the clip)
	bool moving = false;
	if( gunCtx )
	{
		const int wid0 = act ? act->iWeaponID() : 0;
		if( wid0 != m_fbWid && !TF_BotFireOld())
		{
			m_fbWid = wid0;		// P15ct.1: another weapon in hand: its magazine is not the last one's (the rounds "fired" by a switch to a smaller magazine started a burst pause)
			m_fbClip = -1;
			m_fbRounds = 0;
			m_fbWait = false;
		}
		const int clip = w->m_pWeaponContext->m_iClip;
		if( m_fbClip >= 0 && clip < m_fbClip )
		{
			m_fbRounds += m_fbClip - clip;
			m_fbShotAt = now;
		}
		m_fbClip = clip;
		if( !m_fbWait && now - m_fbShotAt > 0.5f )
			m_fbRounds = 0;		// a new run
		in.burstLimit = want.shortBurst > 0 ? want.shortBurst : (int)row.burstRounds;		// P15cf.4: an automatic-only rifle fires short bursts of 2 or 3 at medium and long range
		in.roundsInBurst = m_fbRounds;
		in.resumeAccuracy = row.burstResume;
		in.waiting = m_fbWait;
		in.waited = now - m_fbWaitAt;
		// P15ct.1 (R2): while the bot moves the weapon does not recover its accuracy, so the pause after a burst is short (easy 1.0 s ... expert 0.2 s)
		tf_accuracy::Movement mv = { ( pl->pev->flags & FL_ONGROUND ) != 0, ( pl->pev->flags & FL_DUCKING ) != 0, pl->pev->velocity.Length2D() };
		moving = !tf_accuracy::IsStill( mv );
		in.maxPause = TF_BotFireOld() ? kBurstMaxPause : BurstMaxPause( m_difficulty, moving );
	}
	FireOutput out = DecideFire( in );
	if( !modeOk )
		out.attack = false;		// P15cf.4: the fire mode is being switched: hold fire until the weapon is in it (or the switch is given up)
	// P15cx.3 (H155): an ambusher (and an answerer of a zone alarm) opens fire only when the target is inside its weapon's useful range (shotgun 15 m, SMG 30 m, pistol 20 m);
	// a hit or a shot at it, or a contact it has already fired in, is fought at once. A human-named exception to the P15ct.1 "bots fire at once" rule, for ambushers only.
	bool ambushHeld = false, ambushSelf = false;
	if( m_fireGate && out.attack && gunCtx )
	{
		ambushSelf = now - m_hitAt < tf_bot::kSfThreatHitS || ( m_react.phase != ReactPhase::Idle && m_react.attacker == m_targetEnt );
		if( tf_bot_route_ambush::AmbushHoldsFire( kind, dist, ambushSelf, m_contact.firstShot >= 0.0f, false ))
		{
			out.attack = false;
			ambushHeld = true;
		}
	}
	if( closeEligible && m_stuckEnt != m_targetEnt )
	{
		const Approach ap = ApproachFor( kind, dist, m_closing );
		if(( ap == Approach::Cover || ap == Approach::Rush ) && !FireWhileClosing( kind, dist ))
			out.attack = false;		// D4.7: beyond its useful range a closing bot does not spray
	}
	if( out.startWait )
	{
		m_fbWait = true;
		m_fbWaitAt = now;
		m_fbBursts++;
		m_shortRoll = RANDOM_FLOAT( 0.0f, 1.0f );		// P15cf.4: the next short burst is 2 or 3 rounds
		ALERT( at_aiconsole, "TFBOT burst slot=%d rounds=%d accuracy=%.0f resume=%.0f\n", m_index, m_fbRounds, in.weaponAccuracy, in.resumeAccuracy );
		m_fbRounds = 0;
	}
	else if( m_fbWait && !out.wait )
	{
		m_fbWait = false;
		m_fbRounds = 0;
	}
	// P15ct.1: why this think did not fire (the TFBOTREACT line names the reason held longest)
	HoldWhy holdWhy = HoldWhy::None;
	if( !out.attack )
	{
		if( ambushHeld )
			holdWhy = HoldWhy::Ambush;
		else if( !in.canAim )
			holdWhy = m_pc.unknownEnt == m_targetEnt ? HoldWhy::Budget : ( m_mem.CanAimAt( m_targetEnt, now, ReactionFor( m_targetEnt, now )) ? ( gunCtx ? HoldWhy::Other : HoldWhy::NoGun ) : HoldWhy::Reaction );
		else if( !in.inCone )
			holdWhy = HoldWhy::Turn;
		else if( in.friendInLine )
			holdWhy = tf_bot_perception::HostageHoldFor( pl, now ) ? HoldWhy::Hostage : HoldWhy::Teammate;
		else if( out.wait || in.waiting )
			holdWhy = HoldWhy::Burst;
		else if( !modeOk )
			holdWhy = HoldWhy::Mode;
		else if( in.frozen )
			holdWhy = HoldWhy::Frozen;
		else if( in.scoped && ( in.zoomWant < 0 ? in.dist > kZoomDist : in.zoomWant == 1 ) && !in.zoomed )
			holdWhy = HoldWhy::Zoom;		// a scoped gun zooms first
		else if( !in.scoped && in.dist > kTapDist && in.weaponAccuracy < in.tapAccuracy )
			holdWhy = HoldWhy::Tap;		// the weapon's accuracy is not back yet
		else if(( in.semi || in.burst ) && in.triggerWasDown )
			holdWhy = HoldWhy::Release;		// the trigger is released between two rounds
		else
			holdWhy = HoldWhy::Other;
		m_contact.Note( holdWhy, dt );
	}
	if( in.canAim && in.inCone && in.friendInLine && now >= m_holdLogAt )
	{
		m_holdLogAt = now + 1.0f;
		if( const int hostage = tf_bot_perception::HostageHoldFor( pl, now ))
			ALERT( at_console, "TFBOTH holdfire slot=%d hostage=%d target=%d\n", m_index, hostage, m_targetEnt );		// P15cm.6 (H37)
		else
			ALERT( at_console, "TFBOT holdfire slot=%d target=%d why=teammate-in-line\n", m_index, m_targetEnt );
	}
	// P15bb.1 D5: a teammate stood in the line for kFriendLineSidestep: step aside (up to 64 u, the side with room and a floor, never into a teammate), facing the target, then stand again
	if( in.canAim && in.inCone && in.friendInLine )
	{
		if( m_lineHeldEnt != m_targetEnt || m_lineHeldSince < 0.0f )
		{
			m_lineHeldEnt = m_targetEnt;
			m_lineHeldSince = now;
		}
		if( m_followHolder )
		{
			// P15bb.7 (D6): a follower flips to the other side of the holder instead of the random step
			if( ShouldFlipSide( now - m_lineHeldSince, now - m_followFlipAt ))
				FollowFlipSide( now, "line" );
		}
		else if( now - m_lineHeldSince >= ( tf_bot_perception::HostageHoldFor( pl, now ) ? tf_bot::kHostageSidestepAfter : kFriendLineSidestep ) && now >= m_sidestepUntil && now - m_sidestepAt > 1.0f )
		{
			m_sidestepAt = now;
			const bool hostageLine = tf_bot_perception::HostageHoldFor( pl, now ) != 0;
			const float stepDist = hostageLine ? tf_bot::kHostageSidestepDist : kSidestepDist;
			const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
			float bestClear = -1.0f, bestYaw = 0.0f;
			for( int sgn = -1; sgn <= 1; sgn += 2 )
			{
				const float moveYaw = m_viewYaw - 90.0f * (float)sgn;		// sgn 1: the bot's right, -1: its left
				const float ym = moveYaw / kRad2Deg;
				const Vector dir( cosf( ym ), sinf( ym ), 0 );
				const Vector from = pl->pev->origin;
				TraceResult tr;
				UTIL_TraceHull( from, from + dir * stepDist, dont_ignore_monsters, ( pl->pev->flags & FL_DUCKING ) ? head_hull : human_hull, pl->edict(), &tr );
				const float clear = tr.flFraction * stepDist;
				if( clear < 24.0f )
					continue;
				TraceResult fl;
				UTIL_TraceLine( tr.vecEndPos, tr.vecEndPos - Vector( 0, 0, 36.0f + 24.0f ), ignore_monsters, pl->edict(), &fl );
				if( fl.flFraction >= 1.0f )
					continue;		// no floor within 24 u below the feet: never off a ledge
				if( clear > bestClear )
				{
					bestClear = clear;
					bestYaw = moveYaw;
				}
			}
			if( bestClear >= 24.0f )
			{
				m_sidestepYaw = bestYaw;
				m_sidestepCount++;
				m_sidestepUntil = now + bestClear / speed;
				ALERT( at_console, "TFBOT sidestep slot=%d target=%d why=%s dir=%s dist=%.0f\n", m_index, m_targetEnt, hostageLine ? "hostage-in-line" : "teammate-in-line", NormalizeAngle( bestYaw - m_viewYaw ) < 0.0f ? "right" : "left", bestClear );
			}
		}
	}
	else
		m_lineHeldSince = -1.0f;
	if( now < m_sidestepUntil )
	{
		float fwd, side;
		const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
		MoveFromDirection( m_viewYaw, m_sidestepYaw, speed, fwd, side );
		m_triggerDown = false;
		Send( pl, fwd, side, 0.0f, 0, dt );
		return;
	}
	m_triggerDown = out.attack;
	if( out.attack )
	{
		m_tac.fires++;
		( in.zoomed ? m_tac.firesZoomed : m_tac.firesUnzoomed )++;
		const int fm = gunCtx ? (int)gunCtx->GetTriggerMode() : 0;
		if( fm == tf_trigger::kSemi ) m_tac.firesSemi++;
		else if( fm == tf_trigger::kFullAuto ) m_tac.firesAuto++;
		else if( fm == tf_trigger::kBurst ) m_tac.firesBurst++;
	}
	if( out.attack )
		ReactAnswerLog( now, m_targetEnt );		// P15bb.2
	if( out.attack && m_contact.Fire( now ))
		ContactShotLog( pl, now, te->firstSeen, dist, moving, kind );
	if( out.attack && m_fireGate && m_gateShotEnt != m_targetEnt )
	{
		m_gateShotEnt = m_targetEnt;
		ALERT( at_console, "TFBOTH ambush-fire slot=%d target=%d dist=%.1f weapon=%s why=%s\n", m_index, m_targetEnt, dist / kUnitsPerMeter, KindName( kind ), ambushSelf ? "self-defence" : "in-range" );
	}
	if( out.attack && m_firedFor != m_targetEnt )
	{
		m_firedFor = m_targetEnt;
		ALERT( at_console, "TFBOT fire slot=%d target=%d seen-for=%.2f reaction=%.2f source=seen dist=%.0f\n", m_index, m_targetEnt, now - te->firstSeen, row.reaction, dist );
	}

	unsigned short buttons = ButtonsFor( 0, true, out.attack, out.attack2, false, false );
	if( out.attack )
	{
		// the bot's aim error, on top of the weapon's own cone and the sustained-fire rule (never instead of them)
		const Vec3 ax = { axis.x, axis.y, axis.z };
		float acc = 0.0f, cone = 0.0f;
		const Vec3 d = AimShot( pl, m_targetEnt, ax, dist, now - m_targetSince, m_aimRollA, m_aimRollB, acc, cone );
		m_fireYaw = atan2f( d.y, d.x ) * kRad2Deg;
		m_firePitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y )) * kRad2Deg;
		m_hasFire = true;
#ifdef TF_DEV_TESTS
		if( now >= m_shotLogAt )
		{
			m_shotLogAt = now + 0.3f;
			const AccuracyRange rng = BotAccuracyRange( m_difficulty, pl->m_pActiveItem ? pl->m_pActiveItem->iWeaponID() : 0 );
			const float err = acosf( bound( -1.0f, d.x * axis.x + d.y * axis.y + d.z * axis.z, 1.0f )) * kRad2Deg;
			ALERT( at_console, "TFBOT aim slot=%d dist=%.0f accuracy=%.0f%% cone=%.2fdeg range=%.0f-%.0f error=%.1fdeg view-error=%.1fdeg ghost=%d\n", m_index, dist, acc, cone, rng.low, rng.high, err, acosf( bound( -1.0f, cosAng, 1.0f )) * kRad2Deg, ( tf_ghost_server::MatchOn() && m_targetEnt > 0 && m_targetEnt < 33 && tf_ghost_server::IsGhost( (CBasePlayer *)UTIL_PlayerByIndex( m_targetEnt ))) ? 1 : 0 );
		}
#endif
	}
	// P15cq.9 / P15ct.1 (R4): a guard whose target is beyond its leash walks back to its post and shoots on the way (the normal shot rules decided `out`); only the chase is refused
	if( leash == 2 )
	{
		GuardLeashMove( pl, *te, buttons, out.attack && ( TF_BotFireOld() ? false : FireWhileClosing( kind, dist )), dist, dt );
		return;
	}
	// P15ct.5 (H111): a leader keeps walking his route while he fights: he shoots on the way, stops at most 2 s for an enemy within 15 m, never chases
	if( FightWhileLeading())
	{
		LeadFightMove( pl, *te, buttons, out.attack, dist, dt );
		return;
	}
	// P15ci.5 (D5.6): a zombie closer than 8 m: step back while firing (never off a ledge, never into another zombie)
	if( ZombieBackAway( pl, buttons, dt ))
		return;
	// P15cf.4: a shotgun / SMG bot closes in (cover to cover, then a rush); the log line follows the decision
	{
		const bool closed = closeEligible && CloseInStep( pl, *te, dist, dt, buttons );
		TacticsLog( pl, now );
		if( closed )
			return;
	}
	// a duel that does not end (6 s on the same target, still far): advance on him in turns of 2 s (P15bb.7: never a shield follower, it keeps its slot) (shots through a grate or an equal fight decide nothing)
	if( !m_followHolder && !ZombieHolder() && vsTactic == ShieldTactic::None && now - m_targetSince > 6.0f && dist > 250.0f && fmodf( now - m_targetSince - 6.0f, 4.0f ) < 2.0f && !( m_role == Role::Defuse || m_role == Role::Cover || m_role == Role::Defend || m_role == Role::Guard || tf_bot::IsHostageRole( m_role )))
	{
		m_triggerDown = false;
		WalkTo( pl, Vector( te->pos.x, te->pos.y, te->pos.z ), dt, false );
		return;
	}
	// P15ba.8: close in, flank (a flash window) or press (the VIP): walk with the view on him, the shot (an open part or the box) fired on the way
	if( vsView && !m_stand && ( vsTactic == ShieldTactic::CloseIn || vsTactic == ShieldTactic::Press || ( vsTactic == ShieldTactic::ThrowFlash && m_vs.flank )))
	{
		m_extraButtons = buttons;
		m_triggerDown = out.attack;
		FlankStep( pl, dt, vsView, Vector( te->pos.x, te->pos.y, te->pos.z ), vsTactic == ShieldTactic::Press );
		return;
	}
	// stand and shoot (standing still keeps the accuracy); a far target is approached
	if( dist > 1500.0f && !out.attack && !m_stand && !ZombieHolder() && !GuardRole())
	{
		WalkTo( pl, Vector( te->pos.x, te->pos.y, te->pos.z ), dt, false );
		return;
	}
	if( m_followHolder )
	{
		// P15bb.7 (D5): a follower stays in its slot behind the holder (and never slides: the holder is exempt from the spacing, the slot is its place)
		if( FollowKeepSlot( pl, buttons, Vector( te->pos.x, te->pos.y, te->pos.z ), m_targetEnt, dt ))
			return;
	}
	else if( SpacingSlideStep( pl, axis, out.attack, m_fbWait, dt ))		// P15bb.5: a teammate too close: slide apart between shots
		return;
	// P15cf.5: a hard or expert bot standing still at medium or long range crouches while it fires (the crouched accuracy and its faster recovery)
	{
		const bool reloading = gunCtx && w->m_pWeaponContext->m_fInReload;
		const Approach ap = ( closeEligible && m_stuckEnt != m_targetEnt ) ? ApproachFor( kind, dist, m_closing ) : Approach::None;
		if( m_difficulty == Difficulty::Hard || m_difficulty == Difficulty::Expert )
		{
			m_crouchSeen = true;
			if( CrouchWanted( pl, point, in.canAim && vsTactic == ShieldTactic::None, reloading, kind, ap, now ))
				buttons |= kBtnDuck;
		}
	}
	Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );
}

// P15as.4: the knife in hand. Out of reach the bot goes to the target (straight at it inside kMeleeChaseDirect with a clear line, else along the waypoints); in reach it faces the target
// and holds the primary attack, so the weapon's own rhythm applies. P15cz.8 (G20, human 2027-01-01; REPLACES the 2026-12-09 "a bot never stabs"): tf_bot_melee decides the buttons:
// the slash as before, or the stab (attack2) when one stab would kill the target; the approach, look and steering run every frame whatever the stab state.
void CTfBot::MeleeFightStep( CBasePlayer *pl, const Entry &te, float dt )
{
	const float now = gpGlobals->time;
	const DifficultyRow &row = RowFor( m_difficulty );
	const Vector point( te.pos.x, te.pos.y, te.pos.z );
	const Vector eye = pl->EyePosition();
	Look( pl, point, dt, 1.0f );
	Vector axis = point - eye;
	const float dist = axis.Length();
	if( dist > 1.0f )
		axis = axis * ( 1.0f / dist );
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	const float maxAng = fmaxf( 4.0f, atanf( 20.0f / fmaxf( dist, 50.0f )) * kRad2Deg * 1.5f );
	const bool inCone = acosf( bound( -1.0f, DotProduct( view, axis ), 1.0f )) * kRad2Deg <= maxAng;

	// the reach is measured to the target's box (its entity while it exists, else a player-sized box round the last known point)
	Vector bmin = point + Vector( -16, -16, -36 ), bmax = point + Vector( 16, 16, 36 );
	edict_t *tgt = ( m_targetEnt > 0 && m_targetEnt <= gpGlobals->maxEntities ) ? INDEXENT( m_targetEnt ) : nullptr;
	if( tgt && !FNullEnt( tgt ) && tgt->v.takedamage != DAMAGE_NO && tgt->v.deadflag == DEAD_NO )
	{
		bmin = tgt->v.absmin;
		bmax = tgt->v.absmax;
	}
	CBasePlayerItem *act = pl->m_pActiveItem;
	const tf_melee::Def *def = act ? tf_melee::DefFor( act->iWeaponID()) : nullptr;
	const float reach = def ? def->slashReach : 48.0f;
	MeleeFireInput in = {};
	in.canAim = m_mem.CanAimAt( m_targetEnt, now, ReactionFor( m_targetEnt, now ));
	in.inCone = inCone;
	in.friendInLine = in.canAim && tf_bot_perception::FriendInLine( pl, view, dist );
	if( !in.friendInLine && SneakBHostageOn())
		in.friendInLine = tf_bot_perception::HostageInMeleeLine( pl, view, reach + 16.0f );		// P15cu.6b: the knife never hurts a hostage the bot must protect (a ghost cutting at a player behind a held hostage)
	in.frozen = tf_mode::RoundFrozen();
	in.approachUnaimed = m_za.on || m_ggRush;		// P15cp.2 D2.6: a zombie bot closes in at once, the reaction time gates only the swing
	in.reachDist = tf_npc_melee::ReachDistance( tf_nav::MakeVec3( eye.x, eye.y, eye.z ), tf_nav::MakeVec3( bmin.x, bmin.y, bmin.z ), tf_nav::MakeVec3( bmax.x, bmax.y, bmax.z ));
	in.reach = reach;
	const MeleeFireOutput out = DecideMeleeFire( in );
	const unsigned short mb = MeleeButtons( pl, ( tgt && !FNullEnt( tgt )) ? CBaseEntity::Instance( tgt ) : nullptr, in, out, now );		// P15cz.8 (G20)
	m_triggerDown = mb != 0;
	if( mb != 0 )
		ReactAnswerLog( now, m_targetEnt );		// P15bb.2
	if( now >= m_meleeLogAt )
	{
		m_meleeLogAt = now + 0.5f;
		ALERT( at_console, "TFBOT melee slot=%d target=%d reach=%.0f action=%s\n", m_index, m_targetEnt, in.reachDist, ( mb & kBtnAttack2 ) ? "stab" : ( out.attack ? "attack" : ( out.approach ? "approach" : "hold" )));
	}
	if( out.approach && !m_stand )
		m_extraButtons |= ( mb & kBtnAttack2 );		// P15cz.8: a stab starts up to 24 u beyond its reach: the wind-up runs while the last step closes
	if( out.approach && !m_stand )
	{
		// P15cj: a target on higher ground is not chased straight (the zombie stood at the foot of the crate or the balcony): the last leg is a climb, else the waypoint path
		const Vector feetNow = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
		const Vector tFeet( point.x, point.y, ( tgt && !FNullEnt( tgt ) ) ? tgt->v.origin.z + tgt->v.mins.z : point.z - 36.0f );
		const float rise = tFeet.z - feetNow.z, flat = ( tFeet - feetNow ).Length2D();
		const tf_bot_climb::ClimbKind ck = ( m_za.on && !tf_bot_climb::Legacy()) ? tf_bot_climb::ClimbFor( flat, rise ) : tf_bot_climb::ClimbKind::None;
		// italy-balcony-waypoints: the climbs straight at the target (the last leg, the next ledge) are for a zombie whose waypoint path ends here (the node it would walk to is the one under it, or
		// the target is within 2.5 m across); a zombie on a planned path, or with a path still to walk to a node elsewhere, follows the path (its jump and crouch-jump links included). The
		// climb straight at the target pulled it off the route on cs_italy_cz (along the facade ledge, over its end; under the balcony) each time, and it started the whole route again.
		bool pathEndsHere = !m_follower.Active();
		if( pathEndsHere && ck != tf_bot_climb::ClimbKind::None && flat >= 100.0f && tf_bot_nav::Available())
		{
			const int goal = ApproachNode( point, false ), here = tf_nav_world::NearestReachableNode( feetNow, tf_bot_nav::kMask, m_edict );
			pathEndsHere = goal < 0 || goal == here;
		}
		if( pathEndsHere && ( ck == tf_bot_climb::ClimbKind::Jump || ck == tf_bot_climb::ClimbKind::CrouchJump ) && ClimbStep( pl, tFeet, ck == tf_bot_climb::ClimbKind::CrouchJump, dt ))
			return;
		if( ck == tf_bot_climb::ClimbKind::TooHigh && pathEndsHere && now >= m_climbOffUntil )
		{
			Vector ledge;
			if( FindLedge( pl, tFeet, ledge ))
			{
				// the next ledge toward him (a stack of crates, a stair of balconies): climbed like the last leg, then the next one is looked for
				const float lr = ledge.z - feetNow.z;
				if( now >= m_climbLogAt )
				{
					m_climbLogAt = now + 1.0f;
					m_ledges++;
					ALERT( at_console, "TFBOTZ ledge bot=%d rise=%.0f to-target=%.0f (his rise %.0f, across %.0f)\n", m_index, lr, ( tFeet - ledge ).Length(), rise, flat );
				}
				if( ClimbStep( pl, ledge, lr > tf_bot_climb::kStandJumpU, dt ))
					return;
			}
		}
		if( ck == tf_bot_climb::ClimbKind::TooHigh && !m_follower.Active() && tf_bot_nav::Available())
		{
			const int goal = ApproachNode( point, false ), here = tf_nav_world::NearestReachableNode( feetNow, tf_bot_nav::kMask, m_edict );
			if( goal < 0 || goal == here || flat < 100.0f )
			{
				HopUnderStep( pl, tFeet, dt );		// the way ends under him: no standing idle
				return;
			}
		}
		bool clear = false;
		if( dist < kMeleeChaseDirect && ( !m_za.on || tf_bot_climb::Legacy() || tf_bot_climb::ChaseDirectOk( rise )))
		{
			TraceResult tr;
			UTIL_TraceLine( eye, point, dont_ignore_monsters, pl->edict(), &tr );
			clear = tr.flFraction >= 1.0f || ( tgt && tr.pHit == tgt );
			if( clear && m_za.on && !tf_bot_climb::Legacy() && tf_bot_nav::Available())
			{
				// italy-balcony-waypoints: a clear line is not an open way: a railing or a low wall between the zombie and a target at his level stopped him against it (the waypoint path hops it)
				TraceResult hw;
				UTIL_TraceHull( pl->pev->origin, Vector( point.x, point.y, pl->pev->origin.z ), ignore_monsters, human_hull, pl->edict(), &hw );
				const float flat2 = ( Vector( point.x, point.y, 0 ) - Vector( pl->pev->origin.x, pl->pev->origin.y, 0 )).Length();
				clear = hw.flFraction >= 1.0f || hw.flFraction * flat2 >= flat2 - 48.0f;
			}
		}
		if( m_ggRush && clear && !m_stand )
		{
			// P15cz.4 (D4.5): a knife-stage rusher strafes in: a side step on top of the run, alternating every 0.45 s (the side move only; the buttons stay task 85's)
			const float st = RushStrafe( dist, now, m_index );
			if( st != 0.0f )
			{
				const float spd = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
				Send( pl, spd, st * spd * 0.6f, 0.0f, 0, dt );
				return;
			}
		}
		WalkTo( pl, point, dt, clear );
		return;
	}
	float fwd = 0.0f;
	if( out.attack && in.reachDist > reach * 0.8f && !m_stand )
		fwd = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;		// a small push keeps the target from backing out of reach
	// P15cu.6b (D7.8): a ghost cutting at a Special Force player circles round him toward his back while it swings (a strafe at the run, the way round that is shorter), until it is in the rear arc
	float side = 0.0f;
	if( SneakBHostageOn() && !m_stand && tf_ghost_server::IsGhost( pl ) && m_targetEnt > 0 && m_targetEnt <= gpGlobals->maxClients && in.reachDist < reach * 1.6f )
	{
		CBasePlayer *tp2 = (CBasePlayer *)UTIL_PlayerByIndex( m_targetEnt );
		if( tp2 && tp2->IsAlive() && tp2->m_tfTeam == tf_teams::Team::SpecialForce )
		{
			const Vector dd = pl->pev->origin - tp2->pev->origin;
			float off = atan2f( dd.y, dd.x ) * kRad2Deg - tp2->pev->v_angle.y;
			while( off > 180.0f )
				off -= 360.0f;
			while( off < -180.0f )
				off += 360.0f;
			if( fabsf( off ) < 150.0f )
				side = ( off > 0.0f ? 1.0f : -1.0f ) * ( pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed );
		}
	}
	if( !m_stand )
		fwd = tf_bot_melee::StabSpacing( m_stab.running, in.reachDist, def ? def->stabReach : 48.0f, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed, fwd );		// P15cz.8: no walking into the target while the blade is out
	Send( pl, fwd, side, 0.0f, ButtonsFor( 0, true, ( mb & kBtnAttack ) != 0, ( mb & kBtnAttack2 ) != 0, false, false ), dt );
}

void CTfBot::HuntStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( m_huntEnt >= 0 )
	{
		// the hunted enemy's current position (Server, or a sighting): the hunt goes where he is now
		const Entry *e = m_mem.LastKnown( m_huntEnt );
		if( e && HuntFollows( e->src, tf_bot_roam_server::Active() && !m_ggRush ) && now - e->time < 0.6f )		// P15bc.2 (D2): no Server follow in the roam modes
		{
#ifdef TF_DEV_TESTS
			if( e->src == KnowSource::Server )
				TF_Bot_RoamNoteFollow();
#endif
			if(( Vector( e->pos.x, e->pos.y, e->pos.z ) - m_huntPos ).Length() > 96.0f )
				m_follower.Clear();		// he moved: plan again
			m_huntPos = Vector( e->pos.x, e->pos.y, e->pos.z );
			m_huntUntil = now + 2.0f;
		}
	}
	if( m_hostageActive && m_role == Role::Attack && AttackChaseBlocked( m_huntPos ))
		m_huntUntil = 0.0f;		// P15cx.2 (H137): an attacker does not hunt a place more than 15 m off its route
	if( now > m_huntUntil || WalkTo( pl, m_huntPos, dt, false ))
	{
		m_tasks.Remove( TaskId::HuntEnemy );
		m_huntUntil = 0.0f;
		m_huntDoneAt = now;
	}
}

void CTfBot::CoverStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( m_goalNode < 0 || !m_follower.Active())
	{
		// nearest node out of the enemy's line (SyPB FindCoverWaypoint), the enemy position from the memory
		const Entry *e = m_mem.Best( now, !tf_bot_roam_server::Active());		// P15bc.2 (D2)
		int pick = -1, spare = -1;
		if( e && tf_bot_nav::Available())
		{
			const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
			const Vector from( e->pos.x, e->pos.y, e->pos.z );
			int cand[32];
			const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( feet ), tf_bot_nav::kMask, 700.0f, cand, 32 );
			for( int i = 0; i < n && pick < 0; i++ )
			{
				const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( cand[i] ).floor ) + Vector( 0, 0, 36 );
				TraceResult tr;
				UTIL_TraceLine( from, at, ignore_monsters, nullptr, &tr );
				if( tr.flFraction < 1.0f && ( at - feet ).Length() > 64.0f )
				{
					if( SpacingNodeTaken( pl, tf_nav_world::ToVector( tf_nav_world::Graph().At( cand[i] ).floor )))
					{
						if( spare < 0 )
							spare = cand[i];		// P15bb.5 D6: a node by a teammate only when no other cover is valid
					}
					else
						pick = cand[i];
				}
			}
			if( pick < 0 )
				pick = spare;
		}
		if( pick < 0 || !PlanTo( pl, pick ))
		{
			m_tasks.Remove( TaskId::SeekCover );
			m_coverUntil = now + 4.0f;
			if( m_coverReload )
				m_wantReload = true;		// no cover in reach: reload where it stands
			m_coverReload = false;
			return;
		}
	}
	m_arrived = false;
	StepWalk( pl, dt );
	if( m_arrived )
	{
		// phase D: low magazine -> reload here, out of the enemy's line, then go on (6.9.1)
		CBasePlayerItem *act = pl->m_pActiveItem;
		CBasePlayerWeapon *w = act ? (CBasePlayerWeapon *)act->GetWeaponPtr() : nullptr;
		if( m_coverReload && w && w->m_pWeaponContext && w->iMaxClip() > 0 && ( w->m_pWeaponContext->m_fInReload || MagazineLow( w->m_pWeaponContext->m_iClip, w->iMaxClip())) && now < m_coverUntil + 6.0f )
		{
			if( m_coverHold == 0.0f ) m_coverHold = now + 6.0f;
			if( now < m_coverHold )
			{
				m_wantReload = !w->m_pWeaponContext->m_fInReload;
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				return;
			}
		}
		m_coverHold = 0.0f;
		m_coverReload = false;
		m_tasks.Remove( TaskId::SeekCover );
		m_coverUntil = now + 4.0f;
	}
}

void CTfBot::PickupStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	Vector d = m_itemPos - feet;
	d.z = 0.0f;
	const float dist = d.Length();
	if( m_lpActive )
	{
		// the low-ammo pickup (human 2026-12-03): walk to the weapon, drop the own weapon of the slot first, then take the new one
		CBaseEntity *tgt = m_itemEnt > 0 ? CBaseEntity::Instance( INDEXENT( m_itemEnt )) : nullptr;
		const bool gone = !tgt || ( tgt->pev->flags & FL_KILLME ) || ( tgt->pev->effects & EF_NODRAW );
		bool have = false;
		for( int s = 0; s < MAX_ITEM_TYPES && m_lpDropped; s++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
				if( !strcmp( STRING( it->pev->classname ), m_lpTargetClass ))
					have = true;
		const char *result = nullptr;
		if( have )
		{
			pl->SelectItem( m_lpTargetClass );
			result = "done";
		}
		else if( gone && !m_lpDropped )
			result = "gone";
		else if( now > m_itemUntil || ( m_lpDropped && now > m_lpDropAt + 3.0f ))
			result = "timeout";
		if( result )
		{
			ALERT( at_console, "TFBOT lowammo pickup slot=%d ent=%d result=%s weapon=%s\n", m_index, m_itemEnt, result, m_lpTargetClass );
			m_lpActive = false;
			m_lpDropped = false;
			m_ammoAction = AmmoAction::None;
			m_lowWon = false;
			m_tasks.Remove( TaskId::PickupItem );
			return;
		}
		if( !m_lpDropped && dist < 64.0f )
		{
			CBasePlayerItem *drop = nullptr;
			for( int s = 0; s < MAX_ITEM_TYPES && !drop; s++ )
				for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
					if( !strcmp( STRING( it->pev->classname ), m_lpDropClass ))
						drop = it;
			m_lpDropped = true;
			m_lpDropAt = now;
			if( drop && !pl->TF_DropItem( drop ))
				ALERT( at_console, "TFBOT lowammo pickup slot=%d ent=%d result=drop-refused\n", m_index, m_itemEnt );
			else if( drop )
				ALERT( at_console, "TFBOT lowammo pickup slot=%d ent=%d result=dropped weapon=%s\n", m_index, m_itemEnt, m_lpDropClass );
		}
		if( WalkTo( pl, m_itemPos, dt, dist < 150.0f ) && dist >= 150.0f )
			m_itemUntil = 0.0f;
		return;
	}
	if( now > m_itemUntil || dist < ( m_itemShield ? 10.0f : 40.0f ))
	{
		m_tasks.Remove( TaskId::PickupItem );
		return;
	}
	if( m_itemShield && dist < 80.0f )
	{
		// P15bb.6: the last steps straight onto the shield (the direct walk stops 24 u short, and a lying shield's touch box is small)
		const float moveYaw = atan2f( d.y, d.x ) * kRad2Deg;
		m_viewYaw = TurnToward( m_viewYaw, moveYaw, RowFor( m_difficulty ).turnRate * 1.5f, dt );
		float fwd, side;
		MoveFromDirection( m_viewYaw, moveYaw, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed, fwd, side );
		Send( pl, fwd, side, 0.0f, 0, dt );
		return;
	}
	// P15cf.1: a bot fetching the dropped C4 walks the graph to the node nearest it (also when the straight hull probe from the C4 reaches none) and the last 320 u straight
	const bool fetching = m_role == Role::Fetch;
	const float directNear = fetching ? 320.0f : 150.0f;
	if( WalkTo( pl, m_itemPos, dt, dist < directNear, fetching ) && dist >= directNear )
		m_tasks.Remove( TaskId::PickupItem );
}

// P15by.1 (D19): what a heard shot makes this bot do now. Fighting a seen enemy: keep fighting (the view still leads toward the shot when nothing is in sight);
// a mission role: only turn toward it; otherwise the hunt walks to the firing position.
const char *CTfBot::ShotNewsAction( void ) const
{
	if( m_tasks.Has( TaskId::FightEnemy ))
		return "fighting";
	const bool onMission = m_role == Role::Carry || m_role == Role::Rush || m_role == Role::Fetch || m_role == Role::Escort || m_role == Role::Guard
		|| m_role == Role::Escape || m_role == Role::Defuse || m_role == Role::Cover || m_role == Role::Search || m_role == Role::VipEscape || tf_bot::IsHostageRole( m_role );
	return onMission ? "mission" : "hunt";
}

#ifdef TF_DEV_TESTS
// P15ct.7: one frame of the driven leader: straight at the point by real player movement (the run, the walk cap, the crouch button); 0.5 s without progress and a jump (a step or a crate between two waypoints)
void CTfBot::DevDriveStep( CBasePlayer *pl, float dt )
{
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	Vector d = m_devDrivePt - feet;
	d.z = 0.0f;
	const float dist = d.Length();
	const float now = gpGlobals->time;
	unsigned short buttons = m_devDriveDuck ? tf_bot::kBtnDuck : 0;
	m_moveCap = m_devDriveCap;
	if( dist < 24.0f )
	{
		m_devDriveStuckAt = now;
		m_devDriveLast = feet;
		Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );
		return;
	}
	float moveYaw = atan2f( d.y, d.x ) * kRad2Deg;
	// held for a second (a door frame, a corner the straight line clips): it steers 50 degrees off the line to one side, then the other, every half second, as a player slides round a corner
	if( m_devDriveStuckAt > 0.0f && now - m_devDriveStuckAt > 1.0f )
		moveYaw += ( (int)( ( now - m_devDriveStuckAt ) * 2.0f ) % 2 ) ? 50.0f : -50.0f;
	m_viewYaw = TurnToward( m_viewYaw, moveYaw, 720.0f, dt );
	m_viewPitch = 0.0f;
	if(( feet - m_devDriveLast ).Length2D() > 12.0f || m_devDriveStuckAt <= 0.0f )
	{
		m_devDriveLast = feet;
		m_devDriveStuckAt = now;
	}
	else if( now - m_devDriveStuckAt > 0.5f && !m_devDriveDuck )
		buttons |= tf_bot::kBtnJump;
	else if( now - m_devDriveStuckAt > 1.0f )
		buttons = tf_bot::kBtnJump;		// held 1 s while crouched (a step the crouch cannot climb): it stands up and jumps, as a player does
	float fwd, side;
	const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	MoveFromDirection( m_viewYaw, moveYaw, speed, fwd, side );
	Send( pl, fwd, side, 0.0f, buttons, dt );
}
#endif
