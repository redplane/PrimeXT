/*
tf_bot.cpp - Tactical Force P15o: the controller of one bot player (phase A: respawn, roam on the waypoint graph, hold without waypoints)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/navigate.cpp (FindGoal base mode, CheckTerrain, CheckCloseAvoidance) and
basecode.cpp (RunPlayerMovement) @4c364fb. SyPB is GPL-3.0 (repository) with MIT notices (files): see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_intermission_server.h"
#include "tf_hostage_server.h"	// P15cm.6
#include "bot/tf_bot.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_roam.h"
#include "bot/tf_bot_roam_run.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_unstuck.h"
#include "bot/tf_bot_replan.h"
#include "bot/tf_bot_climb.h"
#include "bot/tf_bot_goals.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_combat.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_learn.h"
#include "nav/tf_nav_climb_server.h"
#include "weapons/awp.h"
#ifdef TF_DEV_TESTS
#include "nav/tf_nav_debug.h"
#include "weapons/tf_speed.h"
#include "tf_zombie_server.h"
#endif
#include <math.h>

static_assert( tf_bot::kBtnAttack == IN_ATTACK && tf_bot::kBtnJump == IN_JUMP && tf_bot::kBtnDuck == IN_DUCK && tf_bot::kBtnUse == IN_USE && tf_bot::kBtnAttack2 == IN_ATTACK2,
	"tf_bot_steer.h button bits must match in_buttons.h" );

using namespace tf_nav;

static int BotDebug( void );

// P14g for bots: a link blocked only by a breakable is usable (the bot shoots it when it gets there), at the cost of the time to break it
class BotBreakCost : public tf_nav::ILinkCost
{
public:
	bool Allowed( int from, int slot ) const override { ( void )from; ( void )slot; return true; }
	float ExtraCost( int from, int slot ) const override { ( void )from; ( void )slot; return 150.0f; }
};

// P15ci.5d (B3): a careful climber's link cost: the caller's cost plus the expected retries of a tight climb link (the learned success and time), a closed one at the closed cost
class ClimbLinkCost : public tf_nav::ILinkCost
{
public:
	ClimbLinkCost( const tf_nav::ILinkCost *inner, float speed ) : m_inner( inner ), m_speed( speed ) {}
	bool Allowed( int from, int slot ) const override { return m_inner->Allowed( from, slot ); }
	float ExtraCost( int from, int slot ) const override { return m_inner->ExtraCost( from, slot ) + tf_nav_climb::LinkCost( from, slot, m_speed ); }
private:
	const tf_nav::ILinkCost *m_inner;
	float m_speed;
};

CTfBot::CTfBot( edict_t *e, tf_bot::Difficulty d, tf_bot::Personality p ) : m_edict( e ), m_index( e ? ENTINDEX( e ) : 0 ), m_difficulty( d ), m_personality( p )
{
	m_basePersonality = p;		// P15ci.5
	m_holdTurnAt = 0.0f;
}

CBasePlayer *CTfBot::Player( void ) const
{
	if( !m_edict || m_edict->free )
		return nullptr;
	CBaseEntity *e = CBaseEntity::Instance( m_edict );
	return ( e && e->IsPlayer()) ? (CBasePlayer *)e : nullptr;
}

static const char *TaskLogName( tf_bot::TaskId id )
{
	static const char *const n[] = { "normal", "pause", "move", "pickup", "camp", "plant", "defuse", "fight", "hunt", "cover", "escape", "break", "retreat", "throw", "answer", "follow" };
	const int i = (int)id;
	return ( i >= 0 && i < (int)( sizeof( n ) / sizeof( n[0] ))) ? n[i] : "?";
}

const char *CTfBot::TaskName( void ) const
{
	if( m_state != Roam::Dead && m_tasks.Current().id != tf_bot::TaskId::Normal )
		return TaskLogName( m_tasks.Current().id );
	switch( m_state )
	{
	case Roam::Dead: return "dead";
	case Roam::NeedGoal: return "pick-goal";
	case Roam::Walking: return "roam";
	case Roam::Pausing: return "pause";
	default: return "hold";
	}
}

void CTfBot::Frame( void )
{
	CBasePlayer *pl = Player();
	if( !pl )
		return;
	const float dt = gpGlobals->frametime > 0.0f ? gpGlobals->frametime : 0.016f;
	m_lastFrameTime = gpGlobals->time;
	if( !pl->IsAlive())
		RunDead( pl, dt );
	else
		RunAlive( pl, dt );
}

void CTfBot::Send( CBasePlayer *pl, float forward, float side, float up, unsigned short buttons, float dt )
{
	float pitch = m_viewPitch, yaw = m_viewYaw;
	if( m_hasFire )
	{
		pitch = m_firePitch;		// the shot's direction (the aim error applied); the view itself keeps turning smoothly
		yaw = m_fireYaw;
		m_hasFire = false;
	}
	if( m_moveCap > 0.0f && !m_capFree )
	{
		// P15cf.10 (D10.3): a Rebel ghost bot walks unless it is safe to run: one cap turns every run of every step into the silent walk
		const float h = sqrtf( forward * forward + side * side );
		if( h > m_moveCap )
		{
			forward *= m_moveCap / h;
			side *= m_moveCap / h;
		}
	}
	m_capFree = false;
#ifdef TF_DEV_TESTS
	if( m_rrHeld )
	{
		forward = side = up = 0.0f;		// tf_dev_bot_hold_move: the walk still means to move, the command is dropped
		m_rrHeld = false;
	}
	TF_Zombie_ChaseDrive( pl, yaw, forward, side );	// P15cp.4: tf_test_zombie chase (measures the zombie knockback; no effect otherwise)
#endif
	buttons |= m_extraButtons;		// P15ba.9: the blind burst of the Retreat task
	m_extraButtons = 0;
	if( m_wantReload )
	{
		buttons |= IN_RELOAD;
		m_wantReload = false;
	}
	// a spawn sets fixangle for the client to turn at once; the engine clears it when it sends the update, never for a fake client:
	// left set, SV_RunCmd keeps the old v_angle, so the bot saw and aimed along its spawn direction (v_angle stayed 0) whatever it turned to
	pl->pev->fixangle = 0;
	const float angles[3] = { pitch, yaw, 0.0f };
	g_engfuncs.pfnRunPlayerMove( m_edict, angles, forward, side, up, buttons, 0, tf_bot::Msec( dt ));
}

// ---- dead: wait 1..3 s, then press fire so DeadThink respawns (when the rules let a respawn through) ----
void CTfBot::RunDead( CBasePlayer *pl, float dt )
{
	if( m_state != Roam::Dead )
	{
		m_state = Roam::Dead;
		// P15cf.11 (D11.8): the evidence counts the Rebel bots that die while fleeing (still on the way, or hiding at the spot)
		if( m_gr.flee != 0 )
			ALERT( at_console, "TFBOT ghost-flee slot=%d died state=%s since=%.1f\n", m_index, m_gr.flee == 1 ? "fleeing" : "hiding", gpGlobals->time - m_gr.fleeStartAt );
		if( m_gr.on )		// P15cu.6 (AC3): a ghost bot's death: was it running at a group
			ALERT( at_console, "TFBOT ghost-death slot=%d target=%d run=%d view=%d watchers=%d flee=%d sneak=%d\n", m_index, m_gr.atkTarget, m_gr.runNow ? 1 : 0, m_gr.viewCount, m_gr.watchersWay, m_gr.flee, m_gr.sneak ? 1 : 0 );
		m_follower.Clear();
		ZombieTripEnd( pl, tf_bot_learn::TripResult::Killed, "dead" );		// P15ci.5d (B5)
		ClimbEnd( pl, false );
		if( m_climbHoldFrom >= 0 )
		{
			tf_nav_climb::Release( m_climbHoldFrom, m_climbHoldTo, pl->entindex(), gpGlobals->time, 0.5f );
			m_climbHoldFrom = -1;
		}
		ClearKnowledge();		// what it knew dies with it
		ResetLife();
		m_respawnAt = gpGlobals->time + 1.0f + RANDOM_FLOAT( 0.0f, 2.0f );
		m_pressLogged = false;
		m_viewInit = false;
	}
	unsigned short buttons = 0;
	if( gpGlobals->time >= m_respawnAt && pl->pev->deadflag == DEAD_RESPAWNABLE )	// DeathThink first waits for every button to be up, then marks the player respawnable
	{
		buttons = tf_bot::kBtnAttack;
		if( !m_pressLogged )
		{
			m_pressLogged = true;
			ALERT( at_aiconsole, "TFBOT respawn press slot=%d deadflag=%d\n", m_index, pl->pev->deadflag );
		}
	}
	m_viewYaw = pl->pev->v_angle.y;
	m_viewPitch = 0.0f;
	Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );
}

void CTfBot::RunAlive( CBasePlayer *pl, float dt )
{
	if( !m_viewInit || m_state == Roam::Dead )
	{
		m_viewYaw = pl->pev->v_angle.y;
		m_viewPitch = 0.0f;
		m_viewInit = true;
		m_follower.Clear();
		ClearRerouteRound();		// P15cg.1: the round's avoids end with the life (and, in the round modes, with the round)
		m_goalNode = -1;
		m_stuckSteps = 0;
		m_state = tf_bot_nav::Available() ? Roam::NeedGoal : Roam::Hold;
		m_retryAt = 0.0f;
		{
			// P15cf.3 (D3.4): the accuracy range this bot aims with, once per spawn
			const tf_bot::AccuracyRange acc = tf_bot::BotAccuracyRange( m_difficulty, 0 ), accB = tf_bot::BotAccuracyRange( m_difficulty, WEAPON_AWP );
			char bolt[16] = "-";
			if( accB.high != acc.high )
				sprintf( bolt, "%.0f", accB.high );
			ALERT( at_console, "TFBOT accuracy slot=%d difficulty=%s range=%.0f-%.0f bolt-expert=%s\n", m_index, tf_bot::Name( m_difficulty ), acc.low, acc.high, bolt );
		}
	}
#ifdef TF_DEV_TESTS
	if( m_devDriveOn )
	{
		DevDriveStep( pl, dt );		// P15ct.7: a stage drives this bot (its leader) by real player movement
		return;
	}
	if( m_devShuttle )
	{
		// P15ct.9: tf_dev_bot_shuttle: a steady run (or crouch-walk) forward and back along the view yaw, 1.2 s each way (the hit box evidence needs a bot that moves and ducks on demand)
		const float forward = fmodf( gpGlobals->time, 2.4f ) < 1.2f ? 400.0f : -400.0f;
		Send( pl, forward, 0.0f, 0.0f, m_devShuttle == 2 ? tf_bot::kBtnDuck : 0, dt );
		return;
	}
#endif
	if( m_paused || tf_mode::RoundFrozen() || tf_intermission_server::IsHeld( pl ))	// P15bi.2 (D4): a bot held during the intermission waits for the map change
	{
		Send( pl, 0.0f, 0.0f, 0.0f, m_forceDuck ? tf_bot::kBtnDuck : 0, dt );
		return;
	}
	// phase B: perception and the brain at 10 Hz (staggered per bot), then the task of this frame
	const float now = gpGlobals->time;
	if( now >= m_nextBrain )
	{
		m_nextBrain = now + ( ReactActive() ? tf_bot::kAnswerTick : 0.1f + 0.002f * m_index );		// P15bb.2: 20 Hz while a reaction runs
		tf_bot_perception::UpdateTimed( *this, now );
		if( m_pc.seenCount > 0 )
			m_lastEnemySeenAt = now;
		else
			ModeUpkeep( pl, now );		// P15ct.1 (R1): between contacts the fire mode is put right
		BrainDecide( pl, now );
		GunGameStep( pl, now );		// P15cz.4: the knife-stage rush of a Gun game match
		GhostRebelStep( pl, now );		// P15cf.10: a Rebel bot of a Ghost match walks, stalks, strikes or flees
	}
	if( GhostRebelMove( pl, dt ))		// P15cf.10: the flee, the wait at the spot, the circle and the stalk take the command first
		return;
	if( GhostCheckStep( pl, dt ))		// P15cf.9: a Special Force bot in a Ghost match shoots to check a noise, or attacks around a hit point (the mission roles stay under it)
		return;
	if( ZombieMove( pl, dt ))		// P15ci.6: a zombie bot dodges a frag, flees, heals, gathers or stalks
		return;
	if( ZombieHumanMove( pl, dt ))		// P15ci.5: a human bot of a Zombie match walks to its camp spot, or holds it
		return;
	const tf_bot::TaskId cur = m_tasks.Current().id;
	if( (int)cur != m_lastTask )
	{
		ALERT( at_aiconsole, "TFBOT task slot=%d task=%s goal=%d\n", m_index, TaskLogName( cur ), m_goalNode );
		m_lastTask = (int)cur;
		m_follower.Clear();
		m_goalNode = -1;
		m_replanAt = 0.0f;
		if( cur == tf_bot::TaskId::Normal )
			m_state = tf_bot_nav::Available() ? Roam::NeedGoal : Roam::Hold;
	}
	if( m_stand && cur != tf_bot::TaskId::FightEnemy && cur != tf_bot::TaskId::PickupItem && cur != tf_bot::TaskId::SeekCover && cur != tf_bot::TaskId::ThrowGrenade && cur != tf_bot::TaskId::AnswerHit )	// the test stand-still still lets the ammo rules walk (D3)
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( cur != tf_bot::TaskId::Normal && cur != tf_bot::TaskId::Pause )
	{
		RunTask( pl, dt );
		return;
	}
	if( !tf_bot_nav::Available())
	{
		RunHold( pl, dt );
		return;
	}
	if( m_state == Roam::Hold )
		m_state = Roam::NeedGoal;
	if( m_state == Roam::NeedGoal )
	{
		if( gpGlobals->time >= m_retryAt && !PickGoal( pl ))
			m_retryAt = gpGlobals->time + 1.0f;
	}
	if( m_state == Roam::Pausing )
	{
		if( gpGlobals->time >= m_pauseUntil )
			m_state = Roam::NeedGoal;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( m_state == Roam::Walking )
	{
		// P15cg.1: the roam walk is watched by the no-progress rule of StepWalk like every walk (it replaces the P15bc.2 64 u / 15 s rule)
		StepWalk( pl, dt );
		return;
	}
	m_roamProgress.Reset();
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// no waypoint file: stay, look around (design 6.8; turning to heard positions is phase B)
void CTfBot::OnNavChanged( void )
{
	m_follower.Clear();
	ClearRerouteRound();
	m_goalNode = -1;
	m_campNode = -1;
	m_avoidGoal = -1;
	m_avoidUntil = 0.0f;
	m_stuckSteps = 0;
	m_retryAt = 0.0f;
	if( m_state != Roam::Dead && m_tasks.Current().id == tf_bot::TaskId::Normal )
		m_state = tf_bot_nav::Available() ? Roam::NeedGoal : Roam::Hold;
}

void CTfBot::RunHold( CBasePlayer *pl, float dt )
{
	m_state = Roam::Hold;
	if( gpGlobals->time >= m_holdTurnAt )
	{
		m_holdTurnAt = gpGlobals->time + RANDOM_FLOAT( 3.0f, 6.0f );
		m_holdYaw = tf_bot::NormalizeAngle( m_viewYaw + RANDOM_FLOAT( -120.0f, 120.0f ));
	}
	m_viewYaw = tf_bot::TurnToward( m_viewYaw, m_holdYaw, tf_bot::RowFor( m_difficulty ).turnRate * 0.5f, dt );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

void CTfBot::AbandonRoamGoal( const char *why )
{
	if( BotDebug() >= 1 )
		ALERT( at_console, "TFBOT roam-abandon slot=%d goal=%d why=%s\n", m_index, m_goalNode, why );
	m_avoidGoal = m_goalNode;
	m_avoidUntil = gpGlobals->time + tf_bot::kRoamAvoidSeconds;
#ifdef TF_DEV_TESTS
	TF_Bot_RoamNoteAbandon();
#endif
	m_follower.Clear();
	m_goalNode = -1;
	m_state = Roam::NeedGoal;
	m_retryAt = gpGlobals->time;
	m_roamProgress.Reset();
	m_roamStuck.Reset();
}

bool CTfBot::RoamWalking( void ) const
{
	return m_tasks.Current().id == tf_bot::TaskId::Normal && m_state == Roam::Walking && m_goalNode >= 0;
}

int CTfBot::RoamGoal( void ) const
{
	const tf_bot::TaskId cur = m_tasks.Current().id;
	if(( cur != tf_bot::TaskId::Normal && cur != tf_bot::TaskId::Pause ) || ( m_state != Roam::Walking && m_state != Roam::Pausing ))
		return -1;
	return m_goalNode;
}

#ifdef TF_DEV_TESTS
void CTfBot::DevGoto( int node )
{
	m_devGoal = node;
	m_follower.Clear();
	m_goalNode = -1;
	m_state = Roam::NeedGoal;
	m_retryAt = 0.0f;
}

void CTfBot::DevLink( const int *nodes, int count )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( count < 2 || count > 8 )
		return;
	Path *path = new Path();
	for( int i = 0; i < count; i++ )
	{
		if( !g.Valid( nodes[i] ))
		{
			delete path;
			return;
		}
		path->nodes[i] = nodes[i];
	}
	path->count = count;
	path->cost = 0.0f;
	m_devGoal = -1;
	m_follower.Clear();
	m_follower.Start( g, *path, tf_bot_nav::kMask, g.At( nodes[count - 1] ).floor, gpGlobals->time, (unsigned)RANDOM_LONG( 1, 0x7fffffff ));
	m_goalNode = nodes[count - 1];
	m_state = Roam::Walking;
	m_stuckSteps = 0;
	delete path;
}
#endif

bool CTfBot::PickGoal( CBasePlayer *pl )
{
	if( m_devGoal >= 0 )
	{
		const tf_nav::Graph &dg = tf_nav_world::Graph();
		const Vector f0 = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
		if( !dg.Valid( m_devGoal ) || ( tf_nav_world::ToVector( dg.At( m_devGoal ).floor ) - f0 ).Length() < 48.0f )
			m_devGoal = -1;			// arrived (or not a node): the roam goes on
		else
			return PlanTo( pl, m_devGoal );
	}
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
	if( from < 0 )
		return false;
	static tf_bot::RoamCandidate cand[kMaxNodes];
	int n = tf_bot_nav::Gather( from, feet, cand, kMaxNodes );
	if( m_avoidGoal >= 0 && gpGlobals->time < m_avoidUntil && n > 1 )		// P15bc.2: not the destination it got stuck on
		for( int i = 0; i < n; i++ )
			if( cand[i].node == m_avoidGoal )
			{
				cand[i] = cand[--n];
				break;
			}
	const float roll = RANDOM_FLOAT( 0.0f, 0.9999f );
	// P15bc.2 (D6): in team deathmatch, free-for-all and classic the goal keeps away from the other bots' goals; the other modes pick as before
	const bool roam = tf_bot_roam_server::Active();
	tf_bot::Vec3 taken[32];
	int nTaken = 0;
#ifdef TF_DEV_TESTS
	nTaken = tf_bot_roam_server::TakenFor( pl, taken, 32 );		// the evidence measures the spread of the legacy picks too
#else
	if( roam )
		nTaken = tf_bot_roam_server::TakenFor( pl, taken, 32 );
#endif
	tf_bot::RoamPickInfo info = { 0, 1e9f };
	const int goal = roam ? tf_bot::PickRoamNodeSpread( cand, n, from, m_personality, roll, taken, nTaken, &info ) : tf_bot::PickRoamNode( cand, n, from, m_personality, roll );
	if( !tf_bot::RoamGoalOk( goal, from ))		// bot-roam-loop-fix: never the node it stands on
		return false;
	m_roamStuck.Reset();
	m_roamProgress.Reset();
#ifdef TF_DEV_TESTS
	{
		float nearest = 1e9f, dist = 0.0f;
		for( int i = 0; i < n; i++ )
			if( cand[i].node == goal )
			{
				dist = cand[i].dist;
				for( int k = 0; k < nTaken; k++ )
				{
					const float d = tf_nav::Dist3( cand[i].pos, taken[k] );
					if( d < nearest ) nearest = d;
				}
			}
		if( BotDebug() >= 1 )
			ALERT( at_console, "TFBOT roam slot=%d goal=%d dist=%.0f pass=%d taken=%d nearest-taken=%.0f\n", m_index, goal, dist, info.pass, nTaken, nearest );
		TF_Bot_RoamNotePick( m_index, goal, roam, info.pass, nearest, nTaken );
	}
#endif
	return PlanTo( pl, goal );
}

bool CTfBot::PlanTo( CBasePlayer *pl, int goal )
{
	return PlanToResult( pl, goal, false ) == SearchResult::Found;
}

SearchResult CTfBot::PlanToResult( CBasePlayer *pl, int goal, bool ignoreLearned )
{
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const int from = tf_nav_world::NearestReachableNode( feet, m_planMask, m_edict );		// P15cm.6: the mask of the plan mode (the hostage's links while a bot leads hostages)
	if( from < 0 || !tf_nav_world::Graph().Valid( goal ))
		return from < 0 ? SearchResult::BadStart : SearchResult::BadGoal;
	Path *path = new Path();
	static const BotBreakCost s_breakCost;
	const tf_nav::ILinkCost *baseCost = m_planCost ? m_planCost : &s_breakCost;
	const ClimbLinkCost climbCost( baseCost, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed );
	const SearchResult r = tf_nav_world::FindPath( from, goal, m_planMask, &m_blacklist, gpGlobals->time, *path, ClimbCareful() ? (const tf_nav::ILinkCost *)&climbCost : baseCost, (int)pl->m_tfTeam, ignoreLearned );		// P15cb.5: the learned danger of the bot's own team
	bool ok = false;
	if( r == SearchResult::Found && path->count > 0 )
	{
		m_follower.Start( tf_nav_world::Graph(), *path, m_planMask, tf_nav_world::Graph().At( goal ).floor, gpGlobals->time, (unsigned)RANDOM_LONG( 1, 0x7fffffff ));
		m_goalNode = goal;
		m_state = Roam::Walking;
		m_stuckSteps = 0;
		ok = true;
		tf_bot_reroute::Rebase( m_rrWatch, m_follower.RemainingLength( tf_nav_world::Graph(), tf_nav_world::FromVector( feet )));		// P15cg.1: a re-plan to the same goal keeps the counted time (a goal change restarts the watch)
		tf_nav_learn::LogPlan( m_index, (int)pl->m_tfTeam, *path );		// P15cb.5: the exposure of the route (the experiment's metric)
		if( BotDebug() >= 1 )
			ALERT( at_console, "TFBOT task slot=%d task=roam goal=%d from=%d nodes=%d\n", m_index, goal, from, path->count );
#ifdef TF_DEV_TESTS
		if( BotDebug() >= 2 )
			tf_nav_draw::SetPath( *path, gpGlobals->time );
#endif
	}
	else if( BotDebug() >= 1 )
		ALERT( at_console, "TFBOT task slot=%d task=roam goal=%d result=%s\n", m_index, goal, SearchResultName( r ));
	delete path;
	if( r == SearchResult::Found && !ok )
		return SearchResult::NoPath;
	return r;
}

bool CTfBot::OrderGoto( int node )
{
	CBasePlayer *pl = Player();
	if( !pl || !pl->IsAlive() || !tf_bot_nav::Available())
		return false;
	m_follower.Clear();
	if( !PlanTo( pl, node ))
	{
		ALERT( at_console, "TFBOT order slot=%d goto=%d refused\n", m_index, node );
		return false;
	}
	return true;
}

bool CTfBot::Replan( CBasePlayer *pl )
{
	if( m_goalNode < 0 )
		return false;
	return PlanTo( pl, m_goalNode );
}

void CTfBot::HandleStuck( CBasePlayer *pl, const Steer &s )
{
	m_stuckSteps = tf_bot::UnstuckStepAfter( m_stuckSteps, m_stuckAt, gpGlobals->time );		// P15cg.1: a stuck a while after the last nudge is a new stuck
	if( m_stuckSteps == 0 )
		m_unstuckSide = RANDOM_LONG( 0, 1 ) ? 1.0f : -1.0f;
	tf_bot::UnstuckNudge nudge;
	if( tf_bot::UnstuckNudgeFor( m_stuckSteps, m_unstuckSide, nudge ))
	{
		// bot-stuck-crouch-jump: before giving the link up a bot tries, as a player does, a jump and a strafe (SyPB CheckTerrain), a crouch-jump with the other strafe, a crouched walk
		m_stuckAt = gpGlobals->time;
		m_follower.Resume( gpGlobals->time );		// P15cg.1: the follower stays on its path (a switched-off follower read as an arrival and the re-plan reset this counter)
		m_strafeUntil = gpGlobals->time + nudge.seconds;
		m_strafeDir = nudge.strafe;
		m_jumpAt = nudge.jump ? gpGlobals->time : -100.0f;
		m_nudgeUntil = gpGlobals->time + nudge.seconds;
		m_nudgeAirDuck = nudge.airDuck;
		m_nudgeDuck = nudge.duck;
		if( BotDebug() >= 1 )
			ALERT( at_console, "TFBOT stuck slot=%d link %d -> %d pos=(%.0f %.0f %.0f), nudge %d%s\n", m_index, s.blockedFrom, s.blockedTo, pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z, m_stuckSteps + 1, nudge.airDuck ? " crouch-jump" : ( nudge.duck ? " crouch" : " jump and strafe" ));
		m_stuckSteps++;
		return;
	}
	m_stuckSteps = 0;
	if( tf_bot_roam_server::Active() && RoamWalking() && m_roamStuck.Note( m_goalNode ))
	{
		AbandonRoamGoal( "stuck" );		// P15bc.2: the third stuck re-plan on the same roam destination: drop it and pick another (avoided for a while)
		return;
	}
	// P15cm.6: a hostage that stands in the way (a leader's follower, one that waits in a doorway) is a body, not a bad link: nothing is learned about the link for the map or the bot
	const bool hostageBody = m_hostageActive && tf_hostage_server::HostageNear( pl->pev->origin, 96.0f );
	if( s.blockedFrom >= 0 && s.blockedTo >= 0 )
	{
		if( !hostageBody && !ZombieJumpLink( s.blockedFrom, s.blockedTo ) && !( ClimbCareful() && tf_nav_climb::State( s.blockedFrom, s.blockedTo ) == tf_nav_climb::PlanState::Valid ))		// P15ci.5d (A4): a planned climb link's failures are learned, not ledgered
			tf_nav_world::ReportStuck( tf_bot_nav::kMask, s.blockedFrom, s.blockedTo, pl->entindex());		// P15cg.1: two different bots close a link for the map
		// P15cm.6b: the bot's own 30 s avoid is kept next to a hostage too: a leader always has a follower within 96 u, so skipping it made a leader stuck on a bad link retry that link for ever (only the map-wide report is skipped)
		m_blacklist.Add( s.blockedFrom, s.blockedTo, gpGlobals->time + ZombieAvoidS( s.blockedFrom, s.blockedTo, 30.0f ));		// P15cp.3: a zombie bot tries a jump link again in 3 s
	}
	if( BotDebug() >= 1 )
		ALERT( at_console, "TFBOT stuck slot=%d link %d -> %d, re-planning\n", m_index, s.blockedFrom, s.blockedTo );
	if( Replan( pl ))
		m_follower.NoteReplan( true );
	else
	{
		m_follower.NoteReplan( false );
		m_follower.Clear();
		m_state = Roam::NeedGoal;
		m_retryAt = gpGlobals->time + 0.5f;
	}
}

// SyPB CheckCloseAvoidance: a teammate close ahead -> step aside. Only a teammate (the radar shows it to a human of the team); classic mode has no teams.
float CTfBot::Avoid( CBasePlayer *pl, float moveYaw ) const
{
	ITfGameMode *mode = tf_mode::Active();
	if( !mode || !mode->HasTeams())
		return 0.0f;
	const float rad = moveYaw * ( 3.14159265f / 180.0f );
	const Vector dir( cosf( rad ), sinf( rad ), 0.0f );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !o || o == pl || !o->IsPlayer() || !o->IsAlive() || o->m_tfTeam != pl->m_tfTeam )
			continue;
		Vector d = o->pev->origin - pl->pev->origin;
		if( fabsf( d.z ) > 48.0f )
			continue;
		d.z = 0.0f;
		const float len = d.Length();
		if( len > 48.0f || len < 1.0f )
			continue;
		if( DotProduct( d * ( 1.0f / len ), dir ) > 0.5f )
			return ( pl->entindex() < o->entindex()) ? 1.0f : -1.0f;
	}
	return 0.0f;
}

void CTfBot::StepWalk( CBasePlayer *pl, float dt )
{
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const AgentState as = { tf_nav_world::FromVector( feet ), tf_nav_world::FromVector( pl->pev->velocity ), FBitSet( pl->pev->flags, FL_ONGROUND ) != 0, gpGlobals->time };
	FollowParams prm;
	prm.blockers = &tf_nav_world::Blockers();
	prm.airborneStuck = true;		// bot-stuck-crouch-jump: a bot that hops in place under a ledge is stuck (the airborne frames used to reset the clock)
#ifdef TF_DEV_TESTS
	if( tf_bot::LegacyUnstuck())
		prm.airborneStuck = false;		// evidence only: the behaviour before bot-stuck-crouch-jump
#endif
	prm.landJumps = ClimbCareful();		// italy-balcony-waypoints: a zombie reaches the node at the end of a jump link on the ground only
	prm.reachBelow = true;		// P15cg.1: standing over a node far below (the lip over de_dust2_cz node 396): it is passed, not hopped over
	if( ClimbCareful() && ( m_lastStyle == (int)MoveStyle::Jump || m_lastStyle == (int)MoveStyle::CrouchJump ))
		prm.stuckWindow = 4.0f;		// italy-balcony-waypoints: a zombie at a ledge needs a few hops (a crouch-jump takes several tries); a stuck report closes the link for the map
	if( gpGlobals->time - m_spaceHoldAt < 2.5f )
		prm.stuckWindow = 3.0f;		// P15bb.5: a wait for a teammate is no sign of a blocked link
	m_rrKind = m_walkKind != tf_bot_reroute::WalkKind::Count ? m_walkKind : CurrentWalkKind();
	m_walkKind = tf_bot_reroute::WalkKind::Count;
	if( m_rrWaitActive )
	{
		// P15cg.1: the 5 s wait of the ladder (the bot stands, a fight still goes on in the task above); then a fresh attempt past the map-wide blocks
		if( RerouteWaiting())
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		m_rrWaitActive = false;
		for( int i = 0; i < m_rrLadder.nLinks; i++ )
			m_blacklist.Remove( m_rrLadder.links[i].from, m_rrLadder.links[i].to );
		if( m_follower.GoalNode() >= 0 && PlanToResult( pl, m_follower.GoalNode(), true ) != SearchResult::Found )
			m_follower.Resume( gpGlobals->time );
	}
	if( ClimbStep( pl, dt ))
		return;		// P15ci.5d: the climb executor took this frame (queue, run-up, take-off, landing)
	const Steer s = m_follower.Update( tf_nav_world::Graph(), as, &tf_nav_world::HullProbe( m_edict ), prm );
	switch( s.status )
	{
	case Steer::Status::Idle:
	case Steer::Status::Arrived:
	{
		m_rrWatch = tf_bot_reroute::Watch();		// P15cg.1: an arrival ends the watch and the ladder of that goal
		m_rrLadder = tf_bot_reroute::Ladder();
		if( m_tasks.Current().id != tf_bot::TaskId::Normal )
		{
			m_arrived = true;		// a task's walk is over (hunt, cover, pickup): the task decides what next
			m_follower.Clear();
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		const bool camp = m_goalNode >= 0 && ( tf_nav_world::Graph().At( m_goalNode ).flags & kNodeCamp ) != 0;
		m_follower.Clear();
		m_state = Roam::Pausing;
		m_pauseUntil = gpGlobals->time + tf_bot::PauseTime( camp, m_personality, RANDOM_FLOAT( 0.0f, 0.9999f ));
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	case Steer::Status::Stuck:
	{
		HandleStuck( pl, s );
		if( m_state != Roam::Walking )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		break;	// the nudge: jump now, strafe below
	}
	case Steer::Status::Obstacle:
		HandleObstacle( pl, s );		// P14g: a breakable in the only way
		m_follower.Clear();
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	case Steer::Status::Failed:
		m_follower.Clear();
		m_state = Roam::NeedGoal;
		m_retryAt = gpGlobals->time + 0.5f;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	default:
		break;
	}

	if( (int)s.style != m_lastStyle )
	{
		m_lastStyle = (int)s.style;
		static const char *const styles[] = { "walk", "run", "crouch", "jump", "ladder", "swim", "drop", "crouchjump" };
		if( s.style != MoveStyle::Walk && s.style != MoveStyle::Run && BotDebug() >= 1 )
			ALERT( at_console, "TFBOT link slot=%d style=%s node=%d origin=(%.0f %.0f %.0f)\n", m_index, styles[(int)s.style], s.node, feet.x, feet.y, feet.z );
	}
	const Vector target = tf_nav_world::ToVector( s.target );
	const Vector delta = target - feet;
	const float dist2d = sqrtf( delta.x * delta.x + delta.y * delta.y );
	const float moveYaw = dist2d > 2.0f ? atan2f( delta.y, delta.x ) * ( 180.0f / 3.14159265f ) : m_viewYaw;
	const float rate = tf_bot::RowFor( m_difficulty ).turnRate;
	float pitchWanted = 0.0f;
	if( s.style == MoveStyle::Ladder )
		pitchWanted = delta.z > 0.0f ? -60.0f : 60.0f;
	else if( s.style == MoveStyle::Swim )
		pitchWanted = atan2f( -delta.z, dist2d + 1.0f ) * ( 180.0f / 3.14159265f );
	float lookYaw = moveYaw;
	if( m_pc.preAim && m_pc.seenCount == 0 && s.style != MoveStyle::Ladder )
	{
		// pre-aim: lead the view toward the known enemy (up to 60 degrees off the walk direction) so he is faced when he comes into sight
		const Vector toE = m_pc.preAimPos - pl->pev->origin;
		float diff = atan2f( toE.y, toE.x ) * ( 180.0f / 3.14159265f ) - moveYaw;
		while( diff > 180.0f ) diff -= 360.0f;
		while( diff < -180.0f ) diff += 360.0f;
		if( fabsf( diff ) <= 100.0f )
			lookYaw = moveYaw + ( diff > 60.0f ? 60.0f : ( diff < -60.0f ? -60.0f : diff ));
	}
	if( m_face.on && s.style != MoveStyle::Ladder && s.style != MoveStyle::Swim )
	{
		// P15ba.9 (D4): the retreat keeps the view on the threat (no 60 degree limit); the path still drives the walk, MoveFromDirection turns it into backward / side input
		lookYaw = tf_bot::FacedLookYaw( true, true, atan2f( m_face.pos.y - pl->pev->origin.y, m_face.pos.x - pl->pev->origin.x ) * ( 180.0f / 3.14159265f ) + ( m_face.away ? 180.0f : 0.0f ), moveYaw );
		const Vector dd = m_face.pos - pl->EyePosition();
		const float hh = sqrtf( dd.x * dd.x + dd.y * dd.y );
		const float pf = atan2f( -dd.z, hh < 1.0f ? 1.0f : hh ) * ( 180.0f / 3.14159265f );
		pitchWanted = pf > tf_bot::kFacePitchClamp ? tf_bot::kFacePitchClamp : ( pf < -tf_bot::kFacePitchClamp ? -tf_bot::kFacePitchClamp : pf );
	}
	m_viewYaw = tf_bot::TurnToward( m_viewYaw, lookYaw, rate * 1.5f, dt );		// the view follows the walk a little faster than an aim turn
	m_viewPitch = tf_bot::TurnToward( m_viewPitch, pitchWanted, rate, dt );

	float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	float fwd, side;
	tf_bot::MoveFromDirection( m_viewYaw, moveYaw, speed, fwd, side );
	if( ClimbCareful() && s.style == MoveStyle::CrouchJump && FBitSet( pl->pev->flags, FL_ONGROUND ) && dist2d < tf_bot_climb::kLedgeApproachU && speed > tf_bot_climb::kLedgeApproachSpeed )
	{
		const float k = tf_bot_climb::kLedgeApproachSpeed / speed;		// italy-balcony-waypoints: slow to the ledge, as a player does
		fwd *= k;
		side *= k;
	}
	const bool zombieJump = ClimbCareful() && ( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump );		// italy-balcony-waypoints: zombies queueing on the facade ledge pushed each other along it (the teammate strafe), a jump link is taken straight
	const float strafe = gpGlobals->time < m_strafeUntil ? m_strafeDir : ( zombieJump ? 0.0f : Avoid( pl, moveYaw ));
	if( strafe != 0.0f )
		side += strafe * speed * 0.7f;
	m_spaceLink = (int)s.style;
	if( s.style != MoveStyle::Ladder && s.style != MoveStyle::Swim )
		SpacingWalkInput( pl, moveYaw, speed, dt, fwd, side );		// P15bb.5: hard and expert bots keep apart in a fight
	float up = 0.0f;
	if( s.style == MoveStyle::Swim )
		up = delta.z > 8.0f ? speed : ( delta.z < -8.0f ? -speed : 0.0f );
	int navStyle = (int)s.style;
	const bool onGround = FBitSet( pl->pev->flags, FL_ONGROUND ) != 0;
	if(( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump ) && m_climb.state != 0 )
		navStyle = (int)MoveStyle::Walk;		// P15ci.5d: the climb executor holds this link (it waits for its turn or its run-up): no jump from where the follower stands
	else if(( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump ) && onGround && !tf_nav_world::TakeoffReady( pl->edict(), feet, target, s.style == MoveStyle::CrouchJump, true, pl->pev->velocity.Length2D()))
		navStyle = (int)MoveStyle::Walk;		// P15cb.6: not at the ledge yet: walk on, the jump comes at the ledge
	unsigned short buttons = tf_bot::ButtonsFor( navStyle, onGround, false, false, false, false );
	if( gpGlobals->time - m_jumpAt < 0.1f && FBitSet( pl->pev->flags, FL_ONGROUND ))
		buttons |= tf_bot::kBtnJump;
	if( gpGlobals->time < m_nudgeUntil && ( m_nudgeDuck || ( m_nudgeAirDuck && !onGround )))
		buttons |= tf_bot::kBtnDuck;		// bot-stuck-crouch-jump: the duck of the crouch-jump (airborne only) or of the crouched walk
	NoteWalkProgress( pl, s, fwd, side );		// P15cg.1: the remaining route must shrink by 1 m in 8 s of counted time
	m_capFree = s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump || s.style == MoveStyle::Ladder || s.style == MoveStyle::Swim;		// P15cf.10: a jump, a ladder and a swim need their own speed (the walk cap is for ground steps)
	Send( pl, fwd, side, up, buttons, dt );
}

#ifdef TF_DEV_TESTS
extern cvar_t tf_bot_debug_cvar;
static int BotDebug( void ) { return (int)tf_bot_debug_cvar.value; }
#else
static int BotDebug( void ) { return 0; }
#endif
