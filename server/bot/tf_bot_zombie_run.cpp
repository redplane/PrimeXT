/*
tf_bot_zombie_run.cpp - Tactical Force P15ci.5: the human bots of a Zombie match (CTfBot members and the per-round groups)
During the countdown the living human bots form groups of up to 4 and walk to a camp spot (a zombie-mode camp waypoint, else a high cover or sniper spot with few ways in), where they stand or
crouch together; at its end each rolls once to be a hunter (leaves its group to seek the zombies) or a holder (stays at the spot), by its trait (Z26 - Z27); a neutral bot that was infected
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
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_steer.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr int kPlanTries = 20;
constexpr float kArriveU = 32.0f, kLeaveU = 160.0f, kDirectMaxU = 200.0f;		// at a camp node within 48 u; walks back when pushed beyond 96 u
constexpr float kGroupU = kGroupRadiusM * kUnitsPerMeter;
constexpr int kMaxP = 33;
constexpr int kTopSpots = 10;
constexpr float kNearShare = 0.85f;		// P15ci.5b: the first pass of a tier offers a bot only the spots within this share of its budget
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
struct Slot { int serial = -1, group = -1, slot = -1, node = -1; Vector pos = Vector( 0, 0, 0 ); float cost = 0.0f; };
Slot g_slot[kMaxP];
Group g_group[kMaxGroups];
int g_nGroups = 0, g_serial = 0;
bool g_inCd = false, g_over = false, g_built = false;
float g_cdStart = 0.0f, g_lateAt = 0.0f;

bool g_badSpot[tf_nav::kMaxNodes];		// P15ci.5b: a spot a member's live plan could not reach (the build's own search ignores the learned stuck links): not offered again on this map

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
	auto Tier = [&]( const int *nodes, int nNodes, const char *src, float budgetScale )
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
			cscore[c] = CampSpotScore( f.z - meanZ, gr.At( nodes[c] ).linkCount, 0.0f, 20.0f, 100.0f );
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
				if( tf_bot_nav::Component( nodes[c] ) == tf_bot_nav::Component( startNode[i] ) && ( tf_nav_world::ToVector( gr.At( nodes[c] ).floor ) - feetOf[i] ).Length() <= budget[i] * budgetScale && searches < kMaxSearches )
				{
					searches++;		// the straight line is the shortest route: a spot farther than the budget in a straight line needs no search
					if( tf_nav::FindPath( gr, startNode[i], nodes[c], tf_bot_nav::kMask, nullptr, *scratch, *path ) == tf_nav::SearchResult::Found )
						v = path->cost;
				}
				ocost[nOpen * nNodes + c] = v;
			}
			obud[nOpen] = budget[i] * budgetScale;
			open[nOpen] = -1;
			map[nOpen++] = i;
		}
		if( nOpen == 0 )
			return;
		if( budgetScale >= 1.0f )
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
		ALERT( at_console, "TFBOTZ group id=%d bots=%s spot=%d score=%.1f source=%s path=%.0f height=%.0f eta=%.0fs pos=%.0f,%.0f,%.0f yaw=%.0f\n", G.id, list, G.node, G.score, G.source, G.pathU, G.node >= 0 ? G.spot.z - centre.z : 0.0f, G.pathU / runSpeed, G.spot.x, G.spot.y, G.spot.z, G.lookYaw );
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
		g_lateAt = now + 2.0f;
		for( int i = 0; i < kMaxP; i++ )
			g_slot[i] = Slot();
	}
	else if( !cd && g_inCd )
	{
		g_inCd = false;
		g_over = true;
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
	if( g_inCd && !g_built && now >= g_cdStart + 0.5f )
		Build();
	else if( g_inCd && g_built && now >= g_lateAt )
	{
		g_lateAt = now + 1.0f;
		AssignLate();
	}
}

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
	CTfBot *b = victim ? tf_bot_manager::Find( victim->entindex()) : nullptr;
	if( b )
		b->ZombieNoteInfected( g_serial );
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
	return ( m_zHoldPos - FeetOf( pl )).Length2D() / kUnitsPerMeter;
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
		m_zRerolled = false;
		m_zHasHold = false;
		m_zArrived = false;
		m_zCrouch = false;
		m_zRolledSerial = -1;
		m_zHuntEnt = 0;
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
			if( node >= 0 )
				ZombieSetHold( pl, zs::MemberPos( m_index ), node );
			else
				ZombieSetHold( pl, FeetOf( pl ), -1 );
		}
	}
	if( !zs::CountdownOver() || !tf_zombie_server::RoundLive())
		return;
	// the end of the countdown: one roll (Z27)
	if( m_zRolledSerial != serial )
	{
		m_zRolledSerial = serial;
		const float roll = RANDOM_FLOAT( 0.0f, 0.9999f );
		m_zRole = RollRole( m_personality, roll );
		ALERT( at_console, "TFBOTZ role bot=%d trait=%s chance=%.2f roll=%.3f role=%s group=%d arrived=%d\n", m_index, ZombieTraitName( m_personality ), HuntChance( m_personality ), roll, HumanRoleName( m_zRole ), m_zGroup, m_zArrived ? 1 : 0 );
		if( m_zRole == HumanRole::Hunter )
		{
			m_zHasHold = false;
			m_zCrouch = false;
			m_follower.Clear();
			m_goalNode = -1;
			m_state = Roam::NeedGoal;
			m_retryAt = 0.0f;
		}
		else if( m_zHasHold && !m_zArrived )
		{
			// the countdown was too short to reach the spot: the group stops where it is
			ALERT( at_console, "TFBOTZ stop bot=%d group=%d dist=%.1fm\n", m_index, m_zGroup, ZombieHoldDistM( pl ));
			ZombieSetHold( pl, FeetOf( pl ), -1 );
			m_zArrived = true;
		}
		else if( !m_zHasHold )
		{
			ZombieSetHold( pl, FeetOf( pl ), -1 );
			m_zArrived = true;
		}
	}
	// a holder whose group is all gone rolls once more
	if( m_zRole == HumanRole::Holder && m_zGroup >= 0 && zs::GroupSize( m_zGroup ) > 1 && RerollAllowed( m_zRole, zs::LivingMates( m_zGroup, m_index ), m_zRerolled ))
	{
		m_zRerolled = true;
		const float roll = RANDOM_FLOAT( 0.0f, 0.9999f );
		m_zRole = RollRole( m_personality, roll );
		ALERT( at_console, "TFBOTZ reroll bot=%d trait=%s chance=%.2f roll=%.3f role=%s\n", m_index, ZombieTraitName( m_personality ), HuntChance( m_personality ), roll, HumanRoleName( m_zRole ));
		if( m_zRole == HumanRole::Hunter )
		{
			m_zHasHold = false;
			m_zCrouch = false;
			m_follower.Clear();
			m_goalNode = -1;
			m_state = Roam::NeedGoal;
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

bool CTfBot::ZombieHumanMove( CBasePlayer *pl, float dt )
{
	if( !m_zHasHold || m_zRole == HumanRole::Hunter || !ZombieHuman())
		return false;
	const TaskId cur = m_tasks.Current().id;
	if( cur != TaskId::Normal && cur != TaskId::Pause )
		return false;
	const Vector feet = FeetOf( pl );
	const float d2 = ( m_zHoldPos - feet ).Length2D();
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
					tf_bot_zombie_server::NoteBadSpot( m_zHoldNode );
					ALERT( at_console, "TFBOTZ unreachable bot=%d group=%d node=%d dist=%.1fm tries=%d\n", m_index, m_zGroup, m_zHoldNode, d2 / kUnitsPerMeter, m_zPlanFails );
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
