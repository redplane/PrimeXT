/*
tf_bot_escort_routes.cpp - Tactical Force P15ct.4: see tf_bot_escort_routes.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "tf_hostage_server.h"
#include "tf_hostage_rules.h"
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_routes.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_route_learn.h"
#include "bot/tf_bot_map.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <stdio.h>
#include <vector>
#include <unordered_map>
#include <math.h>

namespace tf_bot_escort_routes
{
namespace
{
constexpr float kRetryS = 0.5f, kGraphWaitS = 10.0f;
constexpr int kMaxEntrances = 8;
struct Route
{
	std::vector<float> pts;		// x y z per node
	std::vector<unsigned char> cover;
	std::vector<int> nodes;
	std::vector<Hall> halls;
	std::vector<int> cells;
	int zone = -1;
	float len = 0.0f;
	int count() const { return (int)( pts.size() / 3 ); }
};
struct Group
{
	float centre[3] = {};
	int zone = -1;
	int nRoutes = 0;
	Route route[tf_bot_flank::kMaxCandidates];
	bool done = false;
};
struct State
{
	int round = -2;
	bool ready = false, started = false;
	float liveAt = -1.0f, next = 0.0f;
	int groups = 0;
	Group group[kMaxGroups];
	struct { int ent, group; } of[tf_hostage_server::kMaxRecords];
	int nOf = 0;
	float entrance[kMaxZones][kMaxEntrances][3];
	int nEntrance[kMaxZones] = {};
	int reaching[kMaxZones] = {};
	int rep[kMaxZones];		// the zone that stands for the cluster of each zone
	int clusters = 0;
};
State g;

uint64_t HashPoints( const std::vector<float> &pts )
{
	uint64_t h = 0xcbf29ce484222325ull;
	for( float f : pts )
	{
		const int32_t v = (int32_t)f;
		const uint8_t *b = (const uint8_t *)&v;
		for( int i = 0; i < 4; i++ )
		{
			h ^= b[i];
			h *= 0x100000001b3ull;
		}
	}
	return h;
}

// the long halls of a route (H153): for each point the farthest later point with a straight stretch between (every point within kHallStraightU of the line) and a clear line of sight (traced 48 u above the floor)
// whose line is at least kLongHallU long; the next hall starts at the end of the last
void FindHalls( Route &rt, int group, int routeIdx )
{
	static std::unordered_map<uint64_t, std::vector<Hall>> cache;
	static int cacheGen = -1;
	if( cacheGen != tf_nav_world::Generation())
	{
		cache.clear();
		cacheGen = tf_nav_world::Generation();
	}
	const uint64_t key = HashPoints( rt.pts );
	auto it = cache.find( key );
	bool fresh = false;
	if( it == cache.end())
	{
		std::vector<Hall> found;
		float longestStraight = 0.0f, longestClear = 0.0f;
		const int n = rt.count();
		const float ( *pts )[3] = ( const float ( * )[3] )rt.pts.data();
		for( int i = 0; i + 1 < n && (int)found.size() < 8; )
		{
			int bestJ = -1;
			for( int j = i + 1; j < n; j++ )
			{
				if( !tf_bot_escort::StraightStretch( pts, i, j, tf_bot_escort::kHallStraightU ))
					break;
				const float dx = pts[j][0] - pts[i][0], dy = pts[j][1] - pts[i][1], dz = pts[j][2] - pts[i][2];
				const float line = sqrtf( dx * dx + dy * dy + dz * dz );
				if( line > longestStraight )
					longestStraight = line;
				if( !tf_bot_escort::IsLongHall( line ))
					continue;
				TraceResult tr;
				UTIL_TraceLine( Vector( pts[i][0], pts[i][1], pts[i][2] + 48.0f ), Vector( pts[j][0], pts[j][1], pts[j][2] + 48.0f ), ignore_monsters, nullptr, &tr );
				if( tr.flFraction >= 0.99f )
				{
					bestJ = j;
					if( line > longestClear )
						longestClear = line;
				}
			}
			if( bestJ < 0 )
			{
				i++;
				continue;
			}
			Hall h;
			h.from = i;
			h.to = bestJ;
			h.nearEnd = Vector( pts[i][0], pts[i][1], pts[i][2] );
			h.farEnd = Vector( pts[bestJ][0], pts[bestJ][1], pts[bestJ][2] );
			h.lenU = ( h.farEnd - h.nearEnd ).Length();
			found.push_back( h );
			i = bestJ;
		}
		ALERT( at_console, "TFBOTFLANK hall-scan group=%d route=%d points=%d longest-straight=%.1f m longest-clear=%.1f m halls=%d\n", group, routeIdx, n, longestStraight / tf_bot_escort::kUnitsPerMeter, longestClear / tf_bot_escort::kUnitsPerMeter, (int)found.size());
		it = cache.emplace( key, found ).first;
		fresh = true;
	}
	rt.halls = it->second;
	if( fresh )
		for( const Hall &h : rt.halls )
			ALERT( at_console, "TFBOTFLANK hall group=%d route=%d len=%.1f from=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f)\n", group, routeIdx, h.lenU / tf_bot_escort::kUnitsPerMeter, h.nearEnd.x, h.nearEnd.y, h.nearEnd.z, h.farEnd.x, h.farEnd.y, h.farEnd.z );
}

// the 128 u cells of every 4th node of the route without its first and last 15 m (H158), at most kMaxCells, no repeats
void MiddleCells( Route &rt )
{
	rt.cells.clear();
	const int n = rt.count();
	float total = 0.0f;
	for( int i = 1; i < n; i++ )
	{
		const float dx = rt.pts[i * 3] - rt.pts[( i - 1 ) * 3], dy = rt.pts[i * 3 + 1] - rt.pts[( i - 1 ) * 3 + 1], dz = rt.pts[i * 3 + 2] - rt.pts[( i - 1 ) * 3 + 2];
		total += sqrtf( dx * dx + dy * dy + dz * dz );
	}
	float run = 0.0f;
	for( int i = 0; i < n && (int)rt.cells.size() < tf_bot_route_learn::kMaxCells; i++ )
	{
		if( i > 0 )
		{
			const float dx = rt.pts[i * 3] - rt.pts[( i - 1 ) * 3], dy = rt.pts[i * 3 + 1] - rt.pts[( i - 1 ) * 3 + 1], dz = rt.pts[i * 3 + 2] - rt.pts[( i - 1 ) * 3 + 2];
			run += sqrtf( dx * dx + dy * dy + dz * dz );
		}
		if( i % 4 != 0 || run < tf_bot_flank::kTailLength || run > total - tf_bot_flank::kTailLength )
			continue;
		const int c = tf_bot_route_learn::CellKey( rt.pts[i * 3], rt.pts[i * 3 + 1], rt.pts[i * 3 + 2] );
		bool have = false;
		for( int v : rt.cells )
			if( v == c )
				have = true;
		if( !have )
			rt.cells.push_back( c );
	}
	if( rt.cells.empty() && n > 0 )		// a route shorter than 30 m: its middle point
		rt.cells.push_back( tf_bot_route_learn::CellKey( rt.pts[( n / 2 ) * 3], rt.pts[( n / 2 ) * 3 + 1], rt.pts[( n / 2 ) * 3 + 2] ));
}

void Fill( Group &gr, int k, const tf_bot_routes::RouteSet &set, const int *zoneOf, int zone )
{
	gr.nRoutes = set.n;
	gr.zone = zone;
	for( int r = 0; r < set.n; r++ )
	{
		Route &rt = gr.route[r];
		float ( *buf )[3] = new float[tf_nav::kMaxNodes][3];
		int n = 0;
		tf_bot_routes::Points( *set.path[r], buf, tf_nav::kMaxNodes, n );
		if( n > kMaxRoutePoints )
		{
			// keep the last points (the zone end matters most): the start is the group
			memmove( buf, buf + ( n - kMaxRoutePoints ), sizeof( float[3] ) * kMaxRoutePoints );
			n = kMaxRoutePoints;
		}
		rt.pts.assign( &buf[0][0], &buf[0][0] + n * 3 );
		rt.cover.resize( n );
		rt.nodes.resize( n );
		const int skip = set.path[r]->count - n;
		for( int i = 0; i < n; i++ )
		{
			const int node = set.path[r]->nodes[skip + i];
			rt.nodes[i] = node;
			rt.cover[i] = ( tf_nav_world::Graph().At( node ).flags & tf_nav::kNodeCamp ) ? 1 : 0;
		}
		delete[] buf;
		rt.len = set.len[r];
		rt.zone = zoneOf ? zoneOf[set.path[r]->nodes[set.path[r]->count - 1]] : zone;
		FindHalls( rt, k, r );
		MiddleCells( rt );
	}
	( void )k;
}

void Finish( void )
{
	g.ready = true;
	for( int z = 0; z < kMaxZones; z++ )
	{
		g.nEntrance[z] = 0;
		g.reaching[z] = 0;
	}
	for( int k = 0; k < g.groups; k++ )
		for( int r = 0; r < g.group[k].nRoutes; r++ )
		{
			const Route &rt = g.group[k].route[r];
			const int z = rt.zone;
			if( z < 0 || z >= kMaxZones )
				continue;
			g.reaching[z]++;
			float e[3];
			if( tf_bot::EntranceOfRoute( ( const float ( * )[3] )rt.pts.data(), rt.count(), tf_bot::kEntranceAhead, e ))
				g.nEntrance[z] = tf_bot::AddEntrance( g.entrance[z], g.nEntrance[z], kMaxEntrances, e, tf_bot::kEntranceMerge );
		}
	// zone clusters: single link within kZoneClusterU; the representative is the cluster's zone with the most routes (ties: the lower index); the entrances of the cluster fold into it
	const int nz = tf_hostage_server::ZoneCount() < kMaxZones ? tf_hostage_server::ZoneCount() : kMaxZones;
	int parent[kMaxZones];
	for( int z = 0; z < kMaxZones; z++ )
	{
		parent[z] = z;
		g.rep[z] = z;
	}
	for( int a = 0; a < nz; a++ )
		for( int b = a + 1; b < nz; b++ )
		{
			Vector pa, pb;
			if( !tf_hostage_server::ZonePoint( a, pa ) || !tf_hostage_server::ZonePoint( b, pb ))
				continue;
			if(( pa - pb ).Length2D() > kZoneClusterU )
				continue;
			int ra = a, rb = b;
			while( parent[ra] != ra ) ra = parent[ra];
			while( parent[rb] != rb ) rb = parent[rb];
			if( ra != rb )
				parent[ra > rb ? ra : rb] = ra < rb ? ra : rb;
		}
	g.clusters = 0;
	for( int z = 0; z < nz; z++ )
	{
		int root = z;
		while( parent[root] != root ) root = parent[root];
		if( root == z )
			g.clusters++;
		int best = -1;
		for( int y = 0; y < nz; y++ )
		{
			int ry = y;
			while( parent[ry] != ry ) ry = parent[ry];
			if( ry == root && ( best < 0 || g.reaching[y] > g.reaching[best] ))
				best = y;
		}
		g.rep[z] = best;
	}
	for( int z = 0; z < nz; z++ )
		if( g.rep[z] != z )
		{
			const int r = g.rep[z];
			for( int i = 0; i < g.nEntrance[z]; i++ )
				g.nEntrance[r] = tf_bot::AddEntrance( g.entrance[r], g.nEntrance[r], kMaxEntrances, g.entrance[z][i], tf_bot::kEntranceMerge );
			g.nEntrance[z] = 0;
		}
	for( int z = 0; z < tf_hostage_server::ZoneCount() && z < kMaxZones; z++ )
		ALERT( at_console, "TFBOTH routes zone=%d routes-reaching=%d entrances=%d rep=%d\n", z, g.reaching[z], g.nEntrance[z], g.rep[z] );
}
}

void Reset( int round )
{
	g = State();
	g.round = round;
}

bool Ready( void ) { return g.ready; }
int Groups( void ) { return g.groups; }
bool GroupCentre( int group, float out[3] )
{
	if( group < 0 || group >= g.groups )
		return false;
	for( int a = 0; a < 3; a++ )
		out[a] = g.group[group].centre[a];
	return true;
}
int GroupOf( int hostageEnt )
{
	for( int i = 0; i < g.nOf; i++ )
		if( g.of[i].ent == hostageEnt )
			return g.of[i].group;
	return -1;
}
int ZoneOf( int group ) { return group >= 0 && group < g.groups ? g.group[group].zone : -1; }
int RouteCount( int group ) { return group >= 0 && group < g.groups ? g.group[group].nRoutes : 0; }
int RoutePoints( int group, int route, float ( *out )[3], int cap )
{
	if( group < 0 || group >= g.groups || route < 0 || route >= g.group[group].nRoutes || !out )
		return 0;
	const Route &rt = g.group[group].route[route];
	const int n = rt.count() < cap ? rt.count() : cap;
	for( int i = 0; i < n; i++ )
		for( int a = 0; a < 3; a++ )
			out[i][a] = rt.pts[i * 3 + a];
	return n;
}
float RouteLength( int group, int route )
{
	if( group < 0 || group >= g.groups || route < 0 || route >= g.group[group].nRoutes )
		return 0.0f;
	return g.group[group].route[route].len;
}
int ZoneEntrances( int zone, float ( *out )[3], int cap )
{
	if( zone < 0 || zone >= kMaxZones || !out )
		return 0;
	const int n = g.nEntrance[zone] < cap ? g.nEntrance[zone] : cap;
	for( int i = 0; i < n; i++ )
		for( int a = 0; a < 3; a++ )
			out[i][a] = g.entrance[zone][i][a];
	return n;
}
int Halls( int group, int route, Hall *out, int cap )
{
	if( group < 0 || group >= g.groups || route < 0 || route >= g.group[group].nRoutes || !out )
		return 0;
	const Route &rt = g.group[group].route[route];
	const int n = (int)rt.halls.size() < cap ? (int)rt.halls.size() : cap;
	for( int i = 0; i < n; i++ )
		out[i] = rt.halls[i];
	return n;
}
int HallCount( void )
{
	int n = 0;
	if( !g.ready )
		return 0;
	for( int k = 0; k < g.groups; k++ )
		for( int r = 0; r < g.group[k].nRoutes; r++ )
			n += (int)g.group[k].route[r].halls.size();
	return n;
}
bool RouteMiddle( int group, int route, float out[3] )
{
	if( group < 0 || group >= g.groups || route < 0 || route >= g.group[group].nRoutes )
		return false;
	const Route &rt = g.group[group].route[route];
	if( rt.count() < 1 )
		return false;
	for( int a = 0; a < 3; a++ )
		out[a] = rt.pts[( rt.count() / 2 ) * 3 + a];
	return true;
}
int GroupCell( int group )
{
	if( group < 0 || group >= g.groups )
		return 0;
	return tf_bot_route_learn::CellKey( g.group[group].centre[0], g.group[group].centre[1], g.group[group].centre[2] );
}
int RouteCells( int group, int route, int *out, int cap )
{
	if( group < 0 || group >= g.groups || route < 0 || route >= g.group[group].nRoutes || !out )
		return 0;
	const Route &rt = g.group[group].route[route];
	const int n = (int)rt.cells.size() < cap ? (int)rt.cells.size() : cap;
	for( int i = 0; i < n; i++ )
		out[i] = rt.cells[i];
	return n;
}
int ZoneClusters( void ) { return g.clusters; }
int ZoneRep( int zone ) { return zone >= 0 && zone < kMaxZones ? g.rep[zone] : -1; }
int ClusterRoutes( int rep )
{
	int n = 0;
	for( int z = 0; z < kMaxZones; z++ )
		if( g.rep[z] == rep )
			n += g.reaching[z];
	return n;
}
int RoutesReaching( int zone ) { return zone >= 0 && zone < kMaxZones ? g.reaching[zone] : 0; }

void Frame( const tf_bot::MissionFacts &f )
{
	if( f.round != g.round )
		Reset( f.round );
	if( !f.hostageRound || f.phase != tf_bot::Phase::Live || g.ready || gpGlobals->time < g.next )
		return;
	g.next = gpGlobals->time + kRetryS;
	if( g.liveAt < 0.0f )
		g.liveAt = gpGlobals->time;
	tf_bot::HostageView views[tf_hostage_server::kMaxRecords];
	if( !g.started )
	{
		const int nh = tf_hostage_server::Snapshot( views, tf_hostage_server::kMaxRecords, nullptr );
		if( nh == 0 )
			return;
		int groupOf[tf_hostage_server::kMaxRecords];
		float centres[kMaxGroups][3];
		g.groups = tf_bot::GroupHostages( views, nh, groupOf, centres, kMaxGroups );
		for( int k = 0; k < g.groups; k++ )
			for( int a = 0; a < 3; a++ )
				g.group[k].centre[a] = centres[k][a];
		g.nOf = nh;
		for( int i = 0; i < nh; i++ )
		{
			g.of[i].ent = views[i].ent;
			g.of[i].group = groupOf[i];
		}
		g.started = true;
	}
	if( !tf_bot_nav::Available())
	{
		if( gpGlobals->time - g.liveAt < kGraphWaitS )
			return;		// the graph may still be building
		for( int k = 0; k < g.groups; k++ )
			ALERT( at_console, "TFBOTH routes group=%d none why=no-graph\n", k );
		Finish();
		return;
	}
	static unsigned char goal[tf_nav::kMaxNodes];
	static int zoneOf[tf_nav::kMaxNodes];
	static tf_bot_routes::RouteSet set;
	bool busy = false;
	for( int k = 0; k < g.groups && !busy; k++ )
	{
		Group &gr = g.group[k];
		if( gr.done )
			continue;
		const Vector c( gr.centre[0], gr.centre[1], gr.centre[2] );
		int from = tf_nav_world::NearestReachableNode( c, tf_hostage_rules::kAbilityHostage, nullptr );
		if( from < 0 )
			from = tf_bot_nav::NodeNearPoint( c, 300.0f, nullptr );
		if( from < 0 || tf_hostage_server::ZoneCount() <= 0 )
		{
			ALERT( at_console, "TFBOTH routes group=%d none why=%s\n", k, from < 0 ? "no-node" : "no-zone-goal" );
			gr.done = true;
			continue;
		}
		bool found = false;
		for( int stage = 0; stage < tf_hostage_server::kStageCount && !found && !busy; stage++ )
		{
			if( tf_hostage_server::MarkZoneGoals( goal, zoneOf, tf_nav::kMaxNodes, stage < tf_hostage_server::kStageInsideAny ? from : -1, stage, gpGlobals->time ) <= 0 )
				continue;
			tf_bot_routes::FindOptions opt;		// P15cx.2 (H151, H158): up to 4 x route 1, up to 5 candidates, the middles compared (tf_dev_sf_old 1: the P15ct.4 search)
			bool oldSearch = false;
#ifdef TF_DEV_TESTS
			oldSearch = tf_bot_flank_server::SfOld() || !tf_bot_flank_server::RescueOn();
#endif
			if( !oldSearch )
			{
				opt.maxDetour = tf_bot_flank::kHostageMaxDetour;
				opt.attempts = 10;
				opt.trimBothEnds = true;
				opt.maxKeep = tf_bot_flank::kMaxCandidates;
			}
			tf_bot_routes::Result r = tf_bot_routes::Find( from, -1, goal, tf_hostage_rules::kAbilityHostage, tf_hostage_server::HostageLinkCost(), (int)tf_teams::Team::SpecialForce, gpGlobals->time, set, opt );
			if( r == tf_bot_routes::Result::Found && set.n < 2 && !oldSearch )
			{
				// P15cx.3 (H151, H158, the human asked for more routes on cs_italy): a hostage map with one route under the 25 % middle rule is searched once more allowing 50 % of the middle shared
				// (only then: a map that finds several routes keeps the strict rule; the planted-bomb retake keeps its own)
				const int strict = set.n, strictFound = set.found, strictRejected = set.rejected;
				opt.maxShare = tf_bot_flank::kHostageRelaxedShare;
				r = tf_bot_routes::Find( from, -1, goal, tf_hostage_rules::kAbilityHostage, tf_hostage_server::HostageLinkCost(), (int)tf_teams::Team::SpecialForce, gpGlobals->time, set, opt );
				if( r == tf_bot_routes::Result::Found )
					ALERT( at_console, "TFBOTFLANK escort-routes-relaxed group=%d strict-routes=%d (found=%d rejected=%d) relaxed-routes=%d share=%.2f\n", k, strict, strictFound, strictRejected, set.n, opt.maxShare );
			}
			if( r == tf_bot_routes::Result::Busy )
			{
				busy = true;
				break;
			}
			if( r != tf_bot_routes::Result::Found )
				continue;
			const int last = set.path[0]->nodes[set.path[0]->count - 1];
			Fill( gr, k, set, zoneOf, zoneOf[last] );
			gr.done = true;
			found = true;
			char lenText[64] = "";
			for( int r2 = 0; r2 < set.n; r2++ )
				snprintf( lenText + strlen( lenText ), sizeof( lenText ) - strlen( lenText ), r2 ? "/%.0f" : "%.0f", set.len[r2] / tf_bot::kHostageUnitsPerMeter );
			ALERT( at_console, "TFBOTH routes group=%d zone=%d routes=%d len=%s found=%d rejected=%d stage=%d\n", k, gr.zone, set.n, lenText, set.found, set.rejected, stage );
			ALERT( at_console, "TFBOTFLANK escort-routes group=%d routes=%d found=%d rejected=%d detour=%.1f trim=%d len=%s\n", k, set.n, set.found, set.rejected, opt.maxDetour, opt.trimBothEnds ? 1 : 0, lenText );
			set.Free();
		}
		if( !found && !busy )
		{
			ALERT( at_console, "TFBOTH routes group=%d none why=no-path\n", k );
			gr.done = true;
		}
	}
	if( busy )
		return;
	Finish();
}
}
