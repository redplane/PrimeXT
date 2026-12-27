/*
tf_bot_flank_run.cpp - Tactical Force P15cm.7: the Special Force flank / distract plan (server side; design H35, H36)
One team plan per round toward one objective: the hostage group the Special Force bots go for (hostage rescue) or the planted bomb (bomb defuse). A main route (the bots' usual
search) and a second route found with a cost on the links of the first; when the last 15 m of the two share no link the team splits: 1/3 to 1/2 of the bots flank by the second
route, the rest press the main route and hold at the last cover before the objective; everybody pushes in when a flanker is near the objective, a flanker is down, or the hold has
lasted long enough. With no second route the team goes in two waves (the second 4 s behind). The plan is made on the active navigation graph (waypoints when a valid .pwf exists, else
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
#include "nav/tf_nav_world.h"
#include "weapons/tf_speed.h"
#include "weapons.h"
#include <vector>
#include <stdio.h>
#include <string.h>

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_bot_early_fetch_cvar;
#endif

namespace tf_bot_flank_server
{
namespace
{
using tf_nav::Path;
using tf_nav::SearchResult;

constexpr float kPushWalkFactor = 1.4f;		// the bomb-clock push counts the straight walk of the nearest bot to the bomb x this (a real walk is longer than the straight line); the flank test (H47) counts the same walk for the hold spot
constexpr float kBaseLinkExtra = 150.0f;		// the per-link cost of the bots' usual search (BotBreakCost), kept so the main route is the one the bots walk anyway

// the link view of the second search: the usual per-link cost, and a main-route link costs kUsedLinkFactor x its length (H35: different routes come from the existing search with a cost on links already used)
class UsedCost : public tf_nav::ILinkCost
{
public:
	explicit UsedCost( const tf_nav::Graph &g ) : m_g( g ) {}
	void AddMain( const Path &p )
	{
		for( int i = 0; i + 1 < p.count; i++ )
		{
			const int a = p.nodes[i], b = p.nodes[i + 1];
			m_used.push_back( a < b ? a * 8192 + b : b * 8192 + a );
		}
	}
	bool Allowed( int from, int slot ) const override { ( void )from; ( void )slot; return true; }
	float ExtraCost( int from, int slot ) const override
	{
		const tf_nav::Link &l = m_g.At( from ).links[slot];
		const int a = from, b = l.to;
		const int key = a < b ? a * 8192 + b : b * 8192 + a;
		for( int k : m_used )
			if( k == key )
				return kBaseLinkExtra + ( tf_bot_flank::kUsedLinkFactor - 1.0f ) * l.distance;
		return kBaseLinkExtra;
	}
private:
	const tf_nav::Graph &m_g;
	std::vector<int> m_used;
};

struct State
{
	bool made = false;		// a plan decision was taken this round (a plan, or a skip that is not retried)
	bool active = false;		// the plan is held and has not ended
	int round = -1;
	int planId = 0;
	Objective obj = Objective::None;
	tf_bot_flank::PlanKind kind = tf_bot_flank::PlanKind::None;
	float planAt = 0.0f, holdStart = -1.0f;
	bool pushed = false;
	tf_bot_flank::PushWhy why = tf_bot_flank::PushWhy::None;
	Vector objPoint = Vector( 0, 0, 0 ), holdPoint = Vector( 0, 0, 0 );
	bool haveHold = false;
	Role role[33] = {};
	int flankersPlanned = 0;
	Vector hops[48];
	int hopN = 0;
	float nextAt = 0.0f;
	float waveAt = 0.0f;
	bool skipLogged = false;
	float liveAt = -1.0f;		// P15cm.7b (H46): the first live frame of a hostage round (the early fetch is counted from it)
	bool held = false;		// a Special Force bot saw a Rebel in a hostage room: the Rebels hold it, the early fetch is over
	bool earlyLogged = false, earlyEndLogged = false;
};
State g;
#ifdef TF_DEV_TESTS
struct Seg { Vector a, b; };
std::vector<Seg> g_mainLine, g_secLine;		// the two routes of the plan (tf_dev_bot_flank_draw)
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

// the living Special Force bots; skipLeaders: not the ones that already lead hostages out (P15cm.7b: a plan made after the early fetch is for the others)
int SfBots( CBasePlayer **out, int cap, bool skipLeaders = false )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < cap; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam != tf_teams::Team::SpecialForce || !FBitSet( pl->pev->flags, FL_FAKECLIENT ) || !tf_bot_manager::Find( i ))
			continue;
		if( skipLeaders && tf_bot_manager::Find( i )->HostageFollowers() > 0 )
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
	const int nb = SfBots( bots, 33, obj == Objective::Hostages );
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
	Path *mainP = new Path(), *secP = new Path();
	UsedCost plainCost( tf_nav_world::Graph());
	SearchResult r1 = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, nullptr, now, *mainP, &plainCost, team, false );
	if( r1 == SearchResult::Busy )
	{
		delete mainP;
		delete secP;
		return false;
	}
	if( r1 != SearchResult::Found || mainP->count < 2 )
	{
		delete mainP;
		delete secP;
		Skip( "no-main-route", obj );
		return true;
	}
	UsedCost usedCost( tf_nav_world::Graph());
	usedCost.AddMain( *mainP );
	const SearchResult r2 = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, nullptr, now, *secP, &usedCost, team, false );
	if( r2 == SearchResult::Busy )
	{
		delete mainP;
		delete secP;
		return false;
	}
	const float mainLen = RouteLength( *mainP ), secLen = r2 == SearchResult::Found ? RouteLength( *secP ) : 0.0f;
	tf_bot_flank::Link tm[tf_bot_flank::kMaxTail], ts[tf_bot_flank::kMaxTail];
	const int nm = Tail( *mainP, tm, tf_bot_flank::kMaxTail );
	const int ns = r2 == SearchResult::Found ? Tail( *secP, ts, tf_bot_flank::kMaxTail ) : 0;
	const bool distinct = tf_bot_flank::TailsDistinct( tm, nm, ts, ns );
	const bool flank = tf_bot_flank::IsFlank( r2 == SearchResult::Found, mainLen, secLen, distinct );
	if( obj == Objective::Bomb )
	{
		const float travel = ( flank ? secLen : mainLen ) / tf_speed::kBaseMaxSpeed;
		if( !tf_bot_flank::FlankFitsBomb( f.bombLeft, travel, tf_bomb_rules::kDefuseTime ))
		{
			delete mainP;
			delete secP;
			ALERT( at_console, "TFBOTFLANK skip objective=bomb why=bomb-time left=%.1f travel=%.1f\n", f.bombLeft, travel );
			g.made = true;
			g.active = false;
			return true;
		}
		// P15cm.7b (H47): a flank that cannot arrive in time is not made: everyone goes straight to the P15o defuse (the bomb-clock push would end it before the flankers got there)
		const float holdTravel = tf_bot_flank::kHoldBefore * kPushWalkFactor / tf_speed::kBaseMaxSpeed;
		if( flank && !tf_bot_flank::FlankArrivesInTime( f.bombLeft, secLen / tf_speed::kBaseMaxSpeed, holdTravel, tf_bomb_rules::kDefuseTime ))
		{
			delete mainP;
			delete secP;
			ALERT( at_console, "TFBOTFLANK skip objective=bomb why=flank-too-slow left=%.1f flank=%.1f hold=%.1f\n", f.bombLeft, secLen / tf_speed::kBaseMaxSpeed, holdTravel );
			g.made = true;
			g.active = false;
			return true;
		}
	}
#ifdef TF_DEV_TESTS
	g_mainLine.clear();
	g_secLine.clear();
	for( int i = 0; i + 1 < mainP->count; i++ )
		g_mainLine.push_back( { FloorOf( mainP->nodes[i] ) + Vector( 0, 0, 12 ), FloorOf( mainP->nodes[i + 1] ) + Vector( 0, 0, 12 ) } );
	for( int i = 0; r2 == SearchResult::Found && i + 1 < secP->count; i++ )
		g_secLine.push_back( { FloorOf( secP->nodes[i] ) + Vector( 0, 0, 20 ), FloorOf( secP->nodes[i + 1] ) + Vector( 0, 0, 20 ) } );
#endif
	const tf_bot_flank::Split sp = tf_bot_flank::DecideSplit( nb, flank, RANDOM_FLOAT( 0.0f, 1.0f ));
	g.made = true;
	g.active = sp.kind != tf_bot_flank::PlanKind::None;
	g.obj = obj;
	g.kind = sp.kind;
	g.planAt = now;
	g.planId++;
	g.pushed = false;
	g.why = tf_bot_flank::PushWhy::None;
	g.holdStart = -1.0f;
	g.objPoint = objPoint;
	g.haveHold = false;
	g.hopN = 0;
	memset( g.role, 0, sizeof( g.role ));
	g.flankersPlanned = sp.flankers;
	g.waveAt = now + tf_bot_flank::kWaveGap;
	ALERT( at_console, "TFBOTFLANK plan objective=%s kind=%s bots=%d flankers=%d main=%.0f second=%.0f distinct=%d\n", obj == Objective::Bomb ? "bomb" : "hostages", tf_bot_flank::PlanKindName( sp.kind ), nb, sp.flankers, mainLen, r2 == SearchResult::Found ? secLen : -1.0f, distinct ? 1 : 0 );
	if( sp.kind == tf_bot_flank::PlanKind::Flank )
	{
		// who flanks: the bots nearest the point where the two routes part, relative to the main route's (straight lines)
		int div = 0;
		while( div < mainP->count && div < secP->count && mainP->nodes[div] == secP->nodes[div] )
			div++;
		const int dm = div < mainP->count ? div : mainP->count - 1, ds = div < secP->count ? div : secP->count - 1;
		const Vector pm = FloorOf( mainP->nodes[dm] ), ps = FloorOf( secP->nodes[ds] );
		float toSecond[33], toMain[33];
		unsigned char isFlank[33];
		for( int i = 0; i < nb; i++ )
		{
			toSecond[i] = ( Feet( bots[i] ) - ps ).Length();
			toMain[i] = ( Feet( bots[i] ) - pm ).Length();
		}
		tf_bot_flank::AssignRoles( toSecond, toMain, nb, sp.flankers, isFlank );
		for( int i = 0; i < nb; i++ )
		{
			g.role[bots[i]->entindex()] = isFlank[i] ? Role::Flank : Role::Distract;
			ALERT( at_console, "TFBOTFLANK role slot=%d role=%s\n", bots[i]->entindex(), RoleName( g.role[bots[i]->entindex()] ));
		}
		std::vector<float> flat;
		Points( *secP, flat );
		int hopIdx[48];
		const int hn = tf_bot_flank::HopIndices( ( const float ( * )[3] )flat.data(), secP->count, hopIdx, 48 );
		for( int i = 0; i < hn; i++ )
			g.hops[g.hopN++] = FloorOf( secP->nodes[hopIdx[i]] );
		// the hold spot: on the main route, the last node 12 m or more from the objective, a camp node when one is near
		std::vector<float> mflat;
		std::vector<unsigned char> cover;
		Points( *mainP, mflat );
		cover.resize( mainP->count );
		for( int i = 0; i < mainP->count; i++ )
			cover[i] = ( tf_nav_world::Graph().At( mainP->nodes[i] ).flags & tf_nav::kNodeCamp ) ? 1 : 0;
		const int hi = tf_bot_flank::HoldIndex( ( const float ( * )[3] )mflat.data(), cover.data(), mainP->count );
		if( hi >= 0 )
		{
			g.holdPoint = FloorOf( mainP->nodes[hi] );
			g.haveHold = true;
		}
		ALERT( at_console, "TFBOTFLANK route hops=%d hold=%s hold-dist=%.0f\n", g.hopN, g.haveHold ? "yes" : "no", g.haveHold ? ( g.holdPoint - objPoint ).Length() : -1.0f );
	}
	else if( sp.kind == tf_bot_flank::PlanKind::Waves )
	{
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
	}
	delete mainP;
	delete secP;
	return true;
}

// P15cm.7b (H46): a Special Force bot sees a Rebel in a hostage room (within kRoomHeldRadius of a group of living hostages): the Rebels hold it
bool RoomHeldNow( void )
{
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	if( nb <= 0 )
		return false;
	tf_bot::HostageView v[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::Snapshot( v, tf_hostage_server::kMaxRecords, bots[0] );
	if( n <= 0 )
		return false;
	int groupOf[tf_hostage_server::kMaxRecords];
	float centres[tf_bot::kMaxHostageGroups][3];
	const int groups = tf_bot::GroupHostages( v, n, groupOf, centres, tf_bot::kMaxHostageGroups );
	for( int i = 0; i < nb; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( bots[i]->entindex());
		if( !b )
			continue;
		for( int k = 0; k < b->Pc().seenCount; k++ )
		{
			CBasePlayer *e = (CBasePlayer *)UTIL_PlayerByIndex( b->Pc().seen[k].ent );
			if( !e || !e->IsPlayer() || !e->IsAlive() || e->m_tfTeam != tf_teams::Team::Rebel )
				continue;
			const float at[3] = { e->pev->origin.x, e->pev->origin.y, e->pev->origin.z };
			if( tf_bot::RebelHoldsRoom( at, centres, groups ))
			{
				ALERT( at_console, "TFBOTFLANK early-fetch held by=%d rebel=%d\n", bots[i]->entindex(), e->entindex());
				return true;
			}
		}
	}
	return false;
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
	case Role::Flank: return "flank";
	case Role::Distract: return "distract";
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
	if( want == Objective::Hostages && EarlyFetchMode() > 0 )
	{
		// P15cm.7b (H46): the P15cm.7 planner is for the case where the Rebels already hold a room: no plan is made until a Special Force bot has seen a Rebel in a hostage room,
		// the early fetch (kEarlyFetchWindow, no start spread, a far enemy run past) lasts while that has not happened
		if( g.liveAt < 0.0f )
			g.liveAt = now;
		if( !g.held && !g.made && now - g.liveAt >= 1.0f )
			g.held = RoomHeldNow();
		if( !g.earlyLogged )
		{
			g.earlyLogged = true;
			ALERT( at_console, "TFBOTFLANK early-fetch start round=%d window=%.0f\n", f.round, tf_bot::kEarlyFetchWindow );
		}
		if( !g.earlyEndLogged && !tf_bot::EarlyFetchOpen( now - g.liveAt, g.held ))
		{
			g.earlyEndLogged = true;
			ALERT( at_console, "TFBOTFLANK early-fetch end why=%s age=%.1f\n", g.held ? "held" : "window", now - g.liveAt );
		}
		if( !g.held )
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
	// the push: the flankers alive, the nearest to the objective, a flanker fighting near it
	CBasePlayer *bots[33];
	const int nb = SfBots( bots, 33 );
	int alive = 0;
	float nearest = -1.0f;
	bool fighting = false;
	for( int i = 0; i < nb; i++ )
	{
		const int slot = bots[i]->entindex();
		if( g.role[slot] != Role::Flank )
			continue;
		alive++;
		const float d = ( Feet( bots[i] ) - g.objPoint ).Length();
		if( nearest < 0.0f || d < nearest )
			nearest = d;
		CTfBot *b = tf_bot_manager::Find( slot );
		if( b && b->Pc().seenCount > 0 && d < tf_bot_flank::kArriveDist * 2.0f )
			fighting = true;
	}
	const float holdAge = g.holdStart >= 0.0f ? now - g.holdStart : -1.0f;
	tf_bot_flank::PushWhy why = g.kind == tf_bot_flank::PlanKind::Flank ? tf_bot_flank::ShouldPush( holdAge, now - g.planAt, g.flankersPlanned, alive, nearest, fighting ) : tf_bot_flank::PushWhy::None;
	if( g.obj == Objective::Bomb && why == tf_bot_flank::PushWhy::None )
	{
		// the bomb clock: the defuse must still be possible once the nearest bot has walked to the bomb (the P15o rule plus the flank's margin)
		float nb2 = 1e30f;
		for( int i = 0; i < nb; i++ )
		{
			const float d = ( Feet( bots[i] ) - g.objPoint ).Length();
			if( d < nb2 )
				nb2 = d;
		}
		if( nb > 0 && !tf_bot_flank::FlankFitsBomb( f.bombLeft, nb2 * kPushWalkFactor / tf_speed::kBaseMaxSpeed, tf_bomb_rules::kDefuseTime ))
			why = tf_bot_flank::PushWhy::Timeout;
	}
	if( why != tf_bot_flank::PushWhy::None )
	{
		g.pushed = true;
		g.why = why;
		ALERT( at_console, "TFBOTFLANK push why=%s age=%.1f alive=%d nearest=%.0f\n", tf_bot_flank::PushWhyName( why ), now - g.planAt, alive, nearest );
	}
}

Role RoleOf( int slot )
{
	return g.active && slot > 0 && slot < 33 ? g.role[slot] : Role::None;
}

bool Active( void ) { return g.active; }
int EarlyFetchMode( void )
{
#ifdef TF_DEV_TESTS
	return (int)tf_dev_bot_early_fetch_cvar.value;
#else
	return 2;
#endif
}
bool EarlyFetchOpen( int round, float liveAge ) { return EarlyFetchMode() > 0 && tf_bot::EarlyFetchOpen( liveAge, g.round == round && g.held ); }
bool Pushed( void ) { return g.active && g.pushed; }
Objective ObjectiveKind( void ) { return g.active ? g.obj : Objective::None; }
tf_bot_flank::PlanKind Kind( void ) { return g.active ? g.kind : tf_bot_flank::PlanKind::None; }
int PlanId( void ) { return g.planId; }
bool ObjectivePoint( Vector &out ) { out = g.objPoint; return g.active; }
bool HoldPoint( Vector &out ) { out = g.holdPoint; return g.active && g.haveHold; }
int HopCount( void ) { return g.active ? g.hopN : 0; }
bool HopPoint( int hop, Vector &out )
{
	if( !g.active || hop < 0 || hop >= g.hopN )
		return false;
	out = g.hops[hop];
	return true;
}

void NoteHolding( int slot )
{
	( void )slot;
	if( g.active && g.holdStart < 0.0f )
	{
		g.holdStart = gpGlobals->time;
		ALERT( at_console, "TFBOTFLANK hold slot=%d (the 20 s of holding start)\n", slot );
	}
}

bool WaveReleased( float now ) { return !g.active || now >= g.waveAt; }
float PlanAge( float now ) { return g.active ? now - g.planAt : 0.0f; }

bool Controls( int slot, float now )
{
	switch( RoleOf( slot ))
	{
	case Role::Flank: return true;			// a flanker walks the second route to its end, also after the push (the bot clears itself at the last hop)
	case Role::Distract: return !g.pushed;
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

// tf_dev_bot_flank_draw 1: the main route (blue) and the second route (orange) of the plan as beams to the host, 48 per 0.2 s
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
	for( const Seg &s : g_mainLine ) { all.push_back( s ); col.push_back( 0 ); }
	for( const Seg &s : g_secLine ) { all.push_back( s ); col.push_back( 1 ); }
	if( all.empty())
		return;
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
			WRITE_BYTE( c ? 255 : 60 ); WRITE_BYTE( c ? 150 : 140 ); WRITE_BYTE( c ? 0 : 255 );
			WRITE_BYTE( 255 ); WRITE_BYTE( 10 );
		MESSAGE_END();
	}
}

int DevFlankersAlive( void )
{
	int n = 0;
	for( int i = 1; i < 33; i++ )
		if( g.role[i] == Role::Flank )
		{
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( pl && pl->IsAlive())
				n++;
		}
	return n;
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
		m_flankHop = 0;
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
	if( role == Role::Distract )
	{
		Vector hold;
		if( !HoldPoint( hold ))
			return false;
		const float flat = ( hold - feet ).Length2D();
		if( flat < 96.0f && fabsf( hold.z - feet.z ) < 80.0f )
		{
			NoteHolding( m_index );
			Vector obj;
			if( ObjectivePoint( obj ))
				Look( pl, obj + Vector( 0, 0, 40.0f ), dt, 1.0f );		// facing the objective (an enemy in view still wins: the fight task is above the walk)
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return true;
		}
		WalkTo( pl, hold, dt, false, false );
		return true;
	}
	if( role != Role::Flank )
		return false;
	Vector hop;
	while( HopPoint( m_flankHop, hop ))
	{
		if(( hop - feet ).Length2D() < 96.0f && fabsf( hop.z - feet.z ) < 80.0f )
		{
			m_flankHop++;
			m_flankHopAt = now;
			m_follower.Clear();
			continue;
		}
		break;
	}
	if( !HopPoint( m_flankHop, hop ))
		return false;		// the end of the second route: the usual task (the hostage, the defuse) goes on
	if( now - m_flankHopAt > 25.0f )
	{
		ALERT( at_console, "TFBOTFLANK hop-skip slot=%d hop=%d (no progress for 25 s)\n", m_index, m_flankHop );
		m_flankHop++;
		m_flankHopAt = now;
		m_follower.Clear();
		return true;
	}
	if( now >= m_flankLogAt )
	{
		m_flankLogAt = now + 5.0f;
		ALERT( at_console, "TFBOTFLANK walk slot=%d hop=%d/%d dist=%.0f dz=%.0f follower=%d pos=(%.0f %.0f %.0f)\n", m_index, m_flankHop, HopCount(), ( hop - feet ).Length2D(), hop.z - feet.z, m_follower.Active() ? 1 : 0, feet.x, feet.y, feet.z );
	}
	WalkTo( pl, hop, dt, false, false );
	return true;
}
