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
#include "bot/tf_bot_map.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <stdio.h>
#include <vector>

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
	int zone = -1;
	float len = 0.0f;
	int count() const { return (int)( pts.size() / 3 ); }
};
struct Group
{
	float centre[3] = {};
	int zone = -1;
	int nRoutes = 0;
	Route route[tf_bot_flank::kMaxRoutes];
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

bool AmbushPoint( int group, int route, float out[3], int *node, const int *bad, int nbad )
{
	if( group < 0 || group >= g.groups || route < 0 || route >= g.group[group].nRoutes )
		return false;
	const Route &rt = g.group[group].route[route];
	// the route without the nodes a hunter could not reach (the distances run over the remaining ones)
	std::vector<float> pts;
	std::vector<unsigned char> cover;
	std::vector<int> idx;
	for( int i = 0; i < rt.count(); i++ )
	{
		bool skip = false;
		for( int k = 0; k < nbad && bad && !skip; k++ )
			skip = bad[k] == rt.nodes[i];
		if( skip )
			continue;
		pts.push_back( rt.pts[i * 3] );
		pts.push_back( rt.pts[i * 3 + 1] );
		pts.push_back( rt.pts[i * 3 + 2] );
		cover.push_back( rt.cover[i] );
		idx.push_back( i );
	}
	const int j = tf_bot::AmbushIndex( ( const float ( * )[3] )pts.data(), cover.data(), (int)idx.size());
	if( j < 0 )
		return false;
	const int i = idx[j];
	for( int a = 0; a < 3; a++ )
		out[a] = rt.pts[i * 3 + a];
	if( node )
		*node = rt.nodes[i];
	return true;
}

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
			const tf_bot_routes::Result r = tf_bot_routes::Find( from, -1, goal, tf_hostage_rules::kAbilityHostage, tf_hostage_server::HostageLinkCost(), (int)tf_teams::Team::SpecialForce, gpGlobals->time, set );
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
