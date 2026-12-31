/*
tf_bot_route_ambush_server.cpp - Tactical Force P15cx.3: see tf_bot_route_ambush_server.h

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
#include "tf_hostage_spawn_server.h"
#include "tf_hostage_rules.h"
#include "bot/tf_bot_route_ambush_server.h"
#include "bot/tf_bot_route_ambush.h"
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_routes.h"
#include "bot/tf_bot_route_learn_server.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_map.h"
#include "nav/tf_nav_world.h"
#include <vector>
#include <algorithm>
#include <math.h>
#include <stdio.h>

namespace tf_bot_route_ambush_server
{
namespace
{
namespace ra = tf_bot_route_ambush;
constexpr int kMaxCandidates = 64;
constexpr float kStepU = 2.0f * ra::kUnitsPerMeter;		// the sight is sampled every 2 m along the route
constexpr int kRoutesPerCall = 3;
constexpr float kApproachMaxDetour = 2.5f;

struct Route
{
	bool approach = false;
	int group = 0, cand = 0;
	float lenU = 0.0f, weight = ra::kMinWeight;
	std::vector<float> pts;
	std::vector<Spot> spots;
	int candidates = 0, preferred = 0;
	bool spotsDone = false;
	int ambushers = 0;
	int count() const { return (int)( pts.size() / 3 ); }
};
struct State
{
	int round = -2;
	bool gathered = false, approachDone = false, ready = false;
	int nextApproachGroup = 0;
	std::vector<Route> routes;
	int slotRoute[33];
	int slotSpot[33];
	State() { for( int i = 0; i < 33; i++ ) { slotRoute[i] = -1; slotSpot[i] = -1; } }
};
State g;

float UsedOf( int group, int cand )
{
	if( !tf_bot_route_learn_server::Ensure())
		return 0.0f;
	tf_bot_route_learn::Store &st = tf_bot_route_learn_server::Data();
	int cells[tf_bot_route_learn::kMaxCells];
	const int nc = tf_bot_escort_routes::RouteCells( group, cand, cells, tf_bot_route_learn::kMaxCells );
	const int idx = st.Find( tf_bot_escort_routes::GroupCell( group ), tf_bot_escort_routes::ZoneOf( group ), cells, nc );
	return idx >= 0 ? st.At( idx ).rec.used : 0.0f;
}

void Gather( void )
{
	g.gathered = true;
	for( int k = 0; k < tf_bot_escort_routes::Groups(); k++ )
		for( int c = 0; c < tf_bot_escort_routes::RouteCount( k ) && (int)g.routes.size() < kMaxRoutes; c++ )
		{
			Route r;
			float ( *buf )[3] = new float[tf_bot_escort_routes::kMaxRoutePoints][3];
			const int n = tf_bot_escort_routes::RoutePoints( k, c, buf, tf_bot_escort_routes::kMaxRoutePoints );
			if( n >= 2 )
			{
				r.pts.assign( &buf[0][0], &buf[0][0] + n * 3 );
				r.group = k;
				r.cand = c;
				r.lenU = tf_bot_escort_routes::RouteLength( k, c );
				const float used = UsedOf( k, c );
				r.weight = used > ra::kMinWeight ? used : ra::kMinWeight;
				g.routes.push_back( r );
			}
			delete[] buf;
		}
}

// the routes from the Special Force spawn to each hostage group (an unswapped map only): one search per group per call
bool Approach( void )
{
	if( tf_hostage_spawn_server::SfSwapped() || tf_bot_escort_routes::Groups() <= 0 || !tf_bot_nav::Available())
	{
		g.approachDone = true;
		return true;
	}
	Vector spawn;
	bool have = false;
	for( int i = 1; i <= gpGlobals->maxClients && !have; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce )
		{
			spawn = p->pev->origin;
			have = true;
		}
	}
	if( !have )
	{
		g.approachDone = true;
		return true;
	}
	static tf_bot_routes::RouteSet set;
	const int from = tf_nav_world::NearestReachableNode( spawn, tf_bot_nav::kMask, nullptr );
	for( ; g.nextApproachGroup < tf_bot_escort_routes::Groups(); g.nextApproachGroup++ )
	{
		const int k = g.nextApproachGroup;
		float gc[3];
		if( from < 0 || !tf_bot_escort_routes::GroupCentre( k, gc ))
			continue;
		const int to = tf_bot_nav::NodeNearPoint( Vector( gc[0], gc[1], gc[2] ), 300.0f, nullptr );
		if( to < 0 || to == from )
			continue;
		tf_bot_routes::FindOptions opt;
		opt.maxDetour = kApproachMaxDetour;
		opt.attempts = 5;
		opt.trimBothEnds = true;
		opt.maxKeep = 2;
		const tf_bot_routes::Result r = tf_bot_routes::Find( from, to, nullptr, tf_bot_nav::kMask, nullptr, (int)tf_teams::Team::SpecialForce, gpGlobals->time, set, opt );
		if( r == tf_bot_routes::Result::Busy )
			return false;
		if( r != tf_bot_routes::Result::Found )
			continue;
		for( int c = 0; c < set.n && (int)g.routes.size() < kMaxRoutes; c++ )
		{
			Route rt;
			float ( *buf )[3] = new float[tf_nav::kMaxNodes][3];
			int n = 0;
			tf_bot_routes::Points( *set.path[c], buf, tf_nav::kMaxNodes, n );
			if( n > tf_bot_escort_routes::kMaxRoutePoints )
			{
				memmove( buf, buf + ( n - tf_bot_escort_routes::kMaxRoutePoints ), sizeof( float[3] ) * tf_bot_escort_routes::kMaxRoutePoints );
				n = tf_bot_escort_routes::kMaxRoutePoints;
			}
			if( n >= 2 )
			{
				rt.approach = true;
				rt.group = k;
				rt.cand = c;
				rt.lenU = set.len[c];
				rt.weight = ra::kMinWeight;
				rt.pts.assign( &buf[0][0], &buf[0][0] + n * 3 );
				g.routes.push_back( rt );
			}
			delete[] buf;
		}
		ALERT( at_console, "TFBOTH ambush-approach group=%d routes=%d found=%d from=%d to=%d\n", k, set.n, set.found, from, to );
		set.Free();
	}
	g.approachDone = true;
	return true;
}

bool InsideAnyZone( const Vector &p )
{
	tf_hostage_rules::Zone zones[tf_hostage_server::kMaxRecords * 2];
	const int n = tf_hostage_server::Zones( zones, (int)( sizeof( zones ) / sizeof( zones[0] )));
	for( int i = 0; i < n; i++ )
	{
		tf_hostage_rules::Zone z = zones[i];
		for( int a = 0; a < 3; a++ )
		{
			z.mins[a] -= ra::kUnitsPerMeter;
			z.maxs[a] += ra::kUnitsPerMeter;
		}
		const float pt[3] = { p.x, p.y, p.z };
		if( tf_hostage_rules::Inside( z, pt ))
			return true;
	}
	return false;
}

void BuildSpots( Route &rt, int index )
{
	rt.spotsDone = true;
	const int n = rt.count();
	const float ( *pts )[3] = ( const float ( * )[3] )rt.pts.data();
	const float total = tf_bot_escort::PolylineLength( pts, n );
	float hostages[32][3];
	const int nHost = tf_hostage_server::RecordOrigins( hostages, 32 );
	// candidate nodes: those within 12 m of samples every 6 m of the route
	std::vector<int> nodes;
	for( float d = 0.0f; d <= total + 1.0f; d += 6.0f * ra::kUnitsPerMeter )
	{
		float p[3];
		if( !tf_bot_escort::PointAlongPolyline( pts, n, d, p ))
			continue;
		int cand[kMaxCandidates];
		const int m = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( Vector( p[0], p[1], p[2] )), tf_bot_nav::kMask, ra::kSpotMaxU, cand, kMaxCandidates );
		for( int i = 0; i < m; i++ )
			if( std::find( nodes.begin(), nodes.end(), cand[i] ) == nodes.end())
				nodes.push_back( cand[i] );
	}
	struct Cn { int node; float dist; };
	std::vector<Cn> inBand;
	for( int node : nodes )
	{
		const Vector f = tf_bot_map::Floor( node );
		const float fp[3] = { f.x, f.y, f.z };
		const float d = tf_bot_escort::DistToPolyline( pts, n, fp );
		if( d >= ra::kSpotMinU && d <= ra::kSpotMaxU )
			inBand.push_back( { node, d } );
	}
	std::sort( inBand.begin(), inBand.end(), []( const Cn &a, const Cn &b ) { return a.dist < b.dist; } );
	if( (int)inBand.size() > kMaxCandidates )
		inBand.resize( kMaxCandidates );
	rt.candidates = (int)inBand.size();
	for( const Cn &c : inBand )
	{
		const Vector f = tf_bot_map::Floor( c.node );
		const Vector eye = f + Vector( 0, 0, 64.0f );
		const float fp[3] = { f.x, f.y, f.z };
		const float along = tf_bot_escort::AlongPolyline( pts, n, fp );
		float sight = 0.0f;
		bool seesRoute = false;
		// toward the start of the route: where Special Force come from (the hostage end of an escort route, the spawn end of an approach route)
		for( float d = along; d >= -1.0f; d -= kStepU )
		{
			float p[3];
			if( !tf_bot_escort::PointAlongPolyline( pts, n, d < 0.0f ? 0.0f : d, p ))
				break;
			TraceResult tr;
			UTIL_TraceLine( eye, Vector( p[0], p[1], p[2] + 48.0f ), ignore_monsters, nullptr, &tr );
			if( tr.flFraction < 0.97f )
				break;
			seesRoute = true;
			sight = along - ( d < 0.0f ? 0.0f : d );
			if( sight >= ra::kSightRefuseU )
				break;
		}
		if( !seesRoute )
			continue;		// it must see the route it ambushes
		ra::SpotCand sc;
		sc.distToRouteU = c.dist;
		sc.sightDownRouteU = sight;
		float toHost = 1e30f;
		for( int h = 0; h < nHost; h++ )
		{
			const float dx = hostages[h][0] - f.x, dy = hostages[h][1] - f.y, dz = hostages[h][2] - f.z;
			const float dd = sqrtf( dx * dx + dy * dy + dz * dz );
			if( dd < toHost )
				toHost = dd;
		}
		sc.toHostageStartU = toHost;
		sc.insideZone = InsideAnyZone( f );
		bool camp, sniper, tT, tCt;
		tf_bot_map::NodeFlags( c.node, camp, sniper, tT, tCt );
		sc.coverNode = camp;
		sc.nearestMateU = 1e30f;
		const float score = ra::SpotScore( sc );
		if( score < 0.0f )
			continue;
		Spot s;
		s.node = c.node;
		s.pos = f;
		float lp[3];
		tf_bot_escort::PointAlongPolyline( pts, n, along - 10.0f * ra::kUnitsPerMeter, lp );
		s.look = Vector( lp[0], lp[1], lp[2] );
		s.sightU = sight;
		s.distU = c.dist;
		s.score = score;
		s.preferred = ra::SpotPreferred( sc );
		s.cover = camp;
		rt.spots.push_back( s );
		if( s.preferred )
			rt.preferred++;
	}
	std::sort( rt.spots.begin(), rt.spots.end(), []( const Spot &a, const Spot &b ) { return a.score > b.score; } );
	ALERT( at_console, "TFBOTH ambush-spots route=%d kind=%s group=%d cand=%d len=%.1f weight=%.2f candidates=%d preferred=%d usable=%d\n", index, rt.approach ? "approach" : "escort", rt.group, rt.cand,
		rt.lenU / ra::kUnitsPerMeter, rt.weight, rt.candidates, rt.preferred, (int)rt.spots.size());
}
}

void Reset( int round )
{
	g = State();
	g.round = round;
}

bool Ready( void ) { return g.ready; }

bool Build( void )
{
	if( g.ready )
		return true;
	if( !g.gathered )
		Gather();
	if( !g.approachDone && !Approach())
		return false;
	int built = 0;
	for( size_t i = 0; i < g.routes.size() && built < kRoutesPerCall; i++ )
		if( !g.routes[i].spotsDone )
		{
			BuildSpots( g.routes[i], (int)i );
			built++;
		}
	for( const Route &r : g.routes )
		if( !r.spotsDone )
			return false;
	g.ready = true;
	int usable = 0, pref = 0;
	for( const Route &r : g.routes )
	{
		usable += (int)r.spots.size();
		pref += r.preferred;
	}
	int esc = 0, app = 0;
	for( const Route &r : g.routes )
		( r.approach ? app : esc )++;
	ALERT( at_console, "TFBOTH ambush-routes routes=%d escort=%d approach=%d usable-spots=%d preferred=%d\n", (int)g.routes.size(), esc, app, usable, pref );
	return true;
}

int RouteCount( void ) { return (int)g.routes.size(); }

bool RouteInfo( int route, bool &approach, int &group, int &cand, float &weight, float &lenU )
{
	if( route < 0 || route >= (int)g.routes.size())
		return false;
	const Route &r = g.routes[route];
	approach = r.approach;
	group = r.group;
	cand = r.cand;
	weight = r.weight;
	lenU = r.lenU;
	return true;
}

int RoutePoints( int route, float ( *out )[3], int cap )
{
	if( route < 0 || route >= (int)g.routes.size() || !out )
		return 0;
	const Route &r = g.routes[route];
	const int n = r.count() < cap ? r.count() : cap;
	for( int i = 0; i < n; i++ )
		for( int a = 0; a < 3; a++ )
			out[i][a] = r.pts[i * 3 + a];
	return n;
}

int UsableSpots( int route ) { return route >= 0 && route < (int)g.routes.size() ? (int)g.routes[route].spots.size() : 0; }
int PreferredSpots( int route ) { return route >= 0 && route < (int)g.routes.size() ? g.routes[route].preferred : 0; }

int TotalSpots( void )
{
	int n = 0;
	for( const Route &r : g.routes )
		n += (int)r.spots.size();
	return n;
}

bool TakeSpot( int slot, int route, Spot &out )
{
	if( slot < 1 || slot >= 33 || route < 0 || route >= (int)g.routes.size())
		return false;
	Release( slot );
	Route &rt = g.routes[route];
	// the spots already held (any route): a mate within kSpreadU is refused
	std::vector<int> free;
	for( size_t i = 0; i < rt.spots.size(); i++ )
	{
		bool ok = true;
		for( int s = 1; s < 33 && ok; s++ )
		{
			if( g.slotRoute[s] < 0 || g.slotSpot[s] < 0 )
				continue;
			const Spot &m = g.routes[g.slotRoute[s]].spots[g.slotSpot[s]];
			if(( m.pos - rt.spots[i].pos ).Length() < ra::kSpreadU )
				ok = false;
		}
		if( ok )
			free.push_back( (int)i );
	}
	if( free.empty())
		return false;
	// H155: spots that see at most 15 m down the route come first, 15-40 m only when the route has no free short one
	bool anyPreferred = false;
	for( int i : free )
		if( rt.spots[i].preferred )
			anyPreferred = true;
	if( anyPreferred )
		free.erase( std::remove_if( free.begin(), free.end(), [&]( int i ) { return !rt.spots[i].preferred; } ), free.end());
	// the best three at random
	const int top = (int)free.size() < 3 ? (int)free.size() : 3;
	const int pick = free[(int)RANDOM_LONG( 0, top - 1 )];
	g.slotRoute[slot] = route;
	g.slotSpot[slot] = pick;
	rt.ambushers++;
	out = rt.spots[pick];
	return true;
}

int SpotOf( int slot ) { return slot >= 1 && slot < 33 ? g.slotRoute[slot] : -1; }

bool SpotOfSlot( int slot, Spot &out )
{
	if( slot < 1 || slot >= 33 || g.slotRoute[slot] < 0 )
		return false;
	out = g.routes[g.slotRoute[slot]].spots[g.slotSpot[slot]];
	return true;
}

void Release( int slot )
{
	if( slot < 1 || slot >= 33 || g.slotRoute[slot] < 0 )
		return;
	g.routes[g.slotRoute[slot]].ambushers--;
	g.slotRoute[slot] = -1;
	g.slotSpot[slot] = -1;
}

int AmbushersOn( int route ) { return route >= 0 && route < (int)g.routes.size() ? g.routes[route].ambushers : 0; }
}
