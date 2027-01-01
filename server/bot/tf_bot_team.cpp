/*
tf_bot_team.cpp - Tactical Force P15o phase C: the team board (see tf_bot_team.h)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/navigate.cpp (FindGoal DE branch, ChooseBombWaypoint, IsGoalVisited) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot
Development Team. MIT notice: see licenses/NOTICE.txt.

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
#include "entities/tf_planted_c4.h"
#include "tf_bomb.h"
#include "tf_bomb_vis.h"
#include "tf_bomb_drop.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_goals.h"
#include "bot/tf_bot_split.h"
#include "bot/tf_bot_mission.h"
#include "bot/tf_bot_hostage.h"
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_route_ambush.h"
#include "bot/tf_bot_route_ambush_server.h"
#include "bot/tf_bot_chat_server.h"
#include "tf_hostage_server.h"
#include "tf_ghost_server.h"
#include "bot/tf_bot_dropped_bomb.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_speed.h"

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_bot_attack_even_cvar;	// tf_bot_split_test.cpp
extern cvar_t tf_dev_rebel_old_cvar;		// tf_bot_hostage_test.cpp: the pre-P15cq.9 Rebel behaviour (the before of the evidence)
extern cvar_t tf_dev_rebel_split_cvar;		// tf_bot_hostage_test.cpp: P15cx.3: 1 = the P15cv.5 holders and hunters instead of the route ambush
#endif

namespace
{
struct Board
{
	int round = -1;
	int planSite = -1, planBy = 0, carrier = 0, fetcher = 0, lastFetcher = 0;
	bool bombKnown = false;
	bool rotated[tf_bot::kMaxSites] = {};
	bool replanned = false, recorded = false;
	float liveAt = -1.0f;
	int firstDefuser = 0;
	int defend[33];
	bool defuser[33];
	float travel[33];
	int camp[33];
	float next = 0.0f;
	// P15bb.4
	bool sfDecided = false, rebelDecided = false, presenceDone = false;
	int alloc[tf_bot::kMaxSites] = {}, dealtCnt[tf_bot::kMaxSites] = {};
	int attack[33];			// Rebel: the second site of the split group, -1 = the plan site
	int guardZone[33];		// VIP round Rebel: the zone he guards, -1 hunts
	int hostageGroup[33];		// P15cm.6: hostage round Rebel: the hostage group he holds, -1 hunts
	int huntLeader[33];		// P15cq.9: a Rebel hunter: the Special Force leader he chases, 0 guards
	int holdZone[33];		// P15ct.4 (H87): a Rebel holder: the rescue zone he holds, -1 none
	bool hunter[33];		// P15ct.4: a Rebel hunter (ambush on an escort route, then the chase)
	int huntGroup[33], huntRoute[33];	// P15ct.4: the hostage group and the escort route (0 based) of a hunter's ambush
	float huntSince[33], huntCool[33];
	float pendRescues[tf_bot::kMaxSites] = {};	// P15cm.6: the round's rescues per hostage group, added at the round end after the decay
	int plantedSite = -1;
	float pendDeaths[2][tf_bot::kMaxSites] = {};	// the round's deaths per team and target, added at the round end after the decay
	// P15cf.1: the dropped C4
	int dropSeq = 0;			// the drop the fields below belong to (tf_bomb_drop's seq)
	float fetchBest = -1.0f;		// the shortest distance the fetcher had to the bomb so far (-1 none)
	float fetchBestAt = 0.0f;		// when it last shrank by kFetchProgressU (or the fetcher walked kFetchMovedU)
	Vector fetchPos = Vector( 0, 0, 0 );	// where the fetcher stood at that time
	int fetchSource = -1;			// 0 path, 1 straight, 2 kept: the last logged one
	int guardOf[2] = { 0, 0 };		// the Special Force bots guarding the bomb (entity indexes), sticky
	bool guard[33] = {};
	// P15cx.3: the route ambush and the zone alarm of a Default hostage round
	bool ambushMode = false;
	bool ambusher[33];
	Vector ambushPos[33], ambushLook[33];
	int ambushRoute[33];
	int answerZone[33];			// the alarm zone (a rep zone) the ambusher answers, -1 none
	float alarmAt[tf_bot_escort_routes::kMaxZones];		// when the zone's last alarm was raised (-1e9 none)
	float escortNearAt[tf_bot_escort_routes::kMaxZones];	// when a Rebel bot last saw a leader within 30 m of the zone
	bool alarmOn[tf_bot_escort_routes::kMaxZones];
	int alarmCount = 0, answerCount = 0;
	float ambushWaitFrom = -1.0f;
	// P15cx.4: a Ghost match on a hostage map: every ghost bot ambushes an escort route (H142); the near-hostage counters of the round (H157)
	bool ghostMatch = false;
	bool ghostFree[33];			// a ghost bot with no route spot: it takes the no-mission spots (15 m from every hostage start) and never hunts
	float ghostLiveAt = -1.0f;
	bool at30Done = false;
	float minStart[33];			// the closest each ghost bot came to a hostage start position since Live
	int gNear = 0, gWent = 0, gSwings = 0, gKilled = 0, gHeldThrow = 0, gHeldFlee = 0;
};
Board g;
tf_bot::TargetExperience g_exp;
bool g_expOn = false;
// P15cm.6: the hostage groups of this round (the hostages' round-start positions): the centres, and which group each hostage entity belongs to
float g_hostageCentre[tf_bot::kMaxSites][3];
int g_hostageGroups = 0;
struct HostageOf { int ent, group; } g_hostageOf[tf_hostage_server::kMaxRecords];
int g_nHostageOf = 0;
float g_entrance[tf_bot::kMaxSites][tf_bot::kMaxEntrances][3];	// P15cq.9 (D9.2): where the Special Force routes enter a hostage group's 15 m area
int g_entranceCount[tf_bot::kMaxSites] = {};
// P15cq.10: the entrances of the hostage group the Special Force plan goes for come from the plan's real routes (set once per round, kept until the next one)
bool g_routeEntrances = false;
float g_routeObjective[3] = {};
float g_routeEntrance[tf_bot::kMaxEntrances][3];
int g_routeEntranceCount = 0;
char g_skipWhy[16] = "";
int g_recent[2] = { -1, -1 };		// the last two sites a bomb was planted at (this map), newest first

void ResetBoard( int round )
{
	g = Board();
	g.round = round;
	for( int i = 0; i < 33; i++ )
	{
		g.defend[i] = -2;		// not dealt yet
		g.defuser[i] = false;
		g.travel[i] = 0.0f;
		g.camp[i] = -1;
		g.attack[i] = -1;
		g.guardZone[i] = -1;
		g.hostageGroup[i] = -1;
		g.huntLeader[i] = 0;
		g.holdZone[i] = -1;
		g.hunter[i] = false;
		g.huntGroup[i] = g.huntRoute[i] = -1;
		g.huntSince[i] = g.huntCool[i] = 0.0f;
		g.ambusher[i] = false;
		g.ambushPos[i] = g.ambushLook[i] = Vector( 0, 0, 0 );
		g.ambushRoute[i] = -1;
		g.answerZone[i] = -1;
		g.ghostFree[i] = false;
		g.minStart[i] = 1e30f;
	}
	for( int z = 0; z < tf_bot_escort_routes::kMaxZones; z++ )
	{
		g.alarmAt[z] = -1e9f;
		g.escortNearAt[z] = -1e9f;
		g.alarmOn[z] = false;
	}
	tf_bot_route_ambush_server::Reset( round );
	g_hostageGroups = 0;
	g_nHostageOf = 0;
	g_routeEntrances = false;
	for( int k = 0; k < tf_bot::kMaxSites; k++ )
		g_entranceCount[k] = 0;
}

const char *TargetName( int t )
{
	static const char *const z[] = { "Z0", "Z1", "Z2", "Z3" };
	static const char *const hg[] = { "H0", "H1", "H2", "H3" };
	if( g_exp.kind == tf_bot::TargetKind::Hostages )
		return t >= 0 && t < 4 ? hg[t] : "?";
	if( g_exp.kind == tf_bot::TargetKind::Site )
		return tf_bot_map::SiteName( t );
	return t >= 0 && t < 4 ? z[t] : "?";
}

// (re)start the experience of the map when the number or the kind of targets is first known
void EnsureExp( int targets, tf_bot::TargetKind kind )
{
	if( g_expOn && g_exp.targets == targets && g_exp.kind == kind )
		return;
	tf_bot::ResetExperience( g_exp, targets, kind );
	g_expOn = true;
	ALERT( at_console, "TFBOT exp-init map=%s kind=%s targets=%d\n", STRING( gpGlobals->mapname ), kind == tf_bot::TargetKind::Site ? "site" : ( kind == tf_bot::TargetKind::Hostages ? "hostages" : "zone" ), targets );
}

void LogSkipped( const char *why )
{
	if( !strcmp( g_skipWhy, why ))
		return;
	snprintf( g_skipWhy, sizeof( g_skipWhy ), "%s", why );
	ALERT( at_console, "TFBOT split skipped why=%s map=%s\n", why, STRING( gpGlobals->mapname ));
}

// "A:loss=1.8,d=2.0,pl=1.0,df=0.0,ex=1.0;B:..." for the log
void ExpText( int team, char *out, int max )
{
	int len = 0;
	out[0] = 0;
	for( int t = 0; t < g_exp.targets && len < max - 80; t++ )
	{
		const tf_bot::TeamExp &r = g_exp.team[0][t], &sf = g_exp.team[1][t];
		if( g_exp.kind == tf_bot::TargetKind::Hostages )
			len += snprintf( out + len, max - len, "%s%s:loss=%.1f,d=%.1f,resc=%.1f", t ? ";" : "", TargetName( t ), tf_bot::LossScore( g_exp, team, t ), g_exp.team[team][t].deaths, sf.rescues );
		else if( g_exp.kind == tf_bot::TargetKind::Zone )
			len += snprintf( out + len, max - len, "%s%s:loss=%.1f,d=%.1f,esc=%.1f,vk=%.1f", t ? ";" : "", TargetName( t ), tf_bot::LossScore( g_exp, team, t ), g_exp.team[team][t].deaths, sf.escapes, r.vipKills );
		else
			len += snprintf( out + len, max - len, "%s%s:loss=%.1f,d=%.1f,pl=%.1f,df=%.1f,ex=%.1f,np=%.1f,pr=%.2f", t ? ";" : "", TargetName( t ), tf_bot::LossScore( g_exp, team, t ),
				g_exp.team[team][t].deaths, r.plants, sf.defuses, r.explosions, r.attackedNoPlant, sf.presence );
	}
}

void AllocText( const int *count, int n, char *out, int max )
{
	int len = 0;
	out[0] = 0;
	for( int t = 0; t < n && len < max - 12; t++ )
		len += snprintf( out + len, max - len, "%s%s:%d", t ? "," : "", TargetName( t ), count[t] );
}

// path distance from a point to a node (-1: no path); one search per call
float PathDist( const Vector &from, int toNode )
{
	if( toNode < 0 )
		return -1.0f;
	const int a = tf_nav_world::NearestReachableNode( from, tf_bot_nav::kMask, nullptr );
	if( a < 0 )
		return -1.0f;
	tf_nav::Path *p = new tf_nav::Path();
	const tf_nav::SearchResult r = tf_nav_world::FindPath( a, toNode, tf_bot_nav::kMask, nullptr, gpGlobals->time, *p );
	const float d = ( r == tf_nav::SearchResult::Found ) ? p->cost : -1.0f;
	delete p;
	return d;
}

// P15cf.1: as PathDist, and `busy` is true when the per-frame search budget was spent (the answer is then -1 but not "no path")
float PathDistEx( const Vector &from, int toNode, bool &busy )
{
	busy = false;
	if( toNode < 0 )
		return -1.0f;
	const int a = tf_nav_world::NearestReachableNode( from, tf_bot_nav::kMask, nullptr );
	if( a < 0 )
		return -1.0f;
	tf_nav::Path *p = new tf_nav::Path();
	const tf_nav::SearchResult r = tf_nav_world::FindPath( a, toNode, tf_bot_nav::kMask, nullptr, gpGlobals->time, *p );
	busy = r == tf_nav::SearchResult::Busy;
	const float d = ( r == tf_nav::SearchResult::Found ) ? p->cost : -1.0f;
	delete p;
	return d;
}

// P15cf.1: the graph node a bot walks to for a dropped C4 (tf_bot_nav::NodeNearPoint): -1 = off the graph (the fetch is unreachable)
constexpr float kBombNodeSlackU = 300.0f;
int BombNode( const Vector &at )
{
	return tf_bot_nav::NodeNearPoint( at, kBombNodeSlackU, nullptr );
}

CBasePlayer *BotPlayer( int i, tf_teams::Team team )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
	if( !p || !p->IsPlayer() || !p->IsAlive() || !tf_bot_manager::Find( i ) || p->m_tfTeam != team )
		return nullptr;
	return p;
}
}

int tf_bot_team::PlanSite( void ) { return g.planSite; }
int tf_bot_team::CarrierIndex( void ) { return g.carrier; }
bool tf_bot_team::CarrierIsBot( void ) { return g.carrier > 0 && tf_bot_manager::Find( g.carrier ) != nullptr; }
int tf_bot_team::Fetcher( void ) { return g.fetcher; }
bool tf_bot_team::IsDefuser( int idx ) { return idx > 0 && idx < 33 && g.defuser[idx]; }
float tf_bot_team::TravelToBomb( int idx ) { return idx > 0 && idx < 33 ? g.travel[idx] : 0.0f; }
int tf_bot_team::DefendSite( int idx ) { return idx > 0 && idx < 33 && g.defend[idx] != -2 ? g.defend[idx] : -1; }
int tf_bot_team::GuardZone( int idx ) { return idx > 0 && idx < 33 ? g.guardZone[idx] : -1; }
int tf_bot_team::HostageGuardGroup( int idx ) { return idx > 0 && idx < 33 ? g.hostageGroup[idx] : -1; }
int tf_bot_team::HostageGroupCount( void ) { return g_hostageGroups; }
int tf_bot_team::HostageHunt( int idx ) { return idx > 0 && idx < 33 ? g.huntLeader[idx] : 0; }
int tf_bot_team::HostageHoldZone( int idx ) { return idx > 0 && idx < 33 ? ( g.answerZone[idx] >= 0 ? g.answerZone[idx] : g.holdZone[idx] ) : -1; }		// P15cx.3: an ambusher that answers an alarm holds that zone
bool tf_bot_team::HostageAmbusher( int idx ) { return idx > 0 && idx < 33 && g.ambusher[idx]; }
bool tf_bot_team::HostageAmbushSpot( int idx, Vector &pos, Vector &look, int &route )
{
	if( !HostageAmbusher( idx ))
		return false;
	pos = g.ambushPos[idx];
	look = g.ambushLook[idx];
	route = g.ambushRoute[idx];
	return true;
}
bool tf_bot_team::HostageAmbushMode( void ) { return g.ambushMode; }
bool tf_bot_team::HostageGhostMatch( void ) { return g.ghostMatch; }
bool tf_bot_team::HostageGhostFree( int idx ) { return idx > 0 && idx < 33 && g.ghostFree[idx]; }
void tf_bot_team::GhostNote( int what )
{
	switch( what )
	{
	case 0: g.gNear++; break;
	case 1: g.gWent++; break;
	case 2: g.gSwings++; break;
	case 3: g.gKilled++; break;
	case 4: g.gHeldThrow++; break;
	case 5: g.gHeldFlee++; break;
	}
}
int tf_bot_team::HostageAnswerZone( int idx ) { return idx > 0 && idx < 33 ? g.answerZone[idx] : -1; }
#ifdef TF_DEV_TESTS
void tf_bot_team::DevSetAmbushSpot( int idx, const Vector &pos, const Vector &look )
{
	if( idx > 0 && idx < 33 )
	{
		g.ambushPos[idx] = pos;
		g.ambushLook[idx] = look;
	}
}
#endif
int tf_bot_team::HostageAlarmCount( void ) { return g.alarmCount; }
int tf_bot_team::HostageAnswerCount( void ) { return g.answerCount; }
int tf_bot_team::HostageAnswering( void )
{
	int n = 0;
	for( int i = 1; i < 33; i++ )
		if( g.answerZone[i] >= 0 )
			n++;
	return n;
}
bool tf_bot_team::HostageSplitDone( void ) { return g.rebelDecided; }
bool tf_bot_team::HostageHunter( int idx ) { return idx > 0 && idx < 33 && g.hunter[idx]; }
int tf_bot_team::HostageHuntGroup( int idx ) { return idx > 0 && idx < 33 ? g.huntGroup[idx] : -1; }
int tf_bot_team::EntranceCount( int group ) { return group >= 0 && group < tf_bot::kMaxSites ? g_entranceCount[group] : 0; }
namespace
{
void ApplyRouteEntrances( void )
{
	if( !g_routeEntrances )
		return;
	int best = -1;
	float bd = 5.0f * tf_bot::kHostageUnitsPerMeter;
	for( int k = 0; k < g_hostageGroups && k < tf_bot::kMaxSites; k++ )
	{
		const float dx = g_hostageCentre[k][0] - g_routeObjective[0], dy = g_hostageCentre[k][1] - g_routeObjective[1], dz = g_hostageCentre[k][2] - g_routeObjective[2];
		const float d = sqrtf( dx * dx + dy * dy + dz * dz );
		if( d < bd )
		{
			bd = d;
			best = k;
		}
	}
	if( best < 0 )
		return;
	g_entranceCount[best] = 0;
	for( int i = 0; i < g_routeEntranceCount; i++ )
		g_entranceCount[best] = tf_bot::AddEntrance( g_entrance[best], g_entranceCount[best], tf_bot::kMaxEntrances, g_routeEntrance[i], tf_bot::kEntranceMerge );
	ALERT( at_console, "TFBOTH entrances group=%d count=%d sfRoutes=%d source=plan\n", best, g_entranceCount[best], g_routeEntranceCount );
}
}

void tf_bot_team::SetRouteEntrances( const Vector &objective, const float ( *entrances )[3], int n )
{
	g_routeObjective[0] = objective.x;
	g_routeObjective[1] = objective.y;
	g_routeObjective[2] = objective.z;
	g_routeEntranceCount = n > tf_bot::kMaxEntrances ? tf_bot::kMaxEntrances : n;
	for( int i = 0; i < g_routeEntranceCount; i++ )
		for( int a = 0; a < 3; a++ )
			g_routeEntrance[i][a] = entrances[i][a];
	g_routeEntrances = g_routeEntranceCount > 0;
	ApplyRouteEntrances();
}

bool tf_bot_team::Entrance( int group, int k, Vector &out )
{
	if( k < 0 || k >= EntranceCount( group ))
		return false;
	out = Vector( g_entrance[group][k][0], g_entrance[group][k][1], g_entrance[group][k][2] );
	return true;
}
bool tf_bot_team::HostageGroupCentre( int group, Vector &out )
{
	if( group < 0 || group >= g_hostageGroups )
		return false;
	out = Vector( g_hostageCentre[group][0], g_hostageCentre[group][1], g_hostageCentre[group][2] );
	return true;
}
void tf_bot_team::OnHostageRescued( int hostageEntIndex )
{
	for( int i = 0; i < g_nHostageOf; i++ )
		if( g_hostageOf[i].ent == hostageEntIndex )
		{
			if( g_hostageOf[i].group >= 0 && g_hostageOf[i].group < tf_bot::kMaxSites )
				g.pendRescues[g_hostageOf[i].group] += 1.0f;
			return;
		}
}
const tf_bot::TargetExperience &tf_bot_team::Experience( void ) { return g_exp; }
int tf_bot_team::PlanSiteFor( int idx, bool carriesC4 )
{
	if( idx > 0 && idx < 33 && g.attack[idx] >= 0 && !carriesC4 && idx != g.carrier && idx != g.fetcher && !g.bombKnown )
		return g.attack[idx];
	return g.planSite;
}
bool tf_bot_team::BombKnown( void ) { return g.bombKnown; }
bool tf_bot_team::IsDropGuard( int idx ) { return idx > 0 && idx < 33 && g.guard[idx]; }
bool tf_bot_team::DropGivenUp( void ) { return tf_bomb_drop::Current().active && tf_bomb_drop::Current().gaveUp; }

bool tf_bot_team::CampUsed( int node, int byIdx )
{
	for( int i = 1; i < 33; i++ )
		if( i != byIdx && g.camp[i] == node )
			return true;
	return false;
}

bool tf_bot_team::CampNear( const Vector &floor, int byIdx, float radius )
{
	for( int i = 1; i < 33; i++ )
	{
		if( i == byIdx || g.camp[i] < 0 )
			continue;
		const Vector c = tf_bot_map::Floor( g.camp[i] );
		const float dx = c.x - floor.x, dy = c.y - floor.y;
		if( sqrtf( dx * dx + dy * dy ) < radius )
			return true;
	}
	return false;
}

void tf_bot_team::OnNavReady( void )
{
	g_skipWhy[0] = 0;		// the "skipped" latch; an undecided round decides on the next Update (the plans return early without deciding while no site or zone exists)
	g.next = 0.0f;
}

void tf_bot_team::Reset( void )
{
	g_recent[0] = g_recent[1] = -1;
	g = Board();
	for( int i = 0; i < 33; i++ )
		g.attack[i] = g.guardZone[i] = g.hostageGroup[i] = g.holdZone[i] = g.huntGroup[i] = g.huntRoute[i] = -1;
	tf_bot_escort_routes::Reset( -2 );
	g_hostageGroups = 0;
	g_nHostageOf = 0;
	g_expOn = false;
	g_skipWhy[0] = 0;
	memset( &g_exp, 0, sizeof( g_exp ));
}

// living players of a team within 1024 u of each site's centre (humans included): what the Rebel plan weighs and the Special Force defence is dealt from
void CountNear( tf_teams::Team team, int sites, int *out )
{
	for( int s = 0; s < sites; s++ )
		out[s] = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != team )
			continue;
		for( int s = 0; s < sites; s++ )
			if(( p->pev->origin - tf_bot_map::Centre( s )).Length() < 1024.0f )
				out[s]++;
	}
}

void tf_bot_team::ClaimCamp( int node, int idx )
{
	if( idx > 0 && idx < 33 )
		g.camp[idx] = node;
}

namespace
{
// P15bb.4 D5: the VIP round: half of the Rebel bots guard the escape zones (stack or split by experience), the rest hunt the VIP as before
void VipUpdate( const tf_bot::MissionFacts &f )
{
	if( f.round != g.round )
		ResetBoard( f.round );
	if( f.phase != tf_bot::Phase::Live || g.rebelDecided || gpGlobals->time < g.next )
		return;
	g.next = gpGlobals->time + 0.5f;
	const int zones = tf_bot_map::VipZoneCount();
	if( zones < 2 )
	{
		LogSkipped( tf_bot_nav::Available() ? "one-target" : "no-waypoints" );
		return;
	}
	EnsureExp( zones, tf_bot::TargetKind::Zone );
	CBasePlayer *rebels[33];
	int nr = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = BotPlayer( i, tf_teams::Team::Rebel ))
			rebels[nr++] = p;
	if( nr == 0 )
		return;
	bool reach[tf_bot::kMaxSites] = {};
	for( int z = 0; z < zones; z++ )
	{
		const Vector c = tf_bot_map::VipZoneCentreOf( z );
		reach[z] = PathDist( rebels[0]->pev->origin, tf_nav_world::NearestReachableNode( c, tf_bot_nav::kMask, nullptr )) >= 0.0f;
	}
	const int guards = tf_bot::ZoneGuardCount( nr, zones );
	tf_bot::DefenceIn in = { &g_exp, 0, zones, reach, guards };
	const tf_bot::DefenceOut out = tf_bot::DecideDefence( in );
	g.rebelDecided = true;
	int left[tf_bot::kMaxSites];
	memcpy( left, out.count, sizeof( left ));
	int given = 0;
	for( int i = 0; i < nr && given < guards; i++ )
		for( int z = 0; z < zones; z++ )
			if( left[z] > 0 )
			{
				left[z]--;
				g.guardZone[rebels[i]->entindex()] = z;
				given++;
				break;
			}
	char al[96], ex[400];
	AllocText( out.count, zones, al, sizeof( al ));
	ExpText( 0, ex, sizeof( ex ));
	ALERT( at_console, "TFBOT split map=%s round=%d team=rebel kind=zone mode=%s alloc=%s hunters=%d exp=%s rounds=%d\n", STRING( gpGlobals->mapname ), f.round,
		tf_bot::SplitModeName( out.mode ), al, nr - given, ex, g_exp.rounds );
}
}

namespace
{
// P15cm.6 (H37), P15cq.9 (H64, H65): a hostage round: every Rebel bot guards a hostage group (dealt over the groups by their living hostages and over the entrances of each group); when a
// hostage is being rescued (led by Special Force) some guards split off as hunters. A ghost Rebel (a Ghost match) keeps his own brain.
void ComputeEntrances( int groups, const float ( *centres )[3] )
{
	for( int k = 0; k < tf_bot::kMaxSites; k++ )
		g_entranceCount[k] = 0;
	if( !tf_bot_nav::Available())
		return;
	Vector spawns[3];
	int ns = 0;
	for( int i = 1; i <= gpGlobals->maxClients && ns < 3; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		bool apart = true;
		for( int j = 0; j < ns; j++ )
			if(( spawns[j] - p->pev->origin ).Length() < 10.0f * tf_bot::kHostageUnitsPerMeter )
				apart = false;
		if( apart )
			spawns[ns++] = p->pev->origin;
	}
	for( int k = 0; k < groups && k < tf_bot::kMaxSites; k++ )
	{
		const Vector c( centres[k][0], centres[k][1], centres[k][2] );
		const int to = tf_bot_nav::NodeNearPoint( c, 300.0f, nullptr );
		for( int s = 0; s < ns && to >= 0; s++ )
		{
			const int from = tf_nav_world::NearestReachableNode( spawns[s], tf_bot_nav::kMask, nullptr );
			if( from < 0 )
				continue;
			tf_nav::Path *path = new tf_nav::Path();
			const tf_nav::SearchResult r = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, nullptr, gpGlobals->time, *path, nullptr, (int)tf_teams::Team::SpecialForce, false );
			if( r == tf_nav::SearchResult::Found && path->count > 0 )
			{
				static float pts[tf_nav::kMaxNodes][3];
				const int n = path->count < tf_nav::kMaxNodes ? path->count : tf_nav::kMaxNodes;
				for( int i = 0; i < n; i++ )
				{
					const Vector f = tf_bot_map::Floor( path->nodes[i] );
					pts[i][0] = f.x;
					pts[i][1] = f.y;
					pts[i][2] = f.z;
				}
				float e[3];
				if( tf_bot::EntranceOfRoute( pts, n, tf_bot::kEntranceAhead, e ))
					g_entranceCount[k] = tf_bot::AddEntrance( g_entrance[k], g_entranceCount[k], tf_bot::kMaxEntrances, e, tf_bot::kEntranceMerge );
			}
			delete path;
		}
		ALERT( at_console, "TFBOTH entrances group=%d count=%d sfRoutes=%d\n", k, g_entranceCount[k], ns );
	}
	ApplyRouteEntrances();
}

int GroupOfEnt( int ent )
{
	for( int i = 0; i < g_nHostageOf; i++ )
		if( g_hostageOf[i].ent == ent )
			return g_hostageOf[i].group;
	return -1;
}

// ---- P15ct.4 (H87, H88): the Rebel bots of a hostage round hold the rescue zones or hunt the escort ----
bool HasHostageRole( int idx ) { return g.holdZone[idx] >= 0 || g.hunter[idx] || g.ambusher[idx]; }

// the split, once per round when the escort routes are decided: ceil( n / 2 ) hold the rescue zones (at least one per zone while bots last, the zones with more routes first), the others hunt
void HostageSplit( CBasePlayer **rebels, int nr, const tf_bot::HostageView *views, int nh )
{
	const int groups = tf_bot_escort_routes::Groups();
	g_hostageGroups = groups < tf_bot::kMaxSites ? groups : tf_bot::kMaxSites;
	int perGroup[tf_bot::kMaxSites] = {};
	for( int k = 0; k < g_hostageGroups; k++ )
		tf_bot_escort_routes::GroupCentre( k, g_hostageCentre[k] );
	g_nHostageOf = nh;
	for( int i = 0; i < nh; i++ )
	{
		int grp = tf_bot_escort_routes::GroupOf( views[i].ent );
		if( grp < 0 || grp >= tf_bot::kMaxSites )
			grp = 0;
		g_hostageOf[i] = { views[i].ent, grp };
		perGroup[grp]++;
	}
	EnsureExp( g_hostageGroups, tf_bot::TargetKind::Hostages );
	g.rebelDecided = true;
	// the places to hold: zone clusters (zones within 15 m of each other are one place), each by its representative zone
	const int nzAll = tf_hostage_server::ZoneCount() < tf_bot_escort_routes::kMaxZones ? tf_hostage_server::ZoneCount() : tf_bot_escort_routes::kMaxZones;
	int repOf[tf_bot_escort_routes::kMaxZones], zones = 0;
	for( int z = 0; z < nzAll; z++ )
		if( tf_bot_escort_routes::ZoneRep( z ) == z )
			repOf[zones++] = z;
	const int holders = zones > 0 ? tf_bot::ZoneHolderCount( nr, zones ) : 0;
	int routesPerZone[tf_bot_escort_routes::kMaxZones] = {}, count[tf_bot_escort_routes::kMaxZones] = {};
	for( int k = 0; k < zones; k++ )
		routesPerZone[k] = tf_bot_escort_routes::ClusterRoutes( repOf[k] );
	tf_bot::DealZones( routesPerZone, zones, holders, count );
	bool taken[33] = {};
	// each zone's holders: the bots nearest to it, the pairs (bot, zone with a free slot) taken by the shortest distance first
	int given = 0;
	for( int round = 0; round < holders; round++ )
	{
		int bi = -1, bz = -1;
		float bd = 1e30f;
		for( int i = 0; i < nr; i++ )
		{
			if( taken[i] )
				continue;
			for( int z = 0; z < zones; z++ )
			{
				if( count[z] <= 0 )
					continue;
				Vector zp;
				if( !tf_hostage_server::ZonePoint( repOf[z], zp ))
					continue;
				const float d = ( rebels[i]->pev->origin - zp ).Length();
				if( d < bd )
				{
					bd = d;
					bi = i;
					bz = z;
				}
			}
		}
		if( bi < 0 )
			break;
		taken[bi] = true;
		count[bz]--;
		g.holdZone[rebels[bi]->entindex()] = repOf[bz];
		given++;
	}
	// the hunters (P15cv.5, H127): dealt over the hostage groups (every group one first, then the group with the most hostages per hunter); each goes for its group first
	int hunters = 0;
	for( int i = 0; i < nr; i++ )
		if( !taken[i] )
			hunters++;
	int perHunt[tf_bot::kMaxSites] = {};
	tf_bot::DealGuards( perGroup, g_hostageGroups, hunters, perHunt );
	int perHuntStart[tf_bot::kMaxSites];
	memcpy( perHuntStart, perHunt, sizeof( perHuntStart ));
	int ghostsIn = 0;
	for( int round = 0; round < hunters; round++ )
	{
		int bi = -1, bk = -1;
		float bd = 1e30f;
		for( int i = 0; i < nr; i++ )
		{
			if( taken[i] )
				continue;
			for( int k = 0; k < g_hostageGroups; k++ )
			{
				if( perHunt[k] <= 0 )
					continue;
				const float d = ( rebels[i]->pev->origin - Vector( g_hostageCentre[k][0], g_hostageCentre[k][1], g_hostageCentre[k][2] )).Length();
				if( d < bd )
				{
					bd = d;
					bi = i;
					bk = k;
				}
			}
		}
		if( bi < 0 )
			break;
		taken[bi] = true;
		perHunt[bk]--;
		const int idx = rebels[bi]->entindex();
		g.hunter[idx] = true;
		g.huntGroup[idx] = bk;
		if( tf_ghost_server::IsGhost( rebels[bi] ))
			ghostsIn = 1;
		ALERT( at_console, "TFBOTH hunter slot=%d group=%d ghost=%d\n", idx, bk, tf_ghost_server::IsGhost( rebels[bi] ) ? 1 : 0 );
	}
	for( int i = 0; i < nr; i++ )
		if( g.holdZone[rebels[i]->entindex()] >= 0 )
			ALERT( at_console, "TFBOTH holder slot=%d zone=%d routes=%d\n", rebels[i]->entindex(), g.holdZone[rebels[i]->entindex()], tf_bot_escort_routes::ClusterRoutes( g.holdZone[rebels[i]->entindex()] ));
	ALERT( at_console, "TFBOTH zone-split rebels=%d holders=%d hunters=%d zones=%d\n", nr, given, nr - given, zones );
	{
		char zt[120] = "", gt[120] = "";
		int zl = 0, gl = 0;
		for( int k = 0; k < zones; k++ )
		{
			int cnt = 0;
			for( int i = 0; i < nr; i++ )
				if( g.holdZone[rebels[i]->entindex()] == repOf[k] )
					cnt++;
			zl += snprintf( zt + zl, sizeof( zt ) - zl, "%s%d:%d", k ? "," : "", repOf[k], cnt );
		}
		for( int k = 0; k < g_hostageGroups; k++ )
			gl += snprintf( gt + gl, sizeof( gt ) - gl, "%s%d:%d", k ? "," : "", k, perHuntStart[k] - perHunt[k] );
		ALERT( at_console, "TFBOTH split holders=%d hunters=%d zones=%s groups=%s ghosts=%d\n", given, nr - given, zt, gt, ghostsIn );
	}
	char ex[400];
	ExpText( 0, ex, sizeof( ex ));
	ALERT( at_console, "TFBOT split map=%s round=%d team=rebel kind=hostages mode=zone-split holders=%d hunters=%d groups=%d hostages=%d exp=%s rounds=%d\n", STRING( gpGlobals->mapname ), g.round,
		given, nr - given, g_hostageGroups, nh, ex, g_exp.rounds );
}

// ---- P15cx.3 (H141, H155, H158): the Rebel bots of a Default hostage round ambush the routes ----
bool RebelSplitOld( void )
{
#ifdef TF_DEV_TESTS
	return tf_dev_rebel_split_cvar.value > 0.0f;
#else
	return false;
#endif
}

int AmbushRouteForJoin( void )
{
	// a bot that joins later: the route with the fewest ambushers per weight that still has a free spot
	int best = -1;
	float bk = 1e30f;
	for( int r = 0; r < tf_bot_route_ambush_server::RouteCount(); r++ )
	{
		bool app;
		int grp, cand;
		float w, len;
		if( !tf_bot_route_ambush_server::RouteInfo( r, app, grp, cand, w, len ) || tf_bot_route_ambush_server::UsableSpots( r ) <= 0 || ( g.ghostMatch && app ))
			continue;
		const float key = (float)( tf_bot_route_ambush_server::AmbushersOn( r ) + 1 ) / ( w > tf_bot_route_ambush::kMinWeight ? w : tf_bot_route_ambush::kMinWeight );
		if( key < bk )
		{
			bk = key;
			best = r;
		}
	}
	return best;
}

// gives the bot a spot on `route` (else on the other routes, the fewest ambushers per weight first); false = no spot anywhere
bool GiveSpot( CBasePlayer *bot, int route, const char *why )
{
	const int idx = bot->entindex();
	const int nr = tf_bot_route_ambush_server::RouteCount() < tf_bot_route_ambush_server::kMaxRoutes ? tf_bot_route_ambush_server::RouteCount() : tf_bot_route_ambush_server::kMaxRoutes;
	bool tried[tf_bot_route_ambush_server::kMaxRoutes] = {};
	int r = route;
	const int first = route;
	for( int attempt = 0; attempt <= nr; attempt++ )
	{
		if( r >= 0 && r < nr )
		{
			tried[r] = true;
			tf_bot_route_ambush_server::Spot sp;
			if( tf_bot_route_ambush_server::TakeSpot( idx, r, sp ))
			{
				g.ambusher[idx] = true;
				g.ambushPos[idx] = sp.pos;
				g.ambushLook[idx] = sp.look;
				g.ambushRoute[idx] = r;
				bool app;
				int grp, cand;
				float w, len;
				tf_bot_route_ambush_server::RouteInfo( r, app, grp, cand, w, len );
				ALERT( at_console, "TFBOTH ambush slot=%d route=%d kind=%s spot=%d dist=%.1f sight=%.1f preferred=%d weight=%.2f why=%s%s", idx, r, app ? "approach" : "escort", sp.node, sp.distU / 39.37f, sp.sightU / 39.37f, sp.preferred ? 1 : 0, w, why, "\n" );
				return true;
			}
		}
		// the next route: the fewest ambushers per weight among the routes with spots not tried yet
		int best = -1;
		float bk = 1e30f;
		for( int q = 0; q < nr; q++ )
		{
			if( tried[q] || tf_bot_route_ambush_server::UsableSpots( q ) <= 0 )
				continue;
			bool app;
			int grp, cand;
			float w, len;
			tf_bot_route_ambush_server::RouteInfo( q, app, grp, cand, w, len );
			if( g.ghostMatch && app )
				continue;		// P15cx.4 (H142): a ghost ambushes the hostage-to-zone routes only
			const float key = (float)( tf_bot_route_ambush_server::AmbushersOn( q ) + 1 ) / ( w > tf_bot_route_ambush::kMinWeight ? w : tf_bot_route_ambush::kMinWeight );
			if( key < bk )
			{
				bk = key;
				best = q;
			}
		}
		if( best < 0 )
			return false;
		if( first >= 0 && attempt == 0 )
			ALERT( at_console, "TFBOTH ambush slot=%d none route=%d moved-to=%d\n", idx, first, best );
		r = best;
	}
	return false;
}

void AmbushSplit( CBasePlayer **rebels, int nr, const tf_bot::HostageView *views, int nh )
{
	const int groups = tf_bot_escort_routes::Groups();
	g_hostageGroups = groups < tf_bot::kMaxSites ? groups : tf_bot::kMaxSites;
	for( int k = 0; k < g_hostageGroups; k++ )
		tf_bot_escort_routes::GroupCentre( k, g_hostageCentre[k] );
	g_nHostageOf = nh;
	for( int i = 0; i < nh; i++ )
	{
		int grp = tf_bot_escort_routes::GroupOf( views[i].ent );
		if( grp < 0 || grp >= tf_bot::kMaxSites )
			grp = 0;
		g_hostageOf[i] = { views[i].ent, grp };
	}
	EnsureExp( g_hostageGroups, tf_bot::TargetKind::Hostages );
	g.rebelDecided = true;
	g.ambushMode = true;
	// P15cx.10 (H189): one keeper per rescue-zone cluster takes the holder post at the zone; the others ambush the routes
	bool keeper[33] = {};
	int keepers = 0;
	{
		const int nzAll = tf_hostage_server::ZoneCount() < tf_bot_escort_routes::kMaxZones ? tf_hostage_server::ZoneCount() : tf_bot_escort_routes::kMaxZones;
		int repOf[tf_bot_escort_routes::kMaxZones], clusters = 0;
		for( int z = 0; z < nzAll; z++ )
			if( tf_bot_escort_routes::ZoneRep( z ) == z )
				repOf[clusters++] = z;
		const int want = tf_bot_route_ambush::KeeperCount( nr, g.ghostMatch ? clusters * 2 : clusters );		// H197 tuning: a Ghost match keeps two keepers per cluster (the Special Force group won 70 % with one)
		for( int k = 0; k < want; k++ )
		{
			Vector zp;
			if( !tf_hostage_server::ZonePoint( repOf[k % clusters], zp ))
				continue;
			int bi = -1;
			float bd = 1e30f;
			for( int i = 0; i < nr; i++ )
			{
				const float d = ( rebels[i]->pev->origin - zp ).Length();
				if( !keeper[i] && d < bd )
				{
					bd = d;
					bi = i;
				}
			}
			if( bi < 0 )
				break;
			keeper[bi] = true;
			keepers++;
			g.holdZone[rebels[bi]->entindex()] = repOf[k % clusters];
			ALERT( at_console, "TFBOTH keeper slot=%d zone=%d dist=%.1f ghost=%d\n", rebels[bi]->entindex(), repOf[k % clusters], bd / 39.37f, tf_ghost_server::IsGhost( rebels[bi] ) ? 1 : 0 );
		}
	}
	const int routes = tf_bot_route_ambush_server::RouteCount();
	float weight[tf_bot_route_ambush_server::kMaxRoutes];
	bool hasSpot[tf_bot_route_ambush_server::kMaxRoutes];
	int perRoute[tf_bot_route_ambush_server::kMaxRoutes] = {};
	int esc = 0, app = 0;
	for( int r = 0; r < routes && r < tf_bot_route_ambush_server::kMaxRoutes; r++ )
	{
		bool ap;
		int grp, cand;
		float len;
		tf_bot_route_ambush_server::RouteInfo( r, ap, grp, cand, weight[r], len );
		hasSpot[r] = tf_bot_route_ambush_server::UsableSpots( r ) > 0 && !( g.ghostMatch && ap );
		( ap ? app : esc )++;
	}
	const int dealt = tf_bot_route_ambush::DealAmbushers( weight, hasSpot, routes < tf_bot_route_ambush_server::kMaxRoutes ? routes : tf_bot_route_ambush_server::kMaxRoutes, nr - keepers, perRoute );
	for( int r = 0; r < routes; r++ )
		ALERT( at_console, "TFBOTH ambush-deal route=%d weight=%.2f spots=%d preferred=%d bots=%d\n", r, weight[r], tf_bot_route_ambush_server::UsableSpots( r ), tf_bot_route_ambush_server::PreferredSpots( r ), perRoute[r] );
	// each (bot, route slot) pair by the shortest distance from the bot to the route's best spot, the shortest first
	bool taken[33] = {};
	for( int i = 0; i < nr; i++ )
		taken[i] = keeper[i];
	int given = 0;
	for( int round = 0; round < dealt; round++ )
	{
		int bi = -1, br = -1;
		float bd = 1e30f;
		for( int i = 0; i < nr; i++ )
		{
			if( taken[i] )
				continue;
			for( int r = 0; r < routes; r++ )
			{
				if( perRoute[r] <= 0 )
					continue;
				float pts[1][3];
				if( tf_bot_route_ambush_server::RoutePoints( r, pts, 1 ) < 1 )
					continue;
				const float d = ( rebels[i]->pev->origin - Vector( pts[0][0], pts[0][1], pts[0][2] )).Length();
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
		taken[bi] = true;
		perRoute[br]--;
		if( GiveSpot( rebels[bi], br, "first-tick" ))
			given++;
		else
			taken[bi] = false, perRoute[br] = 0;		// no spot on this route after all: the bot is dealt below with the others
	}
	int hunters = 0;
	for( int i = 0; i < nr; i++ )
	{
		const int idx = rebels[i]->entindex();
		if( g.ambusher[idx] || keeper[i] )
			continue;
		if( GiveSpot( rebels[i], AmbushRouteForJoin(), "leftover" ))
		{
			given++;
			continue;
		}
		if( g.ghostMatch )
		{
			g.ghostFree[idx] = true;		// P15cx.4 (H142): a ghost never hunts: it takes the no-mission spots, 15 m from every hostage start
			ALERT( at_console, "TFBOTH ambush slot=%d none why=no-spot ghost-free=1\n", idx );
			continue;
		}
		g.hunter[idx] = true;		// no spot anywhere: this bot hunts as the P15cv.5 hunters do
		g.huntGroup[idx] = 0;
		hunters++;
		ALERT( at_console, "TFBOTH ambush slot=%d none why=no-spot hunter=1\n", idx );
	}
	int ghosts = 0;
	for( int i = 0; i < nr; i++ )
		if( tf_ghost_server::IsGhost( rebels[i] ))
			ghosts++;
	ALERT( at_console, "TFBOTH split ambushers=%d keepers=%d routes=%d escort=%d approach=%d ghosts=%d hunters=%d\n", given, keepers, routes, esc, app, ghosts, hunters );
	char ex[400];
	ExpText( 0, ex, sizeof( ex ));
	ALERT( at_console, "TFBOT split map=%s round=%d team=rebel kind=hostages mode=ambush ambushers=%d routes=%d groups=%d hostages=%d exp=%s rounds=%d\n", STRING( gpGlobals->mapname ), g.round,
		given, routes, g_hostageGroups, nh, ex, g_exp.rounds );
}

void AlarmBoard( CBasePlayer **rebels, int nr, float now )
{
	const int nz = tf_hostage_server::ZoneCount() < tf_bot_escort_routes::kMaxZones ? tf_hostage_server::ZoneCount() : tf_bot_escort_routes::kMaxZones;
	for( int i = 0; i < nr; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( rebels[i]->entindex());
		Vector lp;
		const int leader = b ? b->SeenSfLeader( lp ) : 0;
		if( leader <= 0 )
			continue;
		int bz = -1;
		float bd = 1e30f;
		for( int z = 0; z < nz; z++ )
		{
			if( tf_bot_escort_routes::ZoneRep( z ) != z )
				continue;
			Vector zp;
			if( !tf_hostage_server::ZonePoint( z, zp ))
				continue;
			const float d = ( zp - lp ).Length();
			if( d < bd )
			{
				bd = d;
				bz = z;
			}
		}
		if( bz < 0 )
			continue;
		if( bd <= tf_bot_route_ambush::kAlarmZoneU )
			g.escortNearAt[bz] = now;
		if( !tf_bot_route_ambush::AlarmRaised( true, true, bd, now - g.alarmAt[bz] ))
			continue;
		// raise: the 2 nearest ambushers (1 with 3 or fewer Rebel bots) that are not in a fight and not answering
		g.alarmAt[bz] = now;
		g.alarmOn[bz] = true;
		g.alarmCount++;
		Vector zp;
		tf_hostage_server::ZonePoint( bz, zp );
		tf_bot_route_ambush::AnswerCand cands[33];
		int who[33];
		int n = 0;
		for( int j = 0; j < nr; j++ )
		{
			const int idx = rebels[j]->entindex();
			CTfBot *bj = tf_bot_manager::Find( idx );
			if( !bj || !g.ambusher[idx] )
				continue;
			cands[n].routeToZoneU = ( rebels[j]->pev->origin - zp ).Length();
			cands[n].inFight = bj->FightAgo() < 2.0f;
			cands[n].answering = g.answerZone[idx] >= 0;
			cands[n].alive = true;
			who[n] = j;
			n++;
		}
		int pick[8];
		const int want = tf_bot_route_ambush::AlarmAnswerers( nr );
		const int got = tf_bot_route_ambush::PickAnswerers( cands, n, want < 8 ? want : 8, pick );
		char ans[80] = "";
		for( int p = 0; p < got; p++ )
		{
			const int idx = rebels[who[pick[p]]]->entindex();
			g.answerZone[idx] = bz;
			g.answerCount++;
			snprintf( ans + strlen( ans ), sizeof( ans ) - strlen( ans ), "%s%d", p ? "," : "", idx );
		}
		ALERT( at_console, "TFBOTH alarm zone=%d by=%d leader=%d dist=%.1f answer=%s want=%d\n", bz, rebels[i]->entindex(), leader, bd / 39.37f, got > 0 ? ans : "none", want );
		tf_bot_chat_server::PlanDetail pd;
		pd.place = tf_bot_chat_server::PlaceFor( rebels[i], zp );
		if( !strcmp( pd.place, "near me" ))
			pd.place = "the rescue zone";		// no landmark by the zone: the lines read "at the rescue zone"
		pd.why = "zone-alarm";
		tf_bot_chat_server::Plan( rebels[i], tf_bot_chat::Event::PlanZoneAlarm, pd );
	}
	// an alarm ends when no leader has been seen near its zone for kAlarmLingerS: the answerers go back to their spots
	for( int z = 0; z < nz; z++ )
	{
		if( !g.alarmOn[z] || tf_bot_route_ambush::AlarmStillOn( now - g.escortNearAt[z] ))
			continue;
		g.alarmOn[z] = false;
		int released = 0;
		for( int idx = 1; idx < 33; idx++ )
			if( g.answerZone[idx] == z )
			{
				g.answerZone[idx] = -1;
				released++;
			}
		ALERT( at_console, "TFBOTH alarm-end zone=%d after=%.1f released=%d\n", z, now - g.alarmAt[z], released );
	}
}

void HostageUpdate( const tf_bot::MissionFacts &f )
{
	if( f.round != g.round )
		ResetBoard( f.round );
	tf_bot_escort_routes::Frame( f );
	if( f.phase != tf_bot::Phase::Live || gpGlobals->time < g.next )
		return;
	g.next = gpGlobals->time + 0.5f;
	tf_bot::HostageView views[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::Snapshot( views, tf_hostage_server::kMaxRecords, nullptr );
	if( nh == 0 && !g.rebelDecided )
		return;
	CBasePlayer *rebels[33];
	int nr = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = BotPlayer( i, tf_teams::Team::Rebel ))
			rebels[nr++] = p;		// P15cv.5 (H127): the ghost bots join the split
	if( nr == 0 )
		return;
	// P15cx.4 (AC7): how close each ghost bot comes to a hostage start position in the first 30 s of the round
	if( g.ghostMatch )
	{
		if( g.ghostLiveAt < 0.0f )
			g.ghostLiveAt = gpGlobals->time;
		float starts[32][3];
		const int ns = tf_hostage_server::RecordOrigins( starts, 32 );
		if( !g.at30Done )
			for( int i = 0; i < nr; i++ )
			{
				const int idx = rebels[i]->entindex();
				for( int s = 0; s < ns; s++ )
				{
					const float d = ( rebels[i]->pev->origin - Vector( starts[s][0], starts[s][1], starts[s][2] )).Length();
					if( d < g.minStart[idx] )
						g.minStart[idx] = d;
				}
			}
		if( !g.at30Done && gpGlobals->time - g.ghostLiveAt >= 30.0f )
		{
			g.at30Done = true;
			float closest = 1e30f;
			for( int i = 0; i < nr; i++ )
			{
				const int idx = rebels[i]->entindex();
				ALERT( at_console, "TFGHOST at30 slot=%d dist-hostage-start=%.1f ambusher=%d\n", idx, g.minStart[idx] > 1e29f ? -1.0f : g.minStart[idx] / 39.37f, g.ambusher[idx] ? 1 : 0 );
				if( g.minStart[idx] < closest )
					closest = g.minStart[idx];
			}
			ALERT( at_console, "TFGHOST at30-closest round=%d dist-hostage-start=%.1f ghosts=%d\n", g.round, closest > 1e29f ? -1.0f : closest / 39.37f, nr );
		}
	}
	if( !g.rebelDecided )
	{
		if( !tf_bot_escort_routes::Ready())
			return;		// the escort routes are searched first (a few ticks at most)
		bool ghostMatch = false;
		for( int i = 0; i < nr; i++ )
			if( tf_ghost_server::IsGhost( rebels[i] ))
				ghostMatch = true;
		g.ghostMatch = ghostMatch && !RebelSplitOld();		// P15cx.4: a Ghost match ambushes too (H142); tf_dev_rebel_split 1 keeps the P15cv.5 holders and hunters for the before run
		if( RebelSplitOld())
		{
			HostageSplit( rebels, nr, views, nh );		// tf_dev_rebel_split 1 keeps the P15cv.5 holders and hunters
			return;
		}
		if( g.ambushWaitFrom < 0.0f )
			g.ambushWaitFrom = gpGlobals->time;
		if( !tf_bot_route_ambush_server::Build() && gpGlobals->time - g.ambushWaitFrom < 6.0f )
			return;		// the spots are built a few routes per tick (at most 6 s)
		if( tf_bot_route_ambush_server::RouteCount() == 0 && g.ghostMatch )
		{
			// P15cx.4: no route at all: the ghosts take the no-mission spots (never the hostage start area), the alarm still runs
			ALERT( at_console, "TFBOTH ambush none why=no-route ghost-free=1\n" );
			g.rebelDecided = true;
			g.ambushMode = true;
			for( int i = 0; i < nr; i++ )
				g.ghostFree[rebels[i]->entindex()] = true;
			return;
		}
		if( tf_bot_route_ambush_server::RouteCount() == 0 )
		{
			ALERT( at_console, "TFBOTH ambush none why=no-route\n" );
			HostageSplit( rebels, nr, views, nh );		// no route at all (cs_assault style): the P15cv.5 split, hunters go for Special Force
			return;
		}
		AmbushSplit( rebels, nr, views, nh );
		return;
	}
	if( g.ambushMode )
	{
		// P15cx.3: a bot that joined after the split takes a spot on the route with the fewest ambushers per weight; the alarm board runs at 2 Hz
		for( int i = 0; i < nr; i++ )
		{
			const int idx = rebels[i]->entindex();
			if( HasHostageRole( idx ) || g.ghostFree[idx] )
				continue;
			if( !GiveSpot( rebels[i], AmbushRouteForJoin(), "join" ))
			{
				if( g.ghostMatch )
				{
					g.ghostFree[idx] = true;
					ALERT( at_console, "TFBOTH ambush slot=%d none why=no-spot ghost-free=1\n", idx );
					continue;
				}
				g.hunter[idx] = true;
				g.huntGroup[idx] = 0;
				ALERT( at_console, "TFBOTH ambush slot=%d none why=no-spot hunter=1\n", idx );
			}
		}
		AlarmBoard( rebels, nr, gpGlobals->time );
		return;
	}
	// a bot that joined after the split takes the role with fewer living bots (holder when equal)
	int liveHolders = 0, liveHunters = 0;
	for( int i = 0; i < nr; i++ )
	{
		const int idx = rebels[i]->entindex();
		if( g.holdZone[idx] >= 0 )
			liveHolders++;
		else if( g.hunter[idx] )
			liveHunters++;
	}
	const int zones = tf_hostage_server::ZoneCount() < tf_bot_escort_routes::kMaxZones ? tf_hostage_server::ZoneCount() : tf_bot_escort_routes::kMaxZones;
	for( int i = 0; i < nr; i++ )
	{
		const int idx = rebels[i]->entindex();
		if( HasHostageRole( idx ))
			continue;
		if( zones > 0 && liveHolders <= liveHunters )
		{
			int bz = 0;
			float bk = 1e30f;
			int have[tf_bot_escort_routes::kMaxZones] = {};
			for( int j = 0; j < nr; j++ )
				if( g.holdZone[rebels[j]->entindex()] >= 0 && g.holdZone[rebels[j]->entindex()] < zones + tf_bot_escort_routes::kMaxZones )
					have[g.holdZone[rebels[j]->entindex()] % tf_bot_escort_routes::kMaxZones]++;
			for( int z = 0; z < zones; z++ )
			{
				if( tf_bot_escort_routes::ZoneRep( z ) != z )
					continue;
				const int rt = tf_bot_escort_routes::ClusterRoutes( z );
				const float key = (float)have[z] / (float)( rt > 0 ? rt : 1 );
				if( key < bk )
				{
					bk = key;
					bz = z;
				}
			}
			g.holdZone[idx] = bz;
			liveHolders++;
			ALERT( at_console, "TFBOTH zone-split join slot=%d role=holder zone=%d\n", idx, bz );
		}
		else
		{
			int bg = 0;
			float bk = -1.0f;
			int living[tf_bot::kMaxSites] = {}, have[tf_bot::kMaxSites] = {};
			for( int j = 0; j < nh; j++ )
			{
				const int grp = GroupOfEnt( views[j].ent );
				if( grp >= 0 && grp < tf_bot::kMaxSites )
					living[grp]++;
			}
			for( int j = 0; j < nr; j++ )
				if( g.hunter[rebels[j]->entindex()] && g.huntGroup[rebels[j]->entindex()] >= 0 )
					have[g.huntGroup[rebels[j]->entindex()]]++;
			for( int k = 0; k < g_hostageGroups; k++ )
			{
				const float key = (float)living[k] / (float)( have[k] + 1 );
				if( key > bk )
				{
					bk = key;
					bg = k;
				}
			}
			g.hunter[idx] = true;
			g.huntGroup[idx] = bg;
			liveHunters++;
			ALERT( at_console, "TFBOTH zone-split join slot=%d role=hunter group=%d\n", idx, bg );
		}
	}
}
}

void tf_bot_team::Update( void )
{
	tf_bot::MissionFacts f = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->GetMissionFacts( f );
	if( f.hostageRound )
	{
		HostageUpdate( f );
		return;
	}
	if( f.vipRound )
	{
		VipUpdate( f );
		return;
	}
	if( f.hasMission && tf_bot_map::SiteCount() == 0 && f.phase == tf_bot::Phase::Live )
		LogSkipped( "no-waypoints" );
	if( !f.hasMission || tf_bot_map::SiteCount() == 0 )
		return;
	if( f.round != g.round )
		ResetBoard( f.round );
	if( f.phase != tf_bot::Phase::Live || gpGlobals->time < g.next )
		return;
	g.next = gpGlobals->time + 0.5f;
	const int sites = tf_bot_map::SiteCount();
	if( sites > 1 )
		EnsureExp( sites, tf_bot::TargetKind::Site );
	else
		LogSkipped( "one-target" );
	if( g.liveAt < 0.0f )
		g.liveAt = gpGlobals->time;

	CBaseEntity *bombEnt = nullptr;
	tf_bomb_vis::Kind kind = tf_bomb_vis::Kind::Carried;
	CBasePlayer *carrier = nullptr;
	const bool haveBomb = tf_bomb_vis::Current( bombEnt, kind, carrier );
	const bool planted = haveBomb && kind == tf_bomb_vis::Kind::Planted;
	const int carrierIdx = ( haveBomb && kind == tf_bomb_vis::Kind::Carried && carrier ) ? carrier->entindex() : 0;

	// ---- Rebels: the plan site and the fetcher ----
	CBasePlayer *rebels[33];
	int nr = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = BotPlayer( i, tf_teams::Team::Rebel ))
			rebels[nr++] = p;
	if( !planted && nr > 0 )
	{
		float d[tf_bot::kMaxSites];
		if( g.planSite < 0 )
		{
			CBasePlayer *by = rebels[0];
			const Vector from = carrier ? carrier->pev->origin : by->pev->origin;
			for( int s = 0; s < sites; s++ )
				d[s] = PathDist( from, tf_bot_map::NodeNear( s, from ));
			CTfBot *chooser = tf_bot_manager::Find( by->entindex());
			int sfNear[tf_bot::kMaxSites];
			float wts[tf_bot::kMaxSites];
			CountNear( tf_teams::Team::SpecialForce, sites, sfNear );
			const float planRoll = RANDOM_FLOAT( 0.0f, 0.9999f );
			g.planSite = tf_bot::PickAttackSite( d, sites, chooser ? chooser->Personality() : tf_bot::Personality::Normal, sfNear, g_recent, planRoll, wts );
			if( sites > 1 && g_expOn && g.planSite >= 0 )
			{
				// P15bb.4 D4: what the Rebels met at each site shifts the odds; with no experience every site has the same factor (the pick is today's)
				float fw[tf_bot::kMaxSites], fac[tf_bot::kMaxSites] = {};
				bool reach[tf_bot::kMaxSites];
				for( int s = 0; s < sites; s++ )
				{
					fac[s] = tf_bot::ExpAttackFactor( g_exp, s );
					fw[s] = wts[s] * fac[s];
					reach[s] = d[s] >= 0.0f;
				}
				const int plan = tf_bot::PickWeighted( fw, sites, planRoll );
				if( plan >= 0 )
					g.planSite = plan;
				const float splitRoll = RANDOM_FLOAT( 0.0f, 0.9999f );
#ifdef TF_DEV_TESTS
				float ew[tf_bot::kMaxSites];		// tf_dev_bot_attack_even 1: every reachable site weighs the same in the split decision (the evidence's way to meet the near-tie)
				for( int s = 0; s < sites; s++ )
					ew[s] = reach[s] ? 1.0f : 0.0f;
				tf_bot::AttackIn ain = { tf_dev_bot_attack_even_cvar.value > 0.0f ? ew : fw, sites, reach, nr, g.planSite, splitRoll };
#else
				tf_bot::AttackIn ain = { fw, sites, reach, nr, g.planSite, splitRoll };
#endif
				const tf_bot::AttackOut aout = tf_bot::DecideAttack( ain );
				g.rebelDecided = true;
				if( aout.mode == tf_bot::SplitMode::Split )
				{
					int given = 0;
					for( int i = nr - 1; i >= 0 && given < aout.secondCount; i-- )
					{
						const int idx = rebels[i]->entindex();
						if( idx == carrierIdx || idx == g.fetcher )
							continue;
						g.attack[idx] = aout.second;
						given++;
					}
				}
				char fs[96] = "", al[96], ex[400];
				int fl = 0;
				for( int s = 0; s < sites && fl < 80; s++ )
					fl += snprintf( fs + fl, sizeof( fs ) - fl, "%s%s:%.2f", s ? "," : "", tf_bot_map::SiteName( s ), fac[s] );
				int cnt[tf_bot::kMaxSites] = {};
				const bool sp = aout.mode == tf_bot::SplitMode::Split;
				for( int s = 0; s < sites; s++ )
					cnt[s] = s == g.planSite ? nr - ( sp ? aout.secondCount : 0 ) : ( sp && s == aout.second ? aout.secondCount : 0 );
				AllocText( cnt, sites, al, sizeof( al ));
				ExpText( 0, ex, sizeof( ex ));
				ALERT( at_console, "TFBOT split-attack map=%s round=%d plan=%s second=%s second-count=%d factors=%s roll=%.2f/%.2f\n", STRING( gpGlobals->mapname ), f.round,
					tf_bot_map::SiteName( g.planSite ), sp ? tf_bot_map::SiteName( aout.second ) : "-", sp ? aout.secondCount : 0, fs, planRoll, splitRoll );
				ALERT( at_console, "TFBOT split map=%s round=%d team=rebel kind=site mode=%s alloc=%s exp=%s rounds=%d\n", STRING( gpGlobals->mapname ), f.round,
					tf_bot::SplitModeName( aout.mode ), al, ex, g_exp.rounds );
			}
			{
				char ws[64] = "";
				int wl = 0;
				for( int s = 0; s < sites && wl < 50; s++ )
					wl += snprintf( ws + wl, sizeof( ws ) - wl, s ? ",%.2f" : "%.2f", wts[s] );
				ALERT( at_aiconsole, "TFBOT plan weights=%s recent=%d,%d\n", ws, g_recent[0], g_recent[1] );
			}
			g.planBy = by->entindex();
			g.carrier = carrierIdx;
			if( g.planSite >= 0 )
				ALERT( at_console, "TFBOT plan team=rebel site=%s by=%d carrier=%d\n", tf_bot_map::SiteName( g.planSite ), g.planBy, carrierIdx );
		}
		else if( carrierIdx && carrierIdx != g.carrier )
		{
			const Vector from = carrier->pev->origin;
			float dcur = PathDist( from, tf_bot_map::NodeNear( g.planSite, from )), dother = -1.0f;
			int other = -1;
			for( int s = 0; s < sites; s++ )
				if( s != g.planSite )
				{
					const float x = PathDist( from, tf_bot_map::NodeNear( s, from ));
					if( x >= 0.0f && ( dother < 0.0f || x < dother ))
					{
						dother = x;
						other = s;
					}
				}
			g.carrier = carrierIdx;
			if( other >= 0 && tf_bot::ShouldReplan( dcur, dother ))
			{
				g.planSite = other;
				ALERT( at_console, "TFBOT plan team=rebel site=%s by=%d carrier=%d (new carrier is nearer)\n", tf_bot_map::SiteName( other ), g.planBy, carrierIdx );
			}
		}
		else if( carrierIdx )
			g.carrier = carrierIdx;
		// Q-B12: the plan moves once to the other site when two or more more living Special Force stand at the planned site (the server knows)
		if( g.planSite >= 0 && !g.replanned && sites > 1 && gpGlobals->time - g.liveAt >= 20.0f )		// 20 s into the round: the defenders have taken their places, not the spawn crowd
		{
			int sfNear[tf_bot::kMaxSites];
			CountNear( tf_teams::Team::SpecialForce, sites, sfNear );
			int best = -1;
			for( int s = 0; s < sites; s++ )
				if( s != g.planSite && tf_bot::ReplanOnDefenders( sfNear[g.planSite], sfNear[s] ) && ( best < 0 || sfNear[s] < sfNear[best] ))
					best = s;
			if( best >= 0 )
			{
				g.replanned = true;
				g.planSite = best;
				ALERT( at_aiconsole, "TFBOT plan team=rebel site=%s by=%d carrier=%d (2+ more Special Force at the planned site)\n", tf_bot_map::SiteName( best ), g.planBy, carrierIdx );
			}
		}
	}
	if( planted )
		g.carrier = 0;
	g.fetcher = 0;
	const tf_bomb_drop::Drop &drop = tf_bomb_drop::Current();
	const bool bombDropped = haveBomb && kind == tf_bomb_vis::Kind::Dropped && bombEnt && drop.active;
	if( bombDropped && g.dropSeq != drop.seq )
	{
		// a new drop (the carrier died, the bomb moved): the fetch starts over
		g.dropSeq = drop.seq;
		g.lastFetcher = 0;
		g.fetchBest = -1.0f;
		g.fetchBestAt = gpGlobals->time;
		g.fetchSource = -1;
		g.guardOf[0] = g.guardOf[1] = 0;
	}
	// P15cf.1 (D1.3, D1.5): every Rebel bot already knows where the C4 lies (Q-B12). One of them fetches it: the shortest path; a bot whose search was refused (the per-frame
	// budget) counts by its straight line x 1.4, never as "no path"; when no bot has a path at all the straight-line nearest fetches. The fetch is given up when the bomb
	// cannot be reached, the fetcher makes no progress, or it takes too long; the others then play their normal roles.
	if( bombDropped && nr > 0 && !drop.gaveUp )
	{
		const int bombNode = BombNode( bombEnt->pev->origin );
		float dist[33], straight[33];
		bool real[33];
		int keep = -1, anyPath = 0;
		for( int i = 0; i < nr; i++ )
		{
			bool busy = false;
			straight[i] = ( rebels[i]->pev->origin - bombEnt->pev->origin ).Length();
			dist[i] = PathDistEx( rebels[i]->pev->origin, bombNode, busy );
			real[i] = dist[i] >= 0.0f;
			if( busy || ( dist[i] < 0.0f && rebels[i]->entindex() == g.lastFetcher ))
				dist[i] = straight[i] * 1.4f;		// a refused search, or the fetcher who has no path this moment (he keeps his task)
			if( real[i] )
				anyPath++;
			if( rebels[i]->entindex() == g.lastFetcher )
				keep = i;
		}
		bool usedStraight = false;
		const int pick = tf_bot::PickNearest( dist, straight, nr, keep, tf_bot::kFetchHysteresis, usedStraight );
		// a fetcher who sees an enemy is fighting, not stuck: the no-progress clock does not run then (the 45 s limit still holds)
		if( pick >= 0 )
		{
			CTfBot *fb = tf_bot_manager::Find( rebels[pick]->entindex());
			if( fb && fb->Pc().seenCount > 0 )
				g.fetchBestAt = gpGlobals->time;
		}
		const tf_bot::FetchGiveUp why = tf_bot::ShouldGiveUpFetch( bombNode < 0 && anyPath == 0, pick >= 0 ? gpGlobals->time - g.fetchBestAt : 0.0f, gpGlobals->time - drop.since );
		if( why != tf_bot::FetchGiveUp::None )
			tf_bomb_drop::GiveUp( tf_bot::FetchGiveUpName( why ));
		else if( pick >= 0 )
		{
			const int idx = rebels[pick]->entindex();
			const float d = usedStraight ? straight[pick] : dist[pick];
			g.fetcher = idx;
			// progress: a new fetcher starts the clock; the same one restarts it when the path distance shrank by 64 u, or when he walked kFetchMovedU from where the clock last
			// started (the learned-danger cost of a route can rise while he walks, so a distance that does not shrink alone is no sign of a stuck bot)
			if( idx != g.lastFetcher || g.fetchBest < 0.0f || d < g.fetchBest - tf_bot::kFetchProgressU || ( rebels[pick]->pev->origin - g.fetchPos ).Length() >= tf_bot::kFetchMovedU )
			{
				g.fetchBest = d;
				g.fetchBestAt = gpGlobals->time;
				g.fetchPos = rebels[pick]->pev->origin;
			}
			const int src = usedStraight ? 1 : ( idx == g.lastFetcher ? 2 : 0 );
			if( idx != g.lastFetcher || ( src != g.fetchSource && src != 2 ))
				ALERT( at_console, "TFBOMBDROP fetch seq=%d fetcher=%d dist=%.0f source=%s rebels=%d paths=%d\n", drop.seq, idx, d, usedStraight ? "straight" : "path", nr, anyPath );
			g.fetchSource = src;
			g.lastFetcher = idx;		// the hysteresis
		}
	}

	// ---- Special Force: roles, the known bomb, the defusers, the search ----
	CBasePlayer *sf[33];
	int ns = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *p = BotPlayer( i, tf_teams::Team::SpecialForce ))
			sf[ns++] = p;
	int dealt = 0;
	for( int i = 1; i < 33; i++ )
		if( g.defend[i] >= 0 )
			dealt++;
	// P15bb.4 D3: the round's decision (once, from the experience of the past rounds): stack on one site or split; Rushers keep hunting
	if( !g.sfDecided && sites > 1 && g_expOn && ns > 0 )
	{
		int bots = 0;
		for( int i = 0; i < ns; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( sf[i]->entindex());
			if( !( b && b->Personality() == tf_bot::Personality::Rusher ))
				bots++;
		}
		bool reach[tf_bot::kMaxSites];
		for( int s = 0; s < sites; s++ )
			reach[s] = PathDist( sf[0]->pev->origin, tf_bot_map::NodeNear( s, sf[0]->pev->origin )) >= 0.0f;
		tf_bot::DefenceIn din = { &g_exp, 1, sites, reach, bots };
		const tf_bot::DefenceOut dout = tf_bot::DecideDefence( din );
		g.sfDecided = true;
		memcpy( g.alloc, dout.count, sizeof( g.alloc ));
		char al[96], ex[400];
		AllocText( dout.count, sites, al, sizeof( al ));
		ExpText( 1, ex, sizeof( ex ));
		ALERT( at_console, "TFBOT split map=%s round=%d team=sf kind=site mode=%s alloc=%s rushers=%d exp=%s rounds=%d\n", STRING( gpGlobals->mapname ), f.round,
			tf_bot::SplitModeName( dout.mode ), al, ns - bots, ex, g_exp.rounds );
	}
	for( int i = 0; i < ns; i++ )
	{
		const int idx = sf[i]->entindex();
		if( g.defend[idx] == -2 )
		{
			CTfBot *b = tf_bot_manager::Find( idx );
			if( b && b->Personality() == tf_bot::Personality::Rusher )
				g.defend[idx] = -1;
			else if( g.sfDecided )
			{
				int best = 0;
				for( int s = 1; s < sites; s++ )
					if( g.alloc[s] - g.dealtCnt[s] > g.alloc[best] - g.dealtCnt[best] )
						best = s;
				g.dealtCnt[best]++;
				g.defend[idx] = best;
			}
			else
				g.defend[idx] = dealt++ % sites;
		}
	}
	// the Special Force presence seen at each site 20 s into the round (the moment of the replan below): what the Rebels meet there
	if( !g.presenceDone && sites > 1 && g_expOn && gpGlobals->time - g.liveAt >= 20.0f )
	{
		g.presenceDone = true;
		int sfNear[tf_bot::kMaxSites], total = 0;
		CountNear( tf_teams::Team::SpecialForce, sites, sfNear );
		for( int s = 0; s < sites; s++ )
			total += sfNear[s];
		if( total > 0 )
		{
			float share[tf_bot::kMaxSites];
			for( int s = 0; s < sites; s++ )
				share[s] = (float)sfNear[s] / (float)total;
			tf_bot::SetPresence( g_exp, share, sites );
		}
	}
	// P15cf.1 (D1.6, D1.7): once a Special Force player has seen the dropped C4, up to 2 Special Force bots (1 when the team has 3 players or fewer) guard it: the nearest
	// ones by path (a refused search counts by the straight line x 1.4), sticky, a dead guard is replaced at the next update. A shield carrier never guards.
	for( int i = 0; i < 33; i++ )
		g.guard[i] = false;
	if( bombDropped && drop.sfKnows && !planted && ns > 0 )
	{
		int sfPlayers = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce )
				sfPlayers++;
		}
		CBasePlayer *pool[33];
		int np = 0;
		for( int i = 0; i < ns; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( sf[i]->entindex());
			if( b && !b->ShieldCarrier())
				pool[np++] = sf[i];
		}
		const int count = tf_bot::DropGuardCount( sfPlayers, np );
		const int bombNode = BombNode( bombEnt->pev->origin );
		float dist[33], straight[33];
		for( int i = 0; i < np; i++ )
		{
			bool busy = false;
			straight[i] = ( pool[i]->pev->origin - bombEnt->pev->origin ).Length();
			dist[i] = PathDistEx( pool[i]->pev->origin, bombNode, busy );
			if( busy || ( dist[i] < 0.0f && ( pool[i]->entindex() == g.guardOf[0] || pool[i]->entindex() == g.guardOf[1] )))
				dist[i] = straight[i] * 1.4f;		// a refused search, or a guard with no path this moment (he keeps his post)
		}
		for( int slot = 0; slot < count; slot++ )
		{
			int keep = -1;
			for( int i = 0; i < np; i++ )
				if( pool[i]->entindex() == g.guardOf[slot] )
					keep = i;
			bool usedStraight = false;
			const int pick = tf_bot::PickNearest( dist, straight, np, keep, tf_bot::kGuardHysteresis, usedStraight );
			if( pick < 0 )
			{
				g.guardOf[slot] = 0;
				continue;
			}
			const int idx = pool[pick]->entindex();
			if( idx != g.guardOf[slot] )
				ALERT( at_console, "TFBOMBDROP guard seq=%d slot=%d guard=%d dist=%.0f source=%s count=%d sf=%d\n", drop.seq, slot, idx, usedStraight ? straight[pick] : dist[pick], usedStraight ? "straight" : "path", count, sfPlayers );
			g.guardOf[slot] = idx;
			g.guard[idx] = true;
			dist[pick] = -1.0f;		// the next slot picks another bot
			straight[pick] = -1.0f;
		}
		for( int slot = count; slot < 2; slot++ )
			g.guardOf[slot] = 0;
	}
	else
		g.guardOf[0] = g.guardOf[1] = 0;

	// Q-B12: the bomb's position is always known: the team knows it as soon as it is planted
	g.bombKnown = planted;
	if( planted && bombEnt )
	{
		if( !g.recorded )
		{
			g.recorded = true;
			for( int s = 0; s < sites; s++ )
				if( tf_bot_map::InZoneBox( s, bombEnt->pev->origin ))
				{
					g_recent[1] = g_recent[0];
					g_recent[0] = s;
					g.plantedSite = s;
					ALERT( at_aiconsole, "TFBOT plan planted site=%s recent=%d,%d\n", tf_bot_map::SiteName( s ), g_recent[0], g_recent[1] );
					break;
				}
		}
		// the first defuser is the nearest living Special Force bot by path; the second covers and takes over when he dies (this is recomputed every 0.5 s)
		const int bn = tf_nav_world::NearestReachableNode( bombEnt->pev->origin, tf_bot_nav::kMask, nullptr );
		float dist[33];
		for( int i = 0; i < ns; i++ )
		{
			dist[i] = PathDist( sf[i]->pev->origin, bn );
			g.travel[sf[i]->entindex()] = dist[i] >= 0.0f ? dist[i] / tf_speed::kBaseMaxSpeed : 999.0f;
		}
		// the nearest is the first defuser; he keeps it while he lives unless another is nearer by 25 % (no flip-flop between two bots at equal distance)
		int best = -1, keep = -1;
		for( int i = 0; i < ns; i++ )
		{
			if( dist[i] >= 0.0f && ( best < 0 || dist[i] < dist[best] )) best = i;
			if( sf[i]->entindex() == g.firstDefuser && dist[i] >= 0.0f ) keep = i;
		}
		if( keep >= 0 && best >= 0 && dist[keep] <= dist[best] * 1.25f )
			best = keep;
		g.firstDefuser = best >= 0 ? sf[best]->entindex() : 0;
		for( int i = 0; i < ns; i++ )
			g.defuser[sf[i]->entindex()] = i == best;
	}
	else
		for( int i = 1; i < 33; i++ )
			g.defuser[i] = false;

	// S1 rotation: the carrier (carried or dropped C4) comes within 1500 u of a site: half the defenders of the other sites move to it
	if( !planted && haveBomb && sites > 1 && !( kind == tf_bomb_vis::Kind::Dropped && !drop.sfKnows ))		// P15cf.1: a dropped C4 the Special Force has not seen rotates nobody
	{
		const Vector at = ( kind == tf_bomb_vis::Kind::Carried && carrier ) ? carrier->pev->origin : ( bombEnt ? bombEnt->pev->origin : g_vecZero );
		for( int s = 0; s < sites; s++ )
		{
			if( g.rotated[s] || ( at - tf_bot_map::Centre( s )).Length() * 1.3f > 1500.0f )
				continue;
			g.rotated[s] = true;
			int mine[33], n = 0;
			for( int i = 0; i < ns; i++ )
				if( g.defend[sf[i]->entindex()] >= 0 && g.defend[sf[i]->entindex()] != s )
					mine[n++] = sf[i]->entindex();
			for( int k = 0; k < tf_bot::RotateCount( n ); k++ )
			{
				g.defend[mine[k]] = s;
				ALERT( at_aiconsole, "TFBOT rotate slot=%d site=%s\n", mine[k], tf_bot_map::SiteName( s ));
			}
		}
	}
}

// ---- P15bb.4 D10: the events of the experience ----
namespace
{
int NearestTarget( const Vector &p )
{
	int best = -1;
	float bd = tf_bot::kTargetRegion;
	for( int t = 0; t < g_exp.targets; t++ )
	{
		const Vector c = g_exp.kind == tf_bot::TargetKind::Site ? tf_bot_map::Centre( t ) : ( g_exp.kind == tf_bot::TargetKind::Hostages ? Vector( g_hostageCentre[t][0], g_hostageCentre[t][1], g_hostageCentre[t][2] ) : tf_bot_map::VipZoneCentreOf( t ));
		const float d = ( c - p ).Length();
		if( d < bd ) { bd = d; best = t; }
	}
	return best;
}

void FactsAndSync( tf_bot::MissionFacts &f )
{
	f = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->GetMissionFacts( f );
	if( f.round != g.round )
		ResetBoard( f.round );
}
}

void tf_bot_team::NoteDeath( CBasePlayer *victim )
{
	// P15cq.9 evidence: where a player of a hostage round died, measured from the nearest hostage group (the guards stay within 15 m; a bot far from every group went out to hunt)
	if( !victim || g_hostageGroups <= 0 || !g_pGameRules || !g_pGameRules->Mode() || !g_pGameRules->Mode()->KeepsHostages())
		return;
	float best = 1e9f;
	for( int k = 0; k < g_hostageGroups; k++ )
		best = fminf( best, ( victim->pev->origin - Vector( g_hostageCentre[k][0], g_hostageCentre[k][1], g_hostageCentre[k][2] )).Length2D());
	CTfBot *b = tf_bot_manager::Find( victim->entindex());
	ALERT( at_console, "TFBOTH death slot=%d team=%s bot=%d role=%s dist=%.1f\n", victim->entindex(), victim->m_tfTeam == tf_teams::Team::Rebel ? "rebel" : "sf", b ? 1 : 0, b ? b->RoleLogName() : "human", best / 39.37f );
}

void tf_bot_team::OnPlayerKilled( int victimTeam, const Vector &where )
{
	if( !g_expOn || ( victimTeam != (int)tf_teams::Team::Rebel && victimTeam != (int)tf_teams::Team::SpecialForce ))
		return;
	tf_bot::MissionFacts f;
	FactsAndSync( f );
	if( f.phase != tf_bot::Phase::Live )
		return;
	const int t = NearestTarget( where );
	if( t >= 0 )
		g.pendDeaths[victimTeam == (int)tf_teams::Team::Rebel ? 0 : 1][t] += 1.0f;
}

void tf_bot_team::OnRoundEnd( const tf_round_rules::Decision &d )
{
	if( g.ghostMatch )
		ALERT( at_console, "TFGHOST hostage-stats round=%d near-events=%d went=%d swings=%d killed=%d held-throw=%d held-flee=%d\n", g.round, g.gNear, g.gWent, g.gSwings, g.gKilled, g.gHeldThrow, g.gHeldFlee );
	if( g.ambushMode )
	{
		int ambushers = 0;
		for( int i = 1; i < 33; i++ )
			if( g.ambusher[i] )
				ambushers++;
		ALERT( at_console, "TFBOTH ambush-stats round=%d ambushers=%d spots=%d alarms=%d answers=%d\n", g.round, ambushers, tf_bot_route_ambush_server::TotalSpots(), g.alarmCount, g.answerCount );
	}
	if( !g_expOn )
		return;
	tf_bot::MissionFacts f;
	FactsAndSync( f );
	using tf_bot::ExpEvent;
	tf_bot::DecayExperience( g_exp );
	char ev[200] = "";
	int el = 0;
	auto note = [&]( const char *name, int target )
	{
		if( el < (int)sizeof( ev ) - 40 )
			el += snprintf( ev + el, sizeof( ev ) - el, "%s%s@%s", el ? "," : "", name, TargetName( target ));
	};
	for( int team = 0; team < 2; team++ )
		for( int t = 0; t < g_exp.targets; t++ )
			if( g.pendDeaths[team][t] > 0.0f )
			{
				tf_bot::AddEvent( g_exp, team, t, ExpEvent::Death, g.pendDeaths[team][t] );
				if( el < (int)sizeof( ev ) - 40 )
					el += snprintf( ev + el, sizeof( ev ) - el, "%sdeath-%s=%.0f@%s", el ? "," : "", team ? "sf" : "rebel", g.pendDeaths[team][t], TargetName( t ));
			}
	int target = -1;
	if( g_exp.kind == tf_bot::TargetKind::Site )
	{
		target = g.plantedSite;
		if( target >= 0 )
		{
			tf_bot::AddEvent( g_exp, 0, target, ExpEvent::Plant );
			note( "plant", target );
			if( d.why == tf_round_rules::Why::TargetBombed )
			{
				tf_bot::AddEvent( g_exp, 0, target, ExpEvent::Explode );
				note( "explode", target );
			}
			else if( d.why == tf_round_rules::Why::BombDefused )
			{
				tf_bot::AddEvent( g_exp, 1, target, ExpEvent::Defuse );
				note( "defuse", target );
			}
		}
		else if( d.winner == tf_round_rules::Winner::SpecialForce && g.planSite >= 0 )
		{
			target = g.planSite;
			tf_bot::AddEvent( g_exp, 0, target, ExpEvent::AttackedNoPlant );
			note( "attackedNoPlant", target );
		}
	}
	else if( g_exp.kind == tf_bot::TargetKind::Hostages )
	{
		// P15cm.6: the hostages rescued this round count for the group they came from (recorded under Special Force)
		for( int t = 0; t < g_exp.targets; t++ )
			if( g.pendRescues[t] > 0.0f )
			{
				tf_bot::AddEvent( g_exp, 1, t, ExpEvent::Rescue, g.pendRescues[t] );
				note( "rescue", t );
				target = t;
			}
	}
	else if( f.vipEnt > 0 )
	{
		CBasePlayer *vip = (CBasePlayer *)UTIL_PlayerByIndex( f.vipEnt );
		const int z = vip && vip->IsPlayer() ? tf_bot_map::VipZoneOf( vip->pev->origin ) : -1;
		if( z >= 0 && d.why == tf_round_rules::Why::VipEscaped )
		{
			target = z;
			tf_bot::AddEvent( g_exp, 1, z, ExpEvent::Escape );
			note( "escape", z );
		}
		else if( z >= 0 && d.why == tf_round_rules::Why::VipAssassinated )
		{
			target = z;
			tf_bot::AddEvent( g_exp, 0, z, ExpEvent::VipKill );
			note( "vipkill", z );
		}
	}
	memset( g.pendDeaths, 0, sizeof( g.pendDeaths ));
	memset( g.pendRescues, 0, sizeof( g.pendRescues ));
	ALERT( at_console, "TFBOT exp-update map=%s round=%d winner=%s reason=%s target=%s events=%s rounds=%d\n", STRING( gpGlobals->mapname ), f.round, tf_round_rules::WinnerName( d.winner ),
		tf_round_rules::WhyName( d.why ), target >= 0 ? TargetName( target ) : "-", ev[0] ? ev : "-", g_exp.rounds );
}

#ifdef TF_DEV_TESTS
tf_bot::TargetExperience &tf_bot_team::DevExperience( void ) { return g_exp; }
bool tf_bot_team::DevAlloc( int *count, int *n, bool sf )
{
	if( !g_expOn || !( sf ? g.sfDecided : g.rebelDecided ))
		return false;
	*n = g_exp.targets;
	for( int i = 0; i < tf_bot::kMaxSites; i++ )
		count[i] = sf ? g.alloc[i] : 0;
	return true;
}
int tf_bot_team::DevAttackSite( int idx ) { return idx > 0 && idx < 33 ? g.attack[idx] : -1; }
#endif
