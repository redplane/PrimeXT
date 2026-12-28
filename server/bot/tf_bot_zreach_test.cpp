/*
tf_bot_zreach_test.cpp - Tactical Force P15cj: tf_test_zreach, the high-ground reach check of the zombie bots (test build only)
  tf_test_zreach dump                       one line per node of the loaded graph (position, flags, part) and per link: the waypoint or mesh graph as the bots see it
  tf_test_zreach run <file> [secs] [zombies] [ring]
                                            <file> (in the mod folder) holds one floor position per line: "x y z". For every spot the host (a human) is put on it, frozen and
                                            godded; the living zombie bots are put on graph nodes below it, 15 to 32 m away (ring = 1: any height), and the line says whether a
                                            zombie reached the human (within 56 u across and 64 u up) in [secs] (default 40)
  tf_test_zreach stop
Result lines: TFZREACH spot=<i> ... reached=<0|1> t=<s> best-flat=<m> best-dz=<m>, and a summary TFZREACH summary reached=<n> of=<m>.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "tf_zombie_server.h"
#include "tf_zombie_class.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_zombie.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_climb.h"
#include "npc/tf_npc_melee.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_climb_server.h"
#include <algorithm>
#include "filesystem_utils.h"
#include <vector>
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace
{
struct Spot { float x, y, z; };
std::vector<Spot> g_spots, g_starts;		// g_starts (optional, one per spot): where the zombies start, instead of the graph nodes below the spot
int g_idx = -1, g_reached = 0;
float g_startAt = 0.0f, g_limit = 40.0f, g_nextLog = 0.0f;
int g_nz = 4;
bool g_ring = false;
float g_bestFlat, g_bestDz, g_best3, g_lastNow = 0.0f, g_zfixAt = 0.0f;
bool g_open = false, g_shots = false, g_shotEnd = false;
float g_reachAt = -1.0f;
float g_hitFlat = -1.0f, g_hitDz = 0.0f, g_hitReach = 0.0f;

CBasePlayer *Host( void )
{
	CBaseEntity *e = UTIL_PlayerByIndex( 1 );
	return ( e && e->IsPlayer() && !tf_bot_manager::Find( 1 )) ? (CBasePlayer *)e : nullptr;
}

// P15cp.3 (D3.1): holder=bot puts a godded human BOT on the spot instead of the frozen host; it holds the place and shoots as in a match
bool g_holderBot = false;
int g_holderIdx = 0;
std::vector<float> g_times;		// the time to reach of every trial that reached
int g_trials = 0;
std::vector<int> g_cand;			// the start nodes of the spot; a zombie that cannot leave its start (an island of the file, a door) is moved to the next one
int g_candNext = 0;
Vector g_markPos[33];
float g_markAt[33];

CBasePlayer *Subject( void )
{
	if( !g_holderBot )
		return Host();
	CBaseEntity *e = UTIL_PlayerByIndex( g_holderIdx );
	return ( e && e->IsPlayer() && e->IsAlive() && tf_bot_manager::Find( g_holderIdx )) ? (CBasePlayer *)e : nullptr;
}

void Dump( void )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	ALERT( at_console, "ZRDUMP source=%d nodes=%d\n", (int)tf_nav_world::Source(), g.Count());
	for( int i = 0; i < g.Count(); i++ )
	{
		const tf_nav::Node &n = g.At( i );
		ALERT( at_console, "ZRN %d %.0f %.0f %.0f %u part=%d\n", i, n.floor.x, n.floor.y, n.floor.z, (unsigned)n.flags, tf_bot_nav::Component( i ));
		for( int s = 0; s < n.linkCount; s++ )
			ALERT( at_console, "ZRL %d %d %u %u\n", i, (int)n.links[s].to, (unsigned)n.links[s].flags, (unsigned)n.links[s].derived );
	}
	ALERT( at_console, "ZRDUMP end\n" );
}

void Load( const char *file, std::vector<Spot> &out )
{
	out.clear();
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( file, buf ) || buf.empty())
	{
		ALERT( at_console, "TFZREACH no file %s\n", file );
		return;
	}
	std::string s( (const char *)buf.data(), buf.size());
	const char *p = s.c_str();
	float x, y, z;
	int n;
	while( sscanf( p, "%f %f %f%n", &x, &y, &z, &n ) == 3 )
	{
		out.push_back( { x, y, z } );
		p += n;
	}
}

void Start( float now );
void Place( float now )
{
	CBasePlayer *h = Subject();
	const Spot &sp = g_spots[g_idx];
	const Vector floor( sp.x, sp.y, sp.z );
	UTIL_SetOrigin( h, floor + Vector( 0, 0, 37.0f ));
	h->pev->velocity = g_vecZero;
	if( g_holderBot )
	{
		h->pev->flags |= FL_GODMODE;		// shoots, is shot at, never dies: the trial does not end
		h->pev->health = h->pev->max_health > 0.0f ? h->pev->max_health : 100.0f;
		h->pev->v_angle.y = 0.0f;
		tf_bot_manager::Find( g_holderIdx )->TestZombieHoldHere( h );
	}
	else
	{
		h->pev->flags |= FL_FROZEN;
		h->pev->takedamage = DAMAGE_NO;
	}
	if( g_holderBot )
	{
		// every trial is fresh: no avoided link on any zombie bot, no learned climb close (a round or a map start in a match)
		for( int i = 2; i <= gpGlobals->maxClients; i++ )
			if( tf_bot_manager::Find( i ))
				tf_bot_manager::Find( i )->TestClearAvoids();
		tf_nav_climb::Reset();
	}
	{
		int forgot[8], forgotNodes = 0;
		tf_nav_world::ForgetNear( floor, 1.0e6f, forgot, 0, forgotNodes );		// every learned blocked link of the map: each spot is a fresh trial
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int hn0 = tf_nav_world::NearestReachableNode( floor, tf_bot_nav::kMask, h->edict());
	const int hcomp = hn0 >= 0 ? tf_bot_nav::Component( hn0 ) : -1;		// the zombies start in the human's own part of the graph (a start in an island nobody can leave is no trial)
	int zs[32], nz = 0;
	const bool fixedStart = g_idx < (int)g_starts.size();
	for( int pass = 0; pass < 2 && nz == 0 && !fixedStart; pass++ )
	{
		std::vector<int> c;
		for( int i = 0; i < g.Count(); i++ )
		{
			const Vector f = tf_nav_world::ToVector( g.At( i ).floor );
			const float flat = sqrtf(( f.x - floor.x ) * ( f.x - floor.x ) + ( f.y - floor.y ) * ( f.y - floor.y )) / 39.37f;
			if( flat < 15.0f || flat > 32.0f || tf_bot_nav::Component( i ) < 0 || ( hcomp >= 0 && tf_bot_nav::Component( i ) != hcomp ))
				continue;
			if( pass == 0 && !g_ring && f.z > floor.z - 30.0f )
				continue;
			c.push_back( i );
		}
		for( int k = 0; k < g_nz && !c.empty() && k < 32; k++ )
			zs[nz++] = c[( c.size() * k ) / g_nz];
		if( nz > 0 )
		{
			g_cand = c;
			g_candNext = g_nz;
		}
	}
	int placed = 0;
	for( int i = 2; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *e = UTIL_PlayerByIndex( i );
		if( !e || !e->IsPlayer() || !tf_bot_manager::Find( i ) || !e->IsAlive() || ( nz == 0 && !fixedStart ))
			continue;
		CBasePlayer *z = (CBasePlayer *)e;
		if( tf_zombie_server::IsHuman( z ))
			continue;
		if( fixedStart )
			UTIL_SetOrigin( z, Vector( g_starts[g_idx].x + 40.0f * ( placed % 4 ), g_starts[g_idx].y, g_starts[g_idx].z + 37.0f ));
		else
			UTIL_SetOrigin( z, tf_nav_world::ToVector( g.At( zs[placed % nz] ).floor ) + Vector( 0, 0, 37.0f ));
		z->pev->velocity = g_vecZero;
		placed++;
	}
	const int hn = tf_nav_world::NearestReachableNode( floor, tf_bot_nav::kMask, h->edict());
	float nf = -1, nd = 0;
	if( hn >= 0 )
	{
		const Vector f = tf_nav_world::ToVector( g.At( hn ).floor );
		nf = sqrtf(( f.x - floor.x ) * ( f.x - floor.x ) + ( f.y - floor.y ) * ( f.y - floor.y )) / 39.37f;
		nd = ( floor.z - f.z ) / 39.37f;
	}
	g_startAt = now;
	for( int i = 0; i < 33; i++ )
		g_markAt[i] = now;
	g_nextLog = now + 5.0f;
	g_bestFlat = 1e9f;
	g_best3 = 1e9f;
	g_bestDz = 0.0f;
	g_open = true;
	g_shotEnd = false;
	ALERT( at_console, "TFZREACH start spot=%d pos=(%.0f %.0f %.0f) zombies=%d nearest-node=%d part=%d node-flat=%.1fm node-dz=%.1fm\n", g_idx, sp.x, sp.y, sp.z, placed, hn, hn >= 0 ? tf_bot_nav::Component( hn ) : -1, nf, nd );
}

void Finish( bool reached, float now )
{
	ALERT( at_console, "TFZREACH spot=%d pos=(%.0f %.0f %.0f) reached=%d t=%.1f best-flat=%.1fm best-dz=%.1fm hit-flat=%.1fm hit-dz=%.1fm reach=%.0f\n", g_idx, g_spots[g_idx].x, g_spots[g_idx].y, g_spots[g_idx].z, reached ? 1 : 0, now - g_startAt, g_bestFlat / 39.37f, g_bestDz / 39.37f, reached ? g_hitFlat / 39.37f : -1.0f, reached ? g_hitDz / 39.37f : 0.0f, reached ? g_hitReach : -1.0f );
	g_open = false;
	g_trials++;
	if( reached )
	{
		g_reached++;
		g_times.push_back( now - g_startAt );
	}
}

void Run_f( void )
{
	if( CMD_ARGC() < 3 )
		return;
	int argc = CMD_ARGC();
	g_holderBot = false;
	if( argc > 3 && !strcmp( CMD_ARGV( argc - 1 ), "holder=bot" ))
	{
		g_holderBot = true;
		argc--;
		g_holderIdx = 0;
		for( int i = gpGlobals->maxClients; i >= 2 && !g_holderIdx; i-- )
		{
			CBaseEntity *e = UTIL_PlayerByIndex( i );
			if( e && e->IsPlayer() && e->IsAlive() && tf_bot_manager::Find( i ))
			{
				g_holderIdx = i;
				if( !tf_zombie_server::IsHuman( (CBasePlayer *)e ))
					tf_zombie_server::Humanize( (CBasePlayer *)e, "test" );		// the first zombies of the round may have infected him already
			}
		}
		if( !g_holderIdx )
		{
			ALERT( at_console, "TFZREACH holder=bot: no living human bot (add one more bot than zombies)\n" );
			return;
		}
	}
	Load( CMD_ARGV( 2 ), g_spots );
	g_starts.clear();
	if( argc > 6 )
		Load( CMD_ARGV( 6 ), g_starts );
	g_limit = argc > 3 ? (float)atof( CMD_ARGV( 3 )) : 40.0f;
	g_nz = argc > 4 ? atoi( CMD_ARGV( 4 )) : 4;
	g_ring = argc > 5 && atoi( CMD_ARGV( 5 )) != 0;
	g_reached = 0;
	g_trials = 0;
	g_times.clear();
	g_idx = g_spots.empty() ? -1 : -2;
	ALERT( at_console, "TFZREACH run spots=%d limit=%.0fs zombies=%d\n", (int)g_spots.size(), g_limit, g_nz );
}

void Cmd_f( void )
{
	const char *s = CMD_ARGV( 1 );
	if( !strcmp( s, "dump" )) Dump();
	else if( !strcmp( s, "run" )) Run_f();
	else if( !strcmp( s, "stop" )) g_idx = -1;
	else if( !strcmp( s, "shots" ) && CMD_ARGC() > 2 ) g_shots = atoi( CMD_ARGV( 2 )) != 0;
	else if( !strcmp( s, "p3legacy" ) && CMD_ARGC() > 2 ) { tf_bot_climb::SetP3Legacy( atoi( CMD_ARGV( 2 )) != 0 ); ALERT( at_console, "TFZREACH p3legacy=%d\n", atoi( CMD_ARGV( 2 )) != 0 ? 1 : 0 ); }
	else if( !strcmp( s, "legacy" ) && CMD_ARGC() > 2 ) { tf_bot_climb::SetLegacy( atoi( CMD_ARGV( 2 )) != 0 ); ALERT( at_console, "TFZREACH legacy=%d\n", atoi( CMD_ARGV( 2 )) != 0 ? 1 : 0 ); }
	else ALERT( at_console, "usage: tf_test_zreach dump|run <file> [secs] [zombies] [ring]|stop\n" );
}
}

void TF_Bot_ZReachFrame( float now )
{
	if( g_idx == -1 )
		return;
	if( g_holderBot )
	{
		// the holder was infected after a reach (his job is done): a human again for the next trial; the host stays the round's other living human
		CBaseEntity *he = UTIL_PlayerByIndex( g_holderIdx );
		if( he && he->IsPlayer() && he->IsAlive() && tf_zombie_server::IsZombie( (CBasePlayer *)he ) && tf_zombie_server::RoundLive())
			tf_zombie_server::Humanize( (CBasePlayer *)he, "test" );
	}
	CBasePlayer *h = Subject();
	const float dtFrame = g_lastNow > 0.0f ? now - g_lastNow : 0.0f;
	g_lastNow = now;
	if( !h || !h->IsAlive() || !tf_zombie_server::MatchOn() || !tf_zombie_server::RoundLive())
	{
		g_startAt += dtFrame;		// a round that ended or has not begun does not count against the spot
		return;
	}
	if( now >= g_zfixAt )
	{
		g_zfixAt = now + 1.0f;		// a new round made some bots humans again: every bot is a zombie (holder=bot: the host too, so the holder is the only human to go for)
		for( int i = g_holderBot ? 1 : 2; i <= gpGlobals->maxClients; i++ )
		{
			CBaseEntity *e = UTIL_PlayerByIndex( i );
			if( e && e->IsPlayer() && e->IsAlive() && ( tf_bot_manager::Find( i ) || ( g_holderBot && i == 1 )) && i != g_holderIdx && tf_zombie_server::IsHuman( (CBasePlayer *)e ))
				tf_zombie_server::Zombify( (CBasePlayer *)e, tf_zombie_class::ClassId::Classic, 2500, "test" );
		}
	}
	if( g_idx == -2 || now - g_startAt >= g_limit )
	{
		if( g_idx >= 0 && g_open )
			Finish( false, now );
		g_idx = g_idx == -2 ? 0 : g_idx + 1;
		if( g_idx >= (int)g_spots.size())
		{
			std::sort( g_times.begin(), g_times.end());
			const float med = g_times.empty() ? -1.0f : ( g_times.size() % 2 ? g_times[g_times.size() / 2] : 0.5f * ( g_times[g_times.size() / 2 - 1] + g_times[g_times.size() / 2] ));
			ALERT( at_console, "TFZREACH summary reached=%d of=%d median=%.1f holder=%d\n", g_reached, (int)g_spots.size(), med, g_holderBot ? 1 : 0 );
			g_idx = -1;
			return;
		}
		Place( now );
		return;
	}
	float flat = 1e9f, dzAt = 0.0f;
	for( int i = 2; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *e = UTIL_PlayerByIndex( i );
		if( !e || !e->IsPlayer() || !e->IsAlive() || !tf_bot_manager::Find( i ) || tf_zombie_server::IsHuman( (CBasePlayer *)e ))
			continue;
		const Vector d = e->pev->origin - h->pev->origin;
		const float f = sqrtf( d.x * d.x + d.y * d.y );
		if( d.Length() < g_best3 )
		{
			g_best3 = d.Length();
			g_bestFlat = f;
			g_bestDz = d.z;
		}
		if( f < flat )
		{
			flat = f;
			dzAt = d.z;
		}
	}
	bool melee = false;		// a zombie whose eye is within the knife's reach (48 u + 2) of the human's box: it can hit him
	for( int i = 2; i <= gpGlobals->maxClients && !melee; i++ )
	{
		CBaseEntity *e = UTIL_PlayerByIndex( i );
		if( !e || !e->IsPlayer() || !e->IsAlive() || !tf_bot_manager::Find( i ) || tf_zombie_server::IsHuman( (CBasePlayer *)e ))
			continue;
		const Vector eye = ((CBasePlayer *)e)->EyePosition();
		const float rd = tf_npc_melee::ReachDistance( tf_nav::MakeVec3( eye.x, eye.y, eye.z ), tf_nav::MakeVec3( h->pev->absmin.x, h->pev->absmin.y, h->pev->absmin.z ), tf_nav::MakeVec3( h->pev->absmax.x, h->pev->absmax.y, h->pev->absmax.z ));
		if( rd <= 50.0f )
		{
			melee = true;
			g_hitReach = rd;
			g_hitFlat = sqrtf(( e->pev->origin.x - h->pev->origin.x ) * ( e->pev->origin.x - h->pev->origin.x ) + ( e->pev->origin.y - h->pev->origin.y ) * ( e->pev->origin.y - h->pev->origin.y ));
			g_hitDz = e->pev->origin.z - h->pev->origin.z;
		}
	}
	if( g_shots )
	{
		// screenshot evidence: the host looks at the nearest zombie; a picture once the first zombie is within 8 m across, and one 1 s before the end of an unreached spot
		CBaseEntity *nz = nullptr;
		float nd = 1e9f;
		for( int i = 2; i <= gpGlobals->maxClients; i++ )
		{
			CBaseEntity *e = UTIL_PlayerByIndex( i );
			if( !e || !e->IsPlayer() || !e->IsAlive() || !tf_bot_manager::Find( i ) || tf_zombie_server::IsHuman( (CBasePlayer *)e ))
				continue;
			if(( e->pev->origin - h->pev->origin ).Length() < nd )
			{
				nd = ( e->pev->origin - h->pev->origin ).Length();
				nz = e;
			}
		}
		if( nz )
		{
			const Vector d = nz->pev->origin - h->EyePosition();
			const Vector a( -atan2f( d.z, sqrtf( d.x * d.x + d.y * d.y )) * 57.2958f, atan2f( d.y, d.x ) * 57.2958f, 0.0f );
			h->pev->v_angle = a;
			h->pev->angles = Vector( a.x / -3.0f, a.y, 0.0f );
			h->pev->fixangle = 1;
		}
		if( !g_shotEnd && ( melee || now - g_startAt >= g_limit - 1.0f ))
		{
			g_shotEnd = true;
			if( melee )
				g_reachAt = now;
			CLIENT_COMMAND( h->edict(), "screenshot\n" );
			ALERT( at_console, "TFZREACH shot spot=%d reached=%d t=%.1f\n", g_idx, melee ? 1 : 0, now - g_startAt );
		}
	}
	if( melee && ( !g_shots || now - g_reachAt >= 0.5f ))
	{
		g_reachAt = -1.0f;
		Finish( true, now );
		g_startAt = now - g_limit;		// the next frame starts the next spot
	}
	else if( !melee && now >= g_nextLog )
	{
		g_nextLog = now + ( g_holderBot ? 1.0f : 5.0f );
		if( g_holderBot )
		{
			char zp[200] = "";
			for( int i = 2; i <= gpGlobals->maxClients; i++ )
			{
				CBaseEntity *e = UTIL_PlayerByIndex( i );
				if( e && e->IsPlayer() && e->IsAlive() && tf_bot_manager::Find( i ) && i != g_holderIdx && strlen( zp ) < 150 )
					snprintf( zp + strlen( zp ), sizeof( zp ) - strlen( zp ), " %d:(%.0f %.0f %.0f v%.0f)", i, e->pev->origin.x, e->pev->origin.y, e->pev->origin.z, e->pev->velocity.Length2D());
			}
			// a zombie that has not moved 40 u in 6 s and is still far from the human is stuck at its start: the next start node of the spot (the trial must have its zombies)
			for( int i = 2; i <= gpGlobals->maxClients && g_holderBot; i++ )
			{
				CBaseEntity *e = UTIL_PlayerByIndex( i );
				if( !e || !e->IsPlayer() || !e->IsAlive() || !tf_bot_manager::Find( i ) || i == g_holderIdx || tf_zombie_server::IsHuman( (CBasePlayer *)e ))
					continue;
				if(( e->pev->origin - g_markPos[i] ).Length() >= 40.0f )
				{
					g_markPos[i] = e->pev->origin;
					g_markAt[i] = now;
				}
				else if( now - g_markAt[i] >= 6.0f && !g_cand.empty() && ( e->pev->origin - h->pev->origin ).Length2D() > 14.0f * 39.37f && now - g_startAt < g_limit - 8.0f )
				{
					const tf_nav::Graph &gg = tf_nav_world::Graph();
					const int node = g_cand[g_candNext++ % g_cand.size()];
					UTIL_SetOrigin( e, tf_nav_world::ToVector( gg.At( node ).floor ) + Vector( 0, 0, 37.0f ));
					e->pev->velocity = g_vecZero;
					g_markPos[i] = e->pev->origin;
					g_markAt[i] = now;
					ALERT( at_console, "TFZREACH restart zombie=%d node=%d (stuck at its start)\n", i, node );
				}
			}
			ALERT( at_console, "TFZREACH zpos t=%.0f holder=(%.0f %.0f %.0f)%s\n", now - g_startAt, h->pev->origin.x, h->pev->origin.y, h->pev->origin.z, zp );
		}
		ALERT( at_console, "TFZREACH poll spot=%d t=%.0f best-flat=%.1fm now-flat=%.1fm dz=%.1fm\n", g_idx, now - g_startAt, g_bestFlat / 39.37f, flat / 39.37f, dzAt / 39.37f );
	}
}

void TF_Bot_RegisterZReachTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_zreach", Cmd_f );
}
#endif // TF_DEV_TESTS
