/*
tf_bot_zombie_ai_run.cpp - Tactical Force P15ci.6: the zombie bots (CTfBot members)
A zombie bot of a Zombie match plays by the phase of its team: Surprise (fewer than 40 % zombies): it picks the most isolated human and RUNS the route to him that no human sees, rushing within 20 m, when seen
by him, when he is busy or after a hit; Swarm (40 % or more): the whole team rushes one target group at once, from wherever it is (P15cp.2: no gather point, no wait). A human it sees within 10 m is attacked
on the way, in either phase. It never stands or walks still on purpose while a reachable human lives (no crouched wait, no stop-and-turn after a hit, no seek-cover). Below 30 % health it flees to a spot out of
every human's sight and heals there to 80 % (standing still: P15ci.2 heals it), only in the Surprise phase and only with no other zombie within 15 m (Q2.1 = b); with no way out it fights to the death
(last stand). It sprints (the class skill) whenever that helps and its health stays above the flee level, and it steps out of a live frag's radius when that would kill it (P15cp.1). The Ghost Rebel bot rules
(game_shared/bot/tf_bot_ghost.h, PickFleeSpot) are reused as they are.
Priority per tick (P15cp.2): last stand > flee / heal > engage / rush > stalk > roam toward the nearest human (the pure rows: tf_bot::ZombiePlanFor). See TACTICAL_FORCE.md "Zombie bots (P15ci.6, P15cp.2)".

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
#include "tf_zombie_server.h"
#include "tf_player_grenade.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_grenade.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_steer.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace tf_bot;


#ifdef TF_DEV_TESTS
bool TF_BotZombieHighValueOn( void );		// tf_bot_zombie_test.cpp: the test-build switch tf_dev_zombie_highvalue
#endif
#ifdef TF_DEV_TESTS
int TF_Bot_HoldMoveTarget( void );		// tf_bot_reroute_test.cpp: tf_dev_bot_hold_move (the walk command is dropped; the straight lunge below must not undo it)
#endif

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr int kMaxH = 32;
constexpr float kSeenRangeU = 60.0f * kUnitsPerMeter;		// a human sees a zombie this far (his view cone and a clear line)
constexpr float kPlanRedoU = 120.0f, kPlanRedoSecs = 1.5f;	// the stalk re-plans when the target moved 3 m
constexpr int kPlanTries = 15;
constexpr float kNoHiddenRushS = 5.0f;		// P15cp.2 D2.4: a stalk with no path rushes for this long (it never waits)
constexpr float kPauseSpeedU = 60.0f, kPauseLogS = 1.0f, kPauseReachU = 110.0f;		// the test build's pause metric: slower than this for this long with a human to reach and out of his reach

CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	return ( e && e->IsPlayer()) ? (CBasePlayer *)e : nullptr;
}

struct Hum { CBasePlayer *p; int ent; float d; bool sees; float off; bool reach; bool los; };

float ViewOff( CBasePlayer *h, const Vector &at, bool &clear )
{
	const Vector eye = h->EyePosition();
	Vector d = at - eye;
	const float len = d.Length();
	clear = true;
	if( len < 1.0f )
		return 0.0f;
	d = d * ( 1.0f / len );
	UTIL_MakeVectors( h->pev->v_angle );
	const float c = DotProduct( gpGlobals->v_forward, d );
	TraceResult tr;
	UTIL_TraceLine( eye, at, ignore_monsters, h->edict(), &tr );
	clear = tr.flFraction >= 1.0f;
	return acosf( bound( -1.0f, c, 1.0f )) * kRad2Deg;
}

bool Reloading( CBasePlayer *p )
{
	CBasePlayerItem *it = p->m_pActiveItem;
	CBasePlayerWeapon *w = it ? (CBasePlayerWeapon *)it->GetWeaponPtr() : nullptr;
	return w && w->m_pWeaponContext && w->m_pWeaponContext->m_fInReload != 0;
}

// D6.2: the stalk's path avoids what a human sees: a node in a living human's view costs 800 u more (the P15cf.10 detour cost, here for the nodes of the human side's sight)
class StalkCost : public tf_nav::ILinkCost
{
public:
	bool Allowed( int, int ) const override { return true; }
	float ExtraCost( int from, int slot ) const override
	{
		const tf_nav::Graph &g = tf_nav_world::Graph();
		float c = 150.0f;		// the break cost of every bot walk (BotBreakCost)
		if( from >= 0 && from < g.Count() && slot >= 0 && slot < g.At( from ).linkCount && tf_bot_zombie_server::SeenByHumans( g.At( from ).links[slot].to ))
			c += 800.0f;
		return c;
	}
};
const StalkCost g_stalkCost;
}

void CTfBot::ZombieSetState( ZombieState s, const char *why, float now )
{
	ZombieAi &a = m_za;
	if( s == a.state )
		return;
	CBasePlayer *tp = a.target > 0 ? PlayerAt( a.target ) : nullptr;
	CBasePlayer *pl = Player();
	ALERT( at_console, "TFBOTZ state bot=%d %s->%s why=%s target=%d dist=%.1fm health=%d/%d phase=%s swarm=%d\n", m_index, ZombieStateName( a.state ), ZombieStateName( s ), why, a.target,
		( tp && pl ) ? ( tp->pev->origin - pl->pev->origin ).Length() / kUnitsPerMeter : 0.0f, pl ? (int)pl->pev->health : 0, pl ? (int)pl->pev->max_health : 0,
		ZombiePhaseName( tf_bot_zombie_server::TeamPhase()), a.swarmRush ? 1 : 0 );
	strncpy( a.why2, why, sizeof( a.why2 ) - 1 );
	a.why2[sizeof( a.why2 ) - 1] = 0;
	if( a.state == ZombieState::Stalk && a.stalkFrames > 0 )
		ALERT( at_console, "TFBOTZ stalk-end bot=%d next=%s frames=%d fastest-step=%.1f u/s (the run is %.1f) why=%s\n", m_index, ZombieStateName( s ), a.stalkFrames, a.stalkMaxSpeed, tf_speed::kBaseMaxSpeed, why );
	a.prev = a.state;
	a.state = s;
	a.since = now;
	a.stateChanges++;
	if( s == ZombieState::Rush )
	{
		a.rushes++;
		a.rushSwarm = tf_bot_zombie_server::TeamPhase() == ZombiePhase::Swarm;		// a rush of one phase ends with it
	}
	m_follower.Clear();
	m_goalNode = -1;
	m_replanAt = 0.0f;
	a.planFails = 0;
	a.stillSince = -1.0f;
	if( s == ZombieState::Stalk || s == ZombieState::Flee || s == ZombieState::Heal )
	{
		m_tasks.Remove( TaskId::HuntEnemy );
		m_tasks.Remove( TaskId::FightEnemy );
	}
}

void CTfBot::ZombieHunt( CBasePlayer *pl, int ent, float now )
{
	CBasePlayer *tp = PlayerAt( ent );
	if( !tp || now - m_za.huntAt < 0.5f )
		return;
	m_za.huntAt = now;
	m_huntPos = tp->pev->origin;
	m_huntEnt = ent;
	m_huntUntil = now + 8.0f;
	if( !m_tasks.Has( TaskId::FightEnemy ) && !m_tasks.Has( TaskId::HuntEnemy ))
		m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
	( void )pl;
}

// P15cp.1 (was D6.6a): a zombie bot steps out of the live frags only when the damage they can do at its position would kill it (not in the last stand,
// not within 2 m of the rush target). A frag that cannot kill it changes nothing: no step, no turn.
bool CTfBot::ZombieDodgeFrag( CBasePlayer *pl, float now, bool exempt )
{
	ZombieAi &a = m_za;
	CPlayerGrenade *best = nullptr;
	float bestD = 1e9f, bestR = 0.0f;
	tf_bot::LiveFrag rows[16];
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != nullptr; )
	{
		CPlayerGrenade *g = dynamic_cast<CPlayerGrenade *>( e );
		if( !g || g->pev->dmgtime <= now )
			continue;
		const tf_grenade::Def *def = tf_grenade::DefFor( g->m_iWeaponId );
		if( !def || def->blastKind != tf_grenade::BlastKind::Frag )		// a flashbang is never a reason to move (P15cp.1 D1.4)
			continue;
		const float d = ( g->pev->origin - pl->pev->origin ).Length();
		if( d < def->blastRadius + kFragNearerM * kUnitsPerMeter )
		{
			if( n < 16 )
				rows[n++] = tf_bot::LiveFrag{ d, def->blastRadius, def->maxDamage };
			if( d < bestD )
			{
				best = g;
				bestD = d;
				bestR = def->blastRadius;
			}
		}
	}
	if( !best )
		return false;
	const int hp = (int)pl->pev->health;
	const float expected = tf_bot::FragExpectedDamage( rows, n, kFragNearerM * kUnitsPerMeter );
	const bool lethal = tf_bot::ZombieFragLethal( hp, expected );
	const int act = !lethal ? 1 : ( exempt ? 2 : 3 );
	const int ent = best->entindex();
	if( ent != a.dodgeGren || act != a.dodgeAct )
	{
		ALERT( at_console, "TFBOTZ grenade bot=%d grenades=%d nearest=%d dist=%.1fm radius=%.1fm fuse-left=%.1fs expected=%.0f health=%d action=%s\n", m_index, n, ent, bestD / kUnitsPerMeter, bestR / kUnitsPerMeter, best->pev->dmgtime - now, expected, hp,
			act == 1 ? "stay-not-lethal" : ( act == 2 ? "stay-exempt" : "step-out" ));
		if( act == 3 && ( ent != a.dodgeGren || a.dodgeAct != 3 ))
			a.dodges++;
		a.dodgeGren = ent;
		a.dodgeAct = act;
	}
	if( !lethal || exempt )
		return false;
	// the way out: the clear direction (12 around the circle) that leads farthest from the frag
	Vector away = pl->pev->origin - best->pev->origin;
	away.z = 0.0f;
	if( away.Length() < 1.0f )
		away = Vector( 1, 0, 0 );
	away = away.Normalize();
	float bestScore = -1e9f, bestYaw = atan2f( away.y, away.x ) * kRad2Deg;
	for( int k = 0; k < 12; k++ )
	{
		const float yaw = (float)k * 30.0f / kRad2Deg;
		const Vector dir( cosf( yaw ), sinf( yaw ), 0.0f );
		TraceResult tr;
		UTIL_TraceHull( pl->pev->origin, pl->pev->origin + dir * 160.0f, dont_ignore_monsters, human_hull, pl->edict(), &tr );
		const Vector end = pl->pev->origin + dir * ( tr.flFraction * 160.0f );
		Vector fromGren = end - best->pev->origin;
		fromGren.z = 0.0f;
		const float score = fromGren.Length();		// the end of the step that is farthest from the frag (a wall ends a step early)
		if( score > bestScore )
		{
			bestScore = score;
			bestYaw = (float)k * 30.0f;
		}
	}
	a.dodgeYaw = bestYaw;
	a.dodgeUntil = now + 0.35f;
	return true;
}

void CTfBot::ZombieThink( CBasePlayer *pl, float now )
{
	namespace zs = tf_bot_zombie_server;
	ZombieAi &a = m_za;
	if( !tf_zombie_server::IsZombie( pl ) || !pl->IsAlive())
	{
		if( a.on )
		{
			a = ZombieAi();
			m_gr = GhostRebel();
			m_planCost = nullptr;
			m_follower.Clear();
		}
		return;
	}
	const tf_zombie_class::Def *cls = tf_zombie_server::ClassOf( pl );
	const int hp = (int)pl->pev->health, start = (int)pl->pev->max_health;
	const bool isNem = tf_zombie_server::IsNemesis( pl );		// P15cs.4: the nemesis bot's own plan, sprint and heal cap
	const int capPct = cls && cls->heal.capPercent > 0 ? cls->heal.capPercent : kHealResumePercent;
	if( !a.on )
	{
		a = ZombieAi();
		a.on = true;
		a.onAt = now;
		a.since = now;
		m_gr = GhostRebel();
		m_follower.Clear();
		ALERT( at_console, "TFBOTZ zombie-bot bot=%d class=%s health=%d/%d role=%s infected-rounds=%d\n", m_index, cls ? cls->code : "?", hp, start, HumanRoleName( m_zRole ), m_zInfectedRounds );
	}
	if( !tf_zombie_server::RoundLive())
	{
		a.state = ZombieState::Roam;
		return;
	}
	// the humans: where, how far, and who sees this bot (D10.3 view: 50 degrees, a clear line, within 60 m)
	Hum hs[kMaxH];
	int nh = 0;
	const Vector chest = pl->pev->origin;
	float nearestU = 1e9f;
	int nearestEnt = 0;
	a.seenAny = a.seenByTarget = false;
	if( now >= a.compAt && tf_bot_nav::Available())
	{
		a.compAt = now + 1.0f;
		const int n = tf_nav_world::NearestReachableNode( pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ), tf_bot_nav::kMask, pl->edict());
		a.comp = n >= 0 ? tf_bot_nav::Component( n ) : -1;
	}
	float reachU = 1e9f;
	int reachEnt = 0, reachN = 0;
	for( int i = 1; i <= gpGlobals->maxClients && nh < kMaxH; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || p == pl || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
			continue;
		bool clear;
		const float off = ViewOff( p, chest, clear );
		const float d = ( p->pev->origin - chest ).Length();
		hs[nh] = { p, i, d, InSfView( off, clear ) && d <= kSeenRangeU, off, zs::HumanApproachable( i, a.comp ), clear };
		if( hs[nh].sees )
			a.seenAny = true;
		if( hs[nh].reach )
		{
			reachN++;
			if( d < reachU )
			{
				reachU = d;
				reachEnt = i;
			}
		}
		if( d < nearestU )
		{
			nearestU = d;
			nearestEnt = i;
		}
		nh++;
	}
	a.nearestU = nearestU;
	if( nh == 0 )
	{
		ZombieSetState( ZombieState::Roam, "no-humans", now );
		a.target = 0;
		a.targetU = 1e9f;
		a.allBlocked = false;
		return;
	}
	// a human it has no path to (another part of the graph) is no target; with none reachable it walks to the node nearest the nearest human and hops under him (P15cp.2 D2.4)
	const bool wasBlocked = a.allBlocked;
	a.allBlocked = reachN == 0;
	if( a.allBlocked != wasBlocked )
		ALERT( at_console, "TFBOTZ %s bot=%d humans=%d (%s)\n", a.allBlocked ? "blocked" : "unblocked", m_index, nh, a.allBlocked ? "no human is reachable: it walks to the node nearest the nearest human and hops under him" : "a human is reachable again" );
	const float hurtAgo = now - m_hitAt;
	const ZombiePhase phase = zs::TeamPhase();
	a.swarmRush = false;
	if( a.state != ZombieState::LastStand && a.state != ZombieState::Flee && a.state != ZombieState::Heal && a.allBlocked )
	{
		a.target = nearestEnt;
		a.targetU = nearestU;
		ZombieSetState( ZombieState::Roam, "approach-under", now );
	}
	auto enterLastStand = [&]( LastStandWhy w )
	{
		a.why = w;
		a.lastStands++;
		m_gr.fleeNode = -1;
		a.target = nearestEnt;
		ALERT( at_console, "TFBOTZ laststand bot=%d why=%s health=%d/%d human-dist=%.1fm\n", m_index, LastStandWhyName( w ), hp, start, nearestU / kUnitsPerMeter );
		ZombieSetState( ZombieState::LastStand, LastStandWhyName( w ), now );
	};

	// ---- 1. the last stand (sticky until the bot dies or no human is left) ----
	if( a.state == ZombieState::LastStand )
	{
		a.target = nearestEnt;
		a.targetU = nearestU;
		ZombieHunt( pl, nearestEnt, now );
	}
	else
	{
		// ---- 2. heal ----
		if( a.state == ZombieState::Heal && ZombieResume( hp, start, nearestU, capPct ))
		{
			a.resumes++;
			ALERT( at_console, "TFBOTZ resume bot=%d health=%d/%d human-dist=%.1fm healed-for=%.1fs why=%s\n", m_index, hp, start, nearestU / kUnitsPerMeter, now - a.healStartAt, hp >= tf_zombie_rules::HealCap( start, capPct ) ? "healed" : "human-near" );
			m_gr.fleeNode = -1;
			a.arrivedFlee = false;
			ZombieSetState( ZombieState::Roam, hp >= tf_zombie_rules::HealCap( start, capPct ) ? "healed" : "human-near", now );
		}
		// ---- 3. flee ----
		int packNear = 0;		// P15cp.2 D2.7: the other living zombies within kPackM (a straight line)
		if( a.state != ZombieState::Flee && a.state != ZombieState::Heal && ZombieShouldFlee( hp, start ))
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *zp = PlayerAt( i );
				if( zp && zp != pl && zp->IsAlive() && tf_zombie_server::IsZombie( zp ) && ( zp->pev->origin - pl->pev->origin ).Length() <= kPackM * kUnitsPerMeter )
					packNear++;
			}
		if( a.state != ZombieState::Flee && a.state != ZombieState::Heal && ZombieMayFlee( hp, start, phase, packNear ) && now >= a.fleeRetryAt )
		{
			m_gr.fleeNode = -1;
			m_gr.fleeSkip = 0;
			m_gr.nRejected = 0;
			a.searching = true;
			a.pathRejected = false;
			a.arrivedFlee = false;
			a.wayBlocked = false;
			a.stuckSince = -1.0f;
			a.fleeTries = 0;
			a.fleeStartAt = now;
			a.flees++;
			ZombieSetState( ZombieState::Flee, "health", now );
		}
		if( a.state == ZombieState::Flee )
		{
			a.target = nearestEnt;
			a.targetU = nearestU;
			if( m_gr.fleeNode < 0 )
			{
				const int r = PickFleeSpot( pl );
				if( r == 1 )
				{
					a.searching = false;
					m_gr.bestSpotU = 1e9f;
					m_gr.bestSpotAt = now;
					m_gr.fleeStartAt = now;
					m_follower.Clear();
					a.spotCheckAt = now + 1.0f;
					a.arrivedFlee = false;
					const tf_nav::Graph &g = tf_nav_world::Graph();
					const Vector sp = g.Valid( m_gr.fleeNode ) ? tf_nav_world::ToVector( g.At( m_gr.fleeNode ).floor ) : pl->pev->origin;
					ALERT( at_console, "TFBOTZ flee bot=%d health=%d/%d spot=%d path=%.1fm human-dist=%.1fm sprint-ready=%d\n", m_index, hp, start, m_gr.fleeNode, m_gr.fleePathU / kUnitsPerMeter, nearestU / kUnitsPerMeter, tf_zombie_server::SkillReady( pl ) ? 1 : 0 );
					( void )sp;
				}
				else if( r == 0 || ++a.fleeTries > 60 )
				{
					a.searching = false;
					const LastStandWhy w = LastStand( a.pathRejected, a.pathRejected ? 0.0f : 1e9f, nearestU, false );
					enterLastStand( w == LastStandWhy::None ? LastStandWhy::NoSpot : w );
				}
			}
			else
			{
				if( a.arrivedFlee )
				{
					a.heals++;
					a.healStartAt = now;
					ALERT( at_console, "TFBOTZ heal bot=%d health=%d/%d spot=%d human-dist=%.1fm\n", m_index, hp, start, m_gr.fleeNode, nearestU / kUnitsPerMeter );
					ZombieSetState( ZombieState::Heal, "arrived", now );
				}
				else
				{
					// a spot that a human can see now is no hiding place: pick another (once a second)
					if( now >= a.spotCheckAt )
					{
						a.spotCheckAt = now + 1.0f;
						const tf_nav::Graph &g = tf_nav_world::Graph();
						bool vis = false;
						if( g.Valid( m_gr.fleeNode ))
						{
							const Vector sp = tf_nav_world::ToVector( g.At( m_gr.fleeNode ).floor ) + Vector( 0, 0, 36.0f );
							for( int i = 0; i < nh && !vis; i++ )
							{
								TraceResult tr;
								UTIL_TraceLine( hs[i].p->EyePosition(), sp, ignore_monsters, nullptr, &tr );
								vis = tr.flFraction >= 1.0f && hs[i].d < kSeenRangeU;
							}
						}
						if( vis )
						{
							ALERT( at_console, "TFBOTZ flee-repick bot=%d spot=%d visible-to-a-human\n", m_index, m_gr.fleeNode );
							if( m_gr.nRejected < 8 )
								m_gr.rejected[m_gr.nRejected++] = m_gr.fleeNode;
							m_gr.fleeNode = -1;
							m_gr.fleeSkip = 0;
							a.pathRejected = false;
							a.fleeTries = 0;
							m_follower.Clear();
						}
					}
					// cornered: a human within 3 m and no progress on the way out
					if( m_gr.fleeNode >= 0 )
					{
						if( pl->pev->velocity.Length2D() < 30.0f )
						{
							if( a.stuckSince < 0.0f )
								a.stuckSince = now;
							a.wayBlocked = now - a.stuckSince >= 1.0f;
						}
						else
						{
							a.stuckSince = -1.0f;
							a.wayBlocked = false;
						}
						const LastStandWhy w = LastStand( true, 1e9f, nearestU, a.wayBlocked );
						if( w == LastStandWhy::Cornered )
							enterLastStand( w );
					}
				}
			}
		}
	}

	// ---- 4. the plan (P15cp.2, tf_bot::ZombiePlanFor): engage > swarm rush > surprise rush / stalk > roam ----
	if( a.state != ZombieState::Flee && a.state != ZombieState::Heal && a.state != ZombieState::LastStand && !a.allBlocked )
	{
		auto humanById = [&]( int ent ) -> const Hum * { for( int i = 0; i < nh; i++ ) if( hs[i].ent == ent && hs[i].reach ) return &hs[i]; return nullptr; };
		ZombiePlanIn in = {};
		in.phase = phase;
		in.current = a.state;
		in.currentRushIsSwarm = a.rushSwarm;
		in.hurtAgoS = hurtAgo;
		in.stalkPathFound = now >= a.noHiddenUntil;
		in.engageU = 1e9f;
		int engageEnt = 0;
		for( int i = 0; i < nh; i++ )		// D2.2: the nearest reachable human it sees (a clear line)
			if( hs[i].reach && hs[i].los && hs[i].d < in.engageU )
			{
				in.engageU = hs[i].d;
				engageEnt = hs[i].ent;
			}
		if( isNem )
		{
			// P15cs.4 D4.1: the nearest reachable human (the straight line x 1.3 stands for the route, as the isolated pick does), re-picked every 1.5 s and when the target is gone
			if( !humanById( a.target ) || now - a.targetAt >= 1.5f )
			{
				NemesisTargetIn nt[kMaxH];
				for( int i = 0; i < nh; i++ )
					nt[i] = { hs[i].ent, hs[i].reach, hs[i].d * 1.3f };
				const int id = PickNearestReachable( nt, nh );
				a.target = id > 0 ? id : 0;
				a.targetAt = now;
			}
			const Hum *t = humanById( a.target );
			a.targetU = t ? t->d : 1e9f;
			a.seenByTarget = t && t->sees;
			in.haveTarget = t != nullptr;
		}
		else if( phase == ZombiePhase::Surprise )
		{
			if( !humanById( a.target ) || ( a.state != ZombieState::Rush && now - a.targetAt >= 3.0f ))
			{
				HumanSeen seen[kMaxH];
				int ns = 0;
				for( int i = 0; i < nh; i++ )
				{
					if( !hs[i].reach )
						continue;
					int mates = 0;
					for( int j = 0; j < nh; j++ )
						if( j != i && ( hs[j].p->pev->origin - hs[i].p->pev->origin ).Length() <= kGroupRadiusM * kUnitsPerMeter )
							mates++;
					seen[ns++] = { hs[i].ent, mates, hs[i].d * 1.3f };		// the straight line stands for the path
				}
				const int id = PickIsolatedHuman( seen, ns );
				if( id != a.target )
				{
					int mates = 0;
					for( int i = 0; i < ns; i++ )
						if( seen[i].id == id )
							mates = seen[i].matesWithin6m;
					ALERT( at_console, "TFBOTZ target bot=%d human=%d mates=%d phase=surprise\n", m_index, id, mates );
				}
				a.target = id;
				a.targetAt = now;
			}
			const Hum *t = humanById( a.target );
			a.targetU = t ? t->d : 1e9f;
			a.seenByTarget = t && t->sees;
			in.haveTarget = t != nullptr;
			if( t )
			{
				bool other = false;
				for( int i = 0; i < nh; i++ )
					if( hs[i].ent != t->ent && hs[i].sees )
						other = true;
				GhostAttackIn gin = { t->d, t->sees, Reloading( t->p ), false, false, false, t->off, other };
				in.targetU = t->d;
				in.targetSeesMe = t->sees;
				in.targetBusy = GhostAttackSafe( gin );
			}
		}
		else
		{
			// D2.1: the shared group; the nearest reachable member is this bot's own target
			const zs::Swarm &sw = zs::SwarmNow();
			int best = 0;
			float bestD = 1e9f;
			for( int i = 0; sw.active && i < sw.nTarget; i++ )
				if( const Hum *h = humanById( sw.target[i] ))
					if( h->d < bestD )
					{
						bestD = h->d;
						best = h->ent;
					}
			a.target = best ? best : reachEnt;
			a.targetU = best ? bestD : reachU;
			in.swarmActive = sw.active;
			in.swarmTargetReachable = best != 0;
		}
		// ---- P15cp.5: a lone human this bot really sees (m_pc.seen[]) is a high-value target (D5.1 - D5.6) ----
		HighValueSeen hv[kMaxH];
		int nhv = 0;
		float hvMate = 1e9f;
		auto mateOf = [&]( int ent ) { float m = 1e9f; const Hum *me = nullptr; for( int j = 0; j < nh; j++ ) if( hs[j].ent == ent ) me = &hs[j];
			for( int j = 0; me && j < nh; j++ ) if( hs[j].ent != ent ) m = fminf( m, ( hs[j].p->pev->origin - me->p->pev->origin ).Length()); return m; };
		bool heldInList = false;
		for( int s = 0; s < m_pc.seenCount && nhv < kMaxH; s++ )
		{
			const SeenInfo &si = m_pc.seen[s];
			const Hum *h = humanById( si.ent );
			if( !h )
				continue;
			const bool held = si.ent == a.hvEnt;
			heldInList = heldInList || held;
			hv[nhv++] = { si.ent, true, true, HumanAlone( mateOf( si.ent ), held ), KitFromVisible( si.primaryInHand, si.primaryOnBack ), h->d };
			if( held )
				a.hvSeenAt = now;
		}
		if( a.hvEnt && !heldInList && now - a.hvSeenAt < kHighValueKeepS && humanById( a.hvEnt ) && nhv < kMaxH )		// D5.6: kept for 2 s after he was last seen
			hv[nhv++] = { a.hvEnt, true, true, HumanAlone( mateOf( a.hvEnt ), true ), a.hvKit, humanById( a.hvEnt )->d };
		const int hvPick = PickHighValue( hv, nhv );
		in.highValueId = hvPick > 0 ? hvPick : 0;
		in.currentTargetU = a.target ? a.targetU : 1e9f;
		for( int i = 0; i < nhv; i++ )
			if( hv[i].id == hvPick )
			{
				in.highValueKit = hv[i].kit;
				hvMate = mateOf( hv[i].id );
			}
		ZombiePlanIn in0 = in;
		in0.highValueId = 0;
		const char *over = ZombiePlanFor( in0 ).retargetToEngage ? "engage" : ( phase == ZombiePhase::Swarm ? "swarm" : "isolated" );
		// the keep rule and the shadow switch (test build: tf_dev_zombie_highvalue 0 tracks and logs the pick but never acts on it: the "before" of the evidence)
		const bool hvTaken = in.highValueId > 0 && !( in.currentTargetU > 0.0f && in.currentTargetU <= kKeepTargetM * kUnitsPerMeter );
		bool hvActs = true;
#ifdef TF_DEV_TESTS
		hvActs = TF_BotZombieHighValueOn();
#endif
		ZombiePlanIn inPlan = in;
		if( !hvActs )
			inPlan.highValueId = 0;
		ZombiePlanOut out = ZombiePlanFor( inPlan );
		if( isNem )
		{
			NemesisPlanIn nin = {};
			nin.haveNearest = in.haveTarget;
			nin.engageU = inPlan.engageU;
			nin.highValueId = inPlan.highValueId;
			nin.currentTargetU = inPlan.currentTargetU;
			const NemesisPlanOut no = NemesisPlanFor( nin );
			out = { no.state, false, no.why, no.retargetToEngage, no.retargetToHighValue };
		}
		ZombieState want = out.state;
		const char *why = out.why;
		bool swarmRush = out.swarmRush;
		if( a.hvEnt && in.highValueId != a.hvEnt )
		{
			// the taken human is no longer the pick: say why (kept target of 3 m keeps the state untouched)
			CBasePlayer *hp2 = PlayerAt( a.hvEnt );
			const char *w = !hp2 || !hp2->IsAlive() ? "dead" : ( !tf_zombie_server::IsHuman( hp2 ) ? "infected" : ( !humanById( a.hvEnt ) ? "unreachable" : ( !HumanAlone( mateOf( a.hvEnt ), true ) ? "mate-near" : "unseen" )));
			ALERT( at_console, "TFBOTZ highvalue-end bot=%d human=%d why=%s after=%.1f t=%.1f\n", m_index, a.hvEnt, w, now - a.hvTakenAt, now );
			a.hvEnt = 0;
		}
		if( hvTaken )
		{
			float hvDist = 1e9f;
			for( int i = 0; i < nhv; i++ )
				if( hv[i].id == in.highValueId )
					hvDist = hv[i].distU;
			if( hvActs )
			{
				a.target = in.highValueId;
				a.targetU = hvDist;
				a.targetAt = now;
			}
			if( a.hvEnt != in.highValueId )
			{
				ALERT( at_console, "TFBOTZ highvalue bot=%d human=%d kit=%s nearest-mate=%.1f dist=%.1f over=%s t=%.1f shadow=%d\n", m_index, in.highValueId, VisibleKitName( in.highValueKit ), hvMate / kUnitsPerMeter, hvDist / kUnitsPerMeter, over, now, hvActs ? 0 : 1 );
				a.hvEnt = in.highValueId;
				a.hvKit = in.highValueKit;
				a.hvSeenAt = now;
				a.hvTakenAt = now;
			}
		}
		if( out.retargetToHighValue )
			;		// the plan already carries the state
		else if( out.retargetToEngage )
		{
			a.target = engageEnt;
			a.targetU = in.engageU;
			a.targetAt = now;
		}
		else if( !out.retargetToHighValue && now - a.hitByAt < 1.5f && a.hitBy > 0 && humanById( a.hitBy ) && !m_tasks.Has( TaskId::FightEnemy ))
		{
			// D2.5: a hit from a reachable human with no fight target makes him the target; the hunt goes to his server-known position
			const Hum *h = humanById( a.hitBy );
			a.target = h->ent;
			a.targetU = h->d;
			a.targetAt = now;
			want = ZombieState::Rush;
			why = "hit";
			swarmRush = phase == ZombiePhase::Swarm;
		}
		a.swarmRush = swarmRush && want == ZombieState::Rush && !isNem;
		ZombieSetState( want, why, now );
		if( isNem && a.target != a.nemLogged )
		{
			a.nemLogged = a.target;
			if( a.target )
				ALERT( at_console, "TFBOTZ nemesis-target bot=%d human=%d dist=%.1f why=%s\n", m_index, a.target, a.targetU / kUnitsPerMeter, out.retargetToHighValue ? "highvalue" : ( out.retargetToEngage ? "engage" : "nearest" ));
		}
		if( a.state == ZombieState::Rush || a.state == ZombieState::Roam )
			ZombieHunt( pl, a.target, now );
	}

	// ---- 5. the skill (D6.6): a sprint when it helps and the health after the cost stays above the flee level ----
	if( cls && tf_zombie_server::SkillReady( pl ))
	{
		const ZombieState ss = a.state == ZombieState::LastStand ? ZombieState::Rush : a.state;
		const bool nemUse = isNem && cls->skill.kind == tf_zombie_class::SkillKind::Sprint && NemesisSkillUse( true, a.target != 0, ss );
		if( nemUse || ( !isNem && SkillUseFor( (int)cls->skill.kind, ss, a.swarmRush && a.state == ZombieState::Rush, a.targetU, hp, start, cls->skill.healthCost, true )))
		{
			const tf_zombie_class::SkillResult r = tf_zombie_server::TryUseSkill( pl );
			ALERT( at_console, "TFBOTZ skill bot=%d state=%s result=%s health=%d/%d target-dist=%.1fm swarm=%d nemesis=%d\n", m_index, ZombieStateName( a.state ), r == tf_zombie_class::SkillResult::Started ? "started" : r == tf_zombie_class::SkillResult::NotReady ? "not-ready" :
				r == tf_zombie_class::SkillResult::NoHealth ? "no-health" : "no-skill", hp, start, a.targetU / kUnitsPerMeter, a.swarmRush ? 1 : 0, isNem ? 1 : 0 );
			if( r == tf_zombie_class::SkillResult::Started )
				a.sprints++;
		}
	}

#ifdef TF_DEV_TESTS
	// ---- the pause metric (P15cp.2 D2.9, evidence): a living zombie bot with a reachable human that moves slower than kPauseSpeedU for more than kPauseLogS, out of reach of every human, is logged ----
	{
		const bool excused = m_stand || a.state == ZombieState::Heal || a.state == ZombieState::Flee || a.allBlocked || reachN == 0 || reachU <= kPauseReachU || m_triggerDown || now < a.dodgeUntil;
		if( !excused && pl->pev->velocity.Length() < kPauseSpeedU )		// the whole speed: a zombie climbing a ledge moves
		{
			if( a.pauseSince < 0.0f )
			{
				a.pauseSince = now;
				a.pauseLogAt = now;
			}
			else
				a.pauseMax = fmaxf( a.pauseMax, now - a.pauseSince );
			if( now - a.pauseSince > kPauseLogS && now - a.pauseLogAt >= kPauseLogS )
			{
				a.pauseSum += now - a.pauseLogAt;
				ALERT( at_console, "TFBOTZ pause bot=%d what=%s s=%.1f new=%.1f target=%d dist=%.1fm phase=%s maxspeed=%.0f ground=%d pos=%.0f,%.0f,%.0f vel=%.0f,%.0f,%.0f task=%d\n", m_index, ZombieStateName( a.state ), now - a.pauseSince, now - a.pauseLogAt, a.target, reachU / kUnitsPerMeter, ZombiePhaseName( phase ),
					pl->pev->maxspeed, ( pl->pev->flags & FL_ONGROUND ) ? 1 : 0, pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z, pl->pev->velocity.x, pl->pev->velocity.y, pl->pev->velocity.z, m_lastTask );
				a.pauseLogAt = now;
			}
		}
		else
			a.pauseSince = -1.0f;
	}
#endif

	// ---- 6. a live frag: step out of its radius (not in the last stand, not within 2 m of the rush target) ----
	ZombieDodgeFrag( pl, now, a.state == ZombieState::LastStand || ( a.state == ZombieState::Rush && a.targetU <= kGrenadeKeepM * kUnitsPerMeter ));
}

bool CTfBot::ZombieMove( CBasePlayer *pl, float dt )
{
	ZombieAi &a = m_za;
	if( !a.on || m_stand || !tf_zombie_server::IsZombie( pl ) || !tf_zombie_server::RoundLive())		// m_stand: the test build's stand-still bot never walks
		return false;
	namespace zs = tf_bot_zombie_server;
	const float now = gpGlobals->time;
	m_moveCap = 0.0f;
	m_planCost = nullptr;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	if( now < a.dodgeUntil )
	{
		float fwd, side;
		MoveFromDirection( m_viewYaw, a.dodgeYaw, speed, fwd, side );
		m_triggerDown = false;
		Send( pl, fwd, side, 0.0f, 0, dt );
		return true;
	}
	// P15cp.2 D2.4: a zombie bot with no planned path that does not move for 0.6 s although a human is to be reached (no path found, a wall in the way) goes straight at him for 3 s and hops, it never stands
	{
		CBasePlayer *tp = a.target > 0 ? PlayerAt( a.target ) : nullptr;
		bool chasing = ( a.state == ZombieState::Rush || a.state == ZombieState::Roam ) && !a.allBlocked && tp && tp->IsAlive() && a.targetU > kPauseReachU && !m_triggerDown;
#ifdef TF_DEV_TESTS
		if( TF_Bot_HoldMoveTarget() == pl->entindex() || TF_Bot_HoldMoveTarget() == -1 )
			chasing = false;		// tf_dev_bot_hold_move: the scene wants this bot to stay where it is
#endif
		if( chasing && !m_follower.Active() && pl->pev->velocity.Length() < kPauseSpeedU )		// only with no planned path: a zombie held up by its mates on a path keeps to it
		{
			if( a.stillSince < 0.0f )
				a.stillSince = now;
		}
		else
			a.stillSince = -1.0f;
		if( chasing && a.stillSince >= 0.0f && now - a.stillSince > 0.6f && now >= a.straightUntil )
		{
			a.straightUntil = now + 3.0f;
			a.stillSince = -1.0f;
			a.straights++;
			ALERT( at_console, "TFBOTZ straight bot=%d state=%s target=%d dist=%.1fm (it did not move for 0.6 s: straight at him for 3 s)\n", m_index, ZombieStateName( a.state ), a.target, a.targetU / kUnitsPerMeter );
		}
		if( chasing && now < a.straightUntil )
		{
			m_hopAt = now - 1.3f;		// hop again at every landing: a zombie pushing at a wall is airborne, never standing
			HopUnderStep( pl, Vector( tp->pev->origin.x, tp->pev->origin.y, tp->pev->origin.z + tp->pev->mins.z ), dt );
			return true;
		}
	}
	switch( a.state )
	{
	case ZombieState::Roam:
	{
		if( !a.allBlocked )
			return false;
		// P15cp.2 D2.4: no reachable human: it walks to the reachable node nearest the nearest human and hops under him, it never stands crouched
		CBasePlayer *tp = PlayerAt( a.target );
		if( !tp || !tp->IsAlive())
			return false;
		m_triggerDown = false;
		const Vector tFeet( tp->pev->origin.x, tp->pev->origin.y, tp->pev->origin.z + tp->pev->mins.z );
		const float flat = ( Vector( tFeet.x, tFeet.y, 0 ) - Vector( feet.x, feet.y, 0 )).Length();
		const int goal = tf_bot_nav::Available() ? ApproachNode( tp->pev->origin, false ) : -1;
		const int here = tf_bot_nav::Available() ? tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict ) : -1;
		if( goal < 0 || goal == here || flat < 100.0f )
		{
			HopUnderStep( pl, tFeet, dt );
			return true;
		}
		WalkTo( pl, tp->pev->origin, dt, false, true );
		return true;
	}
	case ZombieState::Heal:
		m_triggerDown = false;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// still: the healing of P15ci.2 needs a still body
		return true;
	case ZombieState::Flee:
	{
		if( !tf_bot_nav::Available())
			return false;
		if( m_gr.fleeNode < 0 )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// the spot is being picked
			return true;
		}
		const tf_nav::Graph &gr = tf_nav_world::Graph();
		const Vector spot = gr.Valid( m_gr.fleeNode ) ? tf_nav_world::ToVector( gr.At( m_gr.fleeNode ).floor ) : feet;
		const Vector d = spot - feet;
		const float flat = sqrtf( d.x * d.x + d.y * d.y );
		if( flat < 56.0f && fabsf( d.z ) < 72.0f )
		{
			a.arrivedFlee = true;
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return true;
		}
		// progress = the way left on the path (a way round a wall first leads away in a straight line), else the straight line
		const float left = m_follower.Active() ? m_follower.RemainingLength( gr, tf_nav_world::FromVector( feet )) : flat;
		if( left < m_gr.bestSpotU - 24.0f )
		{
			m_gr.bestSpotU = left;
			m_gr.bestSpotAt = now;
		}
		if( flat >= 56.0f && now - m_gr.bestSpotAt > 5.0f )
		{
			// no nearer to the spot for 5 s (a link it cannot pass): this spot is dropped, the next tick picks another one
			if( m_gr.nRejected < 8 )
				m_gr.rejected[m_gr.nRejected++] = m_gr.fleeNode;
			ALERT( at_console, "TFBOTZ flee bot=%d spot=%d unreachable best=%.0f\n", m_index, m_gr.fleeNode, m_gr.bestSpotU );
			m_gr.fleeNode = -1;
			m_gr.fleeSkip = 0;
			a.fleeTries = 0;
			m_follower.Clear();
			m_goalNode = -1;
			return false;
		}
		m_walkKind = tf_bot_reroute::WalkKind::Flee;
		if( !WalkTo( pl, spot, dt, false ))
			return true;
		a.arrivedFlee = true;		// no way on: it hides where it stands
		return true;
	}
	case ZombieState::Stalk:
	{
		CBasePlayer *tp = PlayerAt( a.target );
		if( !tp || !tp->IsAlive())
			return false;
		const float distU = ( tp->pev->origin - pl->pev->origin ).Length();
		// P15cp.2 D2.3: the stalk RUNS the hidden route (no silent walk, no crouch)
		if( m_follower.Active() && now - a.planAt > kPlanRedoSecs && ( tp->pev->origin - a.planPos ).Length() > kPlanRedoU )
			m_follower.Clear();
		if( !m_follower.Active())
		{
			a.planAt = now;
			a.planPos = tp->pev->origin;
		}
		m_planCost = &g_stalkCost;
		const bool done = WalkTo( pl, tp->pev->origin, dt, false, true );
		m_planCost = nullptr;
		if( now - a.since >= 1.0f )		// the step speed has settled one second after the stalk began
		{
			a.stalkFrames++;
			a.stalkMaxSpeed = fmaxf( a.stalkMaxSpeed, pl->pev->velocity.Length2D());
		}
		if( now - a.stalkLogAt >= 1.0f )
		{
			a.stalkLogAt = now;
			ALERT( at_console, "TFBOTZ stalk bot=%d target=%d dist=%.1fm speed=%.0f crouch=%d seen-by-a-human=%d\n", m_index, a.target, distU / kUnitsPerMeter, pl->pev->velocity.Length2D(), ( pl->pev->flags & FL_DUCKING ) ? 1 : 0, a.seenAny ? 1 : 0 );
		}
		if( pl->pev->velocity.Length() < kPauseSpeedU )
		{
			if( a.stillSince < 0.0f )
				a.stillSince = now;
			else if( now - a.stillSince > 0.6f )
			{
				a.stillSince = -1.0f;
				a.noHiddenUntil = now + kNoHiddenRushS;		// D2.4: the hidden route does not move it: it rushes (the next think), it never waits
				ALERT( at_console, "TFBOTZ blocked bot=%d state=stalk target=%d dist=%.1fm (the stalk does not move: it rushes for %.0f s)\n", m_index, a.target, distU / kUnitsPerMeter, kNoHiddenRushS );
			}
		}
		else
			a.stillSince = -1.0f;
		if( done && distU > kZombieRushM * kUnitsPerMeter )
		{
			if( ++a.planFails >= kPlanTries )
			{
				a.noHiddenUntil = now + kNoHiddenRushS;		// D2.4: no hidden path: it rushes (the next think), it never waits
				a.planFails = 0;
				ALERT( at_console, "TFBOTZ blocked bot=%d state=stalk target=%d dist=%.1fm (no hidden path: it rushes for %.0f s)\n", m_index, a.target, distU / kUnitsPerMeter, kNoHiddenRushS );
			}
		}
		return true;
	}
	default:
		return false;
	}
}
