/*
tf_bot_flank_run.cpp - Tactical Force P15cm.7: the Special Force flank / distract plan (server side; design H35, H36)
One team plan per round toward one objective: the hostage group the Special Force bots go for (hostage rescue) or the planted bomb (bomb defuse). P15cq.10 (H68): up to three routes
(route 1 the bots' usual search, every other a search with the links of the routes found costing more, kept when at most 2.5 x route 1 and with a distinct last 15 m); the bots are dealt over
the routes (at least one per route, the counts differ by at most 1), every group walks its route to its own hold spot, and the groups push in together when all are in place, 20 s after the
first one, or a group is down. With one route only the team goes in two waves (the second 4 s behind). The plan is made on the active navigation graph (waypoints when a valid .pwf exists, else
the mesh: tf_nav_world, P15cb). The bots' walk is CTfBot::FlankStep (tf_bot_hostage_run.cpp calls it for the hostage GoTo, tf_bot_mission_run.cpp for the retake of a planted bomb).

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
#include "tf_bomb.h"
#include "tf_bomb_vis.h"
#include "tf_bomb_rules.h"
#include "tf_hostage_server.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_hostage.h"
#include "bot/tf_bot_team.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_speed.h"
#include "weapons.h"
#include <vector>
#include <unordered_map>
#include <stdio.h>
#include <string.h>

namespace tf_bot_flank_server
{
namespace
{
using tf_nav::Path;
using tf_nav::SearchResult;

constexpr float kPushWalkFactor = 1.4f;		// the bomb-clock push counts the straight walk of the nearest bot to the bomb x this (a real walk is longer than the straight line); the flank test (H47) counts the same walk for the hold spot
constexpr float kBaseLinkExtra = 150.0f;		// the per-link cost of the bots' usual search (BotBreakCost), kept so the main route is the one the bots walk anyway

// the link view of the next route's search: the usual per-link cost, and a link of a route already found costs kUsedLinkFactor x its length once more for every route that uses it (H35, D10.1)
class UsedCost : public tf_nav::ILinkCost
{
public:
	explicit UsedCost( const tf_nav::Graph &g ) : m_g( g ) {}
	void AddRoute( const Path &p )
	{
		for( int i = 0; i + 1 < p.count; i++ )
		{
			const int a = p.nodes[i], b = p.nodes[i + 1];
			m_used[a < b ? a * 8192 + b : b * 8192 + a]++;
		}
	}
	bool Allowed( int from, int slot ) const override { ( void )from; ( void )slot; return true; }
	float ExtraCost( int from, int slot ) const override
	{
		const tf_nav::Link &l = m_g.At( from ).links[slot];
		const int a = from, b = l.to;
		const auto it = m_used.find( a < b ? a * 8192 + b : b * 8192 + a );
		if( it == m_used.end())
			return kBaseLinkExtra;
		return kBaseLinkExtra + (float)it->second * ( tf_bot_flank::kUsedLinkFactor - 1.0f ) * l.distance;
	}
private:
	const tf_nav::Graph &m_g;
	std::unordered_map<int, int> m_used;
};

struct RoutePlan
{
	float len = 0.0f;
	int dealt = 0;			// the bots dealt to this route
	Vector hops[48];		// the walk of the group: the hops, the hold spot among them
	int hopN = 0, holdHop = -1;
	Vector holdPoint = Vector( 0, 0, 0 );
	float inPlaceAt = -1.0f;	// when the whole living group first stood at the hold spot
};
struct State
{
	bool made = false;		// a plan decision was taken this round (a plan, or a skip that is not retried)
	bool active = false;		// the plan is held and has not ended
	int round = -1;
	int planId = 0;
	Objective obj = Objective::None;
	tf_bot_flank::PlanKind kind = tf_bot_flank::PlanKind::None;
	float planAt = 0.0f;
	bool pushed = false;
	tf_bot_flank::PushWhy why = tf_bot_flank::PushWhy::None;
	Vector objPoint = Vector( 0, 0, 0 );
	Role role[33] = {};
	unsigned char routeOf[33] = {};
	float holdSeen[33] = {};
	bool nearNoted[33] = {};		// P15cq.11: the bot was counted in place by distance alone (not seen holding) and that was logged
	RoutePlan route[tf_bot_flank::kMaxRoutes];
	int routeN = 0;
	float nextAt = 0.0f;
	float waveAt = 0.0f;
	bool skipLogged = false;
};
State g;
#ifdef TF_DEV_TESTS
struct Seg { Vector a, b; };
std::vector<Seg> g_line[tf_bot_flank::kMaxRoutes];		// the routes of the plan (tf_dev_bot_flank_draw)
size_t g_drawCursor = 0;
float g_drawNext = 0.0f;
#endif

Vector FloorOf( int node )
{
	const tf_nav::Node &n = tf_nav_world::Graph().At( node );
	return Vector( n.floor.x, n.floor.y, n.floor.z );
}

float RouteLength( const Path &p )
{
	float len = 0.0f;
	for( int i = 0; i + 1 < p.count; i++ )
		len += ( FloorOf( p.nodes[i] ) - FloorOf( p.nodes[i + 1] )).Length();
	return len;
}

void Points( const Path &p, std::vector<float> &flat )
{
	flat.resize( (size_t)p.count * 3 );
	for( int i = 0; i < p.count; i++ )
	{
		const Vector v = FloorOf( p.nodes[i] );
		flat[i * 3] = v.x;
		flat[i * 3 + 1] = v.y;
		flat[i * 3 + 2] = v.z;
	}
}

int Tail( const Path &p, tf_bot_flank::Link *out, int cap )
{
	std::vector<float> flat;
	Points( p, flat );
	return tf_bot_flank::TailLinks( p.nodes, ( const float ( * )[3] )flat.data(), p.count, out, cap );
}

int SfBots( CBasePlayer **out, int cap )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < cap; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam != tf_teams::Team::SpecialForce || !FBitSet( pl->pev->flags, FL_FAKECLIENT ) || !tf_bot_manager::Find( i ))
			continue;
		out[n++] = pl;
	}
	return n;
}

void ClearAll( int round )
{
	const int id = g.planId;
	g = State();
	g.planId = id;
	g.round = round;
}

Vector Feet( CBasePlayer *pl ) { return pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ); }

// the objective of a hostage round: the centre of the hostage group nearest by path to the team (the groups of the living hostages, kHostageGroupRadius single link)
// Returns 1 found, 0 none, -1 the search budget is spent (try again next time)
int PickHostageObjective( CBasePlayer *viewer, int from, int team, float now, Vector &point, int &node )
{
	tf_bot::HostageView v[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::Snapshot( v, tf_hostage_server::kMaxRecords, viewer );
	if( n <= 0 )
		return 0;
	int groupOf[tf_hostage_server::kMaxRecords];
	float centres[tf_bot::kMaxHostageGroups][3];
	const int groups = tf_bot::GroupHostages( v, n, groupOf, centres, tf_bot::kMaxHostageGroups );
	float best = 1e30f;
	bool found = false, busy = false;
	for( int k = 0; k < groups; k++ )
	{
		const Vector c( centres[k][0], centres[k][1], centres[k][2] );
		const int to = tf_bot_nav::NodeNearPoint( c, 300.0f, nullptr );
		if( to < 0 )
			continue;
		Path *p = new Path();
		const SearchResult r = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, nullptr, now, *p, nullptr, team, false );
		if( r == SearchResult::Busy )
			busy = true;
		if( r == SearchResult::Found && p->cost < best )
		{
			best = p->cost;
			point = c;
			node = to;
			found = true;
		}
		delete p;
	}
	if( busy && !found )
		return -1;
	return found ? 1 : 0;
}

void Skip( const char *why, Objective obj )
{
	g.made = true;
	g.active = false;
	ALERT( at_console, "TFBOTFLANK skip objective=%s why=%s\n", obj == Objective::Bomb ? "bomb" : "hostages", why );
}

// build the plan (true when a plan decision was taken: a plan or a final skip; false = try again later)
bool Build( const tf_bot::MissionFacts &f, Objective obj, float now )
{
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	if( nb < 2 )
	{
		if( !g.skipLogged )
		{
			g.skipLogged = true;
			ALERT( at_console, "TFBOTFLANK skip objective=%s why=%s bots=%d\n", obj == Objective::Bomb ? "bomb" : "hostages", "one-bot", nb );
		}
		return false;		// a bot may join, or the second one is not spawned yet: no plan with one bot, asked again
	}
	if( !tf_bot_nav::Available())
	{
		Skip( "no-graph", obj );
		return true;
	}
	// the team's start: the node of the bot nearest the team's middle
	Vector mid( 0, 0, 0 );
	for( int i = 0; i < nb; i++ )
		mid = mid + bots[i]->pev->origin;
	mid = mid * ( 1.0f / nb );
	int centreBot = 0;
	float bd = 1e30f;
	for( int i = 0; i < nb; i++ )
		if(( bots[i]->pev->origin - mid ).Length() < bd )
		{
			bd = ( bots[i]->pev->origin - mid ).Length();
			centreBot = i;
		}
	const int team = (int)bots[centreBot]->m_tfTeam;
	const int from = tf_nav_world::NearestReachableNode( Feet( bots[centreBot] ), tf_bot_nav::kMask, bots[centreBot]->edict());
	if( from < 0 )
	{
		Skip( "no-start-node", obj );
		return true;
	}
	Vector objPoint( 0, 0, 0 );
	int to = -1;
	if( obj == Objective::Hostages )
	{
		const int r = PickHostageObjective( bots[centreBot], from, team, now, objPoint, to );
		if( r < 0 )
			return false;
		if( r == 0 )
		{
			Skip( "no-hostage-route", obj );
			return true;
		}
	}
	else
	{
		CBaseEntity *bomb = nullptr;
		tf_bomb_vis::Kind kind = tf_bomb_vis::Kind::Carried;
		CBasePlayer *carrier = nullptr;
		if( !tf_bomb_vis::Current( bomb, kind, carrier ) || kind != tf_bomb_vis::Kind::Planted || !bomb )
			return false;
		objPoint = bomb->pev->origin;
		to = tf_nav_world::NearestReachableNode( objPoint, tf_bot_nav::kMask, nullptr );
		if( to < 0 )
		{
			Skip( "no-bomb-node", obj );
			return true;
		}
	}
	std::vector<Path *> paths;		// the kept routes, route 1 first
	std::vector<tf_bot_flank::Link> tails[tf_bot_flank::kMaxRoutes];
	std::vector<float> tailLens[tf_bot_flank::kMaxRoutes];
	float lens[tf_bot_flank::kMaxRoutes] = {};
	float shared[tf_bot_flank::kMaxRoutes] = {};
	auto freeAll = [&]( Path *extra )
	{
		for( Path *p : paths )
			delete p;
		paths.clear();
		delete extra;
	};
	// the tail (last 15 m) of a route: its links and their lengths
	auto tailOf = [&]( const Path &p, std::vector<tf_bot_flank::Link> &links, std::vector<float> &ls )
	{
		std::vector<float> flat;
		Points( p, flat );
		links.resize( tf_bot_flank::kMaxTail );
		ls.resize( tf_bot_flank::kMaxTail );
		const int n = tf_bot_flank::TailLinks( p.nodes, ( const float ( * )[3] )flat.data(), p.count, links.data(), tf_bot_flank::kMaxTail, ls.data());
		links.resize( n );
		ls.resize( n );
	};
	Path *mainP = new Path();
	UsedCost plainCost( tf_nav_world::Graph());
	const SearchResult r1 = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, nullptr, now, *mainP, &plainCost, team, false );
	if( r1 == SearchResult::Busy )
	{
		freeAll( mainP );
		return false;
	}
	if( r1 != SearchResult::Found || mainP->count < 2 )
	{
		freeAll( mainP );
		Skip( "no-main-route", obj );
		return true;
	}
	paths.push_back( mainP );
	lens[0] = RouteLength( *mainP );
	tailOf( *mainP, tails[0], tailLens[0] );
	// D10.1: the next routes: every route found so far (kept or not) makes its links dearer, so the next search goes elsewhere; a candidate is kept when it is not too long and distinct
	UsedCost usedCost( tf_nav_world::Graph());
	usedCost.AddRoute( *mainP );
	int routeCount = 1, rejected = 0;
	for( int attempt = 0; attempt < 5 && routeCount < tf_bot_flank::kMaxRoutes; attempt++ )
	{
		Path *cand = new Path();
		const SearchResult rk = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, nullptr, now, *cand, &usedCost, team, false );
		if( rk == SearchResult::Busy )
		{
			freeAll( cand );
			return false;
		}
		if( rk != SearchResult::Found || cand->count < 2 )
		{
			delete cand;
			break;
		}
		usedCost.AddRoute( *cand );
		std::vector<tf_bot_flank::Link> ct;
		std::vector<float> cl;
		tailOf( *cand, ct, cl );
		bool distinct = true;
		float worst = 0.0f;
		for( int k = 0; k < routeCount; k++ )
		{
			const float s1 = tf_bot_flank::SharedTailShare( ct.data(), (int)ct.size(), cl.data(), tails[k].data(), (int)tails[k].size());
			const float s2 = tf_bot_flank::SharedTailShare( tails[k].data(), (int)tails[k].size(), tailLens[k].data(), ct.data(), (int)ct.size());
			worst = fmaxf( worst, fmaxf( s1, s2 ));
			if( !tf_bot_flank::RoutesDistinct( ct.data(), (int)ct.size(), cl.data(), tails[k].data(), (int)tails[k].size(), tailLens[k].data()))
				distinct = false;
		}
		const float len = RouteLength( *cand );
		if( !tf_bot_flank::KeepRoute( lens[0], len, distinct ))
		{
			rejected++;
			ALERT( at_console, "TFBOTFLANK candidate rejected len=%.0f main=%.0f distinct=%d shared=%.2f\n", len, lens[0], distinct ? 1 : 0, worst );
			delete cand;
			continue;
		}
		lens[routeCount] = len;
		shared[routeCount] = worst;
		tails[routeCount] = ct;
		tailLens[routeCount] = cl;
		paths.push_back( cand );
		routeCount++;
	}
	const int found = routeCount;
	if( obj == Objective::Bomb )
	{
		// H36: the retake must still be possible by the main route; H47: a route that cannot arrive in time is dropped (one left: everyone goes straight to the P15o defuse)
		const float holdTravel = tf_bot_flank::kHoldBefore * kPushWalkFactor / tf_speed::kBaseMaxSpeed;
		if( !tf_bot_flank::FlankFitsBomb( f.bombLeft, lens[0] / tf_speed::kBaseMaxSpeed, tf_bomb_rules::kDefuseTime ))
		{
			ALERT( at_console, "TFBOTFLANK skip objective=bomb why=bomb-time left=%.1f travel=%.1f\n", f.bombLeft, lens[0] / tf_speed::kBaseMaxSpeed );
			freeAll( nullptr );
			g.made = true;
			g.active = false;
			return true;
		}
		int keep = 1;
		for( int k = 1; k < routeCount; k++ )
		{
			if( !tf_bot_flank::FlankArrivesInTime( f.bombLeft, lens[k] / tf_speed::kBaseMaxSpeed, holdTravel, tf_bomb_rules::kDefuseTime ))
			{
				ALERT( at_console, "TFBOTFLANK route dropped objective=bomb route=%d why=too-slow left=%.1f route-time=%.1f hold=%.1f\n", k + 1, f.bombLeft, lens[k] / tf_speed::kBaseMaxSpeed, holdTravel );
				delete paths[k];
				paths[k] = nullptr;
				continue;
			}
			if( keep != k )
			{
				paths[keep] = paths[k];
				paths[k] = nullptr;
				lens[keep] = lens[k];
				shared[keep] = shared[k];
				tails[keep] = tails[k];
				tailLens[keep] = tailLens[k];
			}
			keep++;
		}
		paths.resize( keep );
		routeCount = keep;
		if( found >= 2 && routeCount == 1 )
		{
			ALERT( at_console, "TFBOTFLANK skip objective=bomb why=flank-too-slow left=%.1f routes=%d\n", f.bombLeft, found );
			freeAll( nullptr );
			g.made = true;
			g.active = false;
			return true;
		}
	}
#ifdef TF_DEV_TESTS
	for( int k = 0; k < tf_bot_flank::kMaxRoutes; k++ )
	{
		g_line[k].clear();
		for( int i = 0; k < routeCount && i + 1 < paths[k]->count; i++ )
			g_line[k].push_back( { FloorOf( paths[k]->nodes[i] ) + Vector( 0, 0, 12.0f + 8.0f * k ), FloorOf( paths[k]->nodes[i + 1] ) + Vector( 0, 0, 12.0f + 8.0f * k ) } );
	}
#endif
	const tf_bot_flank::Split sp = tf_bot_flank::DecideSplit( nb, routeCount );
	g.made = true;
	g.active = sp.kind != tf_bot_flank::PlanKind::None;
	g.obj = obj;
	g.kind = sp.kind;
	g.planAt = now;
	g.planId++;
	g.pushed = false;
	g.why = tf_bot_flank::PushWhy::None;
	g.objPoint = objPoint;
	g.routeN = 0;
	g.waveAt = now + tf_bot_flank::kWaveGap;
	memset( g.role, 0, sizeof( g.role ));
	memset( g.routeOf, 0, sizeof( g.routeOf ));
	for( int i = 0; i < 33; i++ )
	{
		g.holdSeen[i] = -100.0f;
		g.nearNoted[i] = false;
	}
	for( int k = 0; k < tf_bot_flank::kMaxRoutes; k++ )
		g.route[k] = RoutePlan();
	if( sp.kind == tf_bot_flank::PlanKind::Routes )
	{
		// each group's walk: hops along its route, the hold spot (12 m or more before the objective, cover preferred) one of them
		g.routeN = sp.routes;
		for( int k = 0; k < g.routeN; k++ )
		{
			RoutePlan &rp = g.route[k];
			rp.len = lens[k];
			std::vector<float> flat;
			std::vector<unsigned char> cover;
			Points( *paths[k], flat );
			cover.resize( paths[k]->count );
			for( int i = 0; i < paths[k]->count; i++ )
				cover[i] = ( tf_nav_world::Graph().At( paths[k]->nodes[i] ).flags & tf_nav::kNodeCamp ) ? 1 : 0;
			const int hi = tf_bot_flank::HoldIndex( ( const float ( * )[3] )flat.data(), cover.data(), paths[k]->count );
			int hopIdx[48];
			int hn = tf_bot_flank::HopIndices( ( const float ( * )[3] )flat.data(), paths[k]->count, hopIdx, 47 );
			if( hi >= 0 )
			{
				// the hold node is a hop of its own: insert it in order
				int at = 0;
				while( at < hn && hopIdx[at] < hi )
					at++;
				if( at >= hn || hopIdx[at] != hi )
				{
					for( int m = hn; m > at; m-- )
						hopIdx[m] = hopIdx[m - 1];
					hopIdx[at] = hi;
					hn++;
				}
				rp.holdHop = at;
				rp.holdPoint = FloorOf( paths[k]->nodes[hi] );
			}
			for( int i = 0; i < hn && rp.hopN < 48; i++ )
				rp.hops[rp.hopN++] = FloorOf( paths[k]->nodes[hopIdx[i]] );
		}
		int count[tf_bot_flank::kMaxRoutes] = {};
		tf_bot_flank::DealRoutes( nb, g.routeN, lens, count );
		// D10.3: a bot goes to the route that has a hop nearest to it (the routes share their first part: the bots there are dealt by the counts)
		float toStart[33][tf_bot_flank::kMaxRoutes];
		for( int k = 0; k < g.routeN; k++ )
			for( int i = 0; i < nb; i++ )
			{
				float best = 1e30f;
				for( int h = 0; h < g.route[k].hopN; h++ )
					best = fminf( best, ( Feet( bots[i] ) - g.route[k].hops[h] ).Length());
				toStart[i][k] = best;
			}
		unsigned char which[33];
		tf_bot_flank::AssignToRoutes( toStart, nb, g.routeN, count, which );
		for( int i = 0; i < nb; i++ )
		{
			g.role[bots[i]->entindex()] = Role::Route;
			g.routeOf[bots[i]->entindex()] = which[i];
			g.route[which[i]].dealt++;
		}
		for( int k = 0; k < g.routeN; k++ )
			g.route[k].len = lens[k];
		char lenText[64] = "", sharedText[64] = "", dealText[64] = "";
		for( int k = 0; k < g.routeN; k++ )
		{
			snprintf( lenText + strlen( lenText ), sizeof( lenText ) - strlen( lenText ), k ? "/%.0f" : "%.0f", lens[k] );
			snprintf( dealText + strlen( dealText ), sizeof( dealText ) - strlen( dealText ), k ? "/%d" : "%d", g.route[k].dealt );
			if( k > 0 )
				snprintf( sharedText + strlen( sharedText ), sizeof( sharedText ) - strlen( sharedText ), k > 1 ? "/%.2f" : "%.2f", shared[k] );
		}
		ALERT( at_console, "TFBOTFLANK plan id=%d objective=%s kind=routes bots=%d routes=%d found=%d rejected=%d len=%s shared=%s deal=%s\n", g.planId, obj == Objective::Bomb ? "bomb" : "hostages", nb, g.routeN, found, rejected, lenText, sharedText, dealText );
		for( int i = 0; i < nb; i++ )
			ALERT( at_console, "TFBOTFLANK role slot=%d route=%d pos=(%.0f %.0f %.0f)\n", bots[i]->entindex(), g.routeOf[bots[i]->entindex()] + 1, bots[i]->pev->origin.x, bots[i]->pev->origin.y, bots[i]->pev->origin.z );
		for( int k = 0; k < g.routeN; k++ )
			ALERT( at_console, "TFBOTFLANK route %d hops=%d hold-hop=%d hold-dist=%.0f bots=%d\n", k + 1, g.route[k].hopN, g.route[k].holdHop, g.route[k].holdHop >= 0 ? ( g.route[k].holdPoint - objPoint ).Length() : -1.0f, g.route[k].dealt );
		// P15cq.9: the Rebel guards of this hostage group watch the entrances of these routes (the point 15 m before the group on each)
		if( obj == Objective::Hostages )
		{
			float entr[tf_bot_flank::kMaxRoutes][3];
			int ne = 0;
			for( int k = 0; k < g.routeN; k++ )
			{
				std::vector<float> flat;
				Points( *paths[k], flat );
				float e[3];
				if( tf_bot::EntranceOfRoute( ( const float ( * )[3] )flat.data(), paths[k]->count, tf_bot::kEntranceAhead, e ))
				{
					entr[ne][0] = e[0];
					entr[ne][1] = e[1];
					entr[ne][2] = e[2];
					ne++;
				}
			}
			tf_bot_team::SetRouteEntrances( objPoint, entr, ne );
		}
	}
	else if( sp.kind == tf_bot_flank::PlanKind::Waves )
	{
		ALERT( at_console, "TFBOTFLANK plan id=%d objective=%s kind=waves bots=%d routes=1 found=%d rejected=%d len=%.0f wave1=%d wave2=%d\n", g.planId, obj == Objective::Bomb ? "bomb" : "hostages", nb, found, rejected, lens[0], sp.wave1, sp.wave2 );
		// the first wave: the bots nearest the objective by straight line
		int order[33];
		for( int i = 0; i < nb; i++ )
			order[i] = i;
		for( int i = 0; i < nb; i++ )
			for( int k = i + 1; k < nb; k++ )
				if(( Feet( bots[order[k]] ) - objPoint ).Length() < ( Feet( bots[order[i]] ) - objPoint ).Length())
				{
					const int t = order[i];
					order[i] = order[k];
					order[k] = t;
				}
		for( int i = 0; i < nb; i++ )
		{
			g.role[bots[order[i]]->entindex()] = i < sp.wave1 ? Role::Wave1 : Role::Wave2;
			ALERT( at_console, "TFBOTFLANK role slot=%d role=%s\n", bots[order[i]]->entindex(), RoleName( g.role[bots[order[i]]->entindex()] ));
		}
		if( obj == Objective::Hostages )
		{
			std::vector<float> flat;
			Points( *paths[0], flat );
			float e[3], entr[1][3];
			if( tf_bot::EntranceOfRoute( ( const float ( * )[3] )flat.data(), paths[0]->count, tf_bot::kEntranceAhead, e ))
			{
				entr[0][0] = e[0]; entr[0][1] = e[1]; entr[0][2] = e[2];
				tf_bot_team::SetRouteEntrances( objPoint, entr, 1 );
			}
		}
	}
	freeAll( nullptr );
	return true;
}

void End( const char *why, float now )
{
	if( !g.active )
		return;
	g.active = false;
	ALERT( at_console, "TFBOTFLANK end why=%s age=%.1f\n", why, now - g.planAt );
}
}

const char *RoleName( Role r )
{
	switch( r )
	{
	case Role::Route: return "route";
	case Role::Wave1: return "wave1";
	case Role::Wave2: return "wave2";
	default: break;
	}
	return "none";
}

void Reset( void )
{
	ClearAll( -1 );
}

void Frame( void )
{
	const float now = gpGlobals->time;
	if( now < g.nextAt )
		return;
	g.nextAt = now + 0.5f;
	tf_bot::MissionFacts f = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->GetMissionFacts( f );
	const Objective want = f.hostageRound ? Objective::Hostages : ( f.hasMission && f.bombState == 1 ? Objective::Bomb : Objective::None );
	if( f.round != g.round )
	{
		if( g.active )
			End( "round", now );
		ClearAll( f.round );
	}
	if( f.phase != tf_bot::Phase::Live )
	{
		if( g.active )
			End( "not-live", now );
		g.active = false;
		return;
	}
	if( want == Objective::None )
	{
		if( g.active )
			End( g.obj == Objective::Bomb ? "bomb-over" : "no-objective", now );
		return;
	}
	if( !g.made )
	{
		if( Build( f, want, now ))
			g.nextAt = now + 0.25f;
		return;
	}
	if( !g.active || g.pushed )
		return;
	// the push (D10.5): the groups alive, the groups in place at their hold spot (a group is in place when every living bot of it was seen holding in the last 1.5 s; it stays in place once it was)
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	float nearest = -1.0f;
	for( int i = 0; i < nb; i++ )
	{
		const float d = ( Feet( bots[i] ) - g.objPoint ).Length();
		if( nearest < 0.0f || d < nearest )
			nearest = d;
	}
	tf_bot_flank::PushWhy why = tf_bot_flank::PushWhy::None;
	int inPlaceN = 0, usedN = 0;
	if( g.kind == tf_bot_flank::PlanKind::Routes )
	{
		int living[tf_bot_flank::kMaxRoutes] = {}, atHold[tf_bot_flank::kMaxRoutes] = {};
		for( int i = 0; i < nb; i++ )
		{
			const int slot = bots[i]->entindex();
			if( g.role[slot] != Role::Route || g.routeOf[slot] >= g.routeN )
				continue;
			const int r = g.routeOf[slot];
			living[r]++;
			// P15cq.11: seen holding, or within 8 m of the hold spot (a fight on the way or at the hold keeps a bot from the walk that notes the hold)
			Vector holdAt;
			const bool haveHold = HopPoint( slot, HoldHop( slot ), holdAt );
			const Vector feet = Feet( bots[i] );
			if( tf_bot_flank::BotInPlace( now - g.holdSeen[slot], haveHold ? ( feet - holdAt ).Length2D() : -1.0f, haveHold ? feet.z - holdAt.z : 0.0f ))
			{
				atHold[r]++;
				if( now - g.holdSeen[slot] > tf_bot_flank::kHoldSeenWindow && !g.nearNoted[slot] )
				{
					g.nearNoted[slot] = true;		// counted in place by the 8 m rule only: before P15cq.11 this bot kept its group from being in place
					ALERT( at_console, "TFBOTFLANK inplace-near slot=%d route=%d dist=%.1f m\n", slot, r + 1, ( feet - holdAt ).Length2D() / tf_bot_flank::kUnitsPerMeter );
				}
			}
		}
		float holdAge[tf_bot_flank::kMaxRoutes];
		bool alive[tf_bot_flank::kMaxRoutes];
		for( int r = 0; r < g.routeN; r++ )
		{
			if( g.route[r].dealt <= 0 )
				continue;		// no bot was dealt to this route: it takes no part in the push
			RoutePlan &rp = g.route[r];
			if( rp.inPlaceAt < 0.0f && living[r] > 0 && atHold[r] == living[r] )
			{
				rp.inPlaceAt = now;
				ALERT( at_console, "TFBOTFLANK inplace route=%d bots=%d age=%.1f\n", r + 1, living[r], now - g.planAt );
			}
			holdAge[usedN] = rp.inPlaceAt >= 0.0f ? now - rp.inPlaceAt : -1.0f;
			alive[usedN] = living[r] > 0;
			if( rp.inPlaceAt >= 0.0f )
				inPlaceN++;
			usedN++;
		}
		why = tf_bot_flank::ShouldPushRoutes( holdAge, alive, usedN, now - g.planAt );
	}
	if( g.obj == Objective::Bomb && why == tf_bot_flank::PushWhy::None )
	{
		// the bomb clock: the defuse must still be possible once the nearest bot has walked to the bomb (the P15o rule plus the flank's margin)
		if( nb > 0 && !tf_bot_flank::FlankFitsBomb( f.bombLeft, nearest * kPushWalkFactor / tf_speed::kBaseMaxSpeed, tf_bomb_rules::kDefuseTime ))
			why = tf_bot_flank::PushWhy::Timeout;
	}
	if( why != tf_bot_flank::PushWhy::None )
	{
		g.pushed = true;
		g.why = why;
		ALERT( at_console, "TFBOTFLANK push why=%s age=%.1f alive=%d nearest=%.0f routes=%d inplace=%d\n", tf_bot_flank::PushWhyName( why ), now - g.planAt, nb, nearest, usedN, inPlaceN );
	}
}

Role RoleOf( int slot )
{
	return g.active && slot > 0 && slot < 33 ? g.role[slot] : Role::None;
}

int RouteOf( int slot )
{
	return g.active && slot > 0 && slot < 33 && g.role[slot] == Role::Route ? g.routeOf[slot] : -1;
}

bool Active( void ) { return g.active; }
bool Pushed( void ) { return g.active && g.pushed; }
Objective ObjectiveKind( void ) { return g.active ? g.obj : Objective::None; }
tf_bot_flank::PlanKind Kind( void ) { return g.active ? g.kind : tf_bot_flank::PlanKind::None; }
int PlanId( void ) { return g.planId; }
int RouteCount( void ) { return g.active ? g.routeN : 0; }
// the hop of the bot's route nearest to `feet` (3D), at most the hold hop: where a bot joins its route when it first walks it (the bots may be far from the start by then: the usual task ran first)
int NearestHop( int slot, const Vector &feet )
{
	const int r = RouteOf( slot );
	if( r < 0 || r >= g.routeN )
		return 0;
	const RoutePlan &rp = g.route[r];
	int best = 0;
	float bd = 1e30f;
	for( int h = 0; h < rp.hopN; h++ )
	{
		const float d = ( feet - rp.hops[h] ).Length();
		if( d < bd )
		{
			bd = d;
			best = h;
		}
	}
	if( rp.holdHop >= 0 && best > rp.holdHop )
		best = rp.holdHop;
	return best;
}
bool ObjectivePoint( Vector &out ) { out = g.objPoint; return g.active; }
bool HoldPoint( int slot, Vector &out )
{
	const int r = RouteOf( slot );
	if( r < 0 || r >= g.routeN || g.route[r].holdHop < 0 )
		return false;
	out = g.route[r].holdPoint;
	return true;
}
int HoldHop( int slot )
{
	const int r = RouteOf( slot );
	return r >= 0 && r < g.routeN ? g.route[r].holdHop : -1;
}
int HopCount( int slot )
{
	const int r = RouteOf( slot );
	return r >= 0 && r < g.routeN ? g.route[r].hopN : 0;
}
bool HopPoint( int slot, int hop, Vector &out )
{
	const int r = RouteOf( slot );
	if( r < 0 || r >= g.routeN || hop < 0 || hop >= g.route[r].hopN )
		return false;
	out = g.route[r].hops[hop];
	return true;
}

void NoteHolding( int slot )
{
	if( slot <= 0 || slot >= 33 )
		return;
	if( g.active && g.holdSeen[slot] < 0.0f )
		ALERT( at_console, "TFBOTFLANK hold slot=%d route=%d\n", slot, g.routeOf[slot] + 1 );
	g.holdSeen[slot] = gpGlobals->time;
}

bool WaveReleased( float now ) { return !g.active || now >= g.waveAt; }
float PlanAge( float now ) { return g.active ? now - g.planAt : 0.0f; }

bool Controls( int slot, float now )
{
	switch( RoleOf( slot ))
	{
	case Role::Route: return true;			// a route bot walks its hops to the end of its route, also after the push (FlankStep gives the bot back at the last hop)
	case Role::Wave2: return !WaveReleased( now );
	default: break;
	}
	return false;
}

#ifdef TF_DEV_TESTS
void DevForcePush( tf_bot_flank::PushWhy why )
{
	if( g.active && !g.pushed )
	{
		g.pushed = true;
		g.why = why;
		ALERT( at_console, "TFBOTFLANK push why=%s age=%.1f alive=%d nearest=%.0f (forced)\n", tf_bot_flank::PushWhyName( why ), gpGlobals->time - g.planAt, -1, -1.0f );
	}
}

void DevForgetPlan( void )
{
	ClearAll( g.round );
	g.round = -1;
}

// tf_dev_bot_flank_draw 1: the routes of the plan (blue, orange, green) as beams to the host, 48 per 0.2 s
void DevDraw( void )
{
	const float now = gpGlobals->time;
	if( now < g_drawNext || !g.active )
		return;
	g_drawNext = now + 0.2f;
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ) || !( host->v.flags & FL_CLIENT ))
		return;
	std::vector<Seg> all;
	std::vector<int> col;
	for( int k = 0; k < tf_bot_flank::kMaxRoutes; k++ )
		for( const Seg &s : g_line[k] ) { all.push_back( s ); col.push_back( k ); }
	if( all.empty())
		return;
	static const unsigned char rgb[3][3] = { { 60, 140, 255 }, { 255, 150, 0 }, { 60, 255, 90 } };
	for( int i = 0; i < 48; i++ )
	{
		if( g_drawCursor >= all.size())
			g_drawCursor = 0;
		const Seg &s = all[g_drawCursor];
		const int c = col[g_drawCursor++];
		MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, nullptr, host );
			WRITE_BYTE( TE_BEAMPOINTS );
			WRITE_COORD( s.a.x ); WRITE_COORD( s.a.y ); WRITE_COORD( s.a.z );
			WRITE_COORD( s.b.x ); WRITE_COORD( s.b.y ); WRITE_COORD( s.b.z );
			WRITE_SHORT( g_sModelIndexLaser );
			WRITE_BYTE( 0 ); WRITE_BYTE( 10 ); WRITE_BYTE( 6 ); WRITE_BYTE( 16 ); WRITE_BYTE( 0 );
			WRITE_BYTE( rgb[c][0] ); WRITE_BYTE( rgb[c][1] ); WRITE_BYTE( rgb[c][2] );
			WRITE_BYTE( 255 ); WRITE_BYTE( 10 );
		MESSAGE_END();
	}
}
#endif
}

// ---- the walk of a bot bound to the plan ----
// true: this tick's movement was the plan's (the caller returns); false: the plan does not bind this bot (now), the usual task goes on
bool CTfBot::FlankStep( CBasePlayer *pl, float dt )
{
	using namespace tf_bot_flank_server;
	const float now = gpGlobals->time;
	if( !Controls( m_index, now ))
		return false;
	if( m_flankPlan != PlanId())
	{
		m_flankPlan = PlanId();
		m_flankHop = NearestHop( m_index, pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ));
		m_flankBest = 1e9f;
		ALERT( at_console, "TFBOTFLANK join slot=%d route=%d hop=%d/%d\n", m_index, RouteOf( m_index ) + 1, m_flankHop, HopCount( m_index ));
		m_flankHopAt = now;
		m_follower.Clear();
	}
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const Role role = RoleOf( m_index );
	if( now - m_flankLastAt > 1.0f )
		m_flankHopAt = now;		// another task ran (a fight, a hunt): the no-progress clock of the hop counts only the time this walk runs
	m_flankLastAt = now;
	if( role == Role::Wave2 )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// the second wave stands at its start until kWaveGap is over
		return true;
	}
	if( role != Role::Route )
		return false;
	Vector hop;
	while( HopPoint( m_index, m_flankHop, hop ))
	{
		if(( hop - feet ).Length2D() < 96.0f && fabsf( hop.z - feet.z ) < 80.0f )
		{
			if( m_flankHop == HoldHop( m_index ) && !Pushed())
			{
				// the group's hold spot: stand, face the objective, until the plan pushes (an enemy in view still wins: the fight task is above the walk)
				NoteHolding( m_index );
				Vector obj;
				if( ObjectivePoint( obj ))
					Look( pl, obj + Vector( 0, 0, 40.0f ), dt, 1.0f );
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				return true;
			}
			m_flankHop++;
			m_flankHopAt = now;
			m_flankBest = 1e9f;
			m_follower.Clear();
			continue;
		}
		break;
	}
	if( !HopPoint( m_index, m_flankHop, hop ))
		return false;		// the end of the route: the usual task (the hostage, the defuse) goes on
	const float toHop = ( hop - feet ).Length2D();
	if( toHop + 96.0f < m_flankBest )
	{
		m_flankBest = toHop;		// a bot that keeps getting nearer to its hop is making progress, however far it started
		m_flankHopAt = now;
	}
	if( now - m_flankHopAt > 25.0f )
	{
		ALERT( at_console, "TFBOTFLANK hop-skip slot=%d hop=%d (no progress for 25 s)\n", m_index, m_flankHop );
		m_flankHop++;
		m_flankHopAt = now;
		m_flankBest = 1e9f;
		m_follower.Clear();
		return true;
	}
	if( now >= m_flankLogAt )
	{
		m_flankLogAt = now + 5.0f;
		ALERT( at_console, "TFBOTFLANK walk slot=%d route=%d hop=%d/%d dist=%.0f dz=%.0f follower=%d pos=(%.0f %.0f %.0f)\n", m_index, RouteOf( m_index ) + 1, m_flankHop, HopCount( m_index ), ( hop - feet ).Length2D(), hop.z - feet.z, m_follower.Active() ? 1 : 0, feet.x, feet.y, feet.z );
	}
	WalkTo( pl, hop, dt, false, false );
	return true;
}
