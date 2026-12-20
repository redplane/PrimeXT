/*
tf_bot_navmesh_test.cpp - Tactical Force P15cb.4: tf_test_bot_navmesh, the live checks of the bots on the navigation mesh (test build only)
One command runs a short script on the live map, driven from tf_bot_manager::Frame:
  1. R1 / caches now: the source line, the bot caches (sites, VIP zones, parts) of the graph that is loaded
  2. wake-up: the graph is dropped, the bots go to Hold, a mesh is built (forced), every bot that was in Hold is out of it within 1.0 s
  3. building: the cache is spoiled and the level's navigation re-initialised with a background build: Building() is seen, then the new generation
  4. R1 end to end: the waypoint file is honoured again (a map that has one): the source is the waypoints, the node count is the file's, no bot goal is outside it
Prints TFTEST botnavmesh <check> pass|fail ... and TFTEST botnavmesh passed N failed M.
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
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_map.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_pwf.h"
#include "nav/tf_navmesh_world.h"
#include "filesystem_utils.h"
#include <vector>
#include <string.h>
#include <stdio.h>

namespace
{
int g_pass, g_fail, g_stage = 0;
float g_t = 0.0f;
std::vector<int> g_hold;
int g_genAt = 0;
bool g_sawBuilding = false;
int g_traceSlot = 0;
float g_traceUntil = 0.0f, g_traceNext = 0.0f;

void Result( bool ok, const char *name, const char *detail )
{
	if( ok ) g_pass++; else g_fail++;
	ALERT( at_console, "TFTEST botnavmesh %s %s %s\n", name, ok ? "pass" : "fail", detail );
}

int MapBombTargets( void )
{
	int n = 0;
	static const char *const kCls[] = { "func_bomb_target", "info_bomb_target" };
	for( const char *c : kCls )
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, c )) != nullptr; )
			n++;
	return n;
}

int MapVipZones( void )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "func_vip_safetyzone" )) != nullptr; )
		n++;
	return n;
}

void CachesCheck( const char *tag )
{
	char d[200], name[64];
	snprintf( name, sizeof( name ), "caches-%s", tag );
	const bool avail = tf_bot_nav::Available();
	int comp = -1;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	for( int i = 0; i < g.Count() && comp < 0; i++ )
		if( g.At( i ).flags & tf_nav::kNodeGoal )
			comp = tf_bot_nav::Component( i );
	if( comp < 0 && g.Count() > 0 )
		comp = tf_bot_nav::Component( 0 );
	const int bombs = MapBombTargets(), zones = MapVipZones();
	const int sites = tf_bot_map::SiteCount(), vip = tf_bot_map::VipZoneCount();
	// a map with bomb targets (de_) gets its sites; a map with escape zones (as_) its zones; other maps need neither
	const bool sitesOk = bombs == 0 || sites > 0, vipOk = zones == 0 || vip > 0;
	snprintf( d, sizeof( d ), "available=%d part=%d sites=%d of %d bomb targets, vip zones=%d of %d", avail ? 1 : 0, comp, sites, bombs, vip, zones );
	Result( avail && comp >= 0 && sitesOk && vipOk, name, d );
}

int HoldCount( std::vector<int> *ids )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( i );
		if( b && b->InHold())
		{
			n++;
			if( ids ) ids->push_back( i );
		}
	}
	return n;
}

void Finish( void )
{
	ALERT( at_console, "TFTEST botnavmesh passed %d failed %d\n", g_pass, g_fail );
	g_stage = 0;
}

// tf_test_bot_trace [vip|<slot>] [seconds]: one line per 2 s with the position, task and goal of that bot (the VIP by default)
void Trace_f( void )
{
	const char *a = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "vip";
	g_traceSlot = !strcmp( a, "vip" ) ? 0 : atoi( a );
	g_traceUntil = gpGlobals->time + ( CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 120.0f );
	g_traceNext = 0.0f;
}

// tf_test_bot_cam [slot]: the listen-server host flies to 140 u behind and 90 u above a living bot (the first one, or the slot) and looks at it (screenshot evidence)
void Cam_f( void )
{
	edict_t *he = INDEXENT( 1 );
	CBaseEntity *host = ( !FNullEnt( he ) && ( he->v.flags & FL_CLIENT )) ? CBaseEntity::Instance( he ) : nullptr;
	if( !host )
		return;
	const int want = CMD_ARGC() > 1 ? atoi( CMD_ARGV( 1 )) : 0;
	for( int i = 2; i <= gpGlobals->maxClients; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( i );
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !b || !p || !p->IsAlive() || ( want > 0 && i != want ))
			continue;
		const Vector at = p->pev->origin + Vector( -140.0f, 0.0f, 90.0f );
		UTIL_SetOrigin( host, at );
		host->pev->velocity = g_vecZero;
		host->pev->movetype = MOVETYPE_NOCLIP;
		host->pev->takedamage = DAMAGE_NO;
		host->pev->angles = Vector( 25.0f, 0.0f, 0.0f );
		host->pev->v_angle = host->pev->angles;
		host->pev->fixangle = 1;
		ALERT( at_console, "TFTEST bottrace cam slot=%d at=(%.0f %.0f %.0f)\n", i, at.x, at.y, at.z );
		return;
	}
}

void Cmd_f( void )
{
	g_pass = g_fail = 0;
	g_hold.clear();
	if( tf_bot_manager::Count() == 0 )
		ALERT( at_console, "TFTEST botnavmesh note: no bots are in the game (the wake-up check needs some)\n" );
	char d[160];
	snprintf( d, sizeof( d ), "source=%s generation=%d bots=%d", tf_nav_source::Name( tf_nav_world::Source()), tf_nav_world::Generation(), tf_bot_manager::Count());
	ALERT( at_console, "TFTEST botnavmesh start %s\n", d );
	CachesCheck( "start" );
	tf_nav_world::LevelShutdown();		// the graph is gone: bots without a graph hold
	g_t = gpGlobals->time;
	g_stage = 1;
}
}

void TF_Bot_NavMeshTestFrame( float now )
{
	if( g_traceUntil > now && now >= g_traceNext )
	{
		g_traceNext = now + 2.0f;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( i );
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !b || !p || !p->IsAlive() || ( g_traceSlot == 0 ? !b->IsVipBot() : i != g_traceSlot ))
				continue;
			ALERT( at_console, "TFTEST bottrace slot=%d t=%.1f pos=(%.0f %.0f %.0f) task=%s goal=%d vip=%d hold=%d\n", i, now, p->pev->origin.x, p->pev->origin.y, p->pev->origin.z,
				b->TaskName(), b->GoalNode(), b->IsVipBot() ? 1 : 0, b->InHold() ? 1 : 0 );
		}
	}
	if( g_stage == 0 )
		return;
	char d[200];
	if( g_stage == 1 && now >= g_t + 1.0f )
	{
		g_hold.clear();
		HoldCount( &g_hold );
		snprintf( d, sizeof( d ), "%d bots in Hold with no graph", (int)g_hold.size());
		if( g_hold.empty())
			ALERT( at_console, "TFTEST botnavmesh hold-without-graph skip no bot was in the roam state (they were in a task); use a roaming mode (tf_mode tdm)\n" );
		else
			Result( true, "hold-without-graph", d );
		tf_nav_world::RebuildNow();			// a forced build, synchronous: Generation() rises now
		g_genAt = tf_nav_world::Generation();
		g_t = now;
		g_stage = 2;
	}
	else if( g_stage == 2 && now >= g_t + 1.0f )
	{
		int still = 0;
		for( int i : g_hold )
		{
			CTfBot *b = tf_bot_manager::Find( i );
			if( b && b->InHold()) still++;
		}
		snprintf( d, sizeof( d ), "%d of %d bots still in Hold 1.0 s after generation %d (manager saw %d)", still, (int)g_hold.size(), g_genAt, tf_bot_manager::NavGeneration());
		Result( still == 0 && tf_bot_manager::NavGeneration() == g_genAt, "wake-up", d );
		CachesCheck( "after-build" );
		// building: spoil the cache so the next level init generates, in the background at once
		tf_navmesh_world::SpoilCache( STRING( gpGlobals->mapname ), "checksum" );
		CVAR_SET_FLOAT( "tf_dev_navmesh_load_ms", 0.0f );
		g_sawBuilding = false;
		tf_nav_world::LevelInit();
		g_sawBuilding = tf_nav_world::Building();
		g_genAt = tf_nav_world::Generation();
		g_t = now;
		g_stage = 3;
	}
	else if( g_stage == 3 )
	{
		if( tf_nav_world::Building())
			g_sawBuilding = true;
		else if( tf_nav_world::Loaded() && tf_bot_manager::NavGeneration() == tf_nav_world::Generation())
		{
			snprintf( d, sizeof( d ), "Building() seen=%d, generation %d -> %d, manager at %d", g_sawBuilding ? 1 : 0, g_genAt, tf_nav_world::Generation(), tf_bot_manager::NavGeneration());
			Result( g_sawBuilding && tf_nav_world::Generation() > g_genAt, "building-state", d );
			CVAR_SET_FLOAT( "tf_dev_navmesh_load_ms", 2000.0f );
			CVAR_SET_FLOAT( "tf_dev_navmesh_ignore_pwf", 0.0f );
			tf_nav_world::LevelInit();		// R1: waypoints win again when the map has a file
			g_t = now;
			g_stage = 4;
		}
		else if( now >= g_t + 8.0f )
		{
			Result( false, "building-state", "the build did not finish in 8 s" );
			g_stage = 4;
			g_t = now;
		}
	}
	else if( g_stage == 4 && now >= g_t + 1.0f )
	{
		const char *map = STRING( gpGlobals->mapname );
		char path[128];
		snprintf( path, sizeof( path ), "maps/%s.pwf", map );
		std::vector<uint8_t> buf;
		int fileNodes = -1;
		if( fs::LoadFileToBuffer( path, buf ) && !buf.empty())
		{
			tf_nav::Graph g;
			if( tf_nav_pwf::Parse( buf.data(), buf.size(), map, g, nullptr ) == tf_nav_pwf::LoadError::None )
				fileNodes = g.Count();
		}
		if( fileNodes < 0 )
			ALERT( at_console, "TFTEST botnavmesh r1-end-to-end skip (no valid waypoint file for %s)\n", map );
		else
		{
			const tf_nav::Graph &g = tf_nav_world::Graph();
			int outside = 0;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
				if( CTfBot *b = tf_bot_manager::Find( i ))
					if( b->GoalNode() >= g.Count()) outside++;
			snprintf( d, sizeof( d ), "source=%s nodes=%d file=%d bot goals outside the graph=%d manager generation %d of %d", tf_nav_source::Name( tf_nav_world::Source()), g.Count(), fileNodes, outside,
				tf_bot_manager::NavGeneration(), tf_nav_world::Generation());
			Result( tf_nav_world::Source() == tf_nav_source::Source::Waypoints && g.Count() == fileNodes && outside == 0 && tf_bot_manager::NavGeneration() == tf_nav_world::Generation(), "r1-end-to-end", d );
		}
		Finish();
	}
}

void TF_Bot_RegisterNavMeshTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_navmesh", Cmd_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_trace", Trace_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_cam", Cam_f );
}
#endif
