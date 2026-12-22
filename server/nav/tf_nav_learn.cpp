/*
tf_nav_learn.cpp - Tactical Force P15cb.5: the server side of runtime learning (see tf_nav_learn.h)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "game.h"
#include "tf_build.h"
#include "filesystem_utils.h"
#include "weapons.h"
#include "nav/tf_nav_learn.h"
#include "nav/tf_nav_world.h"
#include <algorithm>
#include <string.h>
#include <stdio.h>
#include <unordered_map>
#include <vector>
#include <math.h>

using namespace tf_nav_danger;
using tf_nav::Vec3;
#ifdef TF_DEV_TESTS
void TF_NavLearn_RegisterTests( void );
#endif

// The test build registers these; in the real game they stay unregistered and are never read
cvar_t tf_dev_learn = { "tf_dev_learn", "1", FCVAR_SERVER };					// 0 off (nothing recorded, no cost), 1 on, 2 record only (the experiment's control)
cvar_t tf_dev_learn_halflife = { "tf_dev_learn_halflife", "0", FCVAR_SERVER };	// seconds of play for the heat to halve; 0 = the default (one hour)
cvar_t tf_dev_learn_show = { "tf_dev_learn_show", "0", FCVAR_SERVER };			// 1 draws the node heat around the host

namespace
{
constexpr float kAutosaveSeconds = 60.0f;
constexpr float kRefreshDirty = 1.0f, kRefreshIdle = 30.0f;
constexpr int kSets = kTeams + 1;			// the three teams and "every team"

Store g_store;
char g_map[64];
Store::Key g_key;
bool g_keyValid = false;
float g_lastTime = 0.0f, g_lastSave = 0.0f, g_lastRefresh = -1000.0f;
uint32_t g_savedEvents = 0;
int g_hurts = 0, g_deaths = 0;

// node heat per set, valid for the graph generation g_gen
int g_gen = -1, g_n = 0;
uint32_t g_rev = 0xffffffffu;
std::vector<float> g_risk[kSets];
std::unordered_map<CellKey, std::vector<int>, CellKeyHash> g_bins;
std::vector<Store::Entry> g_snap;
struct Hot { CellKey key; float risk[kTeams]; };
std::vector<Hot> g_hot;				// the hottest cells, for the camp favour

Params MakeParams( void )
{
	Params p;
	const float hl = tf_build::kTestBuild ? tf_dev_learn_halflife.value : 0.0f;
	if( hl > 0.0f ) p.halfLife = hl;
	return p;
}

bool KeyFor( const char *map )
{
	g_keyValid = false;
	char path[128];
	snprintf( path, sizeof( path ), "maps/%s.bsp", map );
	std::vector<uint8_t> bsp;
	if( !fs::LoadFileToBuffer( path, bsp ) || bsp.empty())
		return false;
	memset( &g_key, 0, sizeof( g_key ));
	strncpy( g_key.mapName, map, sizeof( g_key.mapName ) - 1 );
	g_key.bspSize = (int32_t)bsp.size();
	g_key.bspHash = Store::Fnv1a64( bsp.data(), bsp.size());
	g_keyValid = true;
	return true;
}

void Path( char *out, int size ) { snprintf( out, size, "maps/%s.tfdanger", g_map ); }

Vec3 FeetOf( CBaseEntity *e )
{
	return tf_nav::MakeVec3( e->pev->origin.x, e->pev->origin.y, e->pev->absmin.z );
}

int TeamOf( CBaseEntity *e )
{
	if( e && e->IsPlayer())
		return (int)( (CBasePlayer *)e )->m_tfTeam;
	return 0;
}

void Rebin( void )
{
	g_bins.clear();
	const tf_nav::Graph &g = tf_nav_world::Graph();
	g_n = g.Count();
	for( int i = 0; i < g_n; i++ )
		g_bins[KeyOf( g.At( i ).floor )].push_back( i );
	g_gen = tf_nav_world::Generation();
	g_rev = 0xffffffffu;
}

void Refresh( bool force )
{
	if( !tf_nav_world::Loaded())
		return;
	if( tf_nav_world::Generation() != g_gen )
		Rebin();
	const float now = gpGlobals->time;
	const bool dirty = g_store.Revision() != g_rev;
	if( !force && now - g_lastRefresh < ( dirty ? kRefreshDirty : kRefreshIdle ))
		return;
	if( !force && !dirty && g_lastRefresh > -999.0f && now - g_lastRefresh < kRefreshIdle )
		return;
	g_lastRefresh = now;
	g_rev = g_store.Revision();
	for( int s = 0; s < kSets; s++ )
		g_risk[s].assign( (size_t)g_n, 0.0f );
	g_store.Snapshot( g_snap );
	const float nb = g_store.GetParams().neighbour;
	g_hot.clear();
	for( const Store::Entry &e : g_snap )
	{
		float any = 0.0f;
		for( int t = 0; t < kTeams; t++ ) any = std::max( any, e.cell.risk[t] );
		if( any >= 0.3f )
		{
			Hot h;
			h.key = e.key;
			for( int t = 0; t < kTeams; t++ ) h.risk[t] = e.cell.risk[t];
			g_hot.push_back( h );
		}
		if( any <= 0.0f )
			continue;
		for( int dy = -1; dy <= 1; dy++ )
			for( int dx = -1; dx <= 1; dx++ )
			{
				CellKey k = e.key;
				k.x = (int16_t)( k.x + dx );
				k.y = (int16_t)( k.y + dy );
				const auto it = g_bins.find( k );
				if( it == g_bins.end())
					continue;
				const float w = ( dx || dy ) ? nb : 1.0f;
				for( int node : it->second )
					for( int t = 0; t < kTeams; t++ )
					{
						g_risk[t][node] += e.cell.risk[t] * w;
						g_risk[kTeams][node] += e.cell.risk[t] * w;
					}
			}
	}
	std::sort( g_hot.begin(), g_hot.end(), []( const Hot &a, const Hot &b ) {
		return std::max( a.risk[0], std::max( a.risk[1], a.risk[2] )) > std::max( b.risk[0], std::max( b.risk[1], b.risk[2] )); } );
	if( g_hot.size() > 32 )
		g_hot.resize( 32 );
}
}

bool tf_nav_learn::Enabled( void ) { return !tf_build::kTestBuild || tf_dev_learn.value != 0.0f; }
#ifdef TF_DEV_TESTS
namespace { int g_costOverride = 1; }
void tf_nav_learn::SetCostOverride( int v ) { g_costOverride = v; }
bool tf_nav_learn::CostEnabled( void ) { return g_costOverride != 0 && tf_dev_learn.value == 1.0f; }
#else
bool tf_nav_learn::CostEnabled( void ) { return true; }
#endif
const Store &tf_nav_learn::Data( void ) { return g_store; }

void tf_nav_learn::LevelInit( const char *map )
{
	strncpy( g_map, map ? map : "", sizeof( g_map ) - 1 );
	g_map[sizeof( g_map ) - 1] = 0;
	g_store.Clear();
	g_store.SetParams( MakeParams());
	g_gen = -1;
	g_n = 0;
	g_hot.clear();
	g_lastTime = gpGlobals->time;
	g_lastSave = gpGlobals->time;
	g_lastRefresh = -1000.0f;
	g_savedEvents = 0;
	g_hurts = g_deaths = 0;
	const char *result = "missing";
	if( !KeyFor( g_map ))
		result = "no-bsp";
	else
	{
		char path[128];
		Path( path, sizeof( path ));
		std::vector<uint8_t> buf;
		if( fs::LoadFileToBuffer( path, buf ) && !buf.empty())
		{
			Store::Why why = Store::Why::None;
			const Store::Check c = g_store.Parse( buf.data(), buf.size(), g_key, &why );
			result = c == Store::Check::Valid ? "valid" : ( c == Store::Check::Stale ? "stale" : "corrupt" );
			if( c != Store::Check::Valid )
				ALERT( at_console, "TFLEARN discard map=%s result=%s why=%s\n", g_map, result, Store::WhyName( why ));
		}
	}
	int cells, hot;
	float top;
	Snapshot( &cells, &hot, &top );
	ALERT( at_console, "TFLEARN load map=%s result=%s cells=%d hot=%d hottest=%.2f halfLife=%.0f\n", g_map, result, cells, hot, top, g_store.GetParams().halfLife );
}

bool tf_nav_learn::Save( void )
{
	if( !g_keyValid || !g_map[0] )
		return false;
	std::vector<uint8_t> bytes;
	g_store.Serialize( g_key, bytes );
	char path[128];
	Path( path, sizeof( path ));
	fs::File f( path, "wb" );
	if( !f.IsOpen())
		return false;
	const int32_t wrote = f.Write( bytes.data(), (int32_t)bytes.size());
	f.Close();
	if( wrote != (int32_t)bytes.size())
		return false;
	g_savedEvents = g_store.Events();
	g_lastSave = gpGlobals->time;
	ALERT( at_console, "TFLEARN save map=%s cells=%d bytes=%d events=%u\n", g_map, g_store.CellCount(), (int)bytes.size(), g_store.Events());
	return true;
}

void tf_nav_learn::LevelShutdown( void )
{
	if( g_map[0] && g_store.Events() != g_savedEvents )
		Save();
	g_map[0] = 0;
	g_keyValid = false;
	g_store.Clear();
	g_bins.clear();
	g_gen = -1;
	g_n = 0;
	g_hot.clear();
}

void tf_nav_learn::StartFrame( void )
{
	if( !g_map[0] )
		return;
	const float now = gpGlobals->time;
	const float dt = now - g_lastTime;
	g_lastTime = now;
	if( dt > 0.0f && dt < 1.0f )
	{
		if( tf_build::kTestBuild )
			g_store.SetParams( MakeParams());
		g_store.Advance( (double)dt );
	}
	if( g_store.Events() != g_savedEvents && now - g_lastSave >= kAutosaveSeconds )
		Save();
	if( CostEnabled())
		Refresh( false );
#ifdef TF_DEV_TESTS
	Frame();
#endif
}

void tf_nav_learn::OnKilled( CBasePlayer *victim, entvars_t *pevAttacker )
{
	if( !Enabled() || !victim || !g_map[0] )
		return;
	const int vt = TeamOf( victim );
	const Vec3 at = FeetOf( victim );
	CBaseEntity *k = pevAttacker ? CBaseEntity::Instance( pevAttacker ) : nullptr;
	bool hasKiller = k && k != victim && k->pev && !FClassnameIs( k->pev, "worldspawn" );
	const int kt = TeamOf( k );
	if( hasKiller && vt != 0 && kt == vt )
		hasKiller = false;			// a team kill is nobody's win
	const Vec3 from = hasKiller ? FeetOf( k ) : at;
	const float heat = g_store.Risk( at, vt );
	g_store.AddDeath( at, vt, hasKiller, from, kt );
	g_deaths++;
	ALERT( at_console, "TFLEARN death victim=%d team=%d at=(%.0f %.0f %.0f) heatBefore=%.2f killer=%d killerTeam=%d from=(%.0f %.0f %.0f) cells=%d\n", victim->entindex(), vt, at.x, at.y, at.z, heat,
		hasKiller ? k->entindex() : -1, hasKiller ? kt : -1, from.x, from.y, from.z, g_store.CellCount());
}

void tf_nav_learn::OnHurt( CBasePlayer *victim, entvars_t *pevAttacker, float damage )
{
	(void)pevAttacker;
	if( !Enabled() || !victim || !g_map[0] || !( damage > 0.0f ))
		return;
	g_store.AddHurt( FeetOf( victim ), TeamOf( victim ), damage );
	g_hurts++;
}

float tf_nav_learn::NodeRisk( int node, int team )
{
	Refresh( false );
	const int set = team < 0 ? kTeams : TeamIndex( team );
	if( node < 0 || node >= g_n || node >= (int)g_risk[set].size())
		return 0.0f;
	return g_risk[set][(size_t)node];
}

float tf_nav_learn::LinkExtra( int from, int slot, int team )
{
	if( team == kNoDanger )
		return 0.0f;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !g.Valid( from ) || slot < 0 || slot >= g.At( from ).linkCount )
		return 0.0f;
	const tf_nav::Link &l = g.At( from ).links[slot];
	const int set = team < 0 ? kTeams : TeamIndex( team );
	if( g_gen != tf_nav_world::Generation() || (int)g_risk[set].size() != g_n || from >= g_n || l.to >= g_n || l.to < 0 )
		return 0.0f;
	const float r = 0.5f * ( g_risk[set][(size_t)from] + g_risk[set][(size_t)l.to] );
	return g_store.LinkExtra( l.distance, r );
}

float tf_nav_learn::CampFavour( const Vector &nodeFloor, int team )
{
	if( !CostEnabled() || !g_map[0] )
		return 0.0f;
	Refresh( false );
	const int t = TeamIndex( team );
	const Vec3 f = tf_nav::MakeVec3( nodeFloor.x, nodeFloor.y, nodeFloor.z );
	float sum = 0.0f;
	const Vector eye = nodeFloor + Vector( 0, 0, 56 );
	int traces = 0;
	for( const Hot &h : g_hot )
	{
		if( h.risk[t] < 0.3f || traces >= 24 )
			continue;
		const Vec3 c = CentreOf( h.key );
		const float dx = c.x - f.x, dy = c.y - f.y;
		if( dx * dx + dy * dy > 800.0f * 800.0f || fabsf( c.z - f.z ) > 400.0f )
			continue;
		if( KeyOf( f ).x == h.key.x && KeyOf( f ).y == h.key.y )
			continue;				// its own cell: standing in the danger is not watching it
		// does the node see the cell? the cell's own floor nodes (up to 3) are where the dying happens; the cell centre only when it holds none
		bool sees = false;
		const auto bin = g_bins.find( h.key );
		const tf_nav::Graph &gr = tf_nav_world::Graph();
		if( bin != g_bins.end())
		{
			for( size_t i = 0; i < bin->second.size() && i < 3 && !sees; i++ )
			{
				const tf_nav::Vec3 &nf = gr.At( bin->second[i] ).floor;
				TraceResult tr;
				UTIL_TraceLine( eye, Vector( nf.x, nf.y, nf.z + 36.0f ), ignore_monsters, nullptr, &tr );
				traces++;
				sees = tr.flFraction >= 0.97f;
			}
		}
		else
		{
			TraceResult tr;
			UTIL_TraceLine( eye, Vector( c.x, c.y, f.z + 36.0f ), ignore_monsters, nullptr, &tr );
			traces++;
			sees = tr.flFraction >= 0.97f;
		}
		if( sees )
			sum += h.risk[t];
	}
	return std::min( 3.0f, 0.5f * sum + g_store.Win( f, t ));
}

void tf_nav_learn::LogPlan( int slot, int team, const tf_nav::Path &path )
{
	if( !Enabled() || !g_map[0] || path.count <= 1 )
		return;
	Refresh( false );
	const int set = TeamIndex( team );
	if( g_gen != tf_nav_world::Generation() || (int)g_risk[set].size() != g_n )
		return;
	float sum = 0.0f, peak = 0.0f;
	int hot = 0;
	for( int i = 0; i < path.count; i++ )
	{
		const int n = path.nodes[i];
		const float r = ( n >= 0 && n < g_n ) ? g_risk[set][(size_t)n] : 0.0f;
		sum += r;
		peak = std::max( peak, r );
		if( r >= 1.0f ) hot++;
	}
	ALERT( at_console, "TFLEARN plan slot=%d team=%d nodes=%d cost=%.0f meanHeat=%.3f peakHeat=%.2f hotNodes=%d cells=%d\n", slot, team, path.count, path.cost, sum / (float)path.count, peak, hot, g_store.CellCount());
}

void tf_nav_learn::Snapshot( int *cells, int *hotCells, float *hottest )
{
	std::vector<Store::Entry> snap;
	g_store.Snapshot( snap );
	int hot = 0;
	float top = 0.0f;
	for( const Store::Entry &e : snap )
		for( int t = 0; t < kTeams; t++ )
		{
			if( e.cell.risk[t] >= 1.0f ) hot++;
			top = std::max( top, e.cell.risk[t] );
		}
	if( cells ) *cells = (int)snap.size();
	if( hotCells ) *hotCells = hot;
	if( hottest ) *hottest = top;
}

#ifdef TF_DEV_TESTS
Store &tf_nav_learn::Mutable( void ) { return g_store; }
void tf_nav_learn::ForceRefresh( void ) { Refresh( true ); }
const char *tf_nav_learn::MapName( void ) { return g_map; }
bool tf_nav_learn::KeyValid( void ) { return g_keyValid; }
namespace
{
struct Seg { Vector a, b; int r, g, b2, width; };
std::vector<Seg> g_segs;
size_t g_cursor = 0;
float g_nextTick = 0.0f, g_nextBuild = 0.0f;

edict_t *Host( void )
{
	if( IS_DEDICATED_SERVER())
		return nullptr;
	edict_t *e = INDEXENT( 1 );
	return ( !FNullEnt( e ) && ( e->v.flags & FL_CLIENT )) ? e : nullptr;
}

void Beam( edict_t *host, const Seg &s )
{
	MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, nullptr, host );
		WRITE_BYTE( TE_BEAMPOINTS );
		WRITE_COORD( s.a.x ); WRITE_COORD( s.a.y ); WRITE_COORD( s.a.z );
		WRITE_COORD( s.b.x ); WRITE_COORD( s.b.y ); WRITE_COORD( s.b.z );
		WRITE_SHORT( g_sModelIndexLaser );
		WRITE_BYTE( 0 ); WRITE_BYTE( 10 ); WRITE_BYTE( 12 );
		WRITE_BYTE( s.width );
		WRITE_BYTE( 0 );
		WRITE_BYTE( s.r ); WRITE_BYTE( s.g ); WRITE_BYTE( s.b2 );
		WRITE_BYTE( 255 );
		WRITE_BYTE( 10 );
	MESSAGE_END();
}

void BuildOverlay( edict_t *host )
{
	g_segs.clear();
	const tf_nav::Graph &g = tf_nav_world::Graph();
	std::vector<std::pair<float, int>> list;
	for( int i = 0; i < g.Count() && i < g_n; i++ )
	{
		const float r = g_risk[kTeams].size() > (size_t)i ? g_risk[kTeams][(size_t)i] : 0.0f;
		if( r < 0.15f )
			continue;
		const tf_nav::Vec3 &f = g.At( i ).floor;
		const float dx = f.x - host->v.origin.x, dy = f.y - host->v.origin.y;
		const float d = sqrtf( dx * dx + dy * dy );
		if( d <= 1800.0f )
			list.push_back( std::make_pair( d, i ));
	}
	std::sort( list.begin(), list.end());
	if( list.size() > 160 )
		list.resize( 160 );
	for( const auto &pr : list )
	{
		const int i = pr.second;
		const float r = g_risk[kTeams][(size_t)i];
		const tf_nav::Vec3 &f = g.At( i ).floor;
		const float t = std::min( 1.0f, r / 3.0f );
		const int red = 255, green = (int)( 220.0f * ( 1.0f - t ));
		const float h = 24.0f + 90.0f * t;
		const Vector b( f.x, f.y, f.z + 2.0f );
		g_segs.push_back( { b, b + Vector( 0, 0, h ), red, green, 0, 18 } );
		g_segs.push_back( { b + Vector( -14, 0, 3 ), b + Vector( 14, 0, 3 ), red, green, 0, 12 } );
		g_segs.push_back( { b + Vector( 0, -14, 3 ), b + Vector( 0, 14, 3 ), red, green, 0, 12 } );
	}
	g_cursor = 0;
}
}

void tf_nav_learn::Frame( void )
{
	if( tf_dev_learn_show.value <= 0.0f )
		return;
	edict_t *host = Host();
	if( !host )
		return;
	if( gpGlobals->time >= g_nextBuild )
	{
		g_nextBuild = gpGlobals->time + 1.0f;
		Refresh( true );
		BuildOverlay( host );
	}
	if( gpGlobals->time < g_nextTick || g_segs.empty())
		return;
	g_nextTick = gpGlobals->time + 0.2f;
	for( int i = 0; i < 48; i++ )
	{
		if( g_cursor >= g_segs.size())
			g_cursor = 0;
		Beam( host, g_segs[g_cursor++] );
	}
}
#endif

void tf_nav_learn::RegisterCvars( void )
{
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_learn );
	CVAR_REGISTER( &tf_dev_learn_halflife );
	CVAR_REGISTER( &tf_dev_learn_show );
	TF_NavLearn_RegisterTests();
#endif
}
