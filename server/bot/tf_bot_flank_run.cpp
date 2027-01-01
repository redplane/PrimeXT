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
#include "npc/npc_hostage.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_hostage.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_routes.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_route_learn.h"
#include "bot/tf_bot_route_learn_server.h"
#include "bot/tf_bot_chat_server.h"

#include "tf_ghost_server.h"
#include "tf_hostage_control.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_speed.h"
#include "weapons.h"
#include <vector>
#include <unordered_map>
#include <stdio.h>
#include <string.h>

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_rebel_old_cvar;		// tf_bot_hostage_test.cpp
extern cvar_t tf_dev_rescue_old_cvar;		// tf_bot_hostage_test.cpp (P15cx.6)
cvar_t tf_dev_sf_old_cvar = { "tf_dev_sf_old", "0", 0 };
cvar_t tf_dev_sf_escort_cvar = { "tf_dev_sf_escort", "0", 0 };		// P15cx.2: 1 = the P15ct.5 escort plan (leaders, escorts, flankers, 2.5 x routes): the "before" of the before / after evidence		// P15ct.5: 1 = the Special Force bots of a hostage round play as before this task (the "before" evidence)
#endif

namespace tf_bot_flank_server
{
namespace
{
using tf_nav::Path;
using tf_nav::SearchResult;

constexpr float kPushWalkFactor = 1.4f;		// the bomb-clock push counts the straight walk of the nearest bot to the bomb x this (a real walk is longer than the straight line); the flank test (H47) counts the same walk for the hold spot

struct RoutePlan
{
	float len = 0.0f;
	int dealt = 0;			// the bots dealt to this route
	Vector hops[48];		// the walk of the group: the hops, the hold spot among them
	int hopN = 0, holdHop = -1;
	Vector holdPoint = Vector( 0, 0, 0 );
	float inPlaceAt = -1.0f;	// when the whole living group first stood at the hold spot
};
// P15cx.2 (H149, H158): one candidate route of a hostage group on the route board
struct RCand
{
	bool rebelSource = false;
	bool exists = false, active = false;
	float len = 0.0f, value = 0.5f, score = 0.0f;
	int storeIdx = -1;
	bool visHost = false, visMid = false, visZone = false;		// an attacker of this route came within kClearEndU of its hostage end, its middle, its zone end (latched)
	float lastRebelAt = -1e9f;
	tf_bot_escort::RouteState state = tf_bot_escort::RouteState::Unknown;
	int led = 0, rescued = 0, lost = 0, deaths = 0, contacts = 0;
	int attackers = 0;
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
	// P15ct.5: the escort plan of a hostage round (slots are player indices, -1 / 0 = none)
	int groupOf[33];
	int flankRoute[33];
	int fetchEnt[33] = {};
	float fetchAt[33] = {};
	int coverEnt[33] = {};
	int banEnt[33] = {};
	float banUntil[33] = {};
	int callerOf[tf_bot_escort_routes::kMaxGroups] = {};
	float callerAt[tf_bot_escort_routes::kMaxGroups] = {};
	int leaderOf[tf_bot_escort_routes::kMaxGroups] = {};
	int groupsN = 0, refetches = 0, covers = 0;
	float refetchAt = 0.0f;
	float statTotalS = 0.0f, statNeedS = 0.0f, statRescueS = 0.0f;
	bool statLogged = false;
	// P15cx.2: the rescue plan of a hostage round (rescuers and attackers)
	bool rescuing = false, allHunt = false, hasRoutes = false;
	bool isRescuer[33] = {};
	int rGroup[33];			// the group a rescuer works for / an attacker sweeps (-1 none)
	int attRoute[33];		// the candidate an attacker sweeps (-1 none: it hunts)
	bool toZone[33] = {};
	bool longRifle[33] = {};
	float deadAt[33];
	int rChosen[33];		// a rescuer's chosen candidate (-1 wait, -2 none yet)
	float rWaitSince[33], rWaited[33], rWaitLogAt[33];
	bool wasAlive[33] = {};
	Vector lastPos[33];
	float rescuerSince[33] = {};
	int clearFor[33] = {};		// P15cx.8: the rescuer an attacker or guard clears the route for
	float frontAlong[33], frontGainAt[33], heldAt[33], markAlong[33][33], markAt[33][33];
	int markRoute[33];
	float clearNextAt = 0.0f, stallLogAt[33];
	bool held[33] = {};
	float coverNextAt = 0.0f, coverSwitchAt = -100.0f, tripAt[33] = {}, at25[33];		// P15cx.7
	int coverAssigned = 0;
	bool at25Done = false;
	bool isGuard[33] = {};		// P15cx.6 (H175): a guard covers one rescuer (bot or human) and his hostages
	int guardFor[33] = {};		// the rescuer's player slot
	bool guardForHuman[33] = {};
	float guardGapAt[33];		// per rescuer slot: since when he has no guard (-1 none)
	int droppedRole = 0;		// RoleSplit3::dropped of the plan
	// P15cx.11 (H185 to H196): the groups of a rescuer and his attackers
	int grpOf[33] = {};		// attacker slot -> the rescuer slot whose group he belongs to
	float collectEndAt[33] = {};	// rescuer slot: the time his collect ended (0 none)
	int grpState[33] = {};		// rescuer slot: tf_bot_escort::GroupState
	int guide[33] = {};		// rescuer slot -> the guide slot the hostages walk behind (0: the rescuer leads)
	float guideAlong[33] = {}, firstAlong[33] = {}, lastAlong[33] = {}, rescuerAlong[33] = {};
	float lagWaitStart[33] = {}, lagOffUntil[33] = {}, groupLogAt[33] = {}, walkLogAt[33] = {};
	bool lagHold[33] = {};
	float guideAt[33] = {};
	float guideBanUntil[33] = {};	// attacker slot: not a guide until then (he stood still as one)
	float ghostFarSince = -1.0f, ghostHoldStart = -1.0f, ghostHoldOffUntil = 0.0f, ghostLogAt = 0.0f;
	int ghostPace = 0;
	RCand cand[tf_bot_escort_routes::kMaxGroups][tf_bot_flank::kMaxCandidates];
	int nCand[tf_bot_escort_routes::kMaxGroups] = {}, nActive[tf_bot_escort_routes::kMaxGroups] = {}, activeIdx[tf_bot_escort_routes::kMaxGroups][tf_bot_route_learn::kMaxActive] = {};
	int humansLeading = 0, rescuersLogged = 0;
	float liveAt = -1.0f;
	bool at30Done = false, finished = false;
	int ledCand[64];		// hostage entity index -> the candidate (group * 8 + idx) it was led onto this round (-1 none)
	int ledState[64] = {};	// 0 not led, 1 led and alive, 2 done
	int lastRescued = 0;
	float roundPlayStart = 0.0f;
	int deathsLogged = 0;
	State()
	{
		for( int i = 0; i < 33; i++ )
		{
			groupOf[i] = flankRoute[i] = -1;
			rGroup[i] = attRoute[i] = -1;
			deadAt[i] = -1.0f;
			rChosen[i] = -2;
			rWaitSince[i] = -1.0f;
			guardGapAt[i] = -1.0f;
			at25[i] = -1.0f;
			frontAlong[i] = -1.0f;
			frontGainAt[i] = heldAt[i] = stallLogAt[i] = -100.0f;
			markRoute[i] = -1;
			for( int j = 0; j < 33; j++ )
				markAlong[i][j] = markAt[i][j] = -1.0f;
			rWaited[i] = rWaitLogAt[i] = 0.0f;
			lastPos[i] = Vector( 0, 0, 0 );
		}
		for( int i = 0; i < 64; i++ )
			ledCand[i] = -1;
	}
};
State g;
#ifdef TF_DEV_TESTS
int g_devRouteForce = -1;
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
Vector g_spawnPos[33];		// P15cx.11: the Live positions of the Special Force bots
float g_maxFromSpawn[33];	// P15cx.11 (H194): the farthest each Special Force bot has been from that position since Live (0.5 s samples)
Vector g_ghostCentre( 0, 0, 0 );	// P15cx.11 (H196): the centre of the living Special Force bots in a Ghost match group
bool g_ghostCentreOk = false;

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
bool BuildEscort( const tf_bot::MissionFacts &f, float now );
bool BuildRescue( const tf_bot::MissionFacts &f, float now );
bool NewPlanOn( void );
bool GroupModeCfg( void );

bool Build( const tf_bot::MissionFacts &f, Objective obj, float now )
{
	if( obj == Objective::Escort )
		return NewPlanOn() ? BuildRescue( f, now ) : BuildEscort( f, now );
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
	// P15ct.4: the route search lives in tf_bot_routes (one finder for the bomb retake and the escort routes of a hostage round); route 1 first
	tf_bot_routes::RouteSet set;
	const tf_bot_routes::Result fr = tf_bot_routes::Find( from, to, nullptr, tf_bot_nav::kMask, nullptr, team, now, set );
	if( fr == tf_bot_routes::Result::Busy )
		return false;
	if( fr != tf_bot_routes::Result::Found )
	{
		Skip( "no-main-route", obj );
		return true;
	}
	std::vector<Path *> paths;		// the kept routes, route 1 first (owned here from now on)
	float lens[tf_bot_flank::kMaxRoutes] = {};
	float shared[tf_bot_flank::kMaxRoutes] = {};
	for( int k = 0; k < set.n; k++ )
	{
		paths.push_back( set.path[k] );
		set.path[k] = nullptr;
		lens[k] = set.len[k];
		shared[k] = set.shared[k];
	}
	int routeCount = set.n;
	const int rejected = set.rejected;
	auto freeAll = [&]( Path *extra )
	{
		for( Path *p : paths )
			delete p;
		paths.clear();
		delete extra;
	};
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

void FinishRound( float now );
void End( const char *why, float now )
{
	if( !g.active )
		return;
	FinishRound( now );
	g.active = false;
	ALERT( at_console, "TFBOTFLANK end why=%s age=%.1f\n", why, now - g.planAt );
}

// ==== P15ct.5: the escort plan of a hostage round (H89, H110 to H112) ====
constexpr int kMaxG = tf_bot_escort_routes::kMaxGroups;
struct HInfo { int ent, group, leader; tf_hostage_control::Control ctl; Vector pos; };
constexpr float kCallerCoverS = 15.0f;		// a caller or fetcher who has not got a follower yet covers the hostages of his group for this long plus the walk to them (straight distance / kCallerWalkU)
constexpr float kNearerMarginU = 8.0f * 39.37f;		// a free bot this much nearer to a hostage than the caller on his way takes it
constexpr float kCallerWalkU = 100.0f;		// u/s: the walk of a caller through a map (doors, turns, fights) counted for the cover window

int ReadHostages( HInfo *out, int cap )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntitiesFrame( ents, tf_hostage_server::kMaxRecords );
	int k = 0;
	for( int i = 0; i < n && k < cap; i++ )
	{
		const tf_hostage_control::Control c = tf_hostage_server::ControlOf( ents[i] );
		if( c == tf_hostage_control::Control::Dead || c == tf_hostage_control::Control::Rescued )
			continue;
		HInfo &h = out[k++];
		h.ent = ents[i]->entindex();
		h.group = tf_bot_escort_routes::GroupOf( h.ent );
		if( h.group < 0 || h.group >= kMaxG )
			h.group = 0;
		h.ctl = c;
		h.leader = c == tf_hostage_control::Control::LedBySf ? tf_hostage_server::ControlLeaderOf( h.ent ) : 0;
		h.pos = ents[i]->pev->origin;
	}
	return k;
}

bool OldMode( void )
{
#ifdef TF_DEV_TESTS
	return SfOld() || tf_dev_rebel_old_cvar.value > 0.0f;
#else
	return false;
#endif
}

int CountLeadBy( const HInfo *hs, int nh, int slot, int group )
{
	int n = 0;
	for( int i = 0; i < nh; i++ )
		if( hs[i].leader == slot && ( group < 0 || hs[i].group == group ))
			n++;
	return n;
}

// the nearest living plan bot (by straight distance) of the list; -1 none
int NearestFree( CBasePlayer **bots, int nb, const bool *taken, const Vector &p )
{
	int best = -1;
	float bd = 1e30f;
	for( int i = 0; i < nb; i++ )
	{
		if( taken[i] )
			continue;
		const float d = ( bots[i]->pev->origin - p ).Length();
		if( d < bd )
		{
			bd = d;
			best = i;
		}
	}
	return best;
}

bool GroupPoint( int group, Vector &out )
{
	float c[3];
	if( !tf_bot_escort_routes::GroupCentre( group, c ))
		return false;
	out = Vector( c[0], c[1], c[2] );
	return true;
}

bool BuildEscort( const tf_bot::MissionFacts &f, float now )
{
	(void)f;
	if( !tf_bot_escort_routes::Ready())
		return false;
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	if( nh == 0 )
	{
		Skip( "no-hostage", Objective::Escort );
		return true;
	}
	if( nb < 2 )
	{
		if( !g.skipLogged )
		{
			g.skipLogged = true;
			ALERT( at_console, "TFBOTFLANK skip objective=zone why=one-bot bots=%d\n", nb );
		}
		return false;
	}
	int living[kMaxG] = {};
	for( int i = 0; i < nh; i++ )
		living[hs[i].group]++;
	int order[kMaxG], ng = 0;
	for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
		if( living[k] > 0 && tf_bot_escort_routes::ZoneOf( k ) >= 0 && tf_bot_escort_routes::RouteCount( k ) > 0 )
			order[ng++] = k;
	if( ng == 0 )
	{
		Skip( "no-hostage-route", Objective::Escort );
		return true;
	}
	Vector mid( 0, 0, 0 );
	for( int i = 0; i < nb; i++ )
		mid = mid + bots[i]->pev->origin;
	mid = mid * ( 1.0f / nb );
	for( int a = 0; a < ng; a++ )		// the group with the most living hostages first, then the nearest
		for( int b = a + 1; b < ng; b++ )
		{
			Vector pa, pb;
			GroupPoint( order[a], pa );
			GroupPoint( order[b], pb );
			if( living[order[b]] > living[order[a]] || ( living[order[b]] == living[order[a]] && ( pb - mid ).Length() < ( pa - mid ).Length()))
			{
				const int t = order[a];
				order[a] = order[b];
				order[b] = t;
			}
		}
	const int routes0 = tf_bot_escort_routes::RouteCount( order[0] );
	const tf_bot_escort::Split sp = tf_bot_escort::EscortRoles( nb, ng, routes0 );
	// a clean plan
	const int id = g.planId;
	const int round = g.round;
	const float st0 = g.statTotalS, st1 = g.statNeedS, st2 = g.statRescueS;		// the rescue share counts from the first live moment, plan or not
	const float liveAt0 = g.liveAt;
	const bool at30 = g.at30Done;
	g = State();
	g.planId = id + 1;
	g.round = round;
	g.statTotalS = st0;
	g.statNeedS = st1;
	g.statRescueS = st2;
	g.liveAt = liveAt0;
	g.at30Done = at30;
	g.made = true;
	g.active = true;
	g.obj = Objective::Escort;
	g.kind = tf_bot_flank::PlanKind::Routes;
	g.planAt = now;
	g.routeN = routes0;
	g.groupsN = ng;
	for( int i = 0; i < 33; i++ )
		g.holdSeen[i] = -100.0f;
	bool taken[33] = {};
	// the leaders: the nearest free bot to each group (a bot that already leads its hostages first)
	int leaderSlotOf[kMaxG];
	for( int k = 0; k < sp.leaders && k < ng; k++ )
	{
		Vector c;
		GroupPoint( order[k], c );
		int pick = -1;
		for( int i = 0; i < nb && pick < 0; i++ )
			if( !taken[i] && CountLeadBy( hs, nh, bots[i]->entindex(), order[k] ) > 0 )
				pick = i;
		if( pick < 0 )
			pick = NearestFree( bots, nb, taken, c );
		if( pick < 0 )
			break;
		taken[pick] = true;
		const int slot = bots[pick]->entindex();
		g.role[slot] = Role::Leader;
		g.groupOf[slot] = order[k];
		g.callerOf[order[k]] = slot;
		g.callerAt[order[k]] = now;
		leaderSlotOf[k] = slot;
	}
	// the escorts dealt over the leaders, the nearest to their group
	int perLeader[kMaxG], hostagesOf[kMaxG];
	for( int k = 0; k < ng; k++ )
		hostagesOf[k] = living[order[k]];
	tf_bot_escort::DealEscorts( hostagesOf, sp.leaders < ng ? sp.leaders : ng, sp.escorts, perLeader );
	for( int k = 0; k < sp.leaders && k < ng; k++ )
	{
		Vector c;
		GroupPoint( order[k], c );
		for( int e = 0; e < perLeader[k]; e++ )
		{
			const int pick = NearestFree( bots, nb, taken, c );
			if( pick < 0 )
				break;
			taken[pick] = true;
			const int slot = bots[pick]->entindex();
			g.role[slot] = Role::Escort;
			g.groupOf[slot] = order[k];
		}
	}
	// the flankers: every bot left, on the routes 2 and 3 of the first group (route 1 when it has one)
	int fi = 0;
	for( int i = 0; i < nb; i++ )
	{
		if( taken[i] )
			continue;
		taken[i] = true;
		const int slot = bots[i]->entindex();
		g.role[slot] = Role::Flanker;
		g.groupOf[slot] = order[0];
		g.flankRoute[slot] = routes0 > 1 ? 1 + ( fi % ( routes0 - 1 )) : 0;
		fi++;
	}
	char lenText[64] = "";
	for( int k = 0; k < routes0; k++ )
		snprintf( lenText + strlen( lenText ), sizeof( lenText ) - strlen( lenText ), k ? "/%.0f" : "%.0f", tf_bot_escort_routes::RouteLength( order[0], k ));
	ALERT( at_console, "TFBOTFLANK plan id=%d objective=zone routes=%d from=hostages groups=%d leaders=%d escorts=%d flankers=%d bots=%d zone=%d len=%s\n", g.planId, routes0, ng, sp.leaders, sp.escorts, sp.flankers, nb, tf_bot_escort_routes::ZoneOf( order[0] ), lenText );
	for( int i = 0; i < nb; i++ )
	{
		const int slot = bots[i]->entindex();
		ALERT( at_console, "TFBOTFLANK role slot=%d role=%s group=%d route=%d pos=(%.0f %.0f %.0f)\n", slot, RoleName( g.role[slot] ), g.groupOf[slot], g.role[slot] == Role::Flanker ? g.flankRoute[slot] + 1 : 0, bots[i]->pev->origin.x, bots[i]->pev->origin.y, bots[i]->pev->origin.z );
	}
#ifdef TF_DEV_TESTS
	for( int k = 0; k < tf_bot_flank::kMaxRoutes; k++ )
	{
		g_line[k].clear();
		static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
		const int n = k < routes0 ? tf_bot_escort_routes::RoutePoints( order[0], k, pts, tf_bot_escort_routes::kMaxRoutePoints ) : 0;
		for( int i = 0; i + 1 < n; i++ )
			g_line[k].push_back( { Vector( pts[i][0], pts[i][1], pts[i][2] + 12.0f + 8.0f * k ), Vector( pts[i + 1][0], pts[i + 1][1], pts[i + 1][2] + 12.0f + 8.0f * k ) } );
	}
#endif
	(void)leaderSlotOf;
	return true;
}

// ==== P15cx.2 (H135 to H138, H149, H152, H158): the rescue plan: rescuers lead, attackers sweep the routes ====
namespace rs = tf_bot_escort;
constexpr float kReplaceAfterS = 2.0f;			// H136: a dead rescuer is replaced by the nearest attacker after this long
constexpr float kRebelMemoryS = 12.0f;			// the memory of a bot holds a Rebel this long (Seen / LastSeen 8 s, Heard 5 s)

bool NewPlanOn( void )
{
#ifdef TF_DEV_TESTS
	if( tf_dev_sf_escort_cvar.value > 0.0f )
		return false;
#endif
	return !OldMode();
}

int CountHumansSf( int *leading, const HInfo *hs, int nh )
{
	int humans = 0, lead = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam != tf_teams::Team::SpecialForce || FBitSet( pl->pev->flags, FL_FAKECLIENT ))
			continue;
		humans++;
		if( CountLeadBy( hs, nh, i, -1 ) > 0 )
			lead++;
	}
	if( leading )
		*leading = lead;
	return humans;
}

float DistXY( const Vector &a, const Vector &b ) { return ( a - b ).Length2D(); }

bool RoutePts( int group, int route, float ( *out )[3], int &n )
{
	n = tf_bot_escort_routes::RoutePoints( group, route, out, tf_bot_escort_routes::kMaxRoutePoints );
	return n >= 2;
}

// the candidates of a group with their records (H158): found or added in the store, valued, scored, the active ones picked
void LoadCandidates( int k, float now )
{
	(void)now;
	const int n = tf_bot_escort_routes::RouteCount( k );
	g.nCand[k] = n;
	g.nActive[k] = 0;
	const bool learn = tf_bot_route_learn_server::Ensure();
	tf_bot_route_learn::Store &st = tf_bot_route_learn_server::Data();
	const int zone = tf_bot_escort_routes::ZoneOf( k ), gcell = tf_bot_escort_routes::GroupCell( k );
	float totalUsed = 0.0f;
	tf_bot_route_learn::Record recs[tf_bot_flank::kMaxCandidates];
	for( int c = 0; c < n && c < tf_bot_flank::kMaxCandidates; c++ )
	{
		RCand &rc = g.cand[k][c];
		rc = RCand();
		rc.exists = true;
		rc.len = tf_bot_escort_routes::RouteLength( k, c );
		if( learn )
		{
			int cells[tf_bot_route_learn::kMaxCells];
			const int nc = tf_bot_escort_routes::RouteCells( k, c, cells, tf_bot_route_learn::kMaxCells );
			int idx = st.Find( gcell, zone, cells, nc );
			if( idx < 0 )
				idx = st.Add( gcell, zone, cells, nc );
			rc.storeIdx = idx;
			recs[c] = st.At( idx ).rec;
		}
		totalUsed += recs[c].used;
	}
	float score[tf_bot_flank::kMaxCandidates], lens[tf_bot_flank::kMaxCandidates];
	for( int c = 0; c < n && c < tf_bot_flank::kMaxCandidates; c++ )
	{
		RCand &rc = g.cand[k][c];
		rc.value = tf_bot_route_learn::Value( recs[c] );
		rc.score = tf_bot_route_learn::Score( recs[c], totalUsed );
		score[c] = rc.score;
		lens[c] = rc.len;
	}
	g.nActive[k] = tf_bot_route_learn::PickActive( score, lens, n < tf_bot_flank::kMaxCandidates ? n : tf_bot_flank::kMaxCandidates, tf_bot_route_learn::kMaxActive, g.activeIdx[k] );
	for( int a = 0; a < g.nActive[k]; a++ )
		g.cand[k][g.activeIdx[k][a]].active = true;
	for( int c = 0; c < n && c < tf_bot_flank::kMaxCandidates; c++ )
		ALERT( at_console, "TFBOTFLANK route-cand group=%d idx=%d len=%.1f rec=%d used=%.1f value=%.2f score=%.2f active=%d\n", k, c, g.cand[k][c].len / rs::kUnitsPerMeter, g.cand[k][c].storeIdx, recs[c].used, g.cand[k][c].value, g.cand[k][c].score, g.cand[k][c].active ? 1 : 0 );
}

// the attackers' route (group, candidate) list: every active candidate of every group with routes
int RouteList( int *outG, int *outC, int cap )
{
	int n = 0;
	for( int k = 0; k < tf_bot_escort_routes::kMaxGroups && k < tf_bot_escort_routes::Groups(); k++ )
		for( int a = 0; a < g.nActive[k] && n < cap; a++ )
		{
			outG[n] = k;
			outC[n] = g.activeIdx[k][a];
			n++;
		}
	return n;
}

void MakeAttacker( CBasePlayer *pl, int ri, const int *rg, const int *rc, int nr, const char *why )
{
	const int slot = pl->entindex();
	g.role[slot] = Role::Attacker;
	g.isRescuer[slot] = false;
	g.isGuard[slot] = false;
	g.guardFor[slot] = 0;
	g.clearFor[slot] = 0;
	g.longRifle[slot] = false;
	g.rChosen[slot] = -2;
	g.fetchEnt[slot] = 0;
	if( nr <= 0 || ri < 0 )
	{
		g.rGroup[slot] = -1;
		g.attRoute[slot] = -1;
		ALERT( at_console, "TFBOTH role slot=%d role=attacker group=-1 route=-1 dir=hunt why=%s\n", slot, why );
		return;
	}
	float p[tf_bot_escort_routes::kMaxRoutePoints][3];
	int n = 0;
	g.rGroup[slot] = rg[ri];
	g.attRoute[slot] = rc[ri];
	bool toZone = true;
	if( RoutePts( rg[ri], rc[ri], p, n ))
	{
		const Vector feet = Feet( pl );
		const float ds = ( feet - Vector( p[0][0], p[0][1], p[0][2] )).Length(), de = ( feet - Vector( p[n - 1][0], p[n - 1][1], p[n - 1][2] )).Length();
		toZone = ds <= de;
	}
	g.toZone[slot] = toZone;
	ALERT( at_console, "TFBOTH role slot=%d role=attacker group=%d route=%d dir=%s why=%s\n", slot, rg[ri], rc[ri], toZone ? "to-zone" : "to-hostages", why );
}

// P15cx.6 (H175): a guard covers one rescuer (a bot, or a human who leads) and his hostages
int HumanGroup( const HInfo *hs, int nh, int slot )
{
	for( int i = 0; i < nh; i++ )
		if( hs[i].leader == slot )
			return hs[i].group;
	return 0;
}

void MakeGuard( CBasePlayer *pl, int rescuerSlot, bool human, const HInfo *hs, int nh, const char *why )
{
	const int slot = pl->entindex();
	g.role[slot] = Role::Guard;
	g.isRescuer[slot] = false;
	g.clearFor[slot] = 0;
	g.isGuard[slot] = true;
	g.guardFor[slot] = rescuerSlot;
	g.guardForHuman[slot] = human;
	g.longRifle[slot] = false;
	g.rChosen[slot] = -2;
	g.fetchEnt[slot] = 0;
	g.attRoute[slot] = -1;
	g.rGroup[slot] = human ? HumanGroup( hs, nh, rescuerSlot ) : g.rGroup[rescuerSlot];
	g.groupOf[slot] = g.rGroup[slot];
	g.guardGapAt[rescuerSlot] = -1.0f;
	ALERT( at_console, "TFBOTH role slot=%d role=guard for=%d guard-for=%s group=%d why=%s\n", slot, rescuerSlot, human ? "human" : "bot", g.rGroup[slot], why );
}

int LeastCrowdedRoute( const int *rg, const int *rc, int nr, CBasePlayer **bots, int nb )
{
	int best = -1, bestN = 1 << 30;
	for( int r = 0; r < nr; r++ )
	{
		int c = 0;
		for( int i = 0; i < nb; i++ )
		{
			const int s = bots[i]->entindex();
			if( g.role[s] == Role::Attacker && g.rGroup[s] == rg[r] && g.attRoute[s] == rc[r] )
				c++;
		}
		if( c < bestN )
		{
			bestN = c;
			best = r;
		}
	}
	return best;
}

bool BuildRescue( const tf_bot::MissionFacts &f, float now )
{
	(void)f;
	if( !tf_bot_escort_routes::Ready())
		return false;
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	if( nh == 0 )
	{
		Skip( "no-hostage", Objective::Escort );
		return true;
	}
	if( nb < 1 )
	{
		if( !g.skipLogged )
		{
			g.skipLogged = true;
			ALERT( at_console, "TFBOTFLANK skip objective=zone why=no-bot bots=%d\n", nb );
		}
		return false;
	}
	int humansLeading = 0;
	const int humans = CountHumansSf( &humansLeading, hs, nh );
	int living[kMaxG] = {};
	for( int i = 0; i < nh; i++ )
		living[hs[i].group]++;
	// every group with a living hostage, the largest first (rescuers); the groups with routes (attackers)
	int order[kMaxG], ng = 0;
	for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
		if( living[k] > 0 )
			order[ng++] = k;
	Vector mid( 0, 0, 0 );
	for( int i = 0; i < nb; i++ )
		mid = mid + bots[i]->pev->origin;
	mid = mid * ( 1.0f / nb );
	for( int a = 0; a < ng; a++ )
		for( int b = a + 1; b < ng; b++ )
		{
			Vector pa, pb;
			GroupPoint( order[a], pa );
			GroupPoint( order[b], pb );
			if( living[order[b]] > living[order[a]] || ( living[order[b]] == living[order[a]] && ( pb - mid ).Length() < ( pa - mid ).Length()))
			{
				const int t = order[a];
				order[a] = order[b];
				order[b] = t;
			}
		}
	if( ng == 0 )
	{
		Skip( "no-hostage-group", Objective::Escort );
		return true;
	}
	const int id = g.planId, round = g.round;
	const float st0 = g.statTotalS, st1 = g.statNeedS, st2 = g.statRescueS, liveAt = g.liveAt;
	const bool at30 = g.at30Done;
	g = State();
	g.at30Done = at30;
	g.planId = id + 1;
	g.round = round;
	g.statTotalS = st0;
	g.statNeedS = st1;
	g.statRescueS = st2;
	g.liveAt = liveAt;
	g.made = true;
	g.active = true;
	g.rescuing = true;
	g.obj = Objective::Escort;
	g.kind = tf_bot_flank::PlanKind::Routes;
	g.planAt = now;
	g.roundPlayStart = now;
	g.groupsN = ng;
	g.humansLeading = humansLeading;
	for( int i = 0; i < 33; i++ )
		g.holdSeen[i] = -100.0f;
	// the candidate routes of the groups with routes, their records, the active ones
	int groupsWithRoutes = 0;
	for( int a = 0; a < ng; a++ )
	{
		const int k = order[a];
		if( tf_bot_escort_routes::ZoneOf( k ) >= 0 && tf_bot_escort_routes::RouteCount( k ) > 0 )
		{
			LoadCandidates( k, now );
			groupsWithRoutes++;
		}
		else
			ALERT( at_console, "TFBOTFLANK skip objective=zone why=no-hostage-route group=%d\n", k );
	}
	g.hasRoutes = groupsWithRoutes > 0;
	int rg[16], rc[16];
	const int nr = RouteList( rg, rc, 16 );
	// H135, H136: the roles
	const int players = nb + humans;
	const rs::RescueSplit sp0 = rs::RescueRoles( players, humansLeading, nb );
	const bool groupMode = GroupModeCfg();		// P15cx.11 (H191): no guard in a group round, the guard is one more attacker
	const bool guardsOn = !RescueOld() && !groupMode;
	const rs::RoleSplit3 sp3 = guardsOn ? rs::RescueGuardRoles( players, humansLeading, nb, tf_hostage_server::Rescue76()) : rs::RoleSplit3{ sp0.botRescuers, 0, sp0.attackers, 0 };
	rs::RescueSplit sp = { sp3.botRescuers, sp3.attackers + sp3.guards };
	if( groupMode && tf_ghost_server::MatchOn() && sp.botRescuers > 1 )
	{
		sp.attackers += sp.botRescuers - 1;		// P15cx.11 (G1): a Ghost match walks as ONE group: one rescuer
		sp.botRescuers = 1;
	}
	g.droppedRole = sp3.dropped;
	int per[kMaxG] = {}, livingOrd[kMaxG];
	for( int a = 0; a < ng; a++ )
		livingOrd[a] = living[order[a]];
	int perOrd[kMaxG] = {};
	rs::DealRescuers( livingOrd, ng, sp.botRescuers, perOrd );
	for( int a = 0; a < ng; a++ )
		per[order[a]] = perOrd[a];
	bool taken[33] = {};
	for( int a = 0; a < ng; a++ )
	{
		const int k = order[a];
		Vector c;
		GroupPoint( k, c );
		for( int e = 0; e < per[k]; e++ )
		{
			int pick = -1;
			for( int i = 0; i < nb && pick < 0; i++ )
				if( !taken[i] && CountLeadBy( hs, nh, bots[i]->entindex(), k ) > 0 )
					pick = i;
			if( pick < 0 )
				pick = NearestFree( bots, nb, taken, c );
			if( pick < 0 )
				break;
			taken[pick] = true;
			const int slot = bots[pick]->entindex();
			g.role[slot] = Role::Rescuer;
			g.isRescuer[slot] = true;
			g.rGroup[slot] = k;
			g.groupOf[slot] = k;
			g.callerOf[k] = g.callerOf[k] ? g.callerOf[k] : slot;
			g.callerAt[k] = now;
			g.rescuerSince[slot] = now;
		}
	}
	// P15cx.6 (H175): the guards: the bots nearest to their rescuer's group, one per rescuer (a human who leads now gets one too)
	if( guardsOn && sp3.guards > 0 )
	{
		int targets[8], nT = 0;
		bool humanT[8];
		for( int i = 0; i < nb && nT < 8; i++ )
			if( taken[i] && g.isRescuer[bots[i]->entindex()] )
			{
				humanT[nT] = false;
				targets[nT++] = bots[i]->entindex();
			}
		for( int i = 1; i <= gpGlobals->maxClients && nT < 8; i++ )
		{
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( pl && pl->IsPlayer() && pl->IsAlive() && pl->m_tfTeam == tf_teams::Team::SpecialForce && !FBitSet( pl->pev->flags, FL_FAKECLIENT ) && CountLeadBy( hs, nh, i, -1 ) > 0 )
			{
				humanT[nT] = true;
				targets[nT++] = i;
			}
		}
		for( int gi = 0; gi < sp3.guards && gi < nT; gi++ )
		{
			Vector c;
			const int grp = humanT[gi] ? HumanGroup( hs, nh, targets[gi] ) : g.rGroup[targets[gi]];
			GroupPoint( grp, c );
			const int pick = NearestFree( bots, nb, taken, c );
			if( pick < 0 )
				break;
			taken[pick] = true;
			MakeGuard( bots[pick], targets[gi], humanT[gi], hs, nh, "plan" );
			if( !g.coverAssigned )
				g.coverAssigned = targets[gi];
		}
	}
	// the attackers dealt over the routes in use, at least one per route, each to the nearest end
	int nAtt = 0;
	for( int i = 0; i < nb; i++ )
		if( !taken[i] )
			nAtt++;
	int counts[16] = {};
	float lens[16];
	for( int r = 0; r < nr; r++ )
		lens[r] = g.cand[rg[r]][rc[r]].len;
	if( nr > 0 )
		tf_bot_flank::DealRoutes( nAtt, nr, lens, counts );
	int assignedTo[33];
	for( int i = 0; i < nb; i++ )
		assignedTo[i] = -1;
	for( ;; )
	{
		int bi = -1, br = -1;
		float bd = 1e30f;
		for( int i = 0; i < nb; i++ )
		{
			if( taken[i] || assignedTo[i] >= 0 )
				continue;
			for( int r = 0; r < nr; r++ )
			{
				if( counts[r] <= 0 )
					continue;
				float p[tf_bot_escort_routes::kMaxRoutePoints][3];
				int n = 0;
				if( !RoutePts( rg[r], rc[r], p, n ))
					continue;
				const Vector feet = Feet( bots[i] );
				const float d = fminf(( feet - Vector( p[0][0], p[0][1], p[0][2] )).Length(), ( feet - Vector( p[n - 1][0], p[n - 1][1], p[n - 1][2] )).Length());
				if( d < bd )
				{
					bd = d;
					bi = i;
					br = r;
				}
			}
		}
		if( bi < 0 )
			break;
		assignedTo[bi] = br;
		counts[br]--;
	}
	int attIdx[33], na = 0;
	for( int i = 0; i < nb; i++ )
		if( !taken[i] )
			attIdx[na++] = i;
	// the role weapons (H152): a sniper / marksman rifle for one in three (one per route with a hall first), a rifle for the other attackers; Default only, only with a long hall on an active route
	bool anyHall = false;
	bool routeHasHall[16] = {};
	for( int r = 0; r < nr; r++ )
	{
		tf_bot_escort_routes::Hall hl[8];
		routeHasHall[r] = tf_bot_escort_routes::Halls( rg[r], rc[r], hl, 8 ) > 0;
		anyHall = anyHall || routeHasHall[r];
	}
	const bool ghost = tf_ghost_server::MatchOn();
	const bool weapons = rs::RoleWeaponsApply( ghost, anyHall, false );
	int nLong = weapons ? rs::LongRifleAttackers( na ) : 0;
	bool isLong[33] = {};
	for( int pass = 0; pass < 2 && nLong > 0; pass++ )
		for( int a = 0; a < na && nLong > 0; a++ )
		{
			const int i = attIdx[a];
			if( isLong[i] )
				continue;
			const int r = assignedTo[i];
			const bool hall = r >= 0 && routeHasHall[r];
			if( pass == 0 )
			{
				bool routeTaken = false;
				for( int b = 0; b < na; b++ )
					if( isLong[attIdx[b]] && assignedTo[attIdx[b]] == r )
						routeTaken = true;
				if( !hall || routeTaken )
					continue;
			}
			isLong[i] = true;
			nLong--;
		}
	int longCount = 0;
	for( int a = 0; a < na; a++ )
	{
		const int i = attIdx[a];
		MakeAttacker( bots[i], assignedTo[i], rg, rc, nr, "plan" );
		g.longRifle[bots[i]->entindex()] = isLong[i];
		if( isLong[i] )
			longCount++;
		if( weapons )
		{
			CTfBot *b = tf_bot_manager::Find( bots[i]->entindex());
			if( b )
				b->GiveRolePrimary( bots[i], isLong[i] );
		}
	}
	ALERT( at_console, "TFBOTFLANK plan id=%d objective=zone rescue=1 routes=%d groups=%d rescuers=%d attackers=%d bots=%d\n", g.planId, nr, ng, sp.botRescuers, na, nb );
	{
		int guardsN = 0;
		for( int i = 0; i < nb; i++ )
			if( g.role[bots[i]->entindex()] == Role::Guard )
				guardsN++;
		const char *wpn = weapons ? "on" : ( ghost ? "off-ghost" : ( anyHall ? "off" : "off-no-long-hall" ));
		if( guardsOn )
			ALERT( at_console, "TFBOTH roles rescuers=%d guards=%d attackers=%d humans-leading=%d players=%d long-rifles=%d weapons=%s dropped=%s\n", sp.botRescuers, guardsN, na, humansLeading, players, longCount, wpn, g.droppedRole == 2 ? "guards" : ( g.droppedRole == 1 ? "attackers" : "none" ));
		else
			ALERT( at_console, "TFBOTH roles rescuers=%d attackers=%d humans-leading=%d players=%d long-rifles=%d weapons=%s\n", sp.botRescuers, na, humansLeading, players, longCount, wpn );
	}
	for( int i = 0; i < nb; i++ )
	{
		const int slot = bots[i]->entindex();
		if( g.role[slot] == Role::Rescuer )
			ALERT( at_console, "TFBOTH role slot=%d role=rescuer group=%d\n", slot, g.rGroup[slot] );
	}
#ifdef TF_DEV_TESTS
	for( int k = 0; k < tf_bot_flank::kMaxRoutes; k++ )
		g_line[k].clear();
	for( int r = 0; r < nr && r < tf_bot_flank::kMaxRoutes; r++ )
	{
		static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
		const int n = tf_bot_escort_routes::RoutePoints( rg[r], rc[r], pts, tf_bot_escort_routes::kMaxRoutePoints );
		for( int i = 0; i + 1 < n; i++ )
			g_line[r].push_back( { Vector( pts[i][0], pts[i][1], pts[i][2] + 12.0f + 8.0f * r ), Vector( pts[i + 1][0], pts[i + 1][1], pts[i + 1][2] + 12.0f + 8.0f * r ) } );
	}
#endif
	return true;
}

// ---- the route board (H149): what the attackers swept and what the Special Force bots saw or heard near each route ----
bool NearPoint( const float p[3], const Vector &feet, float r ) { return ( feet - Vector( p[0], p[1], p[2] )).Length() <= r; }

void LogRouteState( int k, int c, rs::RouteState now, const char *why )
{
	ALERT( at_console, "TFBOTFLANK route id=%d group=%d state=%s why=%s\n", c, k, rs::RouteStateName( now ), why );
}

// the hint to human teammates (H150): the attacker of that route nearest to its zone end says it in the team chat plan line
void RouteHint( int k, int c, tf_bot_chat::Event ev, CBasePlayer **bots, int nb )
{
	float p[tf_bot_escort_routes::kMaxRoutePoints][3];
	int n = 0;
	if( !RoutePts( k, c, p, n ))
		return;
	CBasePlayer *src = nullptr;
	float bd = 1e30f;
	for( int i = 0; i < nb; i++ )
	{
		const int s = bots[i]->entindex();
		if( g.role[s] != Role::Attacker || g.rGroup[s] != k || g.attRoute[s] != c )
			continue;
		const float d = ( Feet( bots[i] ) - Vector( p[n - 1][0], p[n - 1][1], p[n - 1][2] )).Length();
		if( d < bd )
		{
			bd = d;
			src = bots[i];
		}
	}
	if( !src )
		return;
	float gc[3], mid[3];
	Vector zp;
	if( !tf_bot_escort_routes::GroupCentre( k, gc ) || !tf_bot_escort_routes::RouteMiddle( k, c, mid ) || !tf_hostage_server::ZonePoint( tf_bot_escort_routes::ZoneOf( k ), zp ))
		return;
	const float z3[3] = { zp.x, zp.y, zp.z };
	tf_bot_chat_server::PlanDetail d;
	d.place = rs::RouteSide( gc, z3, mid, g.nActive[k] );
	d.why = "route";
	tf_bot_chat_server::Plan( src, ev, d );
}

void UpdateRoutesBoard( float now, CBasePlayer **bots, int nb )
{
	for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
		for( int a = 0; a < g.nActive[k]; a++ )
		{
			const int c = g.activeIdx[k][a];
			RCand &rc = g.cand[k][c];
			float p[tf_bot_escort_routes::kMaxRoutePoints][3];
			int n = 0;
			if( !RoutePts( k, c, p, n ))
				continue;
			float midp[3];
			tf_bot_escort_routes::RouteMiddle( k, c, midp );
			rc.attackers = 0;
			for( int i = 0; i < nb; i++ )
			{
				const int s = bots[i]->entindex();
				if( g.role[s] != Role::Attacker || g.rGroup[s] != k || g.attRoute[s] != c )
					continue;
				rc.attackers++;
				const Vector feet = Feet( bots[i] );
				if( NearPoint( p[0], feet, rs::kClearEndU ))
					rc.visHost = true;
				if( NearPoint( midp, feet, rs::kClearEndU ))
					rc.visMid = true;
				if( NearPoint( p[n - 1], feet, rs::kClearEndU ))
					rc.visZone = true;
			}
		}
	// what the Special Force bots saw or heard of the Rebels (their own memory, never the server's)
	for( int i = 0; i < nb; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( bots[i]->entindex());
		if( !b )
			continue;
		const tf_bot::Memory &mem = b->Mem();
		for( int e = 0; e < mem.Count(); e++ )
		{
			const tf_bot::Entry &en = mem.At( e );
			if( en.src == tf_bot::KnowSource::Server || en.src == tf_bot::KnowSource::Team || en.src == tf_bot::KnowSource::Bomb )
				continue;
			if( now - en.time > kRebelMemoryS )
				continue;
			if( en.ent > 0 && en.ent <= 32 )
			{
				CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( en.ent );
				if( !o || !o->IsPlayer() || o->m_tfTeam != tf_teams::Team::Rebel )
					continue;
			}
			else if( en.src != tf_bot::KnowSource::Heard && en.src != tf_bot::KnowSource::Radar )
				continue;
			const float at[3] = { en.pos.x, en.pos.y, en.pos.z };
			for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
				for( int a = 0; a < g.nActive[k]; a++ )
				{
					const int c = g.activeIdx[k][a];
					float p[tf_bot_escort_routes::kMaxRoutePoints][3];
					int n = 0;
					if( !RoutePts( k, c, p, n ))
						continue;
					if( rs::DistToPolyline( p, n, at ) <= rs::kWatchRadiusU && en.time > g.cand[k][c].lastRebelAt )
					{
						RCand &rc = g.cand[k][c];
						if( now - rc.lastRebelAt > rs::kClearQuietS )
							rc.contacts++;
						rc.lastRebelAt = en.time;
						rc.rebelSource = en.src == tf_bot::KnowSource::Heard || en.src == tf_bot::KnowSource::Radar;
					}
				}
		}
	}
	for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
		for( int a = 0; a < g.nActive[k]; a++ )
		{
			const int c = g.activeIdx[k][a];
			RCand &rc = g.cand[k][c];
			rs::RouteFacts f;
			f.reachedZoneEnd = rc.visHost && rc.visMid && rc.visZone;
			f.reachedMiddle = rc.visHost && rc.visMid;
			f.sinceRebelNearS = rc.lastRebelAt < -1e8f ? 1e9f : now - rc.lastRebelAt;
			const rs::RouteState was = rc.state;
			rs::RouteState st = rs::RouteStateFor( f );
#ifdef TF_DEV_TESTS
			if( g_devRouteForce >= 0 )
				st = (rs::RouteState)g_devRouteForce;		// tf_test_bot_hostage route-force: the evidence forces every route's state
#endif
			if( st == was )
				continue;
			rc.state = st;
			const char *why = st == rs::RouteState::Unsafe ? ( rc.rebelSource ? "rebel-heard" : "rebel-seen" ) : ( st == rs::RouteState::Clear ? ( was == rs::RouteState::Unsafe ? "quiet" : "zone-end" ) : ( st == rs::RouteState::HalfClear ? ( was == rs::RouteState::Unsafe ? "quiet" : "middle" ) : "quiet" ));
			LogRouteState( k, c, st, why );
			if( st == rs::RouteState::Clear || st == rs::RouteState::HalfClear )
				RouteHint( k, c, tf_bot_chat::Event::PlanRouteClear, bots, nb );
			else if( st == rs::RouteState::Unsafe && ( was == rs::RouteState::Clear || was == rs::RouteState::HalfClear ))
				RouteHint( k, c, tf_bot_chat::Event::PlanRouteHot, bots, nb );
		}
}

// H138, H158: the rescuer's route: the best-valued clear route of his group (the shorter on a tie), else half-clear, else he waits in cover at most 20 s, then the route with the most living attackers; on the way a route that
// turns unsafe sends him to another clear one at a junction
void UpdateRescuerRoute( CBasePlayer *pl, int slot, const HInfo *hs, int nh, float now, float dt )
{
	const int k = g.rGroup[slot];
	if( k < 0 || k >= kMaxG || g.nActive[k] <= 0 )
	{
		g.rChosen[slot] = -2;
		return;
	}
	const int led = CountLeadBy( hs, nh, slot, -1 );
	rs::RouteState st[tf_bot_route_learn::kMaxActive];
	float len[tf_bot_route_learn::kMaxActive], val[tf_bot_route_learn::kMaxActive];
	int att[tf_bot_route_learn::kMaxActive];
	const int n = g.nActive[k];
	for( int a = 0; a < n; a++ )
	{
		const RCand &rc = g.cand[k][g.activeIdx[k][a]];
		st[a] = rc.state;
		len[a] = rc.len;
		val[a] = rc.value;
		att[a] = rc.attackers;
	}
	if( !( led > 0 && g.rChosen[slot] >= 0 ))
	{
		// before the lead starts (a rescuer calls at once, so his hostages may follow him already: he still waits in cover, with them, until a route is chosen): the choice is made again every tick, the wait is counted
		rs::RouteChoiceIn in = { n, st, len, val, att, g.rWaited[slot] };
		const bool leaveAtOnce = GuardsOn();		// P15cx.6 (H174): no wait, the best-valued route at once
		const int pick = leaveAtOnce ? rs::PickRescueRouteNow( in ) : rs::PickRescueRoute( in );
		const int cand = pick >= 0 ? g.activeIdx[k][pick] : -1;
		if( pick < 0 )
		{
			if( g.rWaitSince[slot] < 0.0f )
				g.rWaitSince[slot] = now;
			g.rWaited[slot] = now - g.rWaitSince[slot];
			if( now >= g.rWaitLogAt[slot] )
			{
				g.rWaitLogAt[slot] = now + 5.0f;
				ALERT( at_console, "TFBOTH rescuer-wait slot=%d waited=%.1f\n", slot, g.rWaited[slot] );
			}
		}
		if( cand != g.rChosen[slot] )
		{
			g.rChosen[slot] = cand;
			if( cand >= 0 )
			{
				const char *why = leaveAtOnce ? "best" : ( g.rWaited[slot] >= rs::kRescuerWaitMaxS && st[pick] != rs::RouteState::Clear && st[pick] != rs::RouteState::HalfClear ? "waited" : ( st[pick] == rs::RouteState::Clear ? "best-clear" : "half-clear" ));
				ALERT( at_console, "TFBOTH rescuer-route slot=%d route=%d state=%s why=%s waited=%.1f\n", slot, cand, rs::RouteStateName( st[pick] ), why, g.rWaited[slot] );
			}
		}
		return;
	}
	// leading along a chosen route: keep it; at a junction, with his route unsafe and another clear, switch
	const int mine = g.rChosen[slot];
	if( mine < 0 )
		return;
	rs::RouteState mineSt = g.cand[k][mine].state;
	if( mineSt != rs::RouteState::Unsafe )
		return;
	// the best other route (the same pick over the others)
	rs::RouteState st2[tf_bot_route_learn::kMaxActive];
	float len2[tf_bot_route_learn::kMaxActive], val2[tf_bot_route_learn::kMaxActive];
	int att2[tf_bot_route_learn::kMaxActive], idx2[tf_bot_route_learn::kMaxActive], n2 = 0;
	for( int a = 0; a < n; a++ )
	{
		if( g.activeIdx[k][a] == mine )
			continue;
		st2[n2] = st[a];
		len2[n2] = len[a];
		val2[n2] = val[a];
		att2[n2] = att[a];
		idx2[n2++] = g.activeIdx[k][a];
	}
	if( n2 == 0 )
		return;
	rs::RouteChoiceIn in2 = { n2, st2, len2, val2, att2, 0.0f };
	const bool nowRules = GuardsOn();
	const int p2 = nowRules ? rs::PickRescueRouteNow( in2 ) : rs::PickRescueRoute( in2 );
	if( p2 < 0 )
		return;
	// a junction: his position is within 6 m of the other route's line, past the first 10 m of his own and before its last 15 m
	float own[tf_bot_escort_routes::kMaxRoutePoints][3], other[tf_bot_escort_routes::kMaxRoutePoints][3];
	int no = 0, nt = 0;
	if( !RoutePts( k, mine, own, no ) || !RoutePts( k, idx2[p2], other, nt ))
		return;
	const Vector fv = Feet( pl );
	const float me[3] = { fv.x, fv.y, fv.z };
	const float along = rs::AlongPolyline( own, no, me ), total = rs::PolylineLength( own, no );
	const bool junction = rs::DistToPolyline( other, nt, me ) <= 6.0f * rs::kUnitsPerMeter && along > 10.0f * rs::kUnitsPerMeter && along < total - tf_bot_flank::kTailLength;
	if( nowRules ? rs::RescuerSwitchesNow( mineSt, st2[p2], g.cand[k][mine].value, val2[p2], junction ) : rs::RescuerSwitches( mineSt, st2[p2], junction ))
	{
		ALERT( at_console, "TFBOTH rescuer-route slot=%d route=%d state=%s why=switched from=%d\n", slot, idx2[p2], rs::RouteStateName( st2[p2] ), mine );
		g.rChosen[slot] = idx2[p2];
	}
	(void)dt;
}

// the learning of the round (H158): each active route's record is faded by the play time of the round, then counted
void FinishRound( float now )
{
	if( !g.rescuing || g.finished )
		return;
	g.finished = true;
	if( !tf_bot_route_learn_server::Ensure())
		return;
	tf_bot_route_learn::Store &st = tf_bot_route_learn_server::Data();
	float played = now - g.roundPlayStart;
	if( played < 0.0f )
		played = 0.0f;
	st.FadeAll( played );
	for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
		for( int a = 0; a < g.nActive[k]; a++ )
		{
			RCand &rc = g.cand[k][g.activeIdx[k][a]];
			int cells[tf_bot_route_learn::kMaxCells];
			const int nc = tf_bot_escort_routes::RouteCells( k, g.activeIdx[k][a], cells, tf_bot_route_learn::kMaxCells );
			int idx = st.Find( tf_bot_escort_routes::GroupCell( k ), tf_bot_escort_routes::ZoneOf( k ), cells, nc );
			if( idx < 0 )
				idx = st.Add( tf_bot_escort_routes::GroupCell( k ), tf_bot_escort_routes::ZoneOf( k ), cells, nc );		// the record was emptied or replaced meanwhile
			rc.storeIdx = idx;
			tf_bot_route_learn::Record &r = st.At( idx ).rec;
			r.used += 1.0f;
			r.led += (float)rc.led;
			r.rescued += (float)rc.rescued;
			r.lost += (float)rc.lost;
			r.sfDeaths += (float)rc.deaths;
			r.rebelContacts += (float)rc.contacts;
			ALERT( at_console, "TFBOTFLANK route-round group=%d idx=%d led=%d rescued=%d lost=%d sf-deaths=%d contacts=%d now-used=%.2f value=%.2f\n", k, g.activeIdx[k][a], rc.led, rc.rescued, rc.lost, rc.deaths, rc.contacts, r.used, tf_bot_route_learn::Value( r ));
		}
	tf_bot_route_learn_server::MarkDirty();
	tf_bot_route_learn_server::Save( "round-end" );
}

int NearestAttackerTo( CBasePlayer **bots, int nb, const Vector &p )
{
	int best = -1;
	float bd = 1e30f;
	for( int i = 0; i < nb; i++ )
	{
		if( g.role[bots[i]->entindex()] != Role::Attacker )
			continue;
		const float d = ( bots[i]->pev->origin - p ).Length();
		if( d < bd )
		{
			bd = d;
			best = i;
		}
	}
	return best;
}

void PromoteRescuer( CBasePlayer *pl, int group, float now, const char *why )
{
	const int slot = pl->entindex();
	g.role[slot] = Role::Rescuer;
	g.isRescuer[slot] = true;
	g.clearFor[slot] = 0;
	g.isGuard[slot] = false;
	g.guardFor[slot] = 0;
	g.rGroup[slot] = group;
	g.groupOf[slot] = group;
	g.attRoute[slot] = -1;
	g.longRifle[slot] = false;
	g.rChosen[slot] = -2;
	g.rWaitSince[slot] = -1.0f;
	g.rWaited[slot] = 0.0f;
	g.rescuerSince[slot] = now;
	g.deadAt[slot] = -1.0f;
	if( !g.callerOf[group] )
	{
		g.callerOf[group] = slot;
		g.callerAt[group] = now;
	}
	ALERT( at_console, "TFBOTH role slot=%d role=rescuer group=%d why=%s\n", slot, group, why );
}

// P15cx.6 (H175): the guards of the plan. A rescuer (a bot, or a human who leads hostages) without a guard gets the nearest attacker 2 s later (H136's timing) while the plan wants more guards than it has;
// a guard whose rescuer is gone (a human who stopped leading or died) covers another rescuer without a guard, else he becomes an attacker
bool HasGuard( CBasePlayer **bots, int nb, int target )
{
	for( int i = 0; i < nb; i++ )
		if( g.isGuard[bots[i]->entindex()] && g.guardFor[bots[i]->entindex()] == target )
			return true;
	return false;
}

void UpdateGuards( CBasePlayer **bots, int nb, const HInfo *hs, int nh, const bool *present, int players, int humansLeading, const int *rg, const int *rc, int nr, float now )
{
	if( !GuardsOn())
		return;
	const rs::RoleSplit3 want3 = rs::RescueGuardRoles( players, humansLeading, nb, tf_hostage_server::Rescue76());
	// the targets: the bot rescuers and the humans that lead
	int targets[12], nT = 0;
	bool humanT[12];
	for( int i = 0; i < nb && nT < 12; i++ )
		if( g.isRescuer[bots[i]->entindex()] && g.role[bots[i]->entindex()] == Role::Rescuer )
		{
			humanT[nT] = false;
			targets[nT++] = bots[i]->entindex();
		}
	for( int i = 1; i <= gpGlobals->maxClients && nT < 12; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( pl && pl->IsPlayer() && pl->IsAlive() && pl->m_tfTeam == tf_teams::Team::SpecialForce && !FBitSet( pl->pev->flags, FL_FAKECLIENT ) && CountLeadBy( hs, nh, i, -1 ) > 0 )
		{
			humanT[nT] = true;
			targets[nT++] = i;
		}
	}
	// a guard whose target is gone
	int have = 0;
	for( int i = 0; i < nb; i++ )
	{
		const int s = bots[i]->entindex();
		if( !g.isGuard[s] )
			continue;
		const int t = g.guardFor[s];
		bool ok = false;
		for( int k = 0; k < nT; k++ )
			if( targets[k] == t && humanT[k] == g.guardForHuman[s] )
				ok = true;
		if( ok )
		{
			have++;
			continue;
		}
		int newT = -1;
		for( int k = 0; k < nT && newT < 0; k++ )
			if( !HasGuard( bots, nb, targets[k] ))
				newT = k;
		if( newT >= 0 )
		{
			MakeGuard( bots[i], targets[newT], humanT[newT], hs, nh, "rebind" );
			have++;
		}
		else
			MakeAttacker( bots[i], nr > 0 ? LeastCrowdedRoute( rg, rc, nr, bots, nb ) : -1, rg, rc, nr, "guard-orphan" );
	}
	// P15cx.7 (H177): a single guard covers the rescuer who needs him now, chosen every 2 s with a 5 s hold
	if( !tf_hostage_server::Rescue76() && have == 1 && want3.guards == 1 && nT >= 2 && now >= g.coverNextAt )
	{
		g.coverNextAt = now + 2.0f;
		int gi = -1, cur = -1;
		for( int i = 0; i < nb; i++ )
			if( g.isGuard[bots[i]->entindex()] )
				gi = i;
		rs::CoverCand cc[12];
		for( int k = 0; k < nT; k++ )
		{
			cc[k].followers = CountLeadBy( hs, nh, targets[k], -1 );
			CBasePlayer *tp = (CBasePlayer *)UTIL_PlayerByIndex( targets[k] );
			cc[k].routeToZoneU = tp ? tf_hostage_server::ZoneDistance( tp->pev->origin ) : 0.0f;
			cc[k].assignedAtLive = targets[k] == g.coverAssigned;
			if( gi >= 0 && targets[k] == g.guardFor[bots[gi]->entindex()] && humanT[k] == g.guardForHuman[bots[gi]->entindex()] )
				cur = k;
		}
		const int pick = gi >= 0 ? rs::PickCoveredRescuer( cc, nT, cur, now - g.coverSwitchAt ) : -1;
		if( pick >= 0 && pick != cur )
		{
			const char *why = cc[pick].followers > 0 ? ( cur >= 0 && cc[cur].followers > 0 ? ( cc[pick].followers != cc[cur].followers ? "more-followers" : "farther" ) : "leading" ) : "assigned";
			ALERT( at_console, "TFBOTH guard-cover slot=%d for=%d why=%s\n", bots[gi]->entindex(), targets[pick], why );
			MakeGuard( bots[gi], targets[pick], humanT[pick], hs, nh, "cover" );
			g.coverSwitchAt = now;
		}
	}
	for( int k = 0; k < nT; k++ )
	{
		const int t = targets[k];
		if( HasGuard( bots, nb, t ))
		{
			g.guardGapAt[t] = -1.0f;
			continue;
		}
		if( have >= want3.guards )
			continue;
		if( g.guardGapAt[t] < 0.0f )
			g.guardGapAt[t] = now;
		if( now - g.guardGapAt[t] < kReplaceAfterS )
			continue;
		Vector c;
		const int grp = humanT[k] ? HumanGroup( hs, nh, t ) : g.rGroup[t];
		GroupPoint( grp, c );
		const int pi = NearestAttackerTo( bots, nb, c );
		if( pi < 0 )
			continue;
		ALERT( at_console, "TFBOTH guard-replace for=%d new=%d after=%.1f\n", t, bots[pi]->entindex(), now - g.guardGapAt[t] );
		MakeGuard( bots[pi], t, humanT[k], hs, nh, "replace" );
		have++;
	}
	(void)present;
}

// ---- P15cx.8 (H182): fronts and clearers ----
void SendClearer( CBasePlayer *att, int leader, const char *why )
{
	const int s = att->entindex();
	g.clearFor[s] = leader;
	g.rGroup[s] = g.rGroup[leader];
	g.groupOf[s] = g.rGroup[leader];
	g.attRoute[s] = g.rChosen[leader];
	g.toZone[s] = true;
	g.longRifle[s] = false;
	(void)why;
}

void UpdateFronts( CBasePlayer **bots, int nb, const HInfo *hs, int nh, const int *rg, const int *rc, int nr, float now )
{
	namespace rs2 = tf_bot_escort;
	int leaders[8], followers[8], nl = 0;
	float lens[8];
	for( int i = 0; i < nb && nl < 8; i++ )
	{
		const int s = bots[i]->entindex();
		if( g.role[s] != Role::Rescuer )
			continue;
		const int k = g.rGroup[s], c = g.rChosen[s];
		if( k < 0 || k >= kMaxG || c < 0 )
		{
			g.frontAlong[s] = -1.0f;
			continue;
		}
		if( g.markRoute[s] != k * 8 + c )
		{
			g.markRoute[s] = k * 8 + c;
			for( int j = 0; j < 33; j++ )
				g.markAlong[s][j] = g.markAt[s][j] = -1.0f;
			g.frontAlong[s] = -1.0f;
		}
		float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
		int n = 0;
		if( !RoutePts( k, c, pts, n ))
			continue;
		// the marks of the living teammates that clear: attackers, guards that clear, humans
		rs2::FrontMark marks[33];
		int nm = 0;
		for( int j = 1; j <= gpGlobals->maxClients && nm < 33; j++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( j );
			if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce || j == s )
				continue;
			const bool bot = FBitSet( p->pev->flags, FL_FAKECLIENT ) != 0;
			const bool clearing = !bot || ( g.role[j] == Role::Attacker ) || ( g.role[j] == Role::Guard && g.clearFor[j] == s );
			if( !clearing )
				continue;
			const Vector f = Feet( p );
			const float at[3] = { f.x, f.y, f.z };
			const float lat = rs2::DistToPolyline( pts, n, at ), along = rs2::AlongPolyline( pts, n, at );
			if( lat <= rs2::kFrontLateralU )
			{
				if( along >= g.markAlong[s][j] || now - g.markAt[s][j] > rs2::kFrontKeepS || g.markAlong[s][j] < 0.0f )
				{
					g.markAlong[s][j] = along;
					g.markAt[s][j] = now;
				}
			}
			if( g.markAlong[s][j] < 0.0f )
				continue;
			marks[nm].along = g.markAlong[s][j];
			marks[nm].ageS = now - g.markAt[s][j];
			marks[nm].alive = true;
			marks[nm].clearing = true;
			marks[nm].lateralU = 0.0f;
			nm++;
		}
		const float front = rs2::FrontAlong( marks, nm );
		if( front > g.frontAlong[s] + 39.37f || g.frontAlong[s] < 0.0f )
			g.frontGainAt[s] = now;
		g.frontAlong[s] = front;
		if( CountLeadBy( hs, nh, s, -1 ) > 0 )
		{
			leaders[nl] = s;
			followers[nl] = CountLeadBy( hs, nh, s, -1 );
			lens[nl] = g.cand[k][c].len;
			nl++;
		}
	}
	if( now < g.clearNextAt )
		return;
	g.clearNextAt = now + 2.0f;
	// the attackers that clear for a rescuer who no longer leads are released
	for( int i = 0; i < nb; i++ )
	{
		const int s = bots[i]->entindex();
		if( g.clearFor[s] <= 0 )
			continue;
		bool still = false;
		for( int l = 0; l < nl; l++ )
			still = still || leaders[l] == g.clearFor[s];
		if( still )
			continue;
		const int was = g.clearFor[s];
		g.clearFor[s] = 0;
		if( g.role[s] == Role::Attacker )
		{
			MakeAttacker( bots[i], nr > 0 ? LeastCrowdedRoute( rg, rc, nr, bots, nb ) : -1, rg, rc, nr, "clear-end" );
			ALERT( at_console, "TFBOTH clearers release slot=%d rescuer=%d\n", s, was );
		}
	}
	if( nl == 0 )
		return;
	int attackers[33], na = 0;
	for( int i = 0; i < nb; i++ )
		if( g.role[bots[i]->entindex()] == Role::Attacker )
			attackers[na++] = i;
	int per[8] = {};
	tf_bot_escort::DealClearers( followers, lens, nl, na, per );
	for( int l = 0; l < nl; l++ )
	{
		const int L = leaders[l];
		int have = 0;
		for( int a = 0; a < na; a++ )
			if( g.clearFor[bots[attackers[a]]->entindex()] == L )
				have++;
		char list[96] = "";
		bool sent = false;
		while( have < per[l] )
		{
			int pick = -1;
			float bd = 1e30f;
			CBasePlayer *lp = (CBasePlayer *)UTIL_PlayerByIndex( L );
			for( int a = 0; a < na; a++ )
			{
				CBasePlayer *ap = bots[attackers[a]];
				if( g.clearFor[ap->entindex()] > 0 )
					continue;
				const float d = lp ? ( ap->pev->origin - lp->pev->origin ).Length() : 0.0f;
				if( d < bd )
				{
					bd = d;
					pick = a;
				}
			}
			if( pick < 0 )
				break;
			CBasePlayer *ap = bots[attackers[pick]];
			SendClearer( ap, L, "lead-start" );
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%d", list[0] ? "," : "", ap->entindex());
			have++;
			sent = true;
		}
		if( sent )
			ALERT( at_console, "TFBOTH clearers rescuer=%d route=%d slots=%s why=lead-start\n", L, g.rChosen[L], list );
		// C4: no attacker for him: his guard clears 15 m ahead of him
		int clearers = 0, guardSlot = 0;
		for( int i = 0; i < nb; i++ )
		{
			const int s = bots[i]->entindex();
			if( g.clearFor[s] == L )
				clearers++;
			if( g.role[s] == Role::Guard && g.guardFor[s] == L )
				guardSlot = s;
		}
		if( clearers == 0 && guardSlot > 0 && g.clearFor[guardSlot] != L )
		{
			g.clearFor[guardSlot] = L;
			ALERT( at_console, "TFBOTH clearers rescuer=%d route=%d slots=%d why=guard\n", L, g.rChosen[L], guardSlot );
		}
		else if( clearers > 1 && guardSlot > 0 && g.clearFor[guardSlot] == L )
			g.clearFor[guardSlot] = 0;
		// C5: the front stalled for 10 s: the guard joins the clearers
		if( rs2::FrontStalled( now - g.frontGainAt[L] ) && now - g.stallLogAt[L] > 10.0f )
		{
			g.stallLogAt[L] = now;
			if( guardSlot > 0 && g.clearFor[guardSlot] != L )
				g.clearFor[guardSlot] = L;
			ALERT( at_console, "TFBOTH clearers rescuer=%d route=%d slots=%d why=stall front=%.1f\n", L, g.rChosen[L], guardSlot, g.frontAlong[L] / 39.37f );
		}
	}
}

// the 0.5 s upkeep of the rescue plan

// ==== P15cx.11 (H185-H196): the escort walks out as one group ====
bool GroupModeCfg( void )
{
	return !RescueOld() && !tf_hostage_server::Rescue86() && !tf_hostage_server::Rescue83() && !tf_hostage_server::Rescue76();
}

// the attackers dealt over the rescuers (sticky), the group state, the guide and the hostages' guide (H190 to H193)
void UpdateGroups( CBasePlayer **bots, int nb, const HInfo *hs, int nh, float now )
{
	int resc[8], nR = 0;
	for( int i = 0; i < nb && nR < 8; i++ )
	{
		const int s = bots[i]->entindex();
		if( g.role[s] == Role::Rescuer && g.isRescuer[s] )
			resc[nR++] = s;
	}
	if( nR > 0 )
	{
		int un[33], nUn = 0;
		for( int i = 0; i < nb; i++ )
		{
			const int s = bots[i]->entindex();
			if( g.role[s] != Role::Attacker )
				continue;
			bool ok = false;
			for( int r = 0; r < nR; r++ )
				ok = ok || resc[r] == g.grpOf[s];
			if( !ok )
				un[nUn++] = s;
		}
		if( nUn > 0 )
		{
			int hostN[8] = {}, per[8] = {};
			for( int r = 0; r < nR; r++ )
				for( int h = 0; h < nh; h++ )
					if( hs[h].group == g.rGroup[resc[r]] )
						hostN[r]++;
			rs::DealGroupAttackers( hostN, nR, nUn, per );
			for( int r = 0; r < nR; r++ )
			{
				CBasePlayer *rp = (CBasePlayer *)UTIL_PlayerByIndex( resc[r] );
				for( int take = 0; take < per[r] && rp; take++ )
				{
					int bi = -1;
					float bd = 1e30f;
					for( int u = 0; u < nUn; u++ )
					{
						if( un[u] <= 0 )
							continue;
						CBasePlayer *ap = (CBasePlayer *)UTIL_PlayerByIndex( un[u] );
						const float d = ap ? ( ap->pev->origin - rp->pev->origin ).Length() : 1e29f;
						if( d < bd )
						{
							bd = d;
							bi = u;
						}
					}
					if( bi < 0 )
						break;
					g.grpOf[un[bi]] = resc[r];
					ALERT( at_console, "TFBOTH group-deal attacker=%d rescuer=%d hostages=%d\n", un[bi], resc[r], hostN[r] );
					un[bi] = 0;
				}
			}
		}
	}
	for( int r = 0; r < nR; r++ )
	{
		const int s = resc[r];
		CBasePlayer *rp = (CBasePlayer *)UTIL_PlayerByIndex( s );
		if( !rp )
			continue;
		const int k = g.rGroup[s], c = g.rChosen[s];
		float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
		int n = 0;
		const bool haveRoute = k >= 0 && c >= 0 && RoutePts( k, c, pts, n );
		const Vector rf = Feet( rp );
		const float rfa[3] = { rf.x, rf.y, rf.z };
		int att[33], nAtt = 0, nNear = 0;
		float attAlong[33];
		bool attAlive[33];
		for( int i = 0; i < nb; i++ )
		{
			const int t = bots[i]->entindex();
			if( g.role[t] != Role::Attacker || g.grpOf[t] != s )
				continue;
			const Vector af = Feet( bots[i] );
			const float at[3] = { af.x, af.y, af.z };
			att[nAtt] = t;
			attAlive[nAtt] = true;
			attAlong[nAtt] = haveRoute ? rs::AlongPolyline( pts, n, at ) : 0.0f;
			if(( af - rf ).Length() <= rs::kGroupNearU )
				nNear++;
			nAtt++;
		}
		const bool collectEnded = g.collectEndAt[s] > 0.0f && haveRoute;
		const rs::GroupState st = rs::GroupStateFor( collectEnded, nNear, nAtt, collectEnded ? now - g.collectEndAt[s] : 0.0f );
		if( (int)st != g.grpState[s] || now >= g.groupLogAt[s] )
		{
			if( (int)st != g.grpState[s] || st == rs::GroupState::Forming )
				ALERT( at_console, "TFBOTH group rescuer=%d state=%s attackers=%d near=%d since=%.1f\n", s, rs::GroupStateName( st ), nAtt, nNear, collectEnded ? now - g.collectEndAt[s] : 0.0f );
			g.grpState[s] = (int)st;
			g.groupLogAt[s] = now + 5.0f;
		}
		if( st != rs::GroupState::Moving || !haveRoute )
			continue;
		// the hostages that follow him, their place on the route
		float firstH = -1.0f, lastH = 1e30f;
		int nf = 0;
		for( int h = 0; h < nh; h++ )
			if( hs[h].leader == s )
			{
				const float at[3] = { hs[h].pos.x, hs[h].pos.y, hs[h].pos.z };
				const float a = rs::AlongPolyline( pts, n, at );
				firstH = fmaxf( firstH, a );
				lastH = fminf( lastH, a );
				nf++;
			}
		float ra = rs::AlongPolyline( pts, n, rfa );
		if( nf == 0 )
			firstH = lastH = ra;
		// the guide: kept while alive, else the nearest ahead of the first hostage (none: the rescuer)
		// only an attacker within 25 m of the rescuer is in the group; one farther away is still walking to it (it does not guide)
		bool inGroup[33];
		for( int a = 0; a < nAtt; a++ )
		{
			CBasePlayer *ap = (CBasePlayer *)UTIL_PlayerByIndex( att[a] );
			inGroup[a] = ap && ( Feet( ap ) - rf ).Length() <= 25.0f * rs::kUnitsPerMeter && now >= g.guideBanUntil[att[a]];
			attAlive[a] = inGroup[a];
		}
		int want = g.guide[s];
		bool keep = false;
		for( int a = 0; a < nAtt; a++ )
			keep = keep || ( att[a] == want && inGroup[a] );
		if( want == 0 && now < g.guideAt[s] + 3.0f )
			keep = true;		// the rescuer guides for now; an attacker that arrives takes over at most every 3 s
		if( !keep )
		{
			g.guideAt[s] = now;
			const int pick = tf_ghost_server::MatchOn() ? -1 : rs::PickGuide( attAlong, attAlive, nAtt, firstH );		// H196: a Ghost match group has no guide, the rescuer leads it
			want = pick >= 0 ? att[pick] : 0;
		}
		if( want != g.guide[s] || nf > 0 )
		{
			bool changed = want != g.guide[s];
			if( changed )
			{
				ALERT( at_console, "TFBOTH guide rescuer=%d guide=%d was=%d why=%s\n", s, want, g.guide[s], want == 0 ? "no-attacker" : ( g.guide[s] == 0 ? "group" : "guide-dead" ) );
				g.guide[s] = want;
			}
			if( changed )
				tf_hostage_server::SetGuideOf( s, want, want == 0 ? "no-attacker" : "group" );
			else
			{
				// a hostage a hand-over gave him later walks behind the same guide
				CNpcHostage *sib[32];
				const int m = tf_hostage_server::FollowersOf( s, sib, 32 );
				CBasePlayer *gp = want > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( want ) : nullptr;
				for( int i = 0; i < m; i++ )
					if( gp && sib[i]->WalkLeader() != (CBaseEntity *)gp )
						sib[i]->SetGuide( gp, "group" );
			}
		}
		float ga = ra;
		for( int a = 0; a < nAtt; a++ )
			if( att[a] == g.guide[s] )
				ga = attAlong[a];
		g.guideAlong[s] = ga;
		g.firstAlong[s] = firstH;
		g.lastAlong[s] = lastH;
		g.rescuerAlong[s] = ra;
		// the lag wait of the guide: the last hostage more than 15 m behind him holds him for at most 6 s, then not again for 20 s
		if( g.guide[s] > 0 )
		{
			const float lag = ga - lastH;
			if( now >= g.lagOffUntil[s] && lag > 15.0f * rs::kUnitsPerMeter && nf > 0 )
			{
				if( g.lagWaitStart[s] <= 0.0f )
					g.lagWaitStart[s] = now;
				g.lagHold[s] = now - g.lagWaitStart[s] < 6.0f;
				if( !g.lagHold[s] )
				{
					g.lagOffUntil[s] = now + 20.0f;
					g.lagWaitStart[s] = 0.0f;
				}
			}
			else if( lag <= 10.0f * rs::kUnitsPerMeter )
			{
				g.lagHold[s] = false;
				g.lagWaitStart[s] = 0.0f;
			}
		}
		else
			g.lagHold[s] = false;
		if( now >= g.walkLogAt[s] )
		{
			float point = -1.0f;
			for( int a = 0; a < nAtt; a++ )
				if( att[a] != g.guide[s] )
					point = fmaxf( point, attAlong[a] );
			g.walkLogAt[s] = now + 2.0f;
			ALERT( at_console, "TFBOTH group-walk rescuer=%d guide=%d guide-along=%.1f first=%.1f last=%.1f rescuer-along=%.1f point=%.1f hostages=%d lag-hold=%d\n", s, g.guide[s], ga / rs::kUnitsPerMeter, firstH / rs::kUnitsPerMeter, lastH / rs::kUnitsPerMeter, ra / rs::kUnitsPerMeter,
				point / rs::kUnitsPerMeter, nf, g.lagHold[s] ? 1 : 0 );
		}
	}
}

// H196 (G5, G8): the Ghost match group: the centre of the living Special Force bots, the farthest member, the pace the rescuer walks at, the check line every 2 s
void UpdateGhostGroup( CBasePlayer **bots, int nb, float now )
{
	int live[33], nl = 0;
	Vector sum( 0, 0, 0 );
	for( int i = 0; i < nb; i++ )
		if( bots[i]->IsAlive())
		{
			live[nl++] = i;
			sum = sum + Feet( bots[i] );
		}
	if( nl < 2 )
	{
		g.ghostPace = 0;
		g_ghostCentreOk = false;
		return;
	}
	const Vector centre = sum * ( 1.0f / (float)nl );
	g_ghostCentre = centre;
	g_ghostCentreOk = true;
	float far1 = 0.0f;
	char mem[400] = "";
	int ml = 0;
	for( int k = 0; k < nl; k++ )
	{
		const float d = ( Feet( bots[live[k]] ) - centre ).Length2D();
		far1 = fmaxf( far1, d );
		if( ml < (int)sizeof( mem ) - 24 )
			ml += snprintf( mem + ml, sizeof( mem ) - ml, "%s%d:%.1f", k ? "," : "", bots[live[k]]->entindex(), d / rs::kUnitsPerMeter );
	}
	if( far1 > rs::kGhostStopU )
	{
		if( g.ghostFarSince < 0.0f )
			g.ghostFarSince = now;
	}
	else
		g.ghostFarSince = -1.0f;
	const float heldS = g.ghostHoldStart >= 0.0f ? now - g.ghostHoldStart : 0.0f;
	rs::GhostPace p = rs::GhostGroupPace( far1, g.ghostFarSince >= 0.0f ? now - g.ghostFarSince : 0.0f, heldS );
	if( now < g.ghostHoldOffUntil && p == rs::GhostPace::Hold )
		p = rs::GhostPace::Slow;
	if( p == rs::GhostPace::Hold )
	{
		if( g.ghostHoldStart < 0.0f )
			g.ghostHoldStart = now;
	}
	else
	{
		if( g.ghostHoldStart >= 0.0f && heldS >= rs::kGhostHoldMaxS )
			g.ghostHoldOffUntil = now + 10.0f;
		g.ghostHoldStart = -1.0f;
	}
	g.ghostPace = (int)p;
	if( now >= g.ghostLogAt )
	{
		g.ghostLogAt = now + 2.0f;
		ALERT( at_console, "TFBOTH ghost-group size=%d centre=(%.0f %.0f %.0f) spread-max=%.1f pace=%d members=%s\n", nl, centre.x, centre.y, centre.z, far1 / rs::kUnitsPerMeter, (int)p, mem );
	}
}

void UpdateRescue( const tf_bot::MissionFacts &f, float now )
{
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	int living[kMaxG] = {};
	for( int i = 0; i < nh; i++ )
		living[hs[i].group]++;
	int rg[16], rc[16];
	const int nr = RouteList( rg, rc, 16 );
	bool present[33] = {};
	for( int i = 0; i < nb; i++ )
		present[bots[i]->entindex()] = true;
	// the stats of the round: hostages led onto a route (rescued or lost on it later)
	for( int h = 0; h < nh; h++ )
	{
		const int e = hs[h].ent;
		if( e <= 0 || e >= 64 || hs[h].ctl != tf_hostage_control::Control::LedBySf || hs[h].leader <= 0 || hs[h].leader >= 33 )
			continue;
		if( g.ledState[e] == 0 && g.isRescuer[hs[h].leader] && g.rChosen[hs[h].leader] >= 0 )
		{
			const int k = g.rGroup[hs[h].leader], c = g.rChosen[hs[h].leader];
			g.ledState[e] = 1;
			g.ledCand[e] = k * 8 + c;
			g.cand[k][c].led++;
		}
	}
	{
		// a hostage that was led and is gone: rescued when the rescued count rose, else lost
		int gone[16], ng2 = 0;
		for( int e = 1; e < 64; e++ )
		{
			if( g.ledState[e] != 1 )
				continue;
			bool still = false;
			for( int h = 0; h < nh; h++ )
				if( hs[h].ent == e )
					still = true;
			if( !still && ng2 < 16 )
				gone[ng2++] = e;
		}
		int rescuedNow = f.hostagesRescued - g.lastRescued;
		if( rescuedNow < 0 )
			rescuedNow = 0;
		for( int i = 0; i < ng2; i++ )
		{
			const int e = gone[i];
			RCand &cd = g.cand[g.ledCand[e] / 8][g.ledCand[e] % 8];
			g.ledState[e] = 2;
			if( rescuedNow > 0 )
			{
				cd.rescued++;
				rescuedNow--;
			}
			else
				cd.lost++;
		}
		g.lastRescued = f.hostagesRescued;
	}
	// every Special Force player's death is noted near the active routes (H158 sfDeaths): the players alive last tick and not now
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		const bool sf = p && p->IsPlayer() && p->m_tfTeam == tf_teams::Team::SpecialForce;
		const bool alive = sf && p->IsAlive();
		if( g.wasAlive[i] && !alive && sf )
		{
			const float at[3] = { g.lastPos[i].x, g.lastPos[i].y, g.lastPos[i].z };
			for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
				for( int a = 0; a < g.nActive[k]; a++ )
				{
					float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
					int n = 0;
					if( RoutePts( k, g.activeIdx[k][a], pts, n ) && rs::DistToPolyline( pts, n, at ) <= rs::kWatchRadiusU )
						g.cand[k][g.activeIdx[k][a]].deaths++;
				}
		}
		g.wasAlive[i] = alive;
		if( alive )
			g.lastPos[i] = p->pev->origin;
	}
	// every hostage rescued or dead: every Special Force bot hunts (H137)
	if( nh == 0 )
	{
		if( !g.allHunt )
		{
			g.allHunt = true;
			ALERT( at_console, "TFBOTH roles all-hunt why=no-hostage-left rescued=%d\n", f.hostagesRescued );
		}
		return;
	}
	UpdateRoutesBoard( now, bots, nb );
	// humans that lead: the bots name fewer rescuers (H136)
	int humansLeading = 0;
	const int humans = CountHumansSf( &humansLeading, hs, nh );
	const int players = nb + humans;
	if( humansLeading != g.humansLeading )
	{
		const int was = g.humansLeading;
		g.humansLeading = humansLeading;
		const rs::RescueSplit sp = rs::RescueRoles( players, humansLeading, nb );
		int have = 0;
		for( int i = 0; i < nb; i++ )
			if( g.role[bots[i]->entindex()] == Role::Rescuer )
				have++;
		if( have > sp.botRescuers )
		{
			// a human leads: the bot rescuers with no followers (the farthest from their group first) become attackers
			for( int cut = have - sp.botRescuers; cut > 0; cut-- )
			{
				int pick = -1;
				float bd = -1.0f;
				for( int i = 0; i < nb; i++ )
				{
					const int s = bots[i]->entindex();
					if( g.role[s] != Role::Rescuer || CountLeadBy( hs, nh, s, -1 ) > 0 )
						continue;
					Vector c;
					GroupPoint( g.rGroup[s], c );
					const float d = ( bots[i]->pev->origin - c ).Length();
					if( d > bd )
					{
						bd = d;
						pick = i;
					}
				}
				if( pick < 0 )
					break;
				MakeAttacker( bots[pick], nr > 0 ? LeastCrowdedRoute( rg, rc, nr, bots, nb ) : -1, rg, rc, nr, "human-lead" );
				ALERT( at_console, "TFBOTH roles rescuers=%d attackers=%d humans-leading=%d players=%d why=human-lead\n", sp.botRescuers, nb - sp.botRescuers, humansLeading, players );
			}
		}
		else if( have < sp.botRescuers && humansLeading < was )
		{
			for( int add = sp.botRescuers - have; add > 0; add-- )
			{
				int grp = -1;
				for( int k = 0; k < kMaxG && grp < 0; k++ )
					if( living[k] > 0 )
					{
						bool covered = false;
						for( int i = 0; i < nb; i++ )
							if( g.role[bots[i]->entindex()] == Role::Rescuer && g.rGroup[bots[i]->entindex()] == k )
								covered = true;
						if( !covered )
							grp = k;
					}
				if( grp < 0 )
					for( int k = 0; k < kMaxG && grp < 0; k++ )
						if( living[k] > 0 )
							grp = k;
				if( grp < 0 )
					break;
				Vector c;
				GroupPoint( grp, c );
				const int pi = NearestAttackerTo( bots, nb, c );
				if( pi < 0 )
					break;
				PromoteRescuer( bots[pi], grp, now, "human-stopped" );
			}
		}
	}
	// a rescuer that is gone (dead, left): 2 s later the nearest attacker takes his place (H136)
	for( int s = 1; s <= gpGlobals->maxClients && s < 33; s++ )
	{
		if( !g.isRescuer[s] )
			continue;
		if( present[s] )
		{
			g.deadAt[s] = -1.0f;
			continue;
		}
		if( GuardsOn())
		{
			// P15cx.6 (H175): his guard is at the hostages: he takes the rescuer's role at once; a new guard is named from the attackers after 2 s (UpdateGuards)
			int gi = -1;
			for( int i = 0; i < nb && gi < 0; i++ )
				if( g.isGuard[bots[i]->entindex()] && g.guardFor[bots[i]->entindex()] == s )
					gi = i;
			if( gi >= 0 )
			{
				const int grp = g.rGroup[s];
				g.isRescuer[s] = false;
				g.role[s] = Role::None;
				if( grp >= 0 && grp < kMaxG && living[grp] > 0 )
				{
					ALERT( at_console, "TFBOTH rescuer-replace dead=%d new=%d from=guard after=0.0\n", s, bots[gi]->entindex());
					PromoteRescuer( bots[gi], grp, now, "replace-guard" );
				}
				continue;
			}
		}
		if( g.deadAt[s] < 0.0f )
			g.deadAt[s] = now;
		if( now - g.deadAt[s] < kReplaceAfterS )
			continue;
		const int group = g.rGroup[s];
		g.isRescuer[s] = false;
		g.role[s] = Role::None;
		if( group < 0 || group >= kMaxG || living[group] <= 0 )
			continue;
		Vector c;
		GroupPoint( group, c );
		const int pi = NearestAttackerTo( bots, nb, c );
		if( pi < 0 )
			continue;
		ALERT( at_console, "TFBOTH rescuer-replace dead=%d new=%d after=%.1f\n", s, bots[pi]->entindex(), kReplaceAfterS );
		PromoteRescuer( bots[pi], group, now, "replace" );
	}
	// a bot that joined after the plan is an attacker; a rescuer whose group is done goes to a group that still has hostages
	for( int i = 0; i < nb; i++ )
	{
		const int s = bots[i]->entindex();
		if( g.role[s] == Role::None )
		{
			MakeAttacker( bots[i], nr > 0 ? LeastCrowdedRoute( rg, rc, nr, bots, nb ) : -1, rg, rc, nr, "joined" );
			continue;
		}
		if( g.role[s] == Role::Rescuer && ( g.rGroup[s] < 0 || g.rGroup[s] >= kMaxG || living[g.rGroup[s]] <= 0 ))
		{
			int best = -1;
			float bd = 1e30f;
			for( int k = 0; k < kMaxG; k++ )
			{
				Vector c;
				if( living[k] <= 0 || !GroupPoint( k, c ))
					continue;
				const float d = ( c - bots[i]->pev->origin ).Length();
				if( d < bd )
				{
					bd = d;
					best = k;
				}
			}
			if( best >= 0 )
			{
				ALERT( at_console, "TFBOTFLANK regroup slot=%d role=rescuer from=%d to=%d\n", s, g.rGroup[s], best );
				g.rGroup[s] = best;
				g.groupOf[s] = best;
				g.rChosen[s] = -2;
				g.rWaitSince[s] = -1.0f;
				g.rWaited[s] = 0.0f;
			}
		}
	}
	if( GuardsOn() && !tf_hostage_server::Rescue76())
	{
		// P15cx.7 (H179): an attacker or guard that a hand-over gave hostages becomes a rescuer of their group
		for( int i = 0; i < nb; i++ )
		{
			const int s = bots[i]->entindex();
			if( g.role[s] != Role::Attacker && g.role[s] != Role::Guard )
				continue;
			const int nl = CountLeadBy( hs, nh, s, -1 );
			if( nl <= 0 )
				continue;
			int grp = 0;
			for( int h = 0; h < nh; h++ )
				if( hs[h].leader == s )
					grp = hs[h].group;
			ALERT( at_console, "TFBOTH handover-role slot=%d from=%s to=rescuer followers=%d\n", s, g.role[s] == Role::Guard ? "guard" : "attacker", nl );
			PromoteRescuer( bots[i], grp, now, "handover" );
		}
		// P15cx.7 (H180): a rescuer with no followers whose group is done takes the nearest unclaimed group that still has hostages Held or Lost; none: he hunts
		for( int i = 0; i < nb; i++ )
		{
			const int s = bots[i]->entindex();
			if( g.role[s] != Role::Rescuer || now < g.tripAt[s] || CountLeadBy( hs, nh, s, -1 ) > 0 )
				continue;
			g.tripAt[s] = now + 1.0f;
			const int mine = g.rGroup[s];
			int fetch[kMaxG] = {};
			for( int h = 0; h < nh; h++ )
				if( hs[h].ctl == tf_hostage_control::Control::Held || hs[h].ctl == tf_hostage_control::Control::Lost )
					fetch[hs[h].group]++;
			if( mine >= 0 && mine < kMaxG && fetch[mine] > 0 )
				continue;		// his group still has a hostage to collect
			rs::GroupCand gc[kMaxG];
			for( int k = 0; k < kMaxG; k++ )
			{
				Vector c;
				gc[k].fetchable = fetch[k];
				gc[k].claimedByOther = false;
				gc[k].pathU = GroupPoint( k, c ) ? ( c - bots[i]->pev->origin ).Length() : -1.0f;
				for( int j = 0; j < nb; j++ )
					if( j != i && g.role[bots[j]->entindex()] == Role::Rescuer && g.rGroup[bots[j]->entindex()] == k )
						gc[k].claimedByOther = true;
				for( int h = 0; h < nh; h++ )
					if( hs[h].group == k && hs[h].leader > 0 && hs[h].leader != s )
					{
						CBasePlayer *lp = (CBasePlayer *)UTIL_PlayerByIndex( hs[h].leader );
						if( lp && FBitSet( lp->pev->flags, FL_FAKECLIENT ) == 0 )
							gc[k].claimedByOther = true;
					}
			}
			const int pick = rs::PickNextGroup( gc, kMaxG );
			if( pick >= 0 )
			{
				ALERT( at_console, "TFBOTH second-trip slot=%d from=%d to=%d fetchable=%d path=%.1f\n", s, mine, pick, gc[pick].fetchable, gc[pick].pathU / rs::kUnitsPerMeter );
				g.rGroup[s] = pick;
				g.groupOf[s] = pick;
				g.rChosen[s] = -2;
				g.rWaitSince[s] = -1.0f;
				g.rWaited[s] = 0.0f;
			}
			else
			{
				ALERT( at_console, "TFBOTH second-trip slot=%d none -> hunt\n", s );
				MakeAttacker( bots[i], nr > 0 ? LeastCrowdedRoute( rg, rc, nr, bots, nb ) : -1, rg, rc, nr, "second-trip-none" );
				g.isRescuer[s] = false;
			}
		}
	}
	if( FollowOn())
		UpdateFronts( bots, nb, hs, nh, rg, rc, nr, now );
	UpdateGuards( bots, nb, hs, nh, present, players, humansLeading, rg, rc, nr, now );
	for( int i = 0; i < nb; i++ )
		g_maxFromSpawn[bots[i]->entindex()] = fmaxf( g_maxFromSpawn[bots[i]->entindex()], ( Feet( bots[i] ) - g_spawnPos[bots[i]->entindex()] ).Length2D());
	if( GroupModeCfg())
	{
		UpdateGroups( bots, nb, hs, nh, now );		// P15cx.11
		if( tf_ghost_server::MatchOn())
			UpdateGhostGroup( bots, nb, now );
	}
	// the rescuers' routes (H138)
	for( int i = 0; i < nb; i++ )
	{
		const int s = bots[i]->entindex();
		if( g.role[s] == Role::Rescuer )
			UpdateRescuerRoute( bots[i], s, hs, nh, now, 0.5f );
	}
}

// Live + 25 s: the group distance of every bot rescuer (the 5 s gain of the H181 check)
void At25( float now )
{
	(void)now;
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	for( int i = 0; i < nb; i++ )
	{
		const int s = bots[i]->entindex();
		float d = -1.0f;
		if( g.role[s] == Role::Rescuer && RescuerGroupDist( s, Feet( bots[i] ), d ))
			g.at25[s] = d;
	}
}

// Live + 30 s: where every Special Force bot is (H148); the same line in both plans
void At30( float now )
{
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	int nearN = 0, nearNon = 0, farR = 0, guardsN = 0, rescuersN = 0, strayedN = 0;
	for( int i = 0; i < nb; i++ )
	{
		const int s = bots[i]->entindex();
		float best = 1e30f;
		for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
		{
			Vector c;
			if( !GroupPoint( k, c ))
				continue;
			best = fminf( best, ( Feet( bots[i] ) - c ).Length());
		}
		const bool rescuer = g.role[s] == Role::Rescuer || g.role[s] == Role::Leader;
		const bool guard = g.role[s] == Role::Guard;		// P15cx.6 (H148 as amended by H175): a guard is meant to be at the hostages
		const bool isNear = best <= 15.0f * rs::kUnitsPerMeter;
		if( isNear )
		{
			nearN++;
			if( !rescuer && !guard )
				nearNon++;
		}
		float groupDist = -1.0f;
		const char *state = "-";
		if( rescuer || guard )
		{
			Vector anchor;
			bool lead = false;
			int rsl = 0;
			const bool ok = rescuer ? RescuerGroupDist( s, Feet( bots[i] ), groupDist ) : GuardAnchor( s, anchor, lead, rsl );
			if( ok && !rescuer )
				groupDist = ( Feet( bots[i] ) - anchor ).Length();
			if( rescuer )
			{
				rescuersN++;
				if( groupDist > rs::kRescuerLeashU )
					farR++;
				// P15cx.7 (H181): at the group, or walking to it without a hunt (a path gain of 5 m in the last 5 s)
				CTfBot *rb = tf_bot_manager::Find( s );
				const float gain = g.at25[s] >= 0.0f && groupDist >= 0.0f ? g.at25[s] - groupDist : 0.0f;
				const rs::At30State2 st = rs::RescuerAt30H182( groupDist, gain, rb && rb->RescuerStrayed(), HeldBehind( s ));
				state = rs::At30State2Name( st );
				if( st == rs::At30State2::Strayed )
					strayedN++;
			}
			else
				guardsN++;
		}
		ALERT( at_console, "TFBOTFLANK at30 slot=%d role=%s state=%s dist-hostage-spawn=%.1f group-dist=%.1f\n", s, RoleName( g.role[s] ), state, best < 1e29f ? best / rs::kUnitsPerMeter : -1.0f, groupDist >= 0.0f ? groupDist / rs::kUnitsPerMeter : -1.0f );
	}
	if( GroupModeCfg())
	{
		// P15cx.11 (H194): at Live + 30 s no rescuer and no hostage is within 8 m of its start unless its group is forming
		float rec[tf_hostage_server::kMaxRecords][3];
		const int nrec = tf_hostage_server::RecordOrigins( rec, tf_hostage_server::kMaxRecords );
		auto nearStart = []( const Vector &p, const float ( *r )[3], int n )
		{
			float best = 1e30f;
			for( int q = 0; q < n; q++ )
				best = fminf( best, ( p - Vector( r[q][0], r[q][1], r[q][2] )).Length2D());
			return best;
		};
		int rAt = 0, hAt = 0;
		char st[200] = "";
		int sl = 0;
		for( int i = 0; i < nb; i++ )
		{
			const int s = bots[i]->entindex();
			if( g.role[s] != Role::Rescuer )
				continue;
			const bool forming = g.grpState[s] == (int)rs::GroupState::Forming;
			if( rs::At30AtSpawn( nearStart( Feet( bots[i] ), rec, nrec ), forming ))
				rAt++;
			sl += snprintf( st + sl, sizeof( st ) - sl, "%s%d:%s", sl ? "," : "", s, rs::GroupStateName( (rs::GroupState)g.grpState[s] ));
		}
		HInfo hs2[32];
		const int nh2 = ReadHostages( hs2, 32 );
		for( int h = 0; h < nh2; h++ )
		{
			bool forming = false;
			for( int i = 0; i < nb; i++ )
				if( g.role[bots[i]->entindex()] == Role::Rescuer && g.rGroup[bots[i]->entindex()] == hs2[h].group && g.grpState[bots[i]->entindex()] == (int)rs::GroupState::Forming )
					forming = true;
			if( rs::At30AtSpawn( nearStart( hs2[h].pos, rec, nrec ), forming ))
				hAt++;
		}
		ALERT( at_console, "TFBOTFLANK at30-group round=%d at-spawn=%d rescuers-at-spawn=%d hostages-at-spawn=%d states=%s\n", g.round, rAt + hAt, rAt, hAt, st );
		// H194 as amended (coordinator): a collect in progress or a forming group is no miss; a rescuer that has not left the Special Force spawn, or that is moving with his hostages still at their start, is
		int miss = 0, collecting = 0, formingN = 0, movingN = 0;
		char st2[260] = "";
		int sl2 = 0;
		for( int i = 0; i < nb; i++ )
		{
			const int s = bots[i]->entindex();
			if( g.role[s] != Role::Rescuer )
				continue;
			const float fromSpawn = ( Feet( bots[i] ) - g_spawnPos[s] ).Length2D();
			const int gs = g.grpState[s];
			const char *verdict = "collect";
			if( gs == (int)rs::GroupState::Forming )
			{
				verdict = "forming";
				formingN++;
			}
			else if( g_maxFromSpawn[s] <= rs::kAtSpawnU )
			{
				verdict = "MISS-at-spawn";
				miss++;
			}
			else if( gs == (int)rs::GroupState::Moving )
			{
				verdict = ( nearStart( Feet( bots[i] ), rec, nrec ) <= rs::kAtSpawnU && now - g.collectEndAt[s] > rs::kFormMaxS + 5.0f ) ? "MISS-moving-at-start" : "moving";		// a group that started moving less than 5 s ago still has its rear at the start
				if( verdict[0] == 'M' )
					miss++;
				else
					movingN++;
			}
			else
				collecting++;
			sl2 += snprintf( st2 + sl2, sizeof( st2 ) - sl2, "%s%d:%s(%.0fm)", sl2 ? "," : "", s, verdict, fromSpawn / rs::kUnitsPerMeter );
		}
		ALERT( at_console, "TFBOTFLANK at30-group round=%d miss=%d collect=%d forming=%d moving=%d rescuers=%s\n", g.round, miss, collecting, formingN, movingN, st2 );
	}
	ALERT( at_console, "TFBOTFLANK at30 round=%d near=%d of=%d near-non-rescuer=%d rescuers=%d rescuers-far=%d rescuers-strayed=%d guards=%d\n", g.round, nearN, nb, nearNon, rescuersN, farR, strayedN, guardsN );
}

void LogStats( float now )
{
	(void)now;
	if( g.statTotalS <= 0.0f || g.statLogged )
		return;
	g.statLogged = true;
	ALERT( at_console, "TFBOTFLANK stats round=%d sf-bot-s=%.0f need-bot-s=%.0f rescue-bot-s=%.0f share=%.1f refetch=%d cover=%d handovers=%d plan=%s\n", g.round, g.statTotalS, g.statNeedS, g.statRescueS, g.statNeedS > 0.0f ? 100.0f * g.statRescueS / g.statNeedS : 100.0f, g.refetches, g.covers, tf_hostage_server::Handovers(), g.obj == Objective::Escort ? "escort" : "none" );
}

// every 0.5 s of a Live hostage round, plan or not: the share of Special Force bot-seconds spent on a rescue task while a hostage needed rescue (the "before / after" number)
void StatsTick( float now )
{
	(void)now;
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	bool needy = false;
	for( int i = 0; i < nh; i++ )
		if( tf_bot_escort::NeedsRescue( hs[i].ctl ))
			needy = true;
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	for( int i = 0; i < nb; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( bots[i]->entindex());
		if( !b )
			continue;
		g.statTotalS += 0.5f;
		if( !needy )
			continue;
		g.statNeedS += 0.5f;
		const tf_bot::Role r = b->MissionRole();
		if( r == tf_bot::Role::Rescue || r == tf_bot::Role::LeadOut )
			g.statRescueS += 0.5f;
	}
}

bool Rebel_Sees( const Vector &at )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam != tf_teams::Team::Rebel || tf_ghost_server::IsGhost( pl ))
			continue;
		if(( pl->pev->origin - at ).Length() > 25.0f * tf_bot_escort::kUnitsPerMeter )
			continue;
		TraceResult tr;
		UTIL_TraceLine( pl->EyePosition(), at + Vector( 0, 0, 36.0f ), ignore_monsters, ignore_glass, pl->edict(), &tr );
		if( tr.flFraction >= 0.99f )
			return true;
	}
	return false;
}

// the 0.5 s upkeep of the plan: who leads, who covers, regroup, the fetchers (H112), the end
void UpdateEscort( float now )
{
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	if( nh == 0 )
	{
		End( "no-hostage", now );
		return;
	}
	int living[kMaxG] = {}, needy[kMaxG] = {};
	for( int i = 0; i < nh; i++ )
	{
		living[hs[i].group]++;
		if( tf_bot_escort::NeedsRescue( hs[i].ctl ))
			needy[hs[i].group]++;
	}
	int liveGroups = 0;
	for( int k = 0; k < kMaxG; k++ )
		if( living[k] > 0 )
			liveGroups++;
	bool inPlan[33] = {};
	// 1. roles: a bot that leads hostages is the leader of their group; a leader with nobody to lead and no group to call is an escort again
	for( int i = 0; i < nb; i++ )
	{
		const int slot = bots[i]->entindex();
		inPlan[slot] = true;
		CTfBot *b = tf_bot_manager::Find( slot );
		int ledGroup = -1, ledMost = 0;
		for( int k = 0; k < kMaxG; k++ )
		{
			const int c = CountLeadBy( hs, nh, slot, k );
			if( c > ledMost )
			{
				ledMost = c;
				ledGroup = k;
			}
		}
		if( ledGroup >= 0 )
		{
			if( g.role[slot] != Role::Leader || g.groupOf[slot] != ledGroup )
				ALERT( at_console, "TFBOTH escort slot=%d leader=%d why=leads group=%d followers=%d\n", slot, slot, ledGroup, ledMost );
			g.role[slot] = Role::Leader;
			g.groupOf[slot] = ledGroup;
			if( g.fetchEnt[slot] )
				g.fetchEnt[slot] = 0;
			continue;
		}
		if( g.role[slot] == Role::None )
		{
			// a bot that joined the team after the plan: an escort of the nearest group with living hostages
			g.role[slot] = Role::Escort;
			g.groupOf[slot] = -1;
		}
		if( g.role[slot] == Role::Leader )
		{
			const int gr = g.groupOf[slot];
			const bool caller = gr >= 0 && gr < kMaxG && g.callerOf[gr] == slot && living[gr] > 0;
			if( !caller )
			{
				g.role[slot] = Role::Escort;		// his hostages are rescued, dead or taken over: back to escorting
				ALERT( at_console, "TFBOTH escort slot=%d leader=0 why=no-followers group=%d\n", slot, gr );
			}
		}
		(void)b;
	}
	// 2. a group with no living hostage: its bots join the nearest group that has some
	for( int i = 0; i < nb; i++ )
	{
		const int slot = bots[i]->entindex();
		const int gr = g.groupOf[slot];
		if( gr >= 0 && gr < kMaxG && living[gr] > 0 )
			continue;
		int best = -1;
		float bd = 1e30f;
		for( int k = 0; k < tf_bot_escort_routes::Groups() && k < kMaxG; k++ )
		{
			Vector c;
			if( living[k] <= 0 || !GroupPoint( k, c ))
				continue;
			const float d = ( c - bots[i]->pev->origin ).Length();
			if( d < bd )
			{
				bd = d;
				best = k;
			}
		}
		if( best < 0 )
			continue;
		if( gr >= 0 && gr < kMaxG && g.callerOf[gr] == slot )
			g.callerOf[gr] = 0;
		ALERT( at_console, "TFBOTFLANK regroup slot=%d role=%s from=%d to=%d\n", slot, RoleName( g.role[slot] ), gr, best );
		g.groupOf[slot] = best;
		g.fetchEnt[slot] = 0;
		if( g.role[slot] == Role::Flanker )
		{
			const int nr = tf_bot_escort_routes::RouteCount( best );
			g.flankRoute[slot] = nr > 1 ? 1 + ( slot % ( nr - 1 )) : 0;
		}
		if( g.role[slot] == Role::Leader )
			g.role[slot] = Role::Escort;
	}
	// 3. the leader of each group: the bot that leads most of it, else its caller, else a fetcher of it
	for( int k = 0; k < kMaxG; k++ )
	{
		int best = 0, bestN = 0;
		for( int i = 0; i < nb; i++ )
		{
			const int c = CountLeadBy( hs, nh, bots[i]->entindex(), k );
			if( c > bestN )
			{
				bestN = c;
				best = bots[i]->entindex();
			}
		}
		if( !best && g.callerOf[k] && inPlan[g.callerOf[k]] )
			best = g.callerOf[k];
		if( !best )
			for( int i = 0; i < nb && !best; i++ )
			{
				const int slot = bots[i]->entindex();
				for( int h = 0; h < nh; h++ )
					if( g.fetchEnt[slot] == hs[h].ent && hs[h].group == k )
					{
						best = slot;
						break;
					}
			}
		g.leaderOf[k] = best;
	}
	// 4. fetches that are over; covers that are over or became a call
	for( int i = 0; i < nb; i++ )
	{
		const int slot = bots[i]->entindex();
		CTfBot *b = tf_bot_manager::Find( slot );
		const int fe = g.fetchEnt[slot];
		if( fe )
		{
			bool stays = false;
			for( int h = 0; h < nh; h++ )
				if( hs[h].ent == fe && tf_bot_escort::NeedsRescue( hs[h].ctl ))
					stays = true;
			if( stays && b && b->Refuses( fe ))
			{
				stays = false;
				g.banEnt[slot] = fe;
				g.banUntil[slot] = now + 30.0f;
			}
			if( stays && now - g.fetchAt[slot] > 70.0f )
			{
				stays = false;
				g.banEnt[slot] = fe;
				g.banUntil[slot] = now + 30.0f;
				ALERT( at_console, "TFBOTH refetch slot=%d ent=%d state=gave-up dist=0\n", slot, fe );
			}
			if( !stays )
				g.fetchEnt[slot] = 0;
		}
		const int ce = g.coverEnt[slot];
		if( ce )
		{
			const HInfo *hc = nullptr;
			for( int h = 0; h < nh; h++ )
				if( hs[h].ent == ce )
					hc = &hs[h];
			if( !hc || hc->ctl != tf_hostage_control::Control::EscapingAlone )
				g.coverEnt[slot] = 0;
			else if( Rebel_Sees( hc->pos ))
			{
				g.coverEnt[slot] = 0;
				g.fetchEnt[slot] = ce;		// a Rebel sees the runner: the escort calls it (it is safer with an escort)
				g.fetchAt[slot] = now;
				ALERT( at_console, "TFBOTH cover-run slot=%d ent=%d call=rebel-sees\n", slot, ce );
			}
		}
	}
	// 5. the covers (H112): a hostage that runs alone to a zone gets the nearest free escort
	for( int h = 0; h < nh; h++ )
	{
		if( hs[h].ctl != tf_hostage_control::Control::EscapingAlone )
			continue;
		bool held = false;
		for( int i = 0; i < nb && !held; i++ )
			if( g.coverEnt[bots[i]->entindex()] == hs[h].ent || g.fetchEnt[bots[i]->entindex()] == hs[h].ent )
				held = true;
		if( held )
			continue;
		int pick = -1;
		float bd = 1e30f;
		for( int i = 0; i < nb; i++ )
		{
			const int slot = bots[i]->entindex();
			if( g.role[slot] != Role::Escort || g.fetchEnt[slot] || g.coverEnt[slot] )
				continue;
			const float d = ( bots[i]->pev->origin - hs[h].pos ).Length();
			if( d < bd )
			{
				bd = d;
				pick = i;
			}
		}
		if( pick >= 0 )
		{
			g.coverEnt[bots[pick]->entindex()] = hs[h].ent;
			g.covers++;
			ALERT( at_console, "TFBOTH cover-run slot=%d ent=%d dist=%.0f\n", bots[pick]->entindex(), hs[h].ent, bd / tf_bot_escort::kUnitsPerMeter );
		}
	}
	// 6. the fetchers (H112): every needy hostage nobody covers gets one fetcher, at most one new fetch per group per tick
	if( now >= g.refetchAt )
	{
		g.refetchAt = now + tf_bot_escort::kRefetchEveryS;
		bool newForGroup[kMaxG] = {};
		for( int h = 0; h < nh; h++ )
		{
			if( !tf_bot_escort::NeedsRescue( hs[h].ctl ) || hs[h].ctl == tf_hostage_control::Control::EscapingAlone )
				continue;
			bool fetched = false;
			for( int i = 0; i < nb && !fetched; i++ )
				if( g.fetchEnt[bots[i]->entindex()] == hs[h].ent )
					fetched = true;
			if( fetched || newForGroup[hs[h].group] )
				continue;
			tf_bot_escort::FetchCand cand[33];
			int idx[33], n = 0;
			for( int i = 0; i < nb; i++ )
			{
				const int slot = bots[i]->entindex();
				CTfBot *b = tf_bot_manager::Find( slot );
				if( !b )
					continue;
				const bool banned = g.banEnt[slot] == hs[h].ent && now < g.banUntil[slot];
				cand[n].routeLen = ( bots[i]->pev->origin - hs[h].pos ).Length();
				cand[n].alive = !banned && !b->Refuses( hs[h].ent );
				cand[n].hasFollowers = CountLeadBy( hs, nh, slot, -1 ) > 0 || g.fetchEnt[slot] != 0 || g.coverEnt[slot] != 0;		// a caller with nobody to lead yet may still be sent for a hostage nobody else can fetch
				cand[n].sameGroup = g.groupOf[slot] == hs[h].group;
				cand[n].isEscortOrFlanker = g.role[slot] == Role::Escort || g.role[slot] == Role::Flanker;
				idx[n++] = i;
			}
			const int pick = tf_bot_escort::PickFetcher( cand, n );
			if( pick < 0 )
				continue;
			const int L = g.leaderOf[hs[h].group];
			CTfBot *lb = L ? tf_bot_manager::Find( L ) : nullptr;
			CBasePlayer *lp = L ? (CBasePlayer *)UTIL_PlayerByIndex( L ) : nullptr;
			if( lb && lp && lp->IsAlive())
			{
				// the leader (or the caller on his way to call) covers it unless a free bot of the group is clearly nearer to it than he is (the bot nearest to a hostage calls it)
				const int led = CountLeadBy( hs, nh, L, -1 );
				const float lDist = ( lp->pev->origin - hs[h].pos ).Length();
				const float window = kCallerCoverS + lDist / kCallerWalkU;
				const bool coming = led == 0 && g.callerOf[hs[h].group] == L && now - g.callerAt[hs[h].group] < window;
				const bool fetching = led == 0 && g.fetchEnt[L] != 0 && now - g.fetchAt[L] < window;
				const bool closeBy = led > 0 && led < tf_bot::kMaxLeadFollowers && !lb->Refuses( hs[h].ent ) && lDist <= tf_bot::kCollectRange * 1.25f;
				const bool someoneNearer = cand[pick].routeLen + kNearerMarginU < lDist;
				if( closeBy || (( coming || fetching ) && !someoneNearer ))
					continue;
				if( bots[idx[pick]]->entindex() == L )
					continue;		// the nearest free bot is the caller himself
			}
			const int slot = bots[idx[pick]]->entindex();
			g.fetchEnt[slot] = hs[h].ent;
			g.fetchAt[slot] = now;
			g.refetches++;
			newForGroup[hs[h].group] = true;
			ALERT( at_console, "TFBOTH refetch slot=%d ent=%d state=%s dist=%.0f\n", slot, hs[h].ent, tf_hostage_control::ControlName( hs[h].ctl ), cand[pick].routeLen / tf_bot_escort::kUnitsPerMeter );
		}
	}
	(void)liveGroups;
}
}

const char *RoleName( Role r )
{
	switch( r )
	{
	case Role::Leader: return "leader";
	case Role::Escort: return "escort";
	case Role::Flanker: return "flanker";
	case Role::Rescuer: return "rescuer";
	case Role::Attacker: return "attacker";
	case Role::Guard: return "guard";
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
	const Objective want = f.hostageRound ? ( OldMode() ? Objective::Hostages : Objective::Escort ) : ( f.hasMission && f.bombState == 1 ? Objective::Bomb : Objective::None );
	if( f.round != g.round )
	{
		LogStats( now );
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
	if( f.hostageRound && g.liveAt < 0.0f )
	{
		g.liveAt = now;
		{
			CBasePlayer *sb[33];
			const int nsb = SfBots( sb, 33 );
			for( int i = 0; i < 33; i++ )
				g_spawnPos[i] = Vector( 0, 0, 0 );
			for( int i = 0; i < nsb; i++ )
				g_spawnPos[sb[i]->entindex()] = Feet( sb[i] );		// P15cx.11 (H194): where each Special Force bot stood at Live
			for( int i = 0; i < 33; i++ )
				g_maxFromSpawn[i] = 0.0f;
		}
	}
	if( f.hostageRound && g.liveAt >= 0.0f && !g.at25Done && now - g.liveAt >= 25.0f )
	{
		g.at25Done = true;
		At25( now );
	}
	if( f.hostageRound && g.liveAt >= 0.0f && !g.at30Done && now - g.liveAt >= 30.0f )
	{
		g.at30Done = true;
		At30( now );		// P15cx.2 (H148): where every Special Force bot is 30 s after Live (both plans: the before / after number)
	}
	if( f.hostageRound )
		StatsTick( now );		// P15ct.5: the rescue share of the Special Force bots (a plan or not)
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
	if( g.active && g.obj == Objective::Escort )
	{
		if( g.rescuing )
			UpdateRescue( f, now );		// P15cx.2: rescuers lead, attackers sweep the routes
		else
			UpdateEscort( now );		// P15ct.5: no hold, no joint push in an escort plan (H89)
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
bool Escorting( void ) { return g.active && g.obj == Objective::Escort; }
int GroupOfSlot( int slot ) { return g.active && g.obj == Objective::Escort && slot > 0 && slot < 33 ? g.groupOf[slot] : -1; }
int FlankRouteOf( int slot ) { return g.active && g.obj == Objective::Escort && slot > 0 && slot < 33 && g.role[slot] == Role::Flanker ? g.flankRoute[slot] : -1; }
int LeaderOf( int group ) { return g.active && g.obj == Objective::Escort && group >= 0 && group < tf_bot_escort_routes::kMaxGroups ? g.leaderOf[group] : 0; }
bool CallerFor( int slot, int &group )
{
	if( !Escorting() || slot <= 0 || slot >= 33 || g.role[slot] != Role::Leader )
		return false;
	group = g.groupOf[slot];
	return group >= 0 && group < tf_bot_escort_routes::kMaxGroups;
}
int FetchFor( int slot ) { return Escorting() && slot > 0 && slot < 33 ? g.fetchEnt[slot] : 0; }
int CoverFor( int slot ) { return Escorting() && slot > 0 && slot < 33 ? g.coverEnt[slot] : 0; }
#ifdef TF_DEV_TESTS
bool SfOld( void ) { return tf_dev_sf_old_cvar.value > 0.0f; }
bool RescueOld( void ) { return tf_dev_rescue_old_cvar.value > 0.0f; }
#endif
bool RescueOn( void ) { return NewPlanOn(); }
#ifndef TF_DEV_TESTS
bool RescueOld( void ) { return false; }
#endif
bool GuardsOn( void ) { return Rescuing() && !RescueOld(); }
bool GroupInfoOf( int slot, GroupInfo &out )
{
	if( !GroupOn() || slot <= 0 || slot >= 33 )
		return false;
	int s = 0;
	if( g.role[slot] == Role::Rescuer && g.isRescuer[slot] )
		s = slot;
	else if( g.role[slot] == Role::Attacker && g.grpOf[slot] > 0 && g.role[g.grpOf[slot]] == Role::Rescuer )
		s = g.grpOf[slot];
	if( s <= 0 )
		return false;
	CBasePlayer *rp = (CBasePlayer *)UTIL_PlayerByIndex( s );
	if( !rp || !rp->IsAlive())
		return false;
	out.rescuer = s;
	out.state = g.grpState[s];
	out.guide = g.guide[s];
	out.isGuide = g.guide[s] == slot && slot != s;
	out.lagHold = g.lagHold[s];
	out.guideAlong = g.guideAlong[s];
	out.firstAlong = g.firstAlong[s];
	out.lastAlong = g.lastAlong[s];
	out.rescuerAlong = g.rescuerAlong[s];
	out.route = g.rChosen[s];
	out.group = g.rGroup[s];
	int members = 0, idx = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || g.role[i] != Role::Attacker || g.grpOf[i] != s )
			continue;
		if( i == slot )
			idx = members;
		members++;
	}
	out.members = members;
	out.memberIdx = idx;
	return true;
}

void NoteCollectEnded( int rescuerSlot )
{
	if( rescuerSlot > 0 && rescuerSlot < 33 && g.collectEndAt[rescuerSlot] <= 0.0f )
	{
		g.collectEndAt[rescuerSlot] = gpGlobals->time;
		ALERT( at_console, "TFBOTH group collect-end rescuer=%d t=%.1f\n", rescuerSlot, gpGlobals->time );
	}
}

bool EscapeStuck( int slot )
{
	// H193 (coordinator fix round): a guide or rescuer that stood still for 9 s: the guide steps out of the lead (the rescuer leads for 30 s), the rescuer takes another route
	if( !GroupOn() || slot <= 0 || slot >= 33 )
		return false;
	const float now = gpGlobals->time;
	for( int s = 1; s < 33; s++ )
	{
		if( g.role[s] != Role::Rescuer || !g.isRescuer[s] )
			continue;
		if( g.guide[s] == slot )
		{
			g.guideBanUntil[slot] = now + 30.0f;
			g.guide[s] = 0;
			g.guideAt[s] = now;
			tf_hostage_server::SetGuideOf( s, 0, "stuck-guide" );
			ALERT( at_console, "TFBOTH stuck-escape slot=%d action=drop-guide rescuer=%d\n", slot, s );
			return true;
		}
		if( s == slot )
		{
			const int k = g.rGroup[s], mine = g.rChosen[s];
			for( int a = 0; k >= 0 && k < kMaxG && a < g.nActive[k]; a++ )
				if( g.activeIdx[k][a] != mine && mine >= 0 )
				{
					g.rChosen[s] = g.activeIdx[k][a];
					ALERT( at_console, "TFBOTH stuck-escape slot=%d action=other-route from=%d to=%d\n", slot, mine, g.rChosen[s] );
					return true;
				}
			return false;
		}
	}
	return false;
}

bool GhostCentre( Vector &out ) { out = g_ghostCentre; return GroupOn() && tf_ghost_server::MatchOn() && g_ghostCentreOk; }
int GhostPaceNow( void ) { return GroupOn() && tf_ghost_server::MatchOn() ? g.ghostPace : 0; }

bool IsGuard( int slot ) { return Rescuing() && slot > 0 && slot < 33 && g.isGuard[slot] && g.role[slot] == Role::Guard; }
int GuardOf( int slot ) { return IsGuard( slot ) ? g.guardFor[slot] : 0; }
bool RescuerAnchor( int slot, Vector &out )
{
	if( !Rescuing() || slot <= 0 || slot >= 33 )
		return false;
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	const int k = g.rGroup[slot];
	Vector sum( 0, 0, 0 );
	int n = 0;
	for( int i = 0; i < nh; i++ )
		if( hs[i].group == k && ( hs[i].ctl == tf_hostage_control::Control::Held || hs[i].ctl == tf_hostage_control::Control::Lost ))
		{
			sum = sum + hs[i].pos;
			n++;
		}
	if( n == 0 )
		for( int i = 0; i < nh; i++ )
			if( hs[i].leader == slot )
			{
				sum = sum + hs[i].pos;
				n++;
			}
	if( n == 0 )
		return false;
	out = sum * ( 1.0f / (float)n );
	return true;
}
bool GroupOn( void ) { return Rescuing() && !RescueOld() && GroupModeCfg(); }
bool FollowOn( void ) { return GuardsOn() && !tf_hostage_server::Rescue83() && !tf_hostage_server::Rescue76() && !GroupModeCfg(); }
float FrontOf( int s ) { return FollowOn() && s > 0 && s < 33 ? g.frontAlong[s] : -1.0f; }
int ClearForOf( int s ) { return FollowOn() && s > 0 && s < 33 ? g.clearFor[s] : 0; }
void NoteHeld( int s, bool held, float now )
{
	if( s <= 0 || s >= 33 )
		return;
	g.held[s] = held;
	if( held )
		g.heldAt[s] = now;
}
bool HeldBehind( int s ) { return s > 0 && s < 33 && g.held[s] && gpGlobals->time - g.heldAt[s] < 2.0f; }
int ClearerCount( int slot )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce || i == slot )
			continue;
		if( !FBitSet( p->pev->flags, FL_FAKECLIENT ) || g.role[i] == Role::Attacker || g.role[i] == Role::Guard )
			n++;
	}
	return n;
}
void SfCounts( int slot, int &otherBots, int &humans )
{
	otherBots = humans = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce || i == slot )
			continue;
		if( FBitSet( p->pev->flags, FL_FAKECLIENT ))
			otherBots++;
		else
			humans++;
	}
}
bool RescuerGroupDist( int slot, const Vector &feet, float &dist )
{
	// the distance to the nearest hostage of his group that nobody leads, or that he leads (H173: how near he is to the hostages)
	if( !Rescuing() || slot <= 0 || slot >= 33 )
		return false;
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	const int k = g.rGroup[slot];
	float best = 1e30f;
	for( int i = 0; i < nh; i++ )
		if(( hs[i].group == k && ( hs[i].ctl == tf_hostage_control::Control::Held || hs[i].ctl == tf_hostage_control::Control::Lost )) || hs[i].leader == slot )
			best = fminf( best, ( hs[i].pos - feet ).Length());
	if( best > 1e29f )
		return false;
	dist = best;
	return true;
}
bool GuardAnchor( int guardSlot, Vector &out, bool &leading, int &rescuerSlot )
{
	leading = false;
	rescuerSlot = 0;
	if( !IsGuard( guardSlot ))
		return false;
	const int r = g.guardFor[guardSlot];
	rescuerSlot = r;
	CBasePlayer *rp = r > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( r ) : nullptr;
	if( !rp || !rp->IsPlayer() || !rp->IsAlive())
		return false;
	HInfo hs[32];
	const int nh = ReadHostages( hs, 32 );
	if( g.guardForHuman[guardSlot] )
		leading = CountLeadBy( hs, nh, r, -1 ) > 0;
	else
	{
		CTfBot *b = tf_bot_manager::Find( r );
		leading = b && b->MissionRole() == tf_bot::Role::LeadOut && b->HostageFollowers() > 0;
	}
	if( leading )
	{
		out = rp->pev->origin;
		return true;
	}
	if( !g.guardForHuman[guardSlot] && RescuerAnchor( r, out ))
		return true;
	// a human who does not lead: the nearest group of living hostages, else himself
	float bd = 1e30f;
	bool found = false;
	for( int i = 0; i < nh; i++ )
	{
		const float d = ( hs[i].pos - rp->pev->origin ).Length();
		if( d < bd && ( hs[i].ctl == tf_hostage_control::Control::Held || hs[i].ctl == tf_hostage_control::Control::Lost ))
		{
			bd = d;
			out = hs[i].pos;
			found = true;
		}
	}
	if( !found )
		out = rp->pev->origin;
	return true;
}
bool Rescuing( void ) { return g.active && g.rescuing && g.obj == Objective::Escort; }
bool IsRescuer( int slot ) { return Rescuing() && slot > 0 && slot < 33 && g.isRescuer[slot]; }
int AttackGroupOf( int slot ) { return Rescuing() && slot > 0 && slot < 33 && g.role[slot] == Role::Attacker ? g.rGroup[slot] : -1; }
int AttackRouteOf( int slot ) { return Rescuing() && slot > 0 && slot < 33 && g.role[slot] == Role::Attacker ? g.attRoute[slot] : -1; }
bool SweepToZone( int slot ) { return Rescuing() && slot > 0 && slot < 33 && g.toZone[slot]; }
bool HostagesNeedRescue( void ) { return Rescuing() && !g.allHunt; }
bool LongRifle( int slot ) { return Rescuing() && slot > 0 && slot < 33 && g.longRifle[slot]; }
int RescuerRoute( int slot ) { return IsRescuer( slot ) ? g.rChosen[slot] : -2; }
float RescuerWaited( int slot ) { return IsRescuer( slot ) ? g.rWaited[slot] : 0.0f; }
tf_bot_escort::RouteState RouteStateOf( int group, int route )
{
	if( !Rescuing() || group < 0 || group >= tf_bot_escort_routes::kMaxGroups || route < 0 || route >= tf_bot_flank::kMaxCandidates )
		return tf_bot_escort::RouteState::Unknown;
	return g.cand[group][route].state;
}
float RescuerToZone( int group )
{
	if( !Rescuing())
		return -1.0f;
	float best = -1.0f;
	for( int s = 1; s < 33; s++ )
	{
		if( !g.isRescuer[s] || g.rGroup[s] != group )
			continue;
		CTfBot *b = tf_bot_manager::Find( s );
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( s );
		if( !b || !p || !p->IsAlive() || b->HostageFollowers() <= 0 )
			continue;
		const float d = tf_hostage_server::ZoneDistance( Feet( p ));
		if( best < 0.0f || d < best )
			best = d;
	}
	return best;
}
bool RescuerAlong( int group, int route, float &along )
{
	if( !Rescuing())
		return false;
	float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	int n = 0;
	if( !RoutePts( group, route, pts, n ))
		return false;
	bool found = false;
	for( int s = 1; s < 33; s++ )
	{
		if( !g.isRescuer[s] || g.rGroup[s] != group )
			continue;
		CTfBot *b = tf_bot_manager::Find( s );
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( s );
		if( !b || !p || !p->IsAlive() || b->HostageFollowers() <= 0 )
			continue;
		const Vector f = Feet( p );
		const float at[3] = { f.x, f.y, f.z };
		if( rs::DistToPolyline( pts, n, at ) > 10.0f * rs::kUnitsPerMeter )
			continue;
		const float a = rs::AlongPolyline( pts, n, at );
		if( !found || a > along )
			along = a;
		found = true;
	}
	return found;
}
const char *RoleNameOf( int slot ) { return slot > 0 && slot < 33 ? RoleName( g.role[slot] ) : "none"; }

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
	case Role::Escort:
	case Role::Flanker: return g.obj == Objective::Escort;		// P15ct.5: the walk of an escort plan bot is the plan's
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

void DevSeedRecord( int group, int cand, float used, float rescued, float lost )
{
	if( !tf_bot_route_learn_server::Ensure() || cand < 0 || cand >= tf_bot_escort_routes::RouteCount( group ))
		return;
	tf_bot_route_learn::Store &st = tf_bot_route_learn_server::Data();
	int cells[tf_bot_route_learn::kMaxCells];
	const int nc = tf_bot_escort_routes::RouteCells( group, cand, cells, tf_bot_route_learn::kMaxCells );
	const int zone = tf_bot_escort_routes::ZoneOf( group ), gcell = tf_bot_escort_routes::GroupCell( group );
	int idx = st.Find( gcell, zone, cells, nc );
	if( idx < 0 )
		idx = st.Add( gcell, zone, cells, nc );
	tf_bot_route_learn::Record &r = st.At( idx ).rec;
	r.used = used;
	r.rescued = rescued;
	r.lost = lost;
	r.led = rescued + lost;
	tf_bot_route_learn_server::MarkDirty();
	tf_bot_route_learn_server::Save( "dev-seed" );
	ALERT( at_console, "TFBOTFLANK route-learn seed group=%d idx=%d rec=%d used=%.1f rescued=%.1f lost=%.1f\n", group, cand, idx, used, rescued, lost );
}

void DevPrintRecords( void )
{
	if( !tf_bot_route_learn_server::Ensure())
		return;
	tf_bot_route_learn::Store &st = tf_bot_route_learn_server::Data();
	for( int k = 0; k < tf_bot_escort_routes::Groups(); k++ )
		for( int c = 0; c < tf_bot_escort_routes::RouteCount( k ); c++ )
		{
			int cells[tf_bot_route_learn::kMaxCells];
			const int nc = tf_bot_escort_routes::RouteCells( k, c, cells, tf_bot_route_learn::kMaxCells );
			const int idx = st.Find( tf_bot_escort_routes::GroupCell( k ), tf_bot_escort_routes::ZoneOf( k ), cells, nc );
			tf_bot_route_learn::Record r;
			if( idx >= 0 )
				r = st.At( idx ).rec;
			ALERT( at_console, "TFBOTFLANK route-record group=%d idx=%d rec=%d used=%.2f led=%.2f rescued=%.2f lost=%.2f deaths=%.2f value=%.2f\n", k, c, idx, r.used, r.led, r.rescued, r.lost, r.sfDeaths, tf_bot_route_learn::Value( r ));
		}
}

bool DevRoute( int slot, int &group, int &cand )
{
	if( !Rescuing() || slot <= 0 || slot >= 33 || g.role[slot] != Role::Attacker || g.attRoute[slot] < 0 )
		return false;
	group = g.rGroup[slot];
	cand = g.attRoute[slot];
	return true;
}

void DevForceRouteState( int state ) { g_devRouteForce = state; }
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
	if( Escorting())
		return false;		// P15ct.5: the escort plan walks its bots in HostageEscortStep, not by hops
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
