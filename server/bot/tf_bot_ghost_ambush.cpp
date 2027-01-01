/*
tf_bot_ghost_ambush.cpp - Tactical Force P15cu.6: the hold spots of a ghost bot (CTfBot members)
D6.6: on a map with no mission the ghost bots are spread over ambush spots 3-10 m off the route from the Special Force spawn to the Rebel spawn, out of the passers' view until they are
near; D6.1: on a bomb map one ghost covers the carrier's site from a spot within 15 m of it. The scoring is tf_bot::AmbushScore (game_shared/bot/tf_bot_ghost_sneak.h).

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
#include "tf_ghost_server.h"
#include "tf_teams.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_team.h"
#include "tf_hostage_server.h"
#include <math.h>

using namespace tf_bot;

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_ghost_b_cvar;
static bool SneakBOn( void ) { return tf_dev_ghost_b_cvar.value > 0.0f; }
#else
static bool SneakBOn( void ) { return true; }
#endif

namespace
{
constexpr int kMaxRoute = 160, kMaxSpots = 160;
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr float kEyeUp = 64.0f, kBackM1 = 8.0f, kBackM2 = 12.0f, kBackM3 = 15.0f;

struct Spot { int node; float distToRouteU; bool seen, corner; Vector pos, look; int route; };
constexpr int kMaxRoutes = 3;
struct Route { int n = 0; Vector pts[kMaxRoute]; };

// the route and the candidate spots, built once per round (the first ghost bot that asks)
struct Board
{
	int round = -1, generation = -1;
	bool haveSpawns = false, routeDone = false, spotsDone = false, routeFailed = false;
	Vector sfSpawn = Vector( 0, 0, 0 ), rebSpawn = Vector( 0, 0, 0 );
	int nRoutes = 0, routesAsked = 0;		// P15cu.6b: route 0 = the Special Force spawn to the Rebel spawn, then one to each bomb site (a mission map with ambushers: every way the Special Force walk)
	Route routes[kMaxRoutes];
	int nSpots = 0;
	Spot spots[kMaxSpots];
	Vector claim[33];
	bool claimed[33] = {};
	int claimRoute[33] = {};
};
Board g_board;

void NewRound( int round )
{
	if( g_board.round == round && g_board.generation == tf_nav_world::Generation())
		return;
	const int keepRound = round;
	g_board = Board();
	g_board.round = keepRound;
	g_board.generation = tf_nav_world::Generation();
}

float DistToRoute( const Vector &p, int &idx, int &rt )
{
	float best = 1e9f;
	idx = -1;
	rt = 0;
	for( int r = 0; r < g_board.nRoutes; r++ )
		for( int i = 0; i < g_board.routes[r].n; i++ )
		{
			if( fabsf( g_board.routes[r].pts[i].z - p.z ) > 96.0f )
				continue;
			const float d = ( g_board.routes[r].pts[i] - p ).Length2D();
			if( d < best )
			{
				best = d;
				idx = i;
				rt = r;
			}
		}
	return best;
}

// the route point `backU` of walking before index i of route r (towards the Special Force spawn)
int BackIndex( int r, int i, float backU )
{
	float walked = 0.0f;
	int k = i;
	while( k > 0 && walked < backU )
	{
		walked += ( g_board.routes[r].pts[k] - g_board.routes[r].pts[k - 1] ).Length2D();
		k--;
	}
	return k;
}

bool ClearLine( const Vector &a, const Vector &b )
{
	TraceResult tr;
	UTIL_TraceLine( a, b, ignore_monsters, ignore_glass, nullptr, &tr );
	return tr.flFraction >= 0.99f;
}
}

// one pass of the board: the spawns (the teams' positions at the round start), the route, the scored spots. Returns true when the spots are ready
static bool BuildBoard( CBasePlayer *pl, int round, tf_nav::EdgeBlacklist *bl, float now )
{
	NewRound( round );
	Board &b = g_board;
	if( !b.haveSpawns )
	{
		Vector sf = g_vecZero, rb = g_vecZero;
		int ns = 0, nr = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || !p->IsAlive())
				continue;
			if( p->m_tfTeam == tf_teams::Team::SpecialForce )
			{
				sf = sf + p->pev->origin;
				ns++;
			}
			else if( p->m_tfTeam == tf_teams::Team::Rebel )
			{
				rb = rb + p->pev->origin;
				nr++;
			}
		}
		if( ns == 0 || nr == 0 )
			return false;
		b.sfSpawn = sf * ( 1.0f / ns );
		b.rebSpawn = rb * ( 1.0f / nr );
		b.haveSpawns = true;
	}
	if( !b.routeDone )
	{
		const tf_nav::AbilityMask mask = tf_bot_nav::kMask;
		const int from = tf_nav_world::NearestReachableNode( b.sfSpawn + Vector( 0, 0, -36 ), mask, pl->edict());
		if( from < 0 )
		{
			b.routeDone = b.spotsDone = b.routeFailed = true;
			ALERT( at_console, "TFBOT ghost-ambush route=none (no node near a spawn)\n" );
			return false;
		}
		// the goals: the Rebel spawn, then up to two bomb sites (P15cu.6b: the Special Force of a bomb map walk to a site, not to the Rebel spawn)
		Vector goals[kMaxRoutes];
		int ng = 0;
		goals[ng++] = b.rebSpawn;
		for( int s = 0; SneakBOn() && s < tf_bot_map::SiteCount() && ng < kMaxRoutes; s++ )
			goals[ng++] = tf_bot_map::Centre( s );
		while( b.routesAsked < ng )
		{
			const int to = tf_nav_world::NearestReachableNode( goals[b.routesAsked] + Vector( 0, 0, -36 ), mask, pl->edict());
			if( to < 0 )
			{
				b.routesAsked++;
				continue;
			}
			tf_nav::Path *path = new tf_nav::Path();
			const tf_nav::SearchResult res = tf_nav_world::FindPath( from, to, mask, bl, now, *path );
			if( res == tf_nav::SearchResult::Busy )
			{
				delete path;
				return false;
			}
			if( res == tf_nav::SearchResult::Found && b.nRoutes < kMaxRoutes )
			{
				const tf_nav::Graph &gr = tf_nav_world::Graph();
				const int step = path->count > kMaxRoute ? ( path->count + kMaxRoute - 1 ) / kMaxRoute : 1;
				Route &r = b.routes[b.nRoutes++];
				for( int k = 0; k < path->count && r.n < kMaxRoute; k += step )
					r.pts[r.n++] = tf_nav_world::ToVector( gr.At( path->nodes[k] ).floor );
				ALERT( at_console, "TFBOT ghost-ambush route=%d points=%d length=%.0f m\n", b.nRoutes - 1, r.n, r.n > 1 ? ( r.pts[0] - r.pts[r.n - 1] ).Length() / kUnitsPerMeter : 0.0f );
			}
			delete path;
			b.routesAsked++;
		}
		if( b.nRoutes == 0 )
		{
			b.routeDone = b.spotsDone = b.routeFailed = true;
			ALERT( at_console, "TFBOT ghost-ambush route=none (no path between the spawns)\n" );
			return false;
		}
		b.routeDone = true;
	}
	if( !b.spotsDone )
	{
		const tf_nav::Graph &gr = tf_nav_world::Graph();
		const int total = gr.Count();
		const int stride = total > 4 * kMaxSpots ? total / ( 4 * kMaxSpots ) : 1;
		const float lo = kAmbushMinM * kUnitsPerMeter, hi = kAmbushMaxM * kUnitsPerMeter;
		float hostStarts[32][3];
		const int nStarts = tf_hostage_server::RecordOrigins( hostStarts, 32 );		// P15cx.4 (H142): no spot within 15 m of a hostage start position
		for( int node = 0; node < total && b.nSpots < kMaxSpots; node += stride )
		{
			const Vector fl = tf_nav_world::ToVector( gr.At( node ).floor );
			int ri;
			int rt;
			const float d = DistToRoute( fl, ri, rt );
			if( ri < 0 || d < lo || d > hi )
				continue;
			float toStart = 1e30f;
			for( int h = 0; h < nStarts; h++ )
				toStart = fminf( toStart, ( fl - Vector( hostStarts[h][0], hostStarts[h][1], hostStarts[h][2] )).Length());
			if( toStart < kGhostKeepAwayM * kUnitsPerMeter )
				continue;
			// the passers walk from the Special Force spawn: a spot is seen when the route 8, 12 or 15 m before it has a clear line to it inside the 50 degree view along the route
			const float backs[3] = { kBackM1 * kUnitsPerMeter, kBackM2 * kUnitsPerMeter, kBackM3 * kUnitsPerMeter };
			bool seen = false, anyClear = false;
			const Vector me = fl + Vector( 0, 0, 40.0f );
			for( int q = 0; q < 3 && !seen; q++ )
			{
				const Route &R = b.routes[rt];
				const int pi = BackIndex( rt, ri, backs[q] );
				const int ni = pi + 1 < R.n ? pi + 1 : pi;
				Vector dir = R.pts[ni] - R.pts[pi];
				dir.z = 0.0f;
				Vector to = fl - R.pts[pi];
				to.z = 0.0f;
				if( dir.Length() < 1.0f || to.Length() < 1.0f )
					continue;
				const bool clear = ClearLine( R.pts[pi] + Vector( 0, 0, kEyeUp ), me );
				anyClear = anyClear || clear;
				const float cosA = DotProduct( dir.Normalize(), to.Normalize());
				if( clear && acosf( bound( -1.0f, cosA, 1.0f )) * kRad2Deg <= kSfViewHalfDeg )
					seen = true;
			}
			Spot &s = b.spots[b.nSpots++];
			s.node = node;
			s.distToRouteU = d;
			s.seen = seen;
			s.corner = !anyClear;		// no line to the route 8 to 15 m before: it sees the passers only when they are near
			s.pos = fl;
			s.look = b.routes[rt].pts[ri];
			s.route = rt;
		}
		b.spotsDone = true;
		ALERT( at_console, "TFBOT ghost-ambush spots=%d of %d nodes\n", b.nSpots, total );
	}
	return b.nSpots > 0;
}

// the choice of the hold spot, every 10 Hz step
void CTfBot::GhostSpotUpdate( CBasePlayer *pl, float now, bool active )
{
	GhostRebel &g = m_gr;
	const int me = ENTINDEX( m_edict );
	if( !active )
	{
		if( g.spotKind != 0 && me > 0 && me < 33 )
			g_board.claimed[me] = false;
		g.spotKind = 0;
		g.spotNode = -1;
		g.spotArrived = false;
		g.spotRoute = false;
		return;
	}
	MissionFacts f = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( tf_mode::Active())
		tf_mode::Active()->GetMissionFacts( f );
	if( f.phase != Phase::Live && f.phase != Phase::Freeze )
	{
		g.spotKind = 0;
		return;
	}
	NewRound( f.round );
	if( g.spotRound != f.round )
	{
		g.spotRound = f.round;
		g.spotKind = 0;
		g.spotNode = -1;
		g.spotArrived = false;
	}
	// P15cx.4 (H142): in a Ghost hostage match every ghost bot holds a spot: its route spot (tf_bot_team) or, with none, the no-mission spots
	const bool hostageAmbush = g.mission == GhostMission::Hostage && tf_bot_team::HostageGhostMatch() && tf_bot_team::HostageAmbushMode();
	const int want = ( g.mission == GhostMission::None && !HasC4( pl )) || hostageAmbush ? 1 : ( g.sneakWhy == GhostTargetWhy::PlantCover || g.spotWant == 2 ? 2 : 0 );
	if( want != g.spotKind )
	{
		if( g.spotKind != 0 && me > 0 && me < 33 )
			g_board.claimed[me] = false;
		g.spotKind = 0;
		g.spotNode = -1;
		g.spotArrived = false;
	}
	if( want == 0 )
		return;
	// an ambusher leaves a spot where nobody came in 45 s, or when a player sees it
	if( g.spotKind == 1 && g.spotArrived && !g.spotRoute && ( now - g.spotArrivedAt > kAmbushRepickS || g.viewCount > 0 ))
	{
		ALERT( at_console, "TFBOT ghost-ambush slot=%d spot=%d leaves why=%s\n", m_index, g.spotNode, g.viewCount > 0 ? "seen" : "no-passer" );
		if( me > 0 && me < 33 )
			g_board.claimed[me] = false;
		g_board.claim[me > 0 && me < 33 ? me : 0] = g.spotPos;		// the old spot stays as a claim of nobody: the next pick avoids it by the 8 m rule only while claimed
		g.spotKind = 0;
		g.spotArrived = false;
		g.spotNode = -1;
	}
	if( g.spotKind == want && g.spotRoute && !g.spotArrived && now - g.spotSince > 50.0f )
		g.spotSince = now;		// a route spot is the team's: the walk goes on
	if( g.spotKind == want && now - g.spotSince > 50.0f && !g.spotArrived )
	{
		// it did not get there: another spot
		ALERT( at_console, "TFBOT ghost-ambush slot=%d spot=%d unreachable\n", m_index, g.spotNode );
		g.spotKind = 0;
		g.spotNode = -1;
	}
	if( hostageAmbush && g.spotKind == 1 && !g.spotRoute )
	{
		Vector rp, rl;
		int rr;
		if( tf_bot_team::HostageAmbushSpot( m_index, rp, rl, rr ))
		{
			if( me > 0 && me < 33 )
				g_board.claimed[me] = false;
			g.spotKind = 0;		// the team gave this ghost a route spot after it took a board spot (the freeze): the route spot wins
		}
	}
	if( g.spotKind == want )
		return;
	if( want == 2 )
	{
		const Vector centre = g.spotLook;
		int nodes[48];
		const int n = tf_bot_map::CampAround( centre, nodes, 48 );
		int best = -1;
		float bestScore = 1e9f;
		for( int i = 0; i < n; i++ )
		{
			const Vector fl = tf_bot_map::Floor( nodes[i] );
			const float d = ( fl - centre ).Length2D() / kUnitsPerMeter;
			if( d < 4.0f || d > kPlantCoverM )
				continue;
			const float score = fabsf( d - 9.0f );
			if( score < bestScore )
			{
				bestScore = score;
				best = nodes[i];
			}
		}
		if( best < 0 )
			return;
		g.spotKind = 2;
		g.spotNode = best;
		g.spotPos = tf_bot_map::Floor( best );
		g.spotSince = now;
		g.spotArrived = false;
		ALERT( at_console, "TFBOT ghost-target slot=%d target=0 why=plant-cover spot=%d dist-site=%.1f\n", m_index, best, ( g.spotPos - centre ).Length2D() / kUnitsPerMeter );
		return;
	}
	g.spotRoute = false;
	if( hostageAmbush )
	{
		Vector rp, rl;
		int rr;
		if( tf_bot_team::HostageAmbushSpot( m_index, rp, rl, rr ))
		{
			g.spotKind = 1;
			g.spotNode = -2 - rr;
			g.spotPos = rp;
			g.spotLook = rl;
			g.spotSince = now;
			g.spotArrived = false;
			g.spotRoute = true;
			return;
		}
	}
	if( !tf_bot_nav::Available())
		return;
	if( !BuildBoard( pl, f.round, &m_blacklist, now ))
		return;
	Board &b = g_board;
	int best = -1;
	float bestScore = -1.0f;
	int use[kMaxRoutes] = {};		// P15cu.6b: the mates' spots per route: the next bot takes the least watched route
	for( int k = 1; k < 33; k++ )
		if( k != me && b.claimed[k] && b.claimRoute[k] >= 0 && b.claimRoute[k] < kMaxRoutes )
			use[b.claimRoute[k]]++;
	int minUse = 1 << 20;
	for( int r = 0; r < b.nRoutes; r++ )
		minUse = use[r] < minUse ? use[r] : minUse;
	for( int i = 0; i < b.nSpots; i++ )
	{
		const Spot &s = b.spots[i];
		if( s.node == g.spotNode )
			continue;
		float mate = 1e9f;
		for( int k = 1; k < 33; k++ )
			if( k != me && b.claimed[k] )
				mate = fminf( mate, ( b.claim[k] - s.pos ).Length2D());
		const AmbushCand c = { s.distToRouteU, s.seen, s.corner, mate };
		const float sc = AmbushScore( c ) + RANDOM_FLOAT( 0.0f, 0.4f ) + ( SneakBOn() && use[s.route] == minUse ? 0.8f : 0.0f );
		if( AmbushScore( c ) >= 0.0f && sc > bestScore )
		{
			bestScore = sc;
			best = i;
		}
	}
	if( best < 0 )
		return;
	const Spot &s = b.spots[best];
	g.spotKind = 1;
	g.spotNode = s.node;
	g.spotPos = s.pos;
	g.spotLook = s.look;
	g.spotSince = now;
	g.spotArrived = false;
	if( me > 0 && me < 33 )
	{
		b.claimed[me] = true;
		b.claim[me] = s.pos;
		b.claimRoute[me] = s.route;
	}
	ALERT( at_console, "TFBOT ghost-ambush slot=%d spot=%d route=%d dist-route=%.1f corner=%d\n", m_index, s.node, s.route, s.distToRouteU / kUnitsPerMeter, s.corner ? 1 : 0 );
}

// the walk to the spot, then the crouched hold facing the route (or the site)
bool CTfBot::GhostSpotMove( CBasePlayer *pl, float dt )
{
	GhostRebel &g = m_gr;
	if( g.spotKind == 0 )
		return false;
	const float now = gpGlobals->time;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const float flat = ( g.spotPos - feet ).Length2D();
	if( flat > 48.0f || fabsf( g.spotPos.z - feet.z ) > 80.0f )
	{
		g.spotArrived = false;
		WalkTo( pl, g.spotPos, dt, false, true );
		return true;
	}
	if( !g.spotArrived )
	{
		g.spotArrived = true;
		g.spotArrivedAt = now;
		ALERT( at_console, "TFBOT ghost-ambush slot=%d spot=%d arrived kind=%d after=%.1f\n", m_index, g.spotNode, g.spotKind, now - g.spotSince );
	}
	Look( pl, g.spotLook, dt, 1.0f );
	m_triggerDown = false;
	Send( pl, 0.0f, 0.0f, 0.0f, tf_bot::kBtnDuck, dt );
	g.stillNow = true;
	return true;
}
