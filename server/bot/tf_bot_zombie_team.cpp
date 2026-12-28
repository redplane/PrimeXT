/*
tf_bot_zombie_team.cpp - Tactical Force P15ci.6, P15cp.2: the team of the zombie bots (the phase and the swarm's target group)
Twice a second the zombies and the living players are counted: below 40 % zombies the match is in the Surprise phase (each zombie bot stalks the most isolated human), from 40 % in the Swarm
phase (one target group for the whole team; every zombie bot rushes it at once from where it is: no gather point, no wait, no cycle timeout; the next pick is immediate when the group is gone). The pure rules are game_shared/bot/tf_bot_zombie.h;
the per-bot states are tf_bot_zombie_ai_run.cpp. Only a Zombie match is touched. See TACTICAL_FORCE.md "Zombie bots (P15ci.6)".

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
#include "tf_zombie_server.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_ghost.h"
#include "bot/tf_bot_climb.h"
#include <vector>
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr float kTick = 0.5f, kSeenRangeU = 60.0f * kUnitsPerMeter, kSeenTtl = 1.5f;

CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	return ( e && e->IsPlayer()) ? (CBasePlayer *)e : nullptr;
}

ZombiePhase g_phase = ZombiePhase::Surprise;
int g_zombies = 0, g_living = 0, g_humans = 0, g_loggedSerial = -1, g_forced = -1, g_statZombies = -1;
float g_liveAt = -1.0f;		// P15cp.2 D2.9: the time the round went live (-1 not live): the evidence lines "TFBOTZ roundstat"
float g_nextTick = 0.0f, g_nextPick = 0.0f;
tf_bot_zombie_server::Swarm g_swarm;

// the nodes seen by a living human: a value and the time it was computed
struct SeenCache { float at; bool seen; };
SeenCache g_seen[tf_nav::kMaxNodes];
int g_comp[33];
int g_approach[33][4];		// P15cj: the parts of the graph the nodes near a human lie in (the first is g_comp): a zombie may walk to any of them
// which strongly connected parts of the graph lead to which (one-way drops): a breadth-first search per source part, kept until the graph changes
std::vector<std::vector<char>> g_reach;
std::vector<char> g_reachDone;
int g_reachGen = -1;

void ReachRebuild( void )
{
	g_reachGen = tf_nav_world::Generation();
	g_reach.clear();
	g_reachDone.clear();
}

const std::vector<char> &ReachFrom( int from )
{
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	int comps = 0;
	for( int i = 0; i < gr.Count(); i++ )
		comps = tf_bot_nav::Component( i ) + 1 > comps ? tf_bot_nav::Component( i ) + 1 : comps;
	if( (int)g_reach.size() != comps )
	{
		g_reach.assign( comps, std::vector<char>() );
		g_reachDone.assign( comps, 0 );
	}
	if( from < 0 || from >= comps )
	{
		static const std::vector<char> none;
		return none;
	}
	if( g_reachDone[from] )
		return g_reach[from];
	std::vector<char> &seen = g_reach[from];
	seen.assign( comps, 0 );
	seen[from] = 1;
	// the part graph: an edge for every allowed link between two parts
	bool grew = true;
	while( grew )
	{
		grew = false;
		for( int v = 0; v < gr.Count(); v++ )
		{
			const int cv = tf_bot_nav::Component( v );
			if( cv < 0 || !seen[cv] )
				continue;
			for( int s = 0; s < gr.At( v ).linkCount; s++ )
			{
				if( !gr.LinkAllowed( v, s, tf_bot_nav::kMask ))
					continue;
				const int cw = tf_bot_nav::Component( gr.At( v ).links[s].to );
				if( cw >= 0 && !seen[cw] )
				{
					seen[cw] = 1;
					grew = true;
				}
			}
		}
	}
	g_reachDone[from] = 1;
	return seen;
}

bool HumanSees( CBasePlayer *h, const Vector &at )
{
	const Vector eye = h->EyePosition();
	Vector d = at - eye;
	const float len = d.Length();
	if( len < 1.0f )
		return true;
	if( len > kSeenRangeU )
		return false;
	d = d * ( 1.0f / len );
	UTIL_MakeVectors( h->pev->v_angle );
	const float off = acosf( bound( -1.0f, DotProduct( gpGlobals->v_forward, d ), 1.0f )) * kRad2Deg;
	if( off > kSfViewHalfDeg )
		return false;
	TraceResult tr;
	UTIL_TraceLine( eye, at, ignore_monsters, h->edict(), &tr );
	return tr.flFraction >= 1.0f;
}

void Count( void )
{
	g_zombies = g_humans = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive())
			continue;
		if( tf_zombie_server::IsZombie( p ))
			g_zombies++;
		else if( tf_zombie_server::IsHuman( p ))
			g_humans++;
	}
	g_living = g_zombies + g_humans;
	for( int i = 0; i < 33; i++ )
	{
		g_comp[i] = -1;
		for( int k = 0; k < 4; k++ )
			g_approach[i][k] = -1;
	}
	if( !tf_bot_nav::Available())
		return;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
			continue;
		const int n = tf_nav_world::NearestReachableNode( p->pev->origin + Vector( 0, 0, p->pev->mins.z ), tf_bot_nav::kMask, p->edict());
		g_comp[i] = n >= 0 ? tf_bot_nav::Component( n ) : -1;
		// P15cj: a human on a ledge or a balcony the waypoint file never linked stands next to a node of a part of its own (an island, even a single node): a zombie that cannot reach that part
		// still walks to the nearest node it can reach (the parts of the nodes within kApproachMaxU, nearest first)
		int na = 0;
		if( g_comp[i] >= 0 )
			g_approach[i][na++] = g_comp[i];
		int cand[32];
		const int nc = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( p->pev->origin + Vector( 0, 0, p->pev->mins.z )), tf_bot_nav::kMask, tf_bot_climb::kApproachMaxU, cand, 32 );
		for( int c = 0; c < nc && na < 4; c++ )
		{
			const int cc = tf_bot_nav::Component( cand[c] );
			bool have = cc < 0;
			for( int k = 0; k < na; k++ )
				have = have || g_approach[i][k] == cc;
			if( !have )
				g_approach[i][na++] = cc;
		}
	}
}

void EndCycle( const char *why, float now )
{
	if( g_swarm.active )
		ALERT( at_console, "TFBOTZ swarm-end cycle=%d why=%s lasted=%.1fs\n", g_swarm.cycle, why, now - g_swarm.pickedAt );
	const int cycle = g_swarm.cycle;
	g_swarm = tf_bot_zombie_server::Swarm();
	g_swarm.cycle = cycle;
	g_nextPick = now + ( strcmp( why, "group-gone" ) ? 1.0f : 0.0f );		// P15cp.2 D2.1: the next pick is immediate when the group is gone
}

void PickTarget( float now )
{
	CBasePlayer *humans[32];
	GroupPos pos[32];
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < 32; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
			continue;
		humans[n] = p;
		pos[n] = { p->pev->origin.x, p->pev->origin.y, p->pev->origin.z };
		n++;
	}
	if( n == 0 )
		return;
	int grp[32];
	const int ng = MakeGroups( pos, n, grp );
	GroupSeen gs[32];
	Vector centre[32];
	for( int g = 0; g < ng && g < 32; g++ )
	{
		Vector c( 0, 0, 0 );
		int k = 0;
		for( int i = 0; i < n; i++ )
			if( grp[i] == g )
			{
				c = c + humans[i]->pev->origin;
				k++;
			}
		c = c * ( 1.0f / (float)k );
		centre[g] = c;
		float sum = 0.0f;
		for( int z = 1; z <= gpGlobals->maxClients; z++ )
		{
			CBasePlayer *p = PlayerAt( z );
			if( p && p->IsAlive() && tf_zombie_server::IsZombie( p ))
				sum += ( p->pev->origin - c ).Length() * 1.3f;		// the straight line stands for the path (no search budget for a choice)
		}
		gs[g] = { g, k, sum };
	}
	const int pick = PickSwarmTarget( gs, ng < 32 ? ng : 32 );
	if( pick < 0 )
		return;
	tf_bot_zombie_server::Swarm s;
	s.active = true;
	s.cycle = g_swarm.cycle + 1;
	s.centre = centre[pick];
	int nm = 0;
	for( int i = 0; i < n; i++ )
		if( grp[i] == pick && nm < 4 )
		{
			s.target[nm++] = humans[i]->entindex();
		}
	s.nTarget = nm;
	s.pickedAt = now;
	g_swarm = s;
	ALERT( at_console, "TFBOTZ swarm cycle=%d target-humans=%d group-pos=%.0f,%.0f,%.0f zombies=%d humans=%d\n", s.cycle, nm, s.centre.x, s.centre.y, s.centre.z, g_zombies, g_humans );
}

void SwarmTick( float now )
{
	if( g_swarm.active )
	{
		int alive = 0;
		for( int i = 0; i < g_swarm.nTarget; i++ )
		{
			CBasePlayer *p = PlayerAt( g_swarm.target[i] );
			if( p && p->IsAlive() && tf_zombie_server::IsHuman( p ))
				alive++;
		}
		if( alive == 0 )
		{
			EndCycle( "group-gone", now );
			return;
		}
		// every member out of every zombie's reach: the cycle ends (the next pick is a second later)
		int reachers = 0;
		for( int z = 1; z <= gpGlobals->maxClients && reachers == 0; z++ )
		{
			CBasePlayer *zp = PlayerAt( z );
			if( !zp || !zp->IsAlive() || !tf_zombie_server::IsZombie( zp ))
				continue;
			const int zn = tf_bot_nav::Available() ? tf_nav_world::NearestReachableNode( zp->pev->origin + Vector( 0, 0, zp->pev->mins.z ), tf_bot_nav::kMask, zp->edict()) : -1;
			const int zc = zn >= 0 ? tf_bot_nav::Component( zn ) : -1;
			for( int i = 0; i < g_swarm.nTarget; i++ )
			{
				CBasePlayer *p = PlayerAt( g_swarm.target[i] );
				if( p && p->IsAlive() && tf_zombie_server::IsHuman( p ) && tf_bot_zombie_server::HumanApproachable( g_swarm.target[i], zc ))
				{
					reachers++;
					break;
				}
			}
		}
		if( reachers == 0 )
		{
			EndCycle( "unreachable", now );
			return;
		}
		if( !g_swarm.tallied && now - g_swarm.pickedAt >= 1.0f )
		{
			// one second after the pick: how many bots rush the group and how close together they started
			g_swarm.tallied = true;
			int n = 0, zs = 0;
			float lo = 1e9f, hi = -1e9f;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *p = PlayerAt( i );
				if( !p || !p->IsAlive() || !tf_zombie_server::IsZombie( p ))
					continue;
				zs++;
				CTfBot *bot = tf_bot_manager::Find( i );
				if( !bot || bot->ZombieNow().state != ZombieState::Rush || !bot->ZombieNow().swarmRush )
					continue;
				n++;
				lo = fminf( lo, bot->ZombieNow().since );
				hi = fmaxf( hi, bot->ZombieNow().since );
			}
			ALERT( at_console, "TFBOTZ swarm-rush cycle=%d rushing=%d of-zombies=%d start-spread=%.2fs\n", g_swarm.cycle, n, zs, n ? hi - lo : 0.0f );
		}
		return;
	}
	if( now >= g_nextPick && g_zombies > 0 && g_humans > 0 )
		PickTarget( now );
}
}

namespace tf_bot_zombie_server
{
void TeamFrame( void )
{
	if( !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive())
	{
		if( g_swarm.active )
			g_swarm = Swarm();
		g_loggedSerial = -1;
		g_liveAt = -1.0f;
		g_statZombies = -1;
		return;
	}
	const float now = gpGlobals->time;
	if( g_liveAt < 0.0f )
		g_liveAt = now;
	if( now < g_nextTick )
		return;
	g_nextTick = now + kTick;
	Count();
	if( g_zombies != g_statZombies )
	{
		g_statZombies = g_zombies;
		ALERT( at_console, "TFBOTZ roundstat live-for=%.1f zombies=%d humans=%d living=%d serial=%d\n", now - g_liveAt, g_zombies, g_humans, g_living, RoundSerial());
	}
	const ZombiePhase before = g_phase;
	g_phase = g_forced >= 0 ? ( g_forced ? ZombiePhase::Swarm : ZombiePhase::Surprise ) : ZombiePhaseFor( g_zombies, g_living, g_phase );
	if( g_zombies > 0 && ( before != g_phase || g_loggedSerial != RoundSerial()))
	{
		g_loggedSerial = RoundSerial();
		ALERT( at_console, "TFBOTZ phase=%s zombies=%d living=%d humans=%d\n", ZombiePhaseName( g_phase ), g_zombies, g_living, g_humans );
	}
	if( g_phase == ZombiePhase::Swarm && g_zombies > 0 )
		SwarmTick( now );
	else if( g_swarm.active )
		EndCycle( "phase-surprise", now );
}

ZombiePhase TeamPhase( void ) { return g_phase; }
int ZombiesAlive( void ) { return g_zombies; }
int LivingPlayers( void ) { return g_living; }
const Swarm &SwarmNow( void ) { return g_swarm; }

bool ComponentReaches( int fromComp, int toComp )
{
	if( fromComp < 0 || toComp < 0 || fromComp == toComp || !tf_bot_nav::Available())
		return true;
	if( g_reachGen != tf_nav_world::Generation())
		ReachRebuild();
	const std::vector<char> &r = ReachFrom( fromComp );
	return toComp < (int)r.size() ? r[toComp] != 0 : true;
}

int ComponentOf( int ent ) { return ( ent > 0 && ent < 33 ) ? g_comp[ent] : -1; }

// P15cj: a zombie in part `fromComp` can walk to a node near the human (his own part or the part of any node within kApproachMaxU); an unknown part reaches everything
bool HumanApproachable( int ent, int fromComp )
{
	if( tf_bot_climb::Legacy())
		return ComponentReaches( fromComp, ComponentOf( ent ));
	if( ent <= 0 || ent >= 33 || g_approach[ent][0] < 0 )
		return true;
	for( int k = 0; k < 4 && g_approach[ent][k] >= 0; k++ )
		if( ComponentReaches( fromComp, g_approach[ent][k] ))
			return true;
	return false;
}

bool SeenByHumans( int node )
{
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	if( node < 0 || node >= gr.Count() || node >= tf_nav::kMaxNodes )
		return false;
	const float now = gpGlobals->time;
	SeenCache &c = g_seen[node];
	if( now - c.at < kSeenTtl && c.at > 0.0f )
		return c.seen;
	const Vector f = tf_nav_world::ToVector( gr.At( node ).floor ) + Vector( 0, 0, 36.0f );
	bool seen = false;
	for( int i = 1; i <= gpGlobals->maxClients && !seen; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p->IsAlive() && tf_zombie_server::IsHuman( p ) && HumanSees( p, f ))
			seen = true;
	}
	c.at = now;
	c.seen = seen;
	return seen;
}

void TeamLevelStart( void )
{
	g_phase = ZombiePhase::Surprise;
	g_zombies = g_living = g_humans = 0;
	g_loggedSerial = -1;
	g_forced = -1;
	g_nextTick = g_nextPick = 0.0f;
	g_liveAt = -1.0f;
	g_statZombies = -1;
	g_swarm = Swarm();
	memset( g_seen, 0, sizeof( g_seen ));
	for( int i = 0; i < 33; i++ )
		g_comp[i] = -1;
	g_reachGen = -1;
}

#ifdef TF_DEV_TESTS
void TestSetPhase( int forced ) { g_forced = forced; g_nextTick = 0.0f; }
#endif
}
