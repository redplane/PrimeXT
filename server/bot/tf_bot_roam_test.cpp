/*
tf_bot_roam_test.cpp - Tactical Force P15bc.2: the evidence tracker of the roaming bots (test build only)
tf_test_botroam <stage>, every result a line "TFBOTROAMTEST stage=<s> ... ok|FAIL". A tracker sampled once per second over every living bot (no scripted placement).
  start             clear the counters
  stop [name]       print stage=summary (cells, contacts, kills per minute, Server hunts and follows, spread, stuck, ping-pong); with a name the summary is saved to
                    <gamedir>/tf_test/botroam_<name>.txt
  check <name>      compare the last summary with the saved baseline: ok / FAIL per criterion of the design (5.4) with both values
  snap              every bot's slot, team, task, roam state, destination and its distance to the nearest teammate's destination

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
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_roam.h"
#include "bot/tf_bot_roam_run.h"
#include "nav/tf_nav_world.h"
#include <direct.h>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

using namespace tf_bot;

namespace
{
struct PerBot
{
	std::set<long long> cells;
	float lastFight = -1000.0f, anchorT = 0.0f;
	Vector anchor;
	bool anchored = false;
	std::vector<Vector> goals;		// the floors of the last roam destinations
	bool wasAlive = false;
};

struct Stats
{
	double botSeconds = 0.0;
	std::set<long long> cells;
	long lifeCells = 0;
	std::map<long long, int> contactCells;
	int contacts = 0, contactOnPath = 0;
	int serverHunts = 0, serverFollows = 0, huntsBySrc[8] = {};
	int picks = 0, spreadPicks = 0, spreadChecked = 0, spreadOk = 0, passHist[7] = {};
	int stuck = 0, pingPong = 0, pingChecked = 0, abandons = 0;
	int deaths = 0, ticks = 0;		// deaths: the positive steps of every player's m_iDeaths (a match restart resets them); ticks: samples taken (1 s of game time each)
	float t0 = 0.0f;
} s;

PerBot pb[33];
int g_lastDeaths[33] = {};
bool g_on = false;
float g_next = 0.0f;
std::vector<Vector> g_path;
bool g_haveSummary = false;
std::map<std::string, double> g_sum;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[700];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTROAMTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

const char *GameDir( void )
{
	static char gd[260];
	GET_GAME_DIR( gd );
	return gd;
}

CBasePlayer *Pl( int i ) { return (CBasePlayer *)UTIL_PlayerByIndex( i ); }

long long Cell( const Vector &o, float size, float band )
{
	const long long x = (long long)floorf( o.x / size ) + 100, y = (long long)floorf( o.y / size ) + 100, z = (long long)floorf( o.z / band ) + 100;
	return ( x * 1000 + y ) * 1000 + z;
}

void SampleDeaths( bool reset )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = Pl( i );
		const int d = ( p && p->IsPlayer()) ? p->m_iDeaths : 0;
		if( !reset && d > g_lastDeaths[i] )
			s.deaths += d - g_lastDeaths[i];
		g_lastDeaths[i] = d;
	}
}

bool Centroid( const char *cls, Vector &out )
{
	int n = 0;
	Vector sum( 0, 0, 0 );
	for( CBaseEntity *e = UTIL_FindEntityByClassname( nullptr, cls ); e; e = UTIL_FindEntityByClassname( e, cls ))
	{
		sum = sum + e->pev->origin;
		n++;
	}
	if( !n )
		return false;
	out = sum * ( 1.0f / n );
	return true;
}

void BuildPath( void )
{
	g_path.clear();
	Vector a, b;
	if( !tf_bot_nav::Available() || !Centroid( "info_player_deathmatch", a ) || !Centroid( "info_player_start", b ))
		return;
	const int na = tf_nav_world::NearestReachableNode( a, tf_bot_nav::kMask, nullptr ), nb = tf_nav_world::NearestReachableNode( b, tf_bot_nav::kMask, nullptr );
	if( na < 0 || nb < 0 )
		return;
	tf_nav::Path *path = new tf_nav::Path();
	if( tf_nav_world::FindPath( na, nb, tf_bot_nav::kMask, nullptr, gpGlobals->time, *path ) == tf_nav::SearchResult::Found )
		for( int i = 0; i < path->count; i++ )
			g_path.push_back( tf_nav_world::ToVector( tf_nav_world::Graph().At( path->nodes[i] ).floor ));
	delete path;
}

void EndLife( int i )
{
	s.lifeCells += (long)pb[i].cells.size();
	pb[i].cells.clear();
	pb[i].anchored = false;
}

void Start( void )
{
	s = Stats();
	for( int i = 0; i < 33; i++ ) { pb[i] = PerBot(); }
	SampleDeaths( true );
	s.t0 = gpGlobals->time;
	g_next = gpGlobals->time;
	g_on = true;
	BuildPath();
	Line( "start", true, "path-nodes=%d", (int)g_path.size());
}

void Put( const char *k, double v ) { g_sum[k] = v; }

void Stop( const char *name )
{
	g_on = false;
	for( int i = 1; i < 33; i++ ) EndLife( i );
	SampleDeaths( false );
	const double minutes = s.ticks / 60.0, botMin = s.botSeconds / 60.0;
	int top3 = 0;
	{
		std::vector<int> v;
		for( auto &kv : s.contactCells ) v.push_back( kv.second );
		for( int k = 0; k < 3; k++ )
		{
			int bi = -1;
			for( size_t j = 0; j < v.size(); j++ ) if( bi < 0 || v[j] > v[bi] ) bi = (int)j;
			if( bi >= 0 ) { top3 += v[bi]; v.erase( v.begin() + bi ); }
		}
	}
	ITfGameMode *mode = tf_mode::Active();
	const bool teams = mode && mode->HasTeams();
	g_sum.clear();
	Put( "minutes", minutes ); Put( "bot-minutes", botMin );
	Put( "cells", (double)s.cells.size()); Put( "cells-per-bot-min", botMin > 0 ? s.lifeCells / botMin : 0 );
	Put( "contacts", s.contacts ); Put( "contact-cells", (double)s.contactCells.size());
	Put( "contact-top3", s.contacts ? 100.0 * top3 / s.contacts : 0 );
	Put( "contact-on-path", teams && s.contacts && !g_path.empty() ? 100.0 * s.contactOnPath / s.contacts : -1 );
	const int deaths = s.deaths;
	Put( "deaths", deaths ); Put( "kpm", minutes > 0 ? deaths / minutes : 0 );
	Put( "server-hunts", s.serverHunts ); Put( "server-follows", s.serverFollows );
	Put( "picks", s.picks ); Put( "spread-picks", s.spreadPicks );
	Put( "spread-ok", s.spreadChecked ? 100.0 * s.spreadOk / s.spreadChecked : -1 );
	Put( "abandons", s.abandons ); Put( "stuck", s.stuck ); Put( "stuck-per-100", botMin > 0 ? 100.0 * s.stuck / botMin : 0 );
	Put( "ping-pong", s.pingPong ); Put( "ping-pong-pct", s.pingChecked ? 100.0 * s.pingPong / s.pingChecked : 0 );
	g_haveSummary = true;
	char hs[160], ph[160];
	snprintf( hs, sizeof( hs ), "seen=%d lastseen=%d radar=%d heard=%d hit=%d bomb=%d team=%d server=%d", s.huntsBySrc[0], s.huntsBySrc[1], s.huntsBySrc[2], s.huntsBySrc[3], s.huntsBySrc[4], s.huntsBySrc[5], s.huntsBySrc[6], s.huntsBySrc[7] );
	snprintf( ph, sizeof( ph ), "%d,%d,%d,%d,%d,%d", s.passHist[1], s.passHist[2], s.passHist[3], s.passHist[4], s.passHist[5], s.passHist[6] );
	char line[900];
	std::string all;
	for( auto &kv : g_sum )
	{
		snprintf( line, sizeof( line ), "%s=%.2f ", kv.first.c_str(), kv.second );
		all += line;
	}
	Line( "summary", true, "%s hunts-by-src[%s] pass-hist[%s]", all.c_str(), hs, ph );
	if( name && name[0] )
	{
		char dir[260], path[300];
		snprintf( dir, sizeof( dir ), "%s/tf_test", GameDir());
		_mkdir( dir );
		snprintf( path, sizeof( path ), "%s/botroam_%s.txt", dir, name );
		if( FILE *f = fopen( path, "w" ))
		{
			for( auto &kv : g_sum ) fprintf( f, "%s %.4f\n", kv.first.c_str(), kv.second );
			fclose( f );
			Line( "saved", true, "file=%s", path );
		}
		else
			Line( "saved", false, "file=%s", path );
	}
}

void Check( const char *name, bool ffa )
{
	char path[300];
	snprintf( path, sizeof( path ), "%s/tf_test/botroam_%s.txt", GameDir(), name );
	std::map<std::string, double> b;
	if( FILE *f = fopen( path, "r" ))
	{
		char k[80];
		double v;
		while( fscanf( f, "%79s %lf", k, &v ) == 2 ) b[k] = v;
		fclose( f );
	}
	else
	{
		Line( "check", false, "no baseline %s", path );
		return;
	}
	if( !g_haveSummary ) { Line( "check", false, "no summary (run stop first)" ); return; }
	auto &r = g_sum;
	Line( "server-hunts", r["server-hunts"] == 0 && r["server-follows"] == 0, "roam=%.0f/%.0f baseline=%.0f/%.0f", r["server-hunts"], r["server-follows"], b["server-hunts"], b["server-follows"] );
	Line( "cells", r["cells-per-bot-min"] >= 1.3 * b["cells-per-bot-min"] && r["cells"] >= 1.15 * b["cells"], "cells-per-bot-min %.2f vs %.2f, cells %.0f vs %.0f", r["cells-per-bot-min"], b["cells-per-bot-min"], r["cells"], b["cells"] );
	bool pathOk = ffa || ( r["contact-on-path"] <= b["contact-on-path"] - 10.0 || r["contact-on-path"] < 25.0 );
	Line( "contacts", r["contact-cells"] >= 1.3 * b["contact-cells"] && pathOk, "contact-cells %.0f vs %.0f, on-path %.1f vs %.1f", r["contact-cells"], b["contact-cells"], r["contact-on-path"], b["contact-on-path"] );
	Line( "kpm", r["kpm"] >= 0.5 * b["kpm"], "%.2f vs %.2f", r["kpm"], b["kpm"] );
	Line( "spread-ok", r["spread-ok"] >= 70.0, "%.1f%%", r["spread-ok"] );
	Line( "stuck", r["stuck-per-100"] <= b["stuck-per-100"] + 1.0, "%.2f vs %.2f per 100 bot-min", r["stuck-per-100"], b["stuck-per-100"] );
	Line( "ping-pong", r["ping-pong-pct"] <= 5.0, "%.1f%%", r["ping-pong-pct"] );
}

void Snap( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = Pl( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !b || !p->IsAlive()) continue;
		Vec3 taken[32];
		const int n = tf_bot_roam_server::TakenFor( p, taken, 32 );
		float nearest = 1e9f;
		const int g = b->RoamGoal();
		if( g >= 0 )
			for( int k = 0; k < n; k++ )
			{
				const float d = tf_nav::Dist3( tf_nav_world::Graph().At( g ).floor, taken[k] );
				if( d < nearest ) nearest = d;
			}
		Line( "snap", true, "slot=%d team=%d task=%s goal=%d walking=%d nearest-teammate-goal=%.0f pos=%.0f,%.0f,%.0f", i, (int)p->m_tfTeam, b->TaskName(), g, b->RoamWalking() ? 1 : 0, nearest, p->pev->origin.x, p->pev->origin.y, p->pev->origin.z );
	}
}

void Cmd_f( void )
{
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	if( !strcmp( stage, "start" )) Start();
	else if( !strcmp( stage, "stop" )) Stop( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "" );
	else if( !strcmp( stage, "check" )) Check( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "", CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "ffa" ));
	else if( !strcmp( stage, "snap" )) Snap();
	else ALERT( at_console, "tf_test_botroam: start | stop [name] | check <name> [ffa] | snap\n" );
}
}

void TF_Bot_RoamNotePick( int slot, int goal, bool spread, int pass, float nearestTaken, int nTaken )
{
	if( !g_on || slot < 1 || slot > 32 )
		return;
	s.picks++;
	if( spread ) { s.spreadPicks++; if( pass >= 0 && pass <= 6 ) s.passHist[pass]++; }
	if( nTaken > 0 )
	{
		s.spreadChecked++;
		if( nearestTaken >= kRoamSpreadDist ) s.spreadOk++;
	}
	if( !tf_nav_world::Graph().Valid( goal ))
		return;
	const Vector fl = tf_nav_world::ToVector( tf_nav_world::Graph().At( goal ).floor );
	auto &g = pb[slot].goals;
	if( g.size() >= 2 )
	{
		s.pingChecked++;
		if(( fl - g[g.size() - 2] ).Length() < 256.0f )
			s.pingPong++;
	}
	g.push_back( fl );
	if( g.size() > 3 ) g.erase( g.begin());
}

void TF_Bot_RoamNoteHunt( int slot, int src )
{
	if( !g_on ) return;
	if( src >= 0 && src < 8 ) s.huntsBySrc[src]++;
	if( src == (int)KnowSource::Server ) s.serverHunts++;
}

void TF_Bot_RoamNoteAbandon( void )
{
	if( g_on ) s.abandons++;
}

void TF_Bot_RoamNoteFollow( void )
{
	if( g_on ) s.serverFollows++;
}

void TF_Bot_RoamNoteFight( int slot, float x, float y, float z )
{
	if( !g_on || slot < 1 || slot > 32 )
		return;
	const float now = gpGlobals->time;
	const bool fresh = now - pb[slot].lastFight >= 5.0f;
	pb[slot].lastFight = now;
	// lastFight is also refreshed by the FightStep samples below (tracker), so a contact is a fight after a 5 s quiet spell
	if( !fresh )
		return;
	const Vector o( x, y, z );
	s.contacts++;
	s.contactCells[Cell( o, 512.0f, 100000.0f )]++;
	for( const Vector &n : g_path )
		if(( n - o ).Length() < 384.0f ) { s.contactOnPath++; break; }
}

void TF_Bot_RoamTestFrame( float now )
{
	if( !g_on )
		return;
	if( now < g_next - 2.0f ) g_next = now;		// the time went back (a match restart)
	if( now < g_next )
		return;
	g_next = now + 1.0f;
	s.ticks++;
	SampleDeaths( false );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = Pl( i );
		CTfBot *b = tf_bot_manager::Find( i );
		if( !p || !b )
			continue;
		const bool alive = p->IsAlive();
		if( !alive )
		{
			if( pb[i].wasAlive ) EndLife( i );
			pb[i].wasAlive = false;
			continue;
		}
		pb[i].wasAlive = true;
		s.botSeconds += 1.0;
		const long long c = Cell( p->pev->origin, 256.0f, 128.0f );
		pb[i].cells.insert( c );
		s.cells.insert( c );
		if( b->TaskName() && !strcmp( b->TaskName(), "fight" ))
			pb[i].lastFight = now;
		if( b->RoamWalking())
		{
			if( !pb[i].anchored ) { pb[i].anchored = true; pb[i].anchor = p->pev->origin; pb[i].anchorT = now; }
			else if(( p->pev->origin - pb[i].anchor ).Length() >= 64.0f ) { pb[i].anchor = p->pev->origin; pb[i].anchorT = now; }
			else if( now - pb[i].anchorT >= 15.0f ) { s.stuck++; ALERT( at_console, "TFBOT roamstuck slot=%d goal=%d pos=%.0f,%.0f,%.0f\n", i, b->RoamGoal(), p->pev->origin.x, p->pev->origin.y, p->pev->origin.z ); pb[i].anchor = p->pev->origin; pb[i].anchorT = now; }
		}
		else
			pb[i].anchored = false;
	}
}

void TF_Bot_RegisterRoamTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botroam", Cmd_f );
}
#endif // TF_DEV_TESTS
