/*
tf_bot_zombie_run.cpp - Tactical Force P15ci.5: the human bots of a Zombie match (CTfBot members and the per-round groups)
During the countdown the living human bots form groups of up to 4 and walk to a camp spot (a zombie-mode camp waypoint, else a high cover or sniper spot with few ways in), where they stand or
crouch together; at its end every bot is a holder (P15ci.5c: no roll; high ground first; only an aggressive bot hunts, after its group had no zombie contact for 45 s); a neutral bot that was infected
in 2 rounds is defensive for the rest of the match (Z28); a bot backs away from a zombie closer than 8 m while firing and chooses its fire mode by "grouped or alone" (Z30).
The pure rules are in game_shared/bot/tf_bot_zombie.h. Only a human-side bot of a Zombie match is touched; every other bot and game play is unchanged.
See TACTICAL_FORCE.md "Bots in a Zombie match (P15ci.5)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_zombie_server.h"
#include "weapons/tf_speed.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_search.h"
#include "nav/tf_nav_climb_server.h"
#include "bot/tf_bot_learn.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_steer.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <vector>
#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_bot_zombie_quiet_cvar;	// tf_bot_manager.cpp
extern cvar_t tf_dev_bot_climb_careful_cvar;	// tf_bot_manager.cpp
#endif

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr int kPlanTries = 20;
constexpr float kHoldHeightU = 48.0f;		// P15ci.5c: a bot more than this above or below its place is not at it (the street under the west balcony is 2 m from the deck node on the map)
constexpr float kArriveU = 32.0f, kLeaveU = 160.0f, kDirectMaxU = 200.0f;		// at a camp node within 48 u; walks back when pushed beyond 96 u
constexpr float kGroupU = kGroupRadiusM * kUnitsPerMeter;
constexpr int kMaxP = 33;
constexpr int kTopSpots = 10;
constexpr float kNearShare = 0.85f;		// P15ci.5b: the first pass of a tier offers a bot only the spots within this share of its budget
constexpr float kNewsNearM = 15.0f;		// P15ci.5c: a heard noise or a hit counts as zombie news when a living zombie is within this of it
constexpr int kMaxTierNodes = 48, kMaxMeetNodes = 40, kMaxCands = kMaxTierNodes + kMaxMeetNodes, kTier2PerBot = 6, kMaxSearches = 1400;		// P15ci.5b: the candidate spots of one tier, the tier-2 spots a bot offers, the route searches of one build

Vector FeetOf( CBasePlayer *pl ) { return pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ); }

CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	return ( e && e->IsPlayer()) ? (CBasePlayer *)e : nullptr;
}

// the nearest living zombie to a point (3D), its index (0 none) and distance
int NearestZombie( const Vector &from, float &distU, CBasePlayer *except = nullptr )
{
	int best = 0;
	distU = 1e9f;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = PlayerAt( i );
		if( !o || o == except || !o->IsAlive() || !tf_zombie_server::IsZombie( o ))
			continue;
		const float d = ( o->pev->origin - from ).Length();
		if( d < distU )
		{
			distU = d;
			best = i;
		}
	}
	return best;
}
}

// ================= the groups and spots of a round (tf_bot_zombie_server.h) =================
namespace tf_bot_zombie_server
{
namespace
{
struct Slot
{
	int serial = -1, group = -1, slot = -1, node = -1;
	Vector pos = Vector( 0, 0, 0 );
	float cost = 0.0f;
	int rev = 0;
	bool trip = false;		// P15ci.5d: the trip this bot sets out on at the build (a high spot of the countdown): its key, learned time and chance
	float t80 = 0.0f, p = 0.0f;
	tf_bot_learn::TripKey key = {};
};
Slot g_slot[kMaxP];
Group g_group[kMaxGroups];
int g_nGroups = 0, g_serial = 0;
bool g_inCd = false, g_over = false, g_built = false;
float g_cdStart = 0.0f, g_lateAt = 0.0f, g_endedAt = -1.0f, g_contactAt[kMaxGroups];		// P15ci.5c: the countdown's end, the last zombie contact of each group

bool g_badSpot[tf_nav::kMaxNodes];		// P15ci.5b: a spot a member's live plan could not reach (the build's own search ignores the learned stuck links): not offered again on this map

// ---- P15ci.5c (D1, D2): the high-ground spots of the map, once per map ----
constexpr int kMaxHigh = 64, kHighCands = 40;
constexpr float kPlatformRadiusM = 12.0f, kPlatformBandU = 48.0f, kHighSpacingM = 3.0f, kOverlookEyeU = 56.0f, kOverlookDownU = 1024.0f;
HighSpot g_high[kMaxHigh];
int g_nHigh = 0;
bool g_highBuilt = false;

// (c) room for a group: 3 of 8 points 48 u around the node have floor within 8 u of the node's floor, and the standing hull fits at the node
bool SpotHasRoom( const Vector &f )
{
	int with = 0;
	for( int k = 0; k < 8; k++ )
	{
		const float a = (float)k * 45.0f / kRad2Deg;
		const Vector p = f + Vector( cosf( a ), sinf( a ), 0.0f ) * 48.0f;
		TraceResult tr;
		UTIL_TraceLine( p + Vector( 0, 0, 18 ), p - Vector( 0, 0, 40 ), ignore_monsters, nullptr, &tr );
		if( tr.flFraction < 1.0f && !tr.fStartSolid && fabsf( tr.vecEndPos.z - f.z ) <= 8.0f )
			with++;
	}
	TraceResult hull;
	UTIL_TraceHull( f + Vector( 0, 0, 36 ), f + Vector( 0, 0, 36 ), ignore_monsters, human_hull, nullptr, &hull );
	return !hull.fStartSolid && !hull.fAllSolid && HasRoom( with, 8 );
}

// P15ci.5c: a place a bot holds must not be on a ledge: in 8 directions a wall or a railing stops a walk of kEdgeMarginU, or there is floor within 24 u below the point that far out
constexpr float kEdgeMarginU = 56.0f;
bool EdgeSafe( const Vector &f )
{
	for( int k = 0; k < 8; k++ )
	{
		const float a = (float)k * 45.0f / kRad2Deg;
		const Vector p = f + Vector( cosf( a ), sinf( a ), 0.0f ) * kEdgeMarginU;
		TraceResult w, dn;
		UTIL_TraceHull( f + Vector( 0, 0, 36 ), p + Vector( 0, 0, 36 ), ignore_monsters, human_hull, nullptr, &w );
		if( w.flFraction < 1.0f )
			continue;
		UTIL_TraceLine( p + Vector( 0, 0, 18 ), p - Vector( 0, 0, 60 ), ignore_monsters, nullptr, &dn );
		if( dn.flFraction >= 1.0f || f.z - dn.vecEndPos.z > 24.0f )
			return false;
	}
	return true;
}

// (b) it overlooks a drop: of 16 directions from the eye, the open ones (1 m clear) are sampled 1, 2 and 3 m out (before any wall) with a down trace; the largest drop below the node's floor
float SpotOverlook( const Vector &f )
{
	float drops[16];
	const Vector eye = f + Vector( 0, 0, kOverlookEyeU );
	for( int k = 0; k < 16; k++ )
	{
		drops[k] = -1.0f;
		const float a = (float)k * 22.5f / kRad2Deg;
		const Vector dir( cosf( a ), sinf( a ), 0.0f );
		for( int m = 1; m <= 3; m++ )
		{
			const Vector p = eye + dir * ( (float)m * kUnitsPerMeter );
			TraceResult h, dn;
			UTIL_TraceLine( eye, p, ignore_monsters, nullptr, &h );
			if( h.flFraction < 1.0f )
				break;
			UTIL_TraceLine( p, p - Vector( 0, 0, kOverlookDownU + kOverlookEyeU ), ignore_monsters, nullptr, &dn );
			const float drop = dn.flFraction >= 1.0f ? kOverlookDownU : f.z - dn.vecEndPos.z;
			if( drop > drops[k] )
				drops[k] = drop;
		}
	}
	return OverlookDropU( drops, 16 );
}

// the platform of a node: the nodes reached over links within kPlatformBandU of its floor and kPlatformRadiusM of it; the ways in are the links into it from outside
void SpotWays( int node, int &walk, int &jump )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	std::vector<char> in( g.Count(), 0 );
	std::vector<int> q;
	const Vector f0 = tf_nav_world::ToVector( g.At( node ).floor );
	in[node] = 1;
	q.push_back( node );
	for( size_t h = 0; h < q.size(); h++ )
	{
		const tf_nav::Node &nd = g.At( q[h] );
		for( int l = 0; l < nd.linkCount; l++ )
		{
			const int v = nd.links[l].to;
			if( !g.Valid( v ) || in[v] )
				continue;
			const Vector fv = tf_nav_world::ToVector( g.At( v ).floor );
			if( fabsf( fv.z - f0.z ) <= kPlatformBandU && ( fv - f0 ).Length2D() <= kPlatformRadiusM * kUnitsPerMeter )
			{
				in[v] = 1;
				q.push_back( v );
			}
		}
	}
	walk = jump = 0;
	for( int k = 0; k < g.Count(); k++ )
	{
		if( in[k] )
			continue;
		const tf_nav::Node &nd = g.At( k );
		for( int l = 0; l < nd.linkCount; l++ )
			if( g.Valid( nd.links[l].to ) && in[nd.links[l].to] )
			{
				if( nd.links[l].flags & ( tf_nav::kLinkJump | tf_nav::kLinkDouble ))
					jump++;
				else
					walk++;
			}
	}
}

tf_bot_learn::Store g_emptyStore;		// the route model alone: record-only mode, or no learning (single-player never gets here)

constexpr float kBestShare = 0.8f;		// P15ci.5d (C1): the "best high ground" of pass A: the spots scoring at least this share of the best score

bool Live( void ) { return CountdownOver(); }
}

// P15ci.5d (B3): the learned estimate of a route: its tight climb links (the store's chance and time, else the prior) and the trip's own record
tf_bot_learn::TripEstimate EstimatePath( const tf_nav::Path &p, float runSpeed, tf_bot_learn::Phase ph, const tf_bot_learn::TripKey &key )
{
	tf_bot_learn::Store &st = tf_nav_climb::Decide() ? tf_nav_climb::Learn() : g_emptyStore;
	tf_bot_learn::LinkEstimate links[16];
	int nl = 0;
	for( int i = 0; i + 1 < p.count && nl < 16; i++ )
	{
		float rise = 0.0f;
		if( tf_nav_climb::TightLinkOf( p.nodes[i], p.nodes[i + 1], rise ))
			links[nl++] = st.Link( tf_nav_climb::KeyOf( p.nodes[i], p.nodes[i + 1] ));
	}
	tf_bot_learn::TripRecView rec;
	const bool have = st.Trip( key, rec );
	return tf_bot_learn::EstimateTrip( p.cost, runSpeed, st.WalkFactor(), links, nl, ph, have ? &rec : nullptr );
}

float TripAvailS( bool live, float since )
{
	if( !live )
		return fmaxf( 0.0f, (float)tf_zombie_server::CountdownLeft() + kLateWalkS );
	return fmaxf( 0.0f, kLateWalkS - since );		// the late walk's rest
}

namespace
{
void BuildHighSpots( void )
{
	g_highBuilt = true;
	g_nHigh = 0;
	if( !tf_bot_nav::Available())
		return;
	const clock_t t0 = clock();
	const tf_nav::Graph &g = tf_nav_world::Graph();
	std::vector<int> compCount( g.Count() + 1, 0 );
	int mainComp = -1;
	for( int i = 0; i < g.Count(); i++ )
	{
		const int c = tf_bot_nav::Component( i );
		if( c >= 0 && c < (int)compCount.size())
			compCount[c]++;
	}
	for( int c = 0; c < (int)compCount.size(); c++ )
		if( mainComp < 0 || compCount[c] > compCount[mainComp] )
			mainComp = c;
	std::vector<HighSpot> all;
	int pre = 0, nFiltered = 0;
	for( int i = 0; i < g.Count(); i++ )
	{
		if( tf_bot_nav::Component( i ) != mainComp )
			continue;
		const Vector f = tf_nav_world::ToVector( g.At( i ).floor );
		bool lower = false;		// (a) the cheap pre-filter: a graph node within 6 m horizontally lies at least 96 u lower
		for( int k = 0; k < g.Count() && !lower; k++ )
		{
			const Vector fk = tf_nav_world::ToVector( g.At( k ).floor );
			lower = f.z - fk.z >= kHighGroundMinU && ( fk - f ).Length2D() <= kReliefRadiusM * kUnitsPerMeter;
		}
		if( !lower )
			continue;
		pre++;
		if( !SpotHasRoom( f ) || !EdgeSafe( f ))
			continue;
		const float drop = SpotOverlook( f );
		if( drop < kHighGroundMinU )
			continue;
		int walk = 0, jump = 0;
		SpotWays( i, walk, jump );
		HighSpot s = { i, drop, WaysIn( walk, jump ), 0.0f };
		s.score = HighGroundScore( s.dropU, s.waysIn );
		if( s.score >= 0.0f && FewWaysIn( s.waysIn ))
			all.push_back( s );
	}
	nFiltered = (int)all.size();
	// the best score first, kHighSpacingM apart (the assignment spaces the spots by 6 m itself; the extra nodes are the members' places and the fallbacks)
	for( ;; )
	{
		int best = -1;
		for( int k = 0; k < (int)all.size(); k++ )
			if( all[k].node >= 0 && ( best < 0 || all[k].score > all[best].score ))
				best = k;
		if( best < 0 || g_nHigh >= kHighCands )
			break;
		const Vector fb = tf_nav_world::ToVector( g.At( all[best].node ).floor );
		g_high[g_nHigh++] = all[best];
		all[best].node = -1;
		for( int k = 0; k < (int)all.size(); k++ )
			if( all[k].node >= 0 && ( tf_nav_world::ToVector( g.At( all[k].node ).floor ) - fb ).Length() < kHighSpacingM * kUnitsPerMeter )
				all[k].node = -1;
	}
	ALERT( at_console, "TFBOT highground map=%s candidates=%d filtered=%d spots=%d best=%d score=%.1f drop=%.0f ways=%.1f ms=%.1f\n", STRING( gpGlobals->mapname ), pre, nFiltered, g_nHigh, g_nHigh ? g_high[0].node : -1, g_nHigh ? g_high[0].score : 0.0f, g_nHigh ? g_high[0].dropU : 0.0f,
		g_nHigh ? g_high[0].waysIn : 0.0f, (float)( clock() - t0 ) * 1000.0f / (float)CLOCKS_PER_SEC );
}

float YawOf( const Vector &d ) { return atan2f( d.y, d.x ) * kRad2Deg; }

// the longest of 8 horizontal views from the spot at eye height: where the group's open approach is
float OpenYaw( const Vector &spot )
{
	float best = -1.0f, yaw = 0.0f;
	for( int k = 0; k < 8; k++ )
	{
		const float a = (float)k * 45.0f / kRad2Deg;
		const Vector from = spot + Vector( 0, 0, 56.0f );
		TraceResult tr;
		UTIL_TraceLine( from, from + Vector( cosf( a ), sinf( a ), 0.0f ) * 2048.0f, ignore_monsters, nullptr, &tr );
		if( tr.flFraction > best )
		{
			best = tr.flFraction;
			yaw = (float)k * 45.0f;
		}
	}
	return yaw;
}

int CampNodes( int *out, int max, const char *&source )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	source = "none";
	if( !tf_bot_nav::Available())
		return 0;
	int n = 0;
	for( int i = 0; i < g.Count() && n < max; i++ )
		if(( g.At( i ).flags & tf_nav::kNodeZmHmCamp ) && tf_bot_nav::Component( i ) >= 0 )
			out[n++] = i;
	if( n > 0 )
	{
		source = "waypoint";
		return n;
	}
	for( int i = 0; i < g.Count() && n < max; i++ )
		if(( g.At( i ).flags & ( tf_nav::kNodeCamp | tf_nav::kNodeSniper )) && tf_bot_nav::Component( i ) >= 0 )
			out[n++] = i;
	if( n > 0 )
		source = tf_nav_world::Source() == tf_nav_source::Source::Waypoints ? "waypoint-camp" : "mesh";
	return n;
}

void Build( void )
{
	g_built = true;
	g_nGroups = 0;
	int ents[32];
	GroupPos pos[32];
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < 32; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !tf_bot_manager::Find( i ) || !tf_zombie_server::IsHuman( p ))
			continue;
		ents[n] = i;
		pos[n] = { p->pev->origin.x, p->pev->origin.y, p->pev->origin.z };
		n++;
	}
	static int cands[tf_nav::kMaxNodes];
	const char *source = "none";
	int ncAll = CampNodes( cands, tf_nav::kMaxNodes, source );
	const float cdLeft = (float)tf_zombie_server::CountdownLeft();
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	tf_nav::Path *path = new tf_nav::Path();
	tf_nav::SearchScratch *scratch = tf_nav::CreateScratch();		// own scratch: the world's search budget per frame is a few paths, this is one pass over the bots once per round
	const clock_t t0 = clock();

	// P15ci.5b: every bot, its start node and its budget (the route it covers in the countdown); the spot is chosen first and the bots go to the spot they can reach
	if( !g_highBuilt )
		BuildHighSpots();
	int startNode[32];
	float budget[32], meanZ = 0.0f, slowest = tf_speed::kBaseMaxSpeed;
	Vector feetOf[32];
	int nodeOfEnt[kMaxP];
	for( int i = 0; i < kMaxP; i++ )
		nodeOfEnt[i] = -1;
	for( int i = 0; i < n; i++ )
	{
		CBasePlayer *p = PlayerAt( ents[i] );
		feetOf[i] = FeetOf( p );
		meanZ += feetOf[i].z / (float)n;
		const float speed = p->pev->maxspeed > 1.0f ? p->pev->maxspeed : tf_speed::kBaseMaxSpeed;
		if( speed < slowest )
			slowest = speed;
		budget[i] = SpotBudgetU( speed, cdLeft );
		startNode[i] = tf_bot_nav::Available() ? tf_nav_world::NearestReachableNode( feetOf[i], tf_bot_nav::kMask, p->edict()) : -1;
		nodeOfEnt[ents[i]] = startNode[i];
	}
	const float runSpeed = slowest * kSpotTravelShare;
	float costOf[kMaxP];
	for( int i = 0; i < kMaxP; i++ )
		costOf[i] = 0.0f;
	int spotNode[32];
	float spotCostU[32], spotScore[32];
	const char *spotSrc[32];
	for( int i = 0; i < n; i++ )
	{
		spotNode[i] = -1;
		spotCostU[i] = 0.0f;
		spotScore[i] = 0.0f;
		spotSrc[i] = "none";
	}
	int searches = 0;
	// one tier of candidate spots: the routes of the bots still without a spot, then the assignment (the spots already given are kept and keep their distance)
	// P15ci.5c (D3): nodeScore != null is the high-ground tier: the spots' own scores, the bots' high budgets, the best score first
	auto Tier = [&]( const int *nodes, int nNodes, const char *src, float budgetScale, const float *nodeScore = nullptr, const float *budgetArr = nullptr )
	{
		if( nNodes <= 0 )
			return;
		static float ocost[32 * kMaxCands];
		static GroupPos cpos[kMaxCands];
		static float cscore[kMaxCands];
		GroupPos taken[32];
		int nTaken = 0;
		for( int i = 0; i < n; i++ )
			if( spotNode[i] >= 0 )
			{
				const Vector f = tf_nav_world::ToVector( gr.At( spotNode[i] ).floor );
				taken[nTaken++] = { f.x, f.y, f.z };
			}
		for( int c = 0; c < nNodes; c++ )
		{
			const Vector f = tf_nav_world::ToVector( gr.At( nodes[c] ).floor );
			cpos[c] = { f.x, f.y, f.z };
			cscore[c] = nodeScore ? nodeScore[c] : CampSpotScore( f.z - meanZ, gr.At( nodes[c] ).linkCount, 0.0f, 20.0f, 100.0f );
		}
		int open[32], map[32], nOpen = 0;
		float obud[32];
		for( int i = 0; i < n; i++ )
		{
			if( spotNode[i] >= 0 || startNode[i] < 0 )
				continue;
			for( int c = 0; c < nNodes; c++ )
			{
				float v = -1.0f;
				if( tf_bot_nav::Component( nodes[c] ) == tf_bot_nav::Component( startNode[i] ) && ( tf_nav_world::ToVector( gr.At( nodes[c] ).floor ) - feetOf[i] ).Length() <= ( budgetArr ? budgetArr[i] : budget[i] * budgetScale ) && searches < kMaxSearches )
				{
					searches++;		// the straight line is the shortest route: a spot farther than the budget in a straight line needs no search
					if( tf_nav::FindPath( gr, startNode[i], nodes[c], tf_bot_nav::kMask, nullptr, *scratch, *path ) == tf_nav::SearchResult::Found )
						v = path->cost;
				}
				ocost[nOpen * nNodes + c] = v;
			}
			obud[nOpen] = budgetArr ? budgetArr[i] : budget[i] * budgetScale;
			open[nOpen] = -1;
			map[nOpen++] = i;
		}
		if( nOpen == 0 )
			return;
		if( budgetScale >= 1.0f && !nodeScore )
		{
			// the full-budget pass first fills the groups that have room (a bot that fits within its whole budget joins a spot already given, up to kGroupMax), so the groups are not left at 1 or 2
			for( int c = 0; c < nNodes; c++ )
			{
				int cnt = 0;
				for( int i = 0; i < n; i++ )
					if( spotNode[i] == nodes[c] )
						cnt++;
				while( cnt > 0 && cnt < kGroupMax )
				{
					int pick = -1;
					for( int k = 0; k < nOpen; k++ )
					{
						const float v = ocost[k * nNodes + c];
						if( open[k] == -1 && v >= 0.0f && v <= obud[k] && ( pick < 0 || v < ocost[pick * nNodes + c] ))
							pick = k;
					}
					if( pick < 0 )
						break;
					open[pick] = c;
					cnt++;
				}
			}
		}
		if( nodeScore )
			AssignHighSpots( ocost, nOpen, nNodes, cpos, cscore, obud, kGroupMax, kSpotSeparationM * kUnitsPerMeter, taken, nTaken, open );
		else
			AssignSpots( ocost, nOpen, nNodes, cpos, cscore, obud, kGroupMax, kSpotSeparationM * kUnitsPerMeter, taken, nTaken, open );
		for( int k = 0; k < nOpen; k++ )
			if( open[k] >= 0 )
			{
				const int i = map[k];
				spotNode[i] = nodes[open[k]];
				spotCostU[i] = ocost[k * nNodes + open[k]];
				spotScore[i] = cscore[open[k]];
				spotSrc[i] = src;
			}
	};
	// tier 0 (P15ci.5d, C1): the high ground of the map first, by what the bots learned: for each bot and each high spot its route, the learned trip time (T80) and chance (P). Pass A: the best high ground
	// (the spots scoring within kBestShare of the best), the best score first, for every bot whose trip passes GoNow( P, T80, countdown left - startup + the late walk ). Pass B: the bots left take the nearest
	// high ground they can reach in time (the cheapest T80 first, the score only breaks a tie); a group in pass B moves up to the best high ground later (the upgrade, C2).
	float spotT80[32], spotP[32];
	const char *spotPass[32];
	for( int i = 0; i < n; i++ )
	{
		spotT80[i] = spotP[i] = 0.0f;
		spotPass[i] = "";
	}
	{
		int hn[kMaxHigh];
		float hs[kMaxHigh], bestScore = 0.0f;
		int nh = 0;
		for( int h = 0; h < g_nHigh; h++ )
			if( !g_badSpot[g_high[h].node] )
			{
				hn[nh] = g_high[h].node;
				hs[nh] = g_high[h].score;
				if( hs[nh] > bestScore )
					bestScore = hs[nh];
				nh++;
			}
		static float t80[32 * kMaxHigh], pOf[32 * kMaxHigh], ucost[32 * kMaxHigh];
		const float availS = fmaxf( 0.0f, cdLeft - kSpotStartupS + kLateWalkS );
		for( int i = 0; i < n; i++ )
		{
			CBasePlayer *p = PlayerAt( ents[i] );
			const float speed = p->pev->maxspeed > 1.0f ? p->pev->maxspeed : tf_speed::kBaseMaxSpeed;
			const float straightU = SpotBudgetU( speed, cdLeft + kLateWalkS );
			const tf_bot_learn::Key3 cell = tf_bot_learn::StartCell( feetOf[i].x, feetOf[i].y, feetOf[i].z );
			for( int h = 0; h < nh; h++ )
			{
				t80[i * nh + h] = -1.0f;
				pOf[i * nh + h] = 0.0f;
				ucost[i * nh + h] = 0.0f;
				if( startNode[i] < 0 || tf_bot_nav::Component( hn[h] ) != tf_bot_nav::Component( startNode[i] ) || ( tf_nav_world::ToVector( gr.At( hn[h] ).floor ) - feetOf[i] ).Length() > straightU || searches >= kMaxSearches )
					continue;
				searches++;
				if( tf_nav::FindPath( gr, startNode[i], hn[h], tf_bot_nav::kMask, nullptr, *scratch, *path ) != tf_nav::SearchResult::Found )
					continue;
				tf_bot_learn::TripKey key = {};
				key.origin = cell;
				key.dest = tf_nav_climb::NodeKey( hn[h] );
				key.phase = tf_bot_learn::Phase::Countdown;
				key.originKind = 0;
				const tf_bot_learn::TripEstimate e = EstimatePath( *path, speed, tf_bot_learn::Phase::Countdown, key );
				ucost[i * nh + h] = path->cost;
				pOf[i * nh + h] = e.P;
				if( tf_bot_learn::GoNow( e.P, e.T80, availS ))
					t80[i * nh + h] = e.T80;
			}
		}
		auto Offer = [&]( const int *idx, int nIdx, bool nearest )
		{
			if( nIdx <= 0 )
				return;
			static float ocost[32 * kMaxHigh], oav[32];
			static GroupPos cpos[kMaxHigh];
			static float cscore[kMaxHigh];
			GroupPos taken[32];
			int nTaken = 0;
			for( int i = 0; i < n; i++ )
				if( spotNode[i] >= 0 )
				{
					const Vector f = tf_nav_world::ToVector( gr.At( spotNode[i] ).floor );
					taken[nTaken++] = { f.x, f.y, f.z };
				}
			for( int c = 0; c < nIdx; c++ )
			{
				const Vector f = tf_nav_world::ToVector( gr.At( hn[idx[c]] ).floor );
				cpos[c] = { f.x, f.y, f.z };
				cscore[c] = hs[idx[c]];
			}
			int open[32], map[32], nOpen = 0;
			for( int i = 0; i < n; i++ )
			{
				if( spotNode[i] >= 0 || startNode[i] < 0 )
					continue;
				for( int c = 0; c < nIdx; c++ )
					ocost[nOpen * nIdx + c] = t80[i * nh + idx[c]];
				oav[nOpen] = availS;
				open[nOpen] = -1;
				map[nOpen++] = i;
			}
			if( nOpen == 0 )
				return;
			if( nearest )
				AssignNearestHighSpots( ocost, nOpen, nIdx, cpos, cscore, oav, kGroupMax, kSpotSeparationM * kUnitsPerMeter, taken, nTaken, open );
			else
				AssignHighSpots( ocost, nOpen, nIdx, cpos, cscore, oav, kGroupMax, kSpotSeparationM * kUnitsPerMeter, taken, nTaken, open );
			for( int k = 0; k < nOpen; k++ )
				if( open[k] >= 0 )
				{
					const int i = map[k], h = idx[open[k]];
					spotNode[i] = hn[h];
					spotCostU[i] = ucost[i * nh + h];
					spotScore[i] = hs[h];
					spotSrc[i] = "high";
					spotT80[i] = t80[i * nh + h];
					spotP[i] = pOf[i * nh + h];
					spotPass[i] = nearest ? "nearest" : "best";
				}
		};
		int idxBest[kMaxHigh], idxAll[kMaxHigh], nBest = 0, nAll = 0;
		for( int h = 0; h < nh; h++ )
		{
			idxAll[nAll++] = h;
			if( hs[h] >= kBestShare * bestScore )
				idxBest[nBest++] = h;
		}
		Offer( idxBest, nBest, false );
		Offer( idxAll, nAll, true );
		for( int i = 0; i < n; i++ )
			if( spotNode[i] >= 0 && !strcmp( spotSrc[i], "high" ))
			{
				Slot &s = g_slot[ents[i]];
				s.trip = true;
				s.t80 = spotT80[i];
				s.p = spotP[i];
				s.key.origin = tf_bot_learn::StartCell( feetOf[i].x, feetOf[i].y, feetOf[i].z );
				s.key.dest = tf_nav_climb::NodeKey( spotNode[i] );
				s.key.phase = tf_bot_learn::Phase::Countdown;
				s.key.originKind = 0;
				ALERT( at_console, "TFBOTZ plan bot=%d spot=%d pass=%s T80=%.1f p=%.2f avail=%.1f route=%.0f score=%.1f\n", ents[i], spotNode[i], spotPass[i], spotT80[i], spotP[i], availS, spotCostU[i], spotScore[i] );
			}
	}
	// tier 1: the camp / sniper / zombie-camp waypoints (the best by their own score when there are more than kMaxTierNodes)
	int tier1[kMaxTierNodes];
	int nt1 = 0;
	for( int c = 0; c < ncAll; c++ )
		if( g_badSpot[cands[c]] )
			cands[c--] = cands[--ncAll];		// a spot a plan could not reach before is out
	if( ncAll <= kMaxTierNodes )
		for( int c = 0; c < ncAll; c++ )
			tier1[nt1++] = cands[c];
	else
	{
		static bool pickedC[tf_nav::kMaxNodes];
		for( int c = 0; c < ncAll; c++ )
			pickedC[c] = false;
		while( nt1 < kMaxTierNodes )
		{
			int bestC = -1;
			float bestS = -1.0f;
			for( int c = 0; c < ncAll; c++ )
			{
				const float s = pickedC[c] ? -2.0f : CampSpotScore( tf_nav_world::ToVector( gr.At( cands[c] ).floor ).z - meanZ, gr.At( cands[c] ).linkCount, 0.0f, 20.0f, 100.0f );
				if( s > bestS )
				{
					bestS = s;
					bestC = c;
				}
			}
			if( bestC < 0 )
				break;
			pickedC[bestC] = true;
			tier1[nt1++] = cands[bestC];
		}
	}
	// zombie-bot-group-4: meeting points join the camp waypoints. The spawns are random over the map, so a camp waypoint is rarely within the budget of three or four bots: for each bot and its
	// 1, 2 and 3 nearest mates the centre is found and the best-scoring waypoint within kMeetSnapM of it (else the nearest waypoint) is a candidate. The assignment still takes the spot the most
	// bots can reach first (at most kGroupMax), so a camp waypoint wins whenever it serves as many bots.
	int tierAll[kMaxCands];
	int ntAll = 0;
	for( int c = 0; c < nt1; c++ )
		tierAll[ntAll++] = tier1[c];
	{
		GroupPos bp[32];
		for( int i = 0; i < n; i++ )
			bp[i] = { feetOf[i].x, feetOf[i].y, feetOf[i].z };
		for( int i = 0; i < n && ntAll < kMaxCands; i++ )
		{
			if( startNode[i] < 0 )
				continue;
			for( int mates = 1; mates < kGroupMax && ntAll < kMaxCands; mates++ )
			{
				GroupPos mc;
				if( !MeetingCentre( bp, n, i, mates, mc, nullptr ))
					break;
				const Vector centreV( mc.x, mc.y, mc.z );
				int bestNode = -1, nearNode = -1;
				float bestS = -1.0f, nearD = 1e9f;
				for( int k = 0; k < gr.Count(); k++ )
				{
					if( tf_bot_nav::Component( k ) != tf_bot_nav::Component( startNode[i] ) || g_badSpot[k] )
						continue;
					const Vector f = tf_nav_world::ToVector( gr.At( k ).floor );
					const float d = ( f - centreV ).Length();
					if( d < nearD )
					{
						nearD = d;
						nearNode = k;
					}
					if( d <= kMeetSnapM * kUnitsPerMeter )
					{
						const float sc = CampSpotScore( f.z - meanZ, gr.At( k ).linkCount, 0.0f, 20.0f, 100.0f );
						if( sc > bestS )
						{
							bestS = sc;
							bestNode = k;
						}
					}
				}
				if( bestNode < 0 )
					bestNode = nearNode;
				if( bestNode < 0 )
					continue;
				bool dup = false;
				for( int u = 0; u < ntAll; u++ )
					if( tierAll[u] == bestNode )
						dup = true;
				if( !dup )
					tierAll[ntAll++] = bestNode;
			}
		}
	}
	Tier( tierAll, ntAll, source, kNearShare );		// the cheap routes first: a bot with slack arrives, a bot at the limit of its budget is a coin flip
	Tier( tierAll, ntAll, source, 1.0f );
	// tier 2: a bot no camp waypoint is within reach of: the best-scoring waypoints within its own budget (high ground, few ways in), so no bot is sent where it cannot arrive
	int unplaced = 0;
	for( int i = 0; i < n; i++ )
		if( spotNode[i] < 0 && startNode[i] >= 0 )
			unplaced++;
	int tier2[kMaxTierNodes];
	int nt2 = 0;
	if( unplaced > 0 )
	{
		for( int i = 0; i < n; i++ )
		{
			if( spotNode[i] >= 0 || startNode[i] < 0 )
				continue;
			int top[kTier2PerBot];
			float topS[kTier2PerBot];
			int nTop = 0;
			for( int k = 0; k < gr.Count(); k++ )
			{
				if( tf_bot_nav::Component( k ) != tf_bot_nav::Component( startNode[i] ))
					continue;
				const Vector f = tf_nav_world::ToVector( gr.At( k ).floor );
				const float d = ( f - feetOf[i] ).Length();
				if( d > budget[i] * kNearShare || d < 3.0f * kUnitsPerMeter )
					continue;
				const float s = CampSpotScore( f.z - meanZ, gr.At( k ).linkCount, 0.0f, 20.0f, 100.0f );
				if( s < 0.0f || g_badSpot[k] )
					continue;
				if( nTop < kTier2PerBot )
				{
					top[nTop] = k;
					topS[nTop++] = s;
				}
				else
				{
					int w = 0;
					for( int q = 1; q < kTier2PerBot; q++ )
						if( topS[q] < topS[w] )
							w = q;
					if( s > topS[w] )
					{
						top[w] = k;
						topS[w] = s;
					}
				}
			}
			for( int q = 0; q < nTop && nt2 < kMaxTierNodes; q++ )
			{
				bool dup = false;
				for( int u = 0; u < nt2; u++ )
					if( tier2[u] == top[q] )
						dup = true;
				if( !dup )
					tier2[nt2++] = top[q];
			}
		}
		Tier( tier2, nt2, "waypoint-near", kNearShare );
		Tier( tier2, nt2, "waypoint-near", 1.0f );
	}
	// the groups: the bots of one spot (the cheapest route first, at most kGroupMax), then the bots with no spot in groups of their own (they hold where they are)
	int grp[32], gSpot[32], ng = 0;
	for( int i = 0; i < n; i++ )
		grp[i] = -1;
	for( int i = 0; i < n; i++ )
	{
		if( spotNode[i] < 0 || grp[i] >= 0 )
			continue;
		grp[i] = ng;
		gSpot[ng++] = spotNode[i];
	}
	GroupPos rest[32];
	int restIdx[32], nRest = 0;
	for( int i = 0; i < n; i++ )
		if( spotNode[i] < 0 )
		{
			rest[nRest] = pos[i];
			restIdx[nRest++] = i;
		}
	int restGrp[32];
	const int nRestGroups = MakeGroups( rest, nRest, restGrp );
	for( int k = 0; k < nRest; k++ )
		grp[restIdx[k]] = ng + restGrp[k];
	for( int k = 0; k < nRestGroups; k++ )
		gSpot[ng + k] = -1;
	for( int i = 0; i < n; i++ )
		if( spotNode[i] >= 0 )
			for( int g = 0; g < ng; g++ )
				if( gSpot[g] == spotNode[i] )
					grp[i] = g;
	ng += nRestGroups;
	for( int i = 0; i < n; i++ )
	{
		costOf[ents[i]] = spotCostU[i];
		if( spotNode[i] < 0 )
			ALERT( at_console, "TFBOTZ nospot bot=%d start-node=%d budget=%.0f pos=%.0f,%.0f,%.0f\n", ents[i], startNode[i], budget[i], pos[i].x, pos[i].y, pos[i].z );
	}
	for( int g = 0; g < ng && g < kMaxGroups; g++ )
	{
		Group &G = g_group[g_nGroups];
		G = Group();
		G.id = g_nGroups;
		Vector centre( 0, 0, 0 );
		// the members, the cheapest route first
		bool taken[32] = {};
		while( G.n < 4 )
		{
			int pick = -1;
			for( int i = 0; i < n; i++ )
				if( grp[i] == g && !taken[i] && ( pick < 0 || spotCostU[i] < spotCostU[pick] ))
					pick = i;
			if( pick < 0 )
				break;
			taken[pick] = true;
			G.members[G.n++] = ents[pick];
			centre = centre + Vector( pos[pick].x, pos[pick].y, pos[pick].z );
			if( gSpot[g] >= 0 )
			{
				G.score = spotScore[pick];
				G.source = spotSrc[pick];
				if( spotCostU[pick] > G.pathU )
					G.pathU = spotCostU[pick];
			}
		}
		if( G.n == 0 )
			continue;
		centre = centre * ( 1.0f / (float)G.n );
		G.node = gSpot[g];
		if( G.node >= 0 )
			G.spot = tf_nav_world::ToVector( gr.At( G.node ).floor );
		else
			G.source = "none";
		// the members' places: the spot node itself, then the nearest other nodes within 3 m at least 1.5 m apart, else a place abreast of the spot (all within 6 m of each other)
		G.lookYaw = G.node >= 0 ? OpenYaw( G.spot ) : 0.0f;
		Vector used[4];
		int nu = 0;
		char list[96] = "";
		for( int m = 0; m < G.n; m++ )
		{
			int node = G.node;
			Vector at = G.spot;
			if( G.node >= 0 && m > 0 )
			{
				float bestD = 1e9f;
				bool found = false;
				for( int i = 0; i < gr.Count(); i++ )
				{
					if( tf_bot_nav::Component( i ) != tf_bot_nav::Component( G.node ))
						continue;
					const Vector f = tf_nav_world::ToVector( gr.At( i ).floor );
					const float d = ( f - G.spot ).Length();
					if( d > 3.0f * kUnitsPerMeter || d >= bestD )
						continue;
					bool tooNear = false;
					for( int u = 0; u < nu; u++ )
						if(( used[u] - f ).Length() < 1.5f * kUnitsPerMeter )
							tooNear = true;
					if( g_badSpot[i] )
						tooNear = true;
					if( !tooNear && !strcmp( G.source, "high" ) && !EdgeSafe( f ))
						tooNear = true;		// P15ci.5c: a member of a high-ground group never stands on a ledge
					// P15ci.5b: the member must have a route to the place (a place it cannot walk to was the "unreachable" of the first runs)
					if( !tooNear && nodeOfEnt[G.members[m]] >= 0 && tf_nav::FindPath( gr, nodeOfEnt[G.members[m]], i, tf_bot_nav::kMask, nullptr, *scratch, *path ) != tf_nav::SearchResult::Found )
						tooNear = true;
					if( !tooNear )
					{
						bestD = d;
						node = i;
						at = f;
						found = true;
					}
				}
				if( !found )
				{
					// abreast of the spot, perpendicular to the look direction: 1.5 m steps, either side, the hull must fit and there must be floor
					const float a = ( G.lookYaw + 90.0f ) / kRad2Deg;
					const Vector side( cosf( a ), sinf( a ), 0.0f );
					for( int k = 1; k <= 6 && !found; k++ )
					{
						const float off = ( ( k + 1 ) / 2 ) * 1.5f * kUnitsPerMeter * ( ( k & 1 ) ? 1.0f : -1.0f );
						const Vector c = G.spot + side * off;
						TraceResult tr, fl;
						UTIL_TraceHull( G.spot + Vector( 0, 0, 36 ), c + Vector( 0, 0, 36 ), ignore_monsters, human_hull, nullptr, &tr );
						if( tr.flFraction < 1.0f )
							continue;
						UTIL_TraceLine( c + Vector( 0, 0, 36 ), c - Vector( 0, 0, 24 ), ignore_monsters, nullptr, &fl );
						if( fl.flFraction >= 1.0f )
							continue;
						bool tooNear = false;
						for( int u = 0; u < nu; u++ )
							if(( used[u] - c ).Length() < 1.0f * kUnitsPerMeter )
								tooNear = true;
						if( !tooNear )
						{
							at = Vector( c.x, c.y, G.spot.z );
							found = true;
						}
					}
				}
			}
			used[nu++] = at;
			Slot &s = g_slot[G.members[m]];
			s.serial = g_serial;
			s.group = G.id;
			s.slot = m;
			s.node = node;
			s.pos = at;
			s.cost = costOf[G.members[m]];
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%d", m ? "," : "", G.members[m] );
		}
		g_nGroups++;
		float hiDrop = 0.0f, hiWays = 0.0f;
		const bool isHigh = G.node >= 0 && !strcmp( G.source, "high" ) && HighInfo( G.node, hiDrop, hiWays );
		ALERT( at_console, "TFBOTZ group id=%d bots=%s spot=%d score=%.1f source=%s path=%.0f height=%.0f eta=%.0fs pos=%.0f,%.0f,%.0f yaw=%.0f%s", G.id, list, G.node, G.score, G.source, G.pathU, G.node >= 0 ? G.spot.z - centre.z : 0.0f, G.pathU / runSpeed, G.spot.x, G.spot.y, G.spot.z, G.lookYaw, isHigh ? "" : "\n" );
		if( isHigh )
			ALERT( at_console, " drop=%.0f ways=%.1f\n", hiDrop, hiWays );
	}
	delete path;
	tf_nav::DestroyScratch( scratch );
	ALERT( at_console, "TFBOTZ groups serial=%d bots=%d groups=%d candidates=%d source=%s countdown=%.0f searches=%d build-ms=%.1f\n", g_serial, n, g_nGroups, ncAll, source, cdLeft, searches, (float)( clock() - t0 ) * 1000.0f / (float)CLOCKS_PER_SEC );
}

void AssignLate( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !tf_bot_manager::Find( i ) || !tf_zombie_server::IsHuman( p ) || g_slot[i].serial == g_serial )
			continue;
		int best = -1;
		float bestD = 1e9f;
		for( int g = 0; g < g_nGroups; g++ )
			if( g_group[g].n < kGroupMax && g_group[g].node >= 0 )
			{
				const float d = ( g_group[g].spot - p->pev->origin ).Length();
				if( d < bestD )
				{
					bestD = d;
					best = g;
				}
			}
		Slot &s = g_slot[i];
		s.serial = g_serial;
		s.group = best;
		s.slot = best >= 0 ? g_group[best].n : -1;
		s.node = best >= 0 ? g_group[best].node : -1;
		if( best >= 0 )
		{
			g_group[best].members[g_group[best].n++] = i;
			ALERT( at_console, "TFBOTZ group-join bot=%d group=%d spot=%d\n", i, best, g_group[best].node );
		}
	}
}
}

void LevelStart( void )
{
	TeamLevelStart();
	g_nGroups = 0;
	g_serial = 0;
	g_inCd = g_over = g_built = false;
	g_highBuilt = false;
	g_nHigh = 0;
	g_endedAt = -1.0f;
	for( int i = 0; i < kMaxP; i++ )
		g_slot[i] = Slot();
	for( int i = 0; i < tf_nav::kMaxNodes; i++ )
		g_badSpot[i] = false;
}

void NoteBadSpot( int node )
{
	if( node >= 0 && node < tf_nav::kMaxNodes )
		g_badSpot[node] = true;
}

void Frame( void )
{
	TeamFrame();		// P15ci.6
	if( !tf_zombie_server::MatchOn())
	{
		g_inCd = false;
		return;
	}
	const bool cd = tf_zombie_server::RoundLive() && tf_zombie_server::Phase() == tf_zombie_rules::ZPhase::Countdown;
	const float now = gpGlobals->time;
	if( cd && !g_inCd )
	{
		g_inCd = true;
		g_over = false;
		g_built = false;
		g_nGroups = 0;
		g_serial++;
		g_cdStart = now;
		g_endedAt = -1.0f;
		g_lateAt = now + 2.0f;
		for( int i = 0; i < kMaxP; i++ )
			g_slot[i] = Slot();
	}
	else if( !cd && g_inCd )
	{
		g_inCd = false;
		g_over = true;
		g_endedAt = now;
		for( int g = 0; g < kMaxGroups; g++ )
			g_contactAt[g] = now;		// P15ci.5c (D6): the quiet clock of every group starts at the countdown's end
		int reached = 0, total = 0, members = 0, membersAt = 0, strictAt = 0, noSpot = 0;
		for( int g = 0; g < g_nGroups; g++ )
		{
			if( g_group[g].node < 0 )
			{
				noSpot += g_group[g].n;
				continue;
			}
			total++;
			bool all = true;
			for( int m = 0; m < g_group[g].n; m++ )
			{
				CBasePlayer *p = PlayerAt( g_group[g].members[m] );
				CTfBot *b = tf_bot_manager::Find( g_group[g].members[m] );
				if( p && p->IsAlive() && b )
				{
					members++;
					if( b->ZombieHoldDistM( p ) <= kArriveU / kUnitsPerMeter )
						strictAt++;
					if( b->ZombieArrived())
						membersAt++;
					else
					{
						all = false;
						b->ZombieLateLog( p );
					}
				}
			}
			if( all )
				reached++;
		}
		ALERT( at_console, "TFBOTZ countdown-end serial=%d groups=%d with-spot=%d all-at-spot=%d members=%d members-at-spot=%d strict-at-place=%d no-spot=%d percent=%d\n", g_serial, g_nGroups, total, reached, members, membersAt, strictAt, noSpot, members > 0 ? membersAt * 100 / members : 0 );
	}
	UpgradeFrame( now );		// P15ci.5d (C2)
	if( g_inCd && !g_built && now >= g_cdStart + 0.5f )
		Build();
	else if( g_inCd && g_built && now >= g_lateAt )
	{
		g_lateAt = now + 1.0f;
		AssignLate();
	}
}

int HighSpots( const HighSpot *&out ) { out = g_high; return g_nHigh; }

bool HighInfo( int node, float &dropU, float &waysIn )
{
	for( int h = 0; h < g_nHigh; h++ )
		if( g_high[h].node == node )
		{
			dropU = g_high[h].dropU;
			waysIn = g_high[h].waysIn;
			return true;
		}
	return false;
}

void NoteZombieContact( int group, float time )
{
	if( group < 0 || group >= kMaxGroups || !( time == time ) || time <= g_contactAt[group] )
		return;
	if( time - g_contactAt[group] >= 10.0f )
		ALERT( at_console, "TFBOTZ quiet-reset group=%d after=%.0fs\n", group, time - g_contactAt[group] );
	g_contactAt[group] = time;
}

float GroupQuietS( int group, float now ) { return ( group >= 0 && group < g_nGroups && g_over ) ? now - g_contactAt[group] : -1.0f; }
float CountdownEndedAt( void ) { return g_over ? g_endedAt : -1.0f; }

int RoundSerial( void ) { return g_serial; }
bool InCountdown( void ) { return g_inCd; }
bool CountdownOver( void ) { return g_over; }
int GroupCount( void ) { return g_nGroups; }
const Group *GroupById( int id ) { return ( id >= 0 && id < g_nGroups ) ? &g_group[id] : nullptr; }
int GroupOf( int e ) { return ( e > 0 && e < kMaxP && g_slot[e].serial == g_serial ) ? g_slot[e].group : -1; }
int MemberSlot( int e ) { return ( e > 0 && e < kMaxP && g_slot[e].serial == g_serial ) ? g_slot[e].slot : -1; }
Vector MemberPos( int e ) { return ( e > 0 && e < kMaxP && g_slot[e].serial == g_serial ) ? g_slot[e].pos : Vector( 0, 0, 0 ); }
float MemberCostU( int e ) { return ( e > 0 && e < kMaxP && g_slot[e].serial == g_serial ) ? g_slot[e].cost : 0.0f; }
int MemberNode( int e ) { return ( e > 0 && e < kMaxP && g_slot[e].serial == g_serial ) ? g_slot[e].node : -1; }
int GroupSize( int g ) { return ( g >= 0 && g < g_nGroups ) ? g_group[g].n : 0; }

int LivingMates( int group, int exceptEnt )
{
	if( group < 0 || group >= g_nGroups )
		return 0;
	int n = 0;
	for( int m = 0; m < g_group[group].n; m++ )
	{
		const int e = g_group[group].members[m];
		CBasePlayer *p = PlayerAt( e );
		if( e != exceptEnt && p && p->IsAlive() && tf_zombie_server::IsHuman( p ))
			n++;
	}
	return n;
}

void OnInfected( CBasePlayer *victim )
{
	if( victim )
		NoteZombieContact( GroupOf( victim->entindex()), gpGlobals->time );		// P15ci.5c (D6): a member infected is zombie contact for its group
	CTfBot *b = victim ? tf_bot_manager::Find( victim->entindex()) : nullptr;
	if( b )
	{
		b->ZombieNoteInfected( g_serial );
		b->ZombieTripEnd( victim, tf_bot_learn::TripResult::Infected, "infected" );		// B5: infected on the way (or at the place: only an active trip counts)
	}
}

bool SlotTrip( int e, tf_bot_learn::TripKey &key, float &t80, float &p )
{
	if( e <= 0 || e >= kMaxP || g_slot[e].serial != g_serial || !g_slot[e].trip )
		return false;
	key = g_slot[e].key;
	t80 = g_slot[e].t80;
	p = g_slot[e].p;
	return true;
}

bool BadSpot( int node ) { return node >= 0 && node < tf_nav::kMaxNodes && g_badSpot[node]; }
int MemberRev( int e ) { return ( e > 0 && e < kMaxP && g_slot[e].serial == g_serial ) ? g_slot[e].rev : 0; }
int GroupFallback( int g ) { return ( g >= 0 && g < g_nGroups ) ? g_group[g].fallbackNode : -1; }

bool SpotFree( int node, int exceptGroup )
{
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	if( !gr.Valid( node ))
		return false;
	const Vector f = tf_nav_world::ToVector( gr.At( node ).floor );
	for( int g = 0; g < g_nGroups; g++ )
		if( g != exceptGroup && g_group[g].node >= 0 && ( g_group[g].spot - f ).Length() < kSpotSeparationM * kUnitsPerMeter )
			return false;
	return true;
}

void NoteTripEnd( int e, tf_bot_learn::TripResult r )
{
	CTfBot *b = tf_bot_manager::Find( e );
	CBasePlayer *p = PlayerAt( e );
	if( b && p )
		b->ZombieTripEnd( p, r, "note" );
}

// P15ci.5d (C2): the places of a group's living members around its new spot: the spot itself, then the nearest other nodes within 3 m at least 1.5 m apart (never on a ledge), else the spot
static void PlaceMembers( Group &G )
{
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	Vector used[4];
	int nu = 0;
	for( int m = 0; m < G.n; m++ )
	{
		int node = G.node;
		Vector at = G.spot;
		if( m > 0 )
		{
			float bestD = 1e9f;
			for( int i = 0; i < gr.Count(); i++ )
			{
				if( tf_bot_nav::Component( i ) != tf_bot_nav::Component( G.node ) || g_badSpot[i] )
					continue;
				const Vector f = tf_nav_world::ToVector( gr.At( i ).floor );
				const float d = ( f - G.spot ).Length();
				if( d > 3.0f * kUnitsPerMeter || d >= bestD || !EdgeSafe( f ))
					continue;
				bool tooNear = false;
				for( int u = 0; u < nu; u++ )
					if(( used[u] - f ).Length() < 1.5f * kUnitsPerMeter )
						tooNear = true;
				if( !tooNear )
				{
					bestD = d;
					node = i;
					at = f;
				}
			}
		}
		used[nu++] = at;
		Slot &s = g_slot[G.members[m]];
		s.node = node;
		s.pos = at;
		s.rev++;
	}
}

void UpgradeFrame( float now )
{
	static float nextAt = 0.0f;
	static tf_nav::SearchScratch *scratch = nullptr;
	if( now < nextAt || !g_built || !tf_zombie_server::RoundLive() || !g_highBuilt || g_nHigh == 0 || !tf_bot_nav::Available())
		return;
	nextAt = now + 0.5f;
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	if( !scratch )
		scratch = tf_nav::CreateScratch();
	const bool over = g_over;
	const float since = over && g_endedAt >= 0.0f ? now - g_endedAt : 0.0f;
	const bool liveRule = over && since >= kLateWalkS;
	for( int g = 0; g < g_nGroups; g++ )
	{
		Group &G = g_group[g];
		if( G.node < 0 || strcmp( G.source, "high" ) || now < G.upgradeAt )
			continue;
		G.upgradeAt = now + 2.0f;
		int living = 0;
		bool all = true;
		float speed = 1e9f;
		for( int m = 0; m < G.n; m++ )
		{
			CBasePlayer *p = PlayerAt( G.members[m] );
			CTfBot *b = tf_bot_manager::Find( G.members[m] );
			if( !p || !p->IsAlive() || !b || !tf_zombie_server::IsHuman( p ))
				continue;
			living++;
			if( !b->ZombieArrived() || b->ZombieRole() != HumanRole::Holder || b->TripNow().active )
				all = false;
			const float sp = p->pev->maxspeed > 1.0f ? p->pev->maxspeed : tf_speed::kBaseMaxSpeed;
			if( sp < speed )
				speed = sp;
		}
		if( living == 0 || !all )
			continue;
		const float quiet = GroupQuietS( g, now );
		if( liveRule && quiet < tf_bot_learn::kUpgradeQuietS )
			continue;
		const float avail = liveRule ? tf_bot_learn::kLiveTripMaxS : TripAvailS( over, since );
		int searched = 0;
		for( int h = 0; h < g_nHigh && searched < 3; h++ )
		{
			const HighSpot &hs = g_high[h];
			if( g_badSpot[hs.node] || hs.score <= G.score + 0.05f || !SpotFree( hs.node, g ))
				continue;
			const Vector f = tf_nav_world::ToVector( gr.At( hs.node ).floor );
			if(( f - G.spot ).Length() > speed * kSpotTravelShare * avail || tf_bot_nav::Component( hs.node ) != tf_bot_nav::Component( G.node ))
				continue;
			searched++;
			tf_nav::Path *path = new tf_nav::Path();
			const bool found = tf_nav::FindPath( gr, G.node, hs.node, tf_bot_nav::kMask, nullptr, *scratch, *path ) == tf_nav::SearchResult::Found;
			if( found )
			{
				tf_bot_learn::TripKey key = {};
				key.origin = tf_nav_climb::NodeKey( G.node );
				key.dest = tf_nav_climb::NodeKey( hs.node );
				key.phase = over ? tf_bot_learn::Phase::Live : tf_bot_learn::Phase::Countdown;
				key.originKind = 1;
				const tf_bot_learn::TripEstimate e = EstimatePath( *path, speed, key.phase, key );
				const bool go = liveRule ? tf_bot_learn::UpgradeLive( e.P, e.T80, quiet ) : tf_bot_learn::GoNow( e.P, e.T80, avail );
				if( go )
				{
					const int old = G.node;
					G.fallbackNode = old;
					G.node = hs.node;
					G.spot = f;
					G.score = hs.score;
					G.pathU = path->cost;
					PlaceMembers( G );
					for( int m = 0; m < G.n; m++ )
					{
						Slot &s = g_slot[G.members[m]];
						s.trip = true;
						s.t80 = e.T80;
						s.p = e.P;
						s.key = key;
						s.cost = path->cost;
					}
					ALERT( at_console, "TFBOTZ upgrade group=%d from=%d to=%d T80=%.1f p=%.2f phase=%s quiet=%.1f avail=%.1f route=%.0f\n", g, old, hs.node, e.T80, e.P, over ? "live" : "countdown", quiet, avail, path->cost );
					delete path;
					break;
				}
			}
			delete path;
		}
	}
}

void Note( CBasePlayer * ) {}
}

// ================= the bot =================
bool CTfBot::ZombieHuman( void ) const
{
	CBasePlayer *pl = Player();
	return pl && tf_zombie_server::MatchOn() && tf_zombie_server::IsHuman( pl );
}

float CTfBot::ZombieHoldDistM( CBasePlayer *pl ) const
{
	if( !pl || !m_zHasHold )
		return 0.0f;
	const Vector d = m_zHoldPos - FeetOf( pl );
	return ( fabsf( d.z ) > kHoldHeightU ? d.Length() : d.Length2D()) / kUnitsPerMeter;		// another level: the real distance, not the plan view
}

void CTfBot::ZombieLateLog( CBasePlayer *pl ) const
{
	ALERT( at_console, "TFBOTZ late bot=%d group=%d dist=%.1fm task=%s follower=%d pathdone=%d planfails=%d speed=%.0f maxspeed=%.0f hold-node=%d cost=%.0f\n", m_index, m_zGroup, ZombieHoldDistM( pl ), TaskName(),
		m_follower.Active() ? 1 : 0, m_zPathDone ? 1 : 0, m_zPlanFails, pl->pev->velocity.Length2D(), pl->pev->maxspeed, m_zHoldNode, tf_bot_zombie_server::MemberCostU( m_index ));
}

void CTfBot::ZombieSetHold( CBasePlayer *pl, const Vector &pos, int node )
{
	m_zHoldPos = pos;
	m_zHoldNode = node;
	m_zHasHold = true;
	m_zArrived = ( pos - FeetOf( pl )).Length2D() <= kArriveU;
	m_zPathDone = false;
	m_zPlanFails = 0;
	m_zBlockedSince = -1.0f;
	m_follower.Clear();
	m_goalNode = -1;
	m_replanAt = 0.0f;
	m_tasks.Remove( TaskId::HuntEnemy );		// a news hunt of the first moments does not pull it off its place
	m_huntUntil = 0.0f;
	float hiDrop = 0.0f, hiWays = 0.0f;
	if( node >= 0 && !m_zArrived && tf_bot_zombie_server::HighInfo( node, hiDrop, hiWays ))		// P15co.6: the human side walks to a high spot of its group
	{
		tf_bot_chat_server::PlanDetail pd; pd.why = "high-spot";
		tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanHighGround, pd );
	}
}

// P15ci.5c (D6): the newest news of a living zombie in this bot's memory: a Seen / LastSeen entry of one, or (seenOnly false) a Heard / Hit entry within kNewsNearM of one; the server's knowledge never counts
static float NewestZombieNews( const tf_bot::Memory &mem, bool seenOnly )
{
	float best = -1.0f;
	for( int k = 0; k < mem.Count(); k++ )
	{
		const tf_bot::Entry &e = mem.At( k );
		bool news = false;
		if( e.src == KnowSource::Seen || e.src == KnowSource::LastSeen )
		{
			CBasePlayer *o = e.ent > 0 ? PlayerAt( e.ent ) : nullptr;
			news = o && o->IsAlive() && tf_zombie_server::IsZombie( o );
		}
		else if( !seenOnly && ( e.src == KnowSource::Heard || e.src == KnowSource::Hit ))
		{
			float d = 0.0f;
			news = NearestZombie( Vector( e.pos.x, e.pos.y, e.pos.z ), d ) > 0 && d <= kNewsNearM * kUnitsPerMeter;
		}
		if( news && e.time > best )
			best = e.time;
	}
	return best;
}

bool CTfBot::ClimbCareful( void ) const
{
#ifdef TF_DEV_TESTS
	if( tf_dev_bot_climb_careful_cvar.value <= 0.0f )
		return m_za.on;		// evidence only: the behaviour before P15ci.5c (a human bot climbs like any bot)
#endif
	return m_za.on || ZombieHuman();
}

float CTfBot::ZombieContactAt( void ) const { return NewestZombieNews( m_mem, false ); }
float CTfBot::ZombieSeenAt( void ) const { return NewestZombieNews( m_mem, true ); }

float CTfBot::ZombieQuietS( float now ) const
{
	return m_zGroup >= 0 ? tf_bot_zombie_server::GroupQuietS( m_zGroup, now ) : ( m_zOwnContactAt >= 0.0f ? now - m_zOwnContactAt : -1.0f );
}

void CTfBot::ZombieNoteInfected( int serial )
{
	if( serial == m_zInfectedSerial )
		return;
	m_zInfectedSerial = serial;
	m_zInfectedRounds++;
	ALERT( at_console, "TFBOTZ infected bot=%d rounds=%d trait=%s\n", m_index, m_zInfectedRounds, ZombieTraitName( m_personality ));
}

#ifdef TF_DEV_TESTS
void CTfBot::TestZombieGoto( int node )
{
	CBasePlayer *pl = Player();
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !pl || !g.Valid( node ))
		return;
	if( m_zRole == HumanRole::Hunter )
		m_zRole = HumanRole::Holder;
	m_zLateOk = false;
	ZombieTripEnd( pl, tf_bot_learn::TripResult::RoundEnd, "test-goto" );		// a redirected bot's trip is no record of the trip it was given
	ZombieSetHold( pl, tf_nav_world::ToVector( g.At( node ).floor ), node );
}

void CTfBot::TestZombieApplyDrift( int serial )
{
	m_zSerial = serial;
	const tf_bot::Personality d = DriftedTrait( m_basePersonality, m_zInfectedRounds );
	if( d != m_personality )
	{
		ALERT( at_console, "TFBOTZ drift bot=%d %s->%s rounds=%d\n", m_index, ZombieTraitName( m_personality ), ZombieTraitName( d ), m_zInfectedRounds );
		m_personality = d;
	}
}
#endif

void CTfBot::ZombieHumanThink( CBasePlayer *pl, float now )
{
	namespace zs = tf_bot_zombie_server;
	if( !tf_zombie_server::MatchOn())
	{
		m_zRole = HumanRole::None;
		m_zGroup = -1;
		m_zHasHold = false;
		m_zWasHuman = false;
		return;
	}
	const int serial = zs::RoundSerial();
	if( serial != m_zSerial )
	{
		// a new round: the drift of the trait, no role, no spot (the round start's respawn is a new life)
		m_zSerial = serial;
		m_zRole = HumanRole::None;
		m_zGroup = -1;
		m_zHasHold = false;
		m_zArrived = false;
		m_zCrouch = false;
		m_zRoleSerial = -1;
		m_zLateOk = false;
		m_zHuntStartAt = -1.0f;
		m_zHuntFought = false;
		m_zHuntEnt = 0;
		m_zSlotRev = 0;
		ZombieTripEnd( pl, tf_bot_learn::TripResult::RoundEnd, "round" );
		m_zTrip = HighTrip();
		const tf_bot::Personality d = DriftedTrait( m_basePersonality, m_zInfectedRounds );
		if( d != m_personality )
		{
			ALERT( at_console, "TFBOTZ drift bot=%d %s->%s rounds=%d\n", m_index, ZombieTraitName( m_personality ), ZombieTraitName( d ), m_zInfectedRounds );
			m_personality = d;
		}
	}
	if( !tf_zombie_server::IsHuman( pl ))
	{
		// D5.8: an infected bot leaves this layer (P15ci.6 drives it)
		if( m_zWasHuman )
			ALERT( at_console, "TFBOTZ infected-bot bot=%d role=%s\n", m_index, HumanRoleName( m_zRole ));
		m_zWasHuman = false;
		m_zRole = HumanRole::None;
		m_zHasHold = false;
		ZombieTripEnd( pl, tf_bot_learn::TripResult::RoundEnd, "zombie" );
		return;
	}
	m_zWasHuman = true;
	// grouped: at least 2 other living humans within 6 m (D5.5)
	int mates = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = PlayerAt( i );
		if( o && o != pl && o->IsAlive() && tf_zombie_server::IsHuman( o ) && ( o->pev->origin - pl->pev->origin ).Length() <= kGroupU )
			mates++;
	}
	m_zGrouped = IsGrouped( mates );
	// the camp spot of the countdown (a spot-less group, or a bot the groups never reached, holds where it is)
	if( m_zGroup < 0 && !m_zHasHold )
	{
		const int g = zs::GroupOf( m_index );
		if( g >= 0 )
		{
			const int node = zs::MemberNode( m_index );
			m_zGroup = g;
			m_zCrouch = ( zs::MemberSlot( m_index ) & 1 ) != 0;
			m_zSlotRev = zs::MemberRev( m_index );
			if( node >= 0 )
			{
				ZombieSetHold( pl, zs::MemberPos( m_index ), node );
				tf_bot_learn::TripKey key = {};
				float t80 = 0.0f, pr = 0.0f;
				if( zs::SlotTrip( m_index, key, t80, pr ) && !m_zArrived )
					ZombieTripBegin( pl, node, key, t80, pr, zs::MemberCostU( m_index ), now );		// B5: the countdown trip of the build
			}
			else
				ZombieSetHold( pl, FeetOf( pl ), -1 );
		}
	}
	// C2: the group moved up to a better high spot: this member takes its new place and sets out
	if( m_zGroup >= 0 && m_zHasHold && m_zRole != HumanRole::Hunter && zs::MemberRev( m_index ) != m_zSlotRev && zs::MemberNode( m_index ) >= 0 )
	{
		m_zSlotRev = zs::MemberRev( m_index );
		const int node = zs::MemberNode( m_index );
		ZombieTripEnd( pl, tf_bot_learn::TripResult::RoundEnd, "upgrade" );
		const bool over = zs::CountdownOver();
		const float since = over ? now - zs::CountdownEndedAt() : 0.0f;
		ZombieSetHold( pl, zs::MemberPos( m_index ), node );
		m_zLateOk = !over || KeepWalkingToSpot( since );
		m_zCrouch = ( zs::MemberSlot( m_index ) & 1 ) != 0;
		tf_bot_learn::TripKey key = {};
		float t80 = 0.0f, pr = 0.0f;
		if( zs::SlotTrip( m_index, key, t80, pr ) && !m_zArrived )
			ZombieTripBegin( pl, node, key, t80, pr, zs::MemberCostU( m_index ), now );
		ALERT( at_console, "TFBOTZ upgrade-go bot=%d group=%d node=%d\n", m_index, m_zGroup, node );
	}
	// B5: the trip ends when the bot is at its place; C3: a trip that took too long or spent its climb tries gives up
	if( m_zTrip.active && m_zArrived )
		ZombieTripEnd( pl, tf_bot_learn::TripResult::Arrived, "arrived" );
	ZombieGiveUpCheck( pl, now );
	if( !zs::CountdownOver() || !tf_zombie_server::RoundLive())
		return;
	// P15ci.5c (D5): no roll at the countdown's end: every human bot is a holder, a bot still on its way keeps walking for kLateWalkS (D4)
	const float ended = zs::CountdownEndedAt();
	if( m_zRoleSerial != serial )
	{
		m_zRoleSerial = serial;
		m_zRole = HumanRole::Holder;
		m_zLateOk = true;
		m_zOwnContactAt = ended >= 0.0f ? ended : now;
		m_zHuntStartAt = -1.0f;
		m_zHuntFought = false;
		m_zLastZombieSeenAt = -1.0f;
		ALERT( at_console, "TFBOTZ role bot=%d trait=%s role=holder why=countdown-end group=%d arrived=%d dist=%.1fm\n", m_index, ZombieTraitName( m_personality ), m_zGroup, m_zArrived ? 1 : 0, ZombieHoldDistM( pl ));
		if( !m_zHasHold )
		{
			ZombieSetHold( pl, FeetOf( pl ), -1 );
			m_zArrived = true;
		}
	}
	if( m_zArrived )
		m_zLateOk = false;		// the late walk is over once it is at its place (a bot pushed away later walks back without a time limit)
	if( m_zLateOk && m_zRole == HumanRole::Holder && m_zHasHold && !m_zArrived && !KeepWalkingToSpot( now - ended ))
	{
		// the walk took too long even with the late walk: the group stops where it is
		float hiDrop = 0.0f, hiWays = 0.0f;
		const bool highSpot = zs::HighInfo( m_zHoldNode, hiDrop, hiWays );
		const bool tooFar = ZombieHoldDistM( pl ) >= kLateBadM && !( highSpot && HighSpotRouteExists( pl, m_zHoldNode ));		// P15ci.5d (A5): a high spot a route leads to stays: the failed trip is learned
		ALERT( at_console, "TFBOTZ stop bot=%d group=%d dist=%.1fm why=late bad-spot=%d\n", m_index, m_zGroup, ZombieHoldDistM( pl ), tooFar ? 1 : 0 );
		ZombieTripEnd( pl, tf_bot_learn::TripResult::GaveUp, "late" );
		if( tooFar )
			zs::NoteBadSpot( m_zHoldNode );		// P15ci.5b: a spot its member could not get near is not offered again on this map
		ZombieSetHold( pl, FeetOf( pl ), -1 );
		m_zArrived = true;
		m_zLateOk = false;
	}
	// D6: the news of this bot (a zombie seen, heard or a hit by one) restarts its group's quiet clock
	const float contact = ZombieContactAt();
	if( contact > 0.0f )
	{
		if( m_zGroup >= 0 )
			zs::NoteZombieContact( m_zGroup, contact );
		else if( contact > m_zOwnContactAt )
			m_zOwnContactAt = contact;
	}
	const float seenAt = ZombieSeenAt();
	if( seenAt > m_zLastZombieSeenAt )
		m_zLastZombieSeenAt = seenAt;
	float nearestZ = 0.0f;
	const int anyZombie = NearestZombie( pl->pev->origin, nearestZ );
	// D7 (HG1, HG2): an aggressive bot settled at its place hunts when its group had no zombie contact for the quiet time
	if( m_zRole == HumanRole::Holder && m_zArrived && anyZombie > 0 )
	{
		float over = 0.0f;
#ifdef TF_DEV_TESTS
		over = tf_dev_bot_zombie_quiet_cvar.value;
#endif
		const float quiet = ZombieQuietS( now );
		if( HuntDue( m_personality, quiet, true, over ))
		{
			m_zRole = HumanRole::Hunter;
			m_zHasHold = false;
			m_zCrouch = false;
			m_zLateOk = false;
			m_zHuntStartAt = now;
			m_zHuntFought = false;
			m_zHuntEnt = 0;
			m_follower.Clear();
			m_goalNode = -1;
			m_state = Roam::NeedGoal;
			m_retryAt = 0.0f;
			ALERT( at_console, "TFBOTZ hunt-start bot=%d trait=%s quiet=%.1f group=%d\n", m_index, ZombieTraitName( m_personality ), quiet, m_zGroup );
		}
	}
	// D8 (HG3): the end of a hunt: the target is dead (or no zombie is left), or the bot fought and has seen no zombie for kHuntOverLostS: back to its place as a holder, the clock restarts
	if( m_zRole == HumanRole::Hunter )
	{
		if( m_zLastZombieSeenAt > m_zHuntStartAt )
			m_zHuntFought = true;
		CBasePlayer *tp = m_zHuntEnt > 0 ? PlayerAt( m_zHuntEnt ) : nullptr;
		const bool targetAlive = m_zHuntEnt > 0 ? ( tp && tp->IsAlive() && tf_zombie_server::IsZombie( tp )) : anyZombie > 0;
		if( HuntOver( targetAlive, m_zHuntFought, now - m_zLastZombieSeenAt, now - m_zHuntStartAt ))
		{
			ALERT( at_console, "TFBOTZ hunt-end bot=%d why=%s -> holder group=%d\n", m_index, !targetAlive ? "killed" : ( m_zHuntFought ? "lost" : "gave-up" ), m_zGroup );
			m_zRole = HumanRole::Holder;
			m_zHuntStartAt = -1.0f;
			if( m_zGroup >= 0 )
				zs::NoteZombieContact( m_zGroup, now );
			m_zOwnContactAt = now;
			m_tasks.Remove( TaskId::HuntEnemy );
			m_huntUntil = 0.0f;
			if( m_zGroup >= 0 && zs::MemberNode( m_index ) >= 0 && ( zs::GroupSize( m_zGroup ) <= 1 || zs::LivingMates( m_zGroup, m_index ) > 0 ))
			{
				m_zCrouch = ( zs::MemberSlot( m_index ) & 1 ) != 0;
				m_zSlotRev = zs::MemberRev( m_index );
				ZombieSetHold( pl, zs::MemberPos( m_index ), zs::MemberNode( m_index ));		// back to its slot of the group's place
			}
			else
				ZombieSetHold( pl, FeetOf( pl ), -1 );		// the rest of a group of 2 or more is all gone: it holds where the hunt ended
		}
	}
	// a hunter seeks the nearest living zombie (the bots know every enemy position)
	if( m_zRole == HumanRole::Hunter && now - m_zHuntAt >= 0.5f && !m_tasks.Has( TaskId::FightEnemy ) && !m_tasks.Has( TaskId::HuntEnemy ))
	{
		float d = 0.0f;
		const int z = NearestZombie( pl->pev->origin, d );
		if( z > 0 )
		{
			CBasePlayer *zp = PlayerAt( z );
			m_zHuntAt = now;
			m_huntPos = zp->pev->origin;
			m_huntEnt = z;
			m_huntUntil = now + 8.0f;
			m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
			if( z != m_zHuntEnt || now - m_zHuntLogAt > 4.0f )
			{
				m_zHuntEnt = z;
				m_zHuntLogAt = now;
				ALERT( at_console, "TFBOTZ hunt bot=%d zombie=%d dist=%.1fm\n", m_index, z, d / kUnitsPerMeter );
			}
		}
	}
}

#ifdef TF_DEV_TESTS
void CTfBot::TestZombieHoldHere( CBasePlayer *pl )
{
	m_zSerial = tf_bot_zombie_server::RoundSerial();
	m_zRoleSerial = m_zSerial;
	m_zRole = HumanRole::Holder;
	m_zLateOk = false;
	m_zHuntStartAt = -1.0f;
	m_tasks.Remove( TaskId::HuntEnemy );
	m_huntUntil = 0.0f;
	ZombieSetHold( pl, FeetOf( pl ), -1 );
	m_zArrived = true;
}
#endif

bool CTfBot::ZombieHumanMove( CBasePlayer *pl, float dt )
{
	if( !m_zHasHold || m_zRole == HumanRole::Hunter || !ZombieHuman())
		return false;
	const TaskId cur = m_tasks.Current().id;
	if( cur != TaskId::Normal && cur != TaskId::Pause )
		return false;
	const Vector feet = FeetOf( pl );
	float d2 = ( m_zHoldPos - feet ).Length2D();
	const float dzHold = fabsf( m_zHoldPos.z - feet.z );
	if( dzHold > kHoldHeightU )
		d2 += dzHold + kDirectMaxU;		// P15ci.5c: on another level (the street under the balcony): not at the place, and not 'the last metres are straight'
	if( m_zArrived && d2 > kLeaveU )
	{
		m_zArrived = false;		// pushed away: back to the spot
		m_zPathDone = false;
	}
	if( !m_zArrived )
	{
		// P15ci.5b: held up by its mates (slow, within kBlockedArriveM of its place for kBlockedArriveS) is at its place
		const float speed = pl->pev->velocity.Length2D();
		if( d2 <= kBlockedArriveM * kUnitsPerMeter && speed < kBlockedSpeedU )
		{
			if( m_zBlockedSince < 0.0f )
				m_zBlockedSince = gpGlobals->time;
		}
		else
			m_zBlockedSince = -1.0f;
		bool arrived = ArrivedAtPlace( d2, speed, m_zBlockedSince >= 0.0f ? gpGlobals->time - m_zBlockedSince : 0.0f, kArriveU );
		const bool blockedArrival = arrived && d2 > kArriveU;
		if( !arrived && !m_zPathDone )
		{
			if( !WalkTo( pl, m_zHoldPos, dt, false ))
			{
				if( m_follower.Active())
					m_zPlanFails = 0;		// walking: no failed plan counts against it (the 1 s waits between the tries do not reset the count)
				return true;
			}
			if( d2 > kDirectMaxU )
			{
				// no path this time (the world answers only a few searches a frame and nine bots plan at once: WalkTo tries again in a second), or the walk ended far from the place
				m_zPlanFails++;
				if( m_zPlanFails >= kPlanTries )
				{
					float hiDrop = 0.0f, hiWays = 0.0f;
					const bool keepSpot = tf_bot_zombie_server::HighInfo( m_zHoldNode, hiDrop, hiWays ) && HighSpotRouteExists( pl, m_zHoldNode );		// P15ci.5d (A5)
					if( !keepSpot )
						tf_bot_zombie_server::NoteBadSpot( m_zHoldNode );
					ZombieTripEnd( pl, tf_bot_learn::TripResult::GaveUp, "unreachable" );
					ALERT( at_console, "TFBOTZ unreachable bot=%d group=%d node=%d dist=%.1fm tries=%d kept=%d\n", m_index, m_zGroup, m_zHoldNode, d2 / kUnitsPerMeter, m_zPlanFails, keepSpot ? 1 : 0 );
					ZombieSetHold( pl, FeetOf( pl ), -1 );
					m_zArrived = true;
				}
				else
				{
					m_replanAt = gpGlobals->time + RANDOM_FLOAT( 0.1f, 0.7f );		// not all bots at the same moment: the search budget of a frame would starve the same ones
					Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				}
				return true;
			}
			m_zPathDone = true;		// the waypoint walk ended (at the spot's node): the last metres are straight
			return true;
		}
		if( !arrived )
			arrived = WalkTo( pl, m_zHoldPos, dt, true );
		if( !arrived )
			return true;
		m_zArrived = true;
		m_follower.Clear();
		m_goalNode = -1;
		m_state = Roam::Hold;
		ALERT( at_console, "TFBOTZ arrive bot=%d group=%d node=%d dist=%.1fm crouch=%d countdown=%d blocked=%d cost=%.0f\n", m_index, m_zGroup, m_zHoldNode, d2 / kUnitsPerMeter, m_zCrouch ? 1 : 0, tf_zombie_server::CountdownLeft(), blockedArrival ? 1 : 0, tf_bot_zombie_server::MemberCostU( m_index ));
	}
	// at the spot: stand or crouch, look toward the group's open approach and sweep a little
	const tf_bot_zombie_server::Group *G = tf_bot_zombie_server::GroupById( m_zGroup );
	const float now = gpGlobals->time;
	if( now >= m_scanAt )
	{
		m_scanAt = now + RANDOM_FLOAT( 1.5f, 3.5f );
		m_scanYaw = RANDOM_FLOAT( -35.0f, 35.0f );
	}
	const float yaw = ( G ? G->lookYaw : m_viewYaw ) + m_scanYaw;
	m_viewYaw = TurnToward( m_viewYaw, yaw, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	m_viewPitch = TurnToward( m_viewPitch, 0.0f, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	Send( pl, 0.0f, 0.0f, 0.0f, m_zCrouch ? kBtnDuck : 0, dt );
	return true;
}

bool CTfBot::ZombieBackAway( CBasePlayer *pl, unsigned short buttons, float dt )
{
	if( !ZombieHuman())
		return false;
	float dist = 0.0f;
	const int z = NearestZombie( pl->pev->origin, dist );
	if( z <= 0 || dist >= kBackAwayM * kUnitsPerMeter )
		return false;
	if( ZombieHolder() && ZombieHoldDistM( pl ) > kGroupRadiusM )
		return false;		// a holder never leaves its spot farther than 6 m
	CBasePlayer *zp = PlayerAt( z );
	Vector away = pl->pev->origin - zp->pev->origin;
	away.z = 0.0f;
	if( away.Length() < 1.0f )
		return false;
	away = away.Normalize();
	// the step behind must be floor (never off a ledge)
	const Vector from = pl->pev->origin;
	TraceResult tr;
	UTIL_TraceHull( from, from + away * 64.0f, dont_ignore_monsters, ( pl->pev->flags & FL_DUCKING ) ? head_hull : human_hull, pl->edict(), &tr );
	bool floorBehind = tr.flFraction * 64.0f >= 24.0f;
	if( floorBehind )
	{
		TraceResult fl;
		UTIL_TraceLine( tr.vecEndPos, tr.vecEndPos - Vector( 0, 0, 36.0f + 24.0f ), ignore_monsters, pl->edict(), &fl );
		floorBehind = fl.flFraction < 1.0f;
	}
	// no other zombie within 4 m behind
	bool zombieBehind = false;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = PlayerAt( i );
		if( !o || i == z || !o->IsAlive() || !tf_zombie_server::IsZombie( o ))
			continue;
		Vector d = o->pev->origin - pl->pev->origin;
		const float len = d.Length();
		if( len <= kBackAwayClearBehindM * kUnitsPerMeter && len > 1.0f && DotProduct( d * ( 1.0f / len ), away ) > 0.3f )
			zombieBehind = true;
	}
	if( !tf_bot::BackAway( dist, floorBehind, zombieBehind ))
		return false;
	const float moveYaw = atan2f( away.y, away.x ) * kRad2Deg;
	const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	float fwd, side;
	MoveFromDirection( m_viewYaw, moveYaw, speed, fwd, side );
	m_zBackSteps++;
	const float now = gpGlobals->time;
	if( now - m_zBackLogAt >= 1.0f )
	{
		m_zBackLogAt = now;
		ALERT( at_console, "TFBOTZ backaway bot=%d zombie=%d dist=%.1fm role=%s steps=%d\n", m_index, z, dist / kUnitsPerMeter, HumanRoleName( m_zRole ), m_zBackSteps );
	}
	Send( pl, fwd, side, 0.0f, buttons, dt );
	return true;
}

// ================= P15ci.5d: the high-ground trips of a human bot (B5, C3) =================
void CTfBot::ZombieTripBegin( CBasePlayer *pl, int dest, const tf_bot_learn::TripKey &key, float T80, float P, float routeU, float now )
{
	( void )pl;
	m_zTrip = HighTrip();
	m_zTrip.active = true;
	m_zTrip.dest = dest;
	m_zTrip.key = key;
	m_zTrip.startedAt = now;
	m_zTrip.T80 = T80;
	m_zTrip.P = P;
	m_zTrip.routeU = routeU;
	m_climb.tries = 0;
	m_climb.triesFrom = m_climb.triesTo = -1;
}

void CTfBot::ZombieTripEnd( CBasePlayer *pl, tf_bot_learn::TripResult r, const char *why )
{
	if( !m_zTrip.active )
		return;
	m_zTrip.active = false;
	const float now = gpGlobals->time;
	const float elapsed = now - m_zTrip.startedAt;
	const float speed = pl && pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	if( tf_nav_climb::Active())
	{
		tf_nav_climb::Learn().AddTrip( m_zTrip.key, r, elapsed * speed );
		if( r == tf_bot_learn::TripResult::Arrived && m_zTrip.routeU > 1.0f )
		{
			const float planned = m_zTrip.routeU / ( speed * tf_bot_learn::kTripSpeedShare );
			const float observed = elapsed - m_zTrip.climbS;
			if( observed > 0.5f )
				tf_nav_climb::Learn().AddWalk( observed, planned );
		}
	}
	ALERT( at_console, "TFCLIMB trip bot=%d from=%d,%d,%d to=%d phase=%s result=%s s=%.1f expected=%.1f p=%.2f climb=%.1f why=%s\n", m_index, (int)m_zTrip.key.origin.x, (int)m_zTrip.key.origin.y, (int)m_zTrip.key.origin.z, m_zTrip.dest,
		m_zTrip.key.phase == tf_bot_learn::Phase::Live ? "live" : "countdown", tf_bot_learn::TripResultName( r ), elapsed, m_zTrip.T80, m_zTrip.P, m_zTrip.climbS, why ? why : "" );
}

void CTfBot::ZombieGiveUpCheck( CBasePlayer *pl, float now )
{
	namespace zs = tf_bot_zombie_server;
	if( !m_zTrip.active || m_zArrived || !m_zHasHold )
		return;
	const float elapsed = now - m_zTrip.startedAt;
	if( !tf_bot_learn::GiveUp( elapsed, m_zTrip.T80, m_zTrip.triesMax ))
		return;
	const bool tries = m_zTrip.triesMax >= tf_bot_learn::kClimbTries;
	const int failedDest = m_zTrip.dest;
	ZombieTripEnd( pl, tf_bot_learn::TripResult::GaveUp, tries ? "tries" : "time" );
	const bool over = zs::CountdownOver();
	const float since = over ? now - zs::CountdownEndedAt() : 0.0f;
	float avail = zs::TripAvailS( over, since );
	if( over && since >= kLateWalkS )
		avail = tf_bot_learn::kLiveTripMaxS;
	const tf_bot_learn::Phase ph = over ? tf_bot_learn::Phase::Live : tf_bot_learn::Phase::Countdown;
	const Vector feet = FeetOf( pl );
	const float speed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
	int best = -1;
	float bestT = 1e9f, bestP = 0.0f, bestRoute = 0.0f;
	tf_bot_learn::TripKey bestKey = {};
	const tf_bot_zombie_server::HighSpot *spots = nullptr;
	const int nSpots = zs::HighSpots( spots );
	int searched = 0;
	if( from >= 0 )
		for( int h = 0; h < nSpots && searched < 4; h++ )
		{
			const int node = spots[h].node;
			if( node == failedDest || node == m_zHoldNode || zs::BadSpot( node ) || tf_bot_nav::Component( node ) != tf_bot_nav::Component( from ))
				continue;
			if(( tf_nav_world::ToVector( gr.At( node ).floor ) - feet ).Length() > speed * kSpotTravelShare * avail )
				continue;
			searched++;
			tf_nav::Path *path = new tf_nav::Path();
			const tf_nav::SearchResult r = tf_nav_world::FindPath( from, node, tf_bot_nav::kMask, &m_blacklist, now, *path, nullptr, (int)pl->m_tfTeam, false );
			if( r == tf_nav::SearchResult::Found )
			{
				tf_bot_learn::TripKey key = {};
				key.origin = tf_bot_learn::StartCell( feet.x, feet.y, feet.z );
				key.dest = tf_nav_climb::NodeKey( node );
				key.phase = ph;
				key.originKind = 0;
				const tf_bot_learn::TripEstimate e = zs::EstimatePath( *path, speed, ph, key );
				if( tf_bot_learn::GoNow( e.P, e.T80, avail ) && e.T80 < bestT )
				{
					best = node;
					bestT = e.T80;
					bestP = e.P;
					bestRoute = path->cost;
					bestKey = key;
				}
			}
			delete path;
			if( r == tf_nav::SearchResult::Busy )
				break;
		}
	const char *to = "hold";
	int toNode = -1;
	const int fb = zs::GroupFallback( m_zGroup );
	if( best >= 0 )
	{
		to = "nearest";
		toNode = best;
		ZombieSetHold( pl, tf_nav_world::ToVector( gr.At( best ).floor ), best );
		m_zLateOk = !over || KeepWalkingToSpot( since );
		ZombieTripBegin( pl, best, bestKey, bestT, bestP, bestRoute, now );
	}
	else if( fb >= 0 && fb != failedDest && gr.Valid( fb ) && !zs::BadSpot( fb ) && HighSpotRouteExists( pl, fb ))
	{
		to = "fallback";
		toNode = fb;
		ZombieSetHold( pl, tf_nav_world::ToVector( gr.At( fb ).floor ), fb );
		m_zLateOk = !over || KeepWalkingToSpot( since );
	}
	else
	{
		ZombieSetHold( pl, feet, -1 );
		m_zArrived = true;
		m_zLateOk = false;
	}
	ALERT( at_console, "TFBOTZ giveup bot=%d to=%d why=%s elapsed=%.1f -> %s node=%d T80=%.1f avail=%.1f\n", m_index, failedDest, tries ? "tries" : "time", elapsed, to, toNode, bestT < 1e8f ? bestT : 0.0f, avail );
}
