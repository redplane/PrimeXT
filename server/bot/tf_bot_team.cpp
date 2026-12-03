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
#include "bot/tf_bot_team.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_goals.h"
#include "bot/tf_bot_mission.h"
#include "nav/tf_nav_world.h"

namespace
{
struct Board
{
	int round = -1;
	int planSite = -1, planBy = 0, carrier = 0, fetcher = 0, lastFetcher = 0;
	bool bombKnown = false;
	unsigned searched = 0;
	unsigned visited[tf_bot::kMaxSites] = {};
	int defend[33];
	int searchSite[33];
	bool defuser[33];
	float travel[33];
	int camp[33];
	float next = 0.0f;
};
Board g;

void ResetBoard( int round )
{
	g = Board();
	g.round = round;
	for( int i = 0; i < 33; i++ )
	{
		g.defend[i] = -2;		// not dealt yet
		g.searchSite[i] = -1;
		g.defuser[i] = false;
		g.travel[i] = 0.0f;
		g.camp[i] = -1;
	}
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
int tf_bot_team::SearchSite( int idx ) { return idx > 0 && idx < 33 ? g.searchSite[idx] : -1; }
bool tf_bot_team::BombKnown( void ) { return g.bombKnown; }

bool tf_bot_team::CampUsed( int node, int byIdx )
{
	for( int i = 1; i < 33; i++ )
		if( i != byIdx && g.camp[i] == node )
			return true;
	return false;
}

void tf_bot_team::NoteScanned( int site, int node )
{
	if( site >= 0 && site < tf_bot::kMaxSites && node >= 0 && node < 32 )
		g.visited[site] |= 1u << node;
}

void tf_bot_team::ClaimCamp( int node, int idx )
{
	if( idx > 0 && idx < 33 )
		g.camp[idx] = node;
}

void tf_bot_team::Update( void )
{
	tf_bot::MissionFacts f = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->GetMissionFacts( f );
	if( !f.hasMission || tf_bot_map::SiteCount() == 0 )
		return;
	if( f.round != g.round )
		ResetBoard( f.round );
	if( f.phase != tf_bot::Phase::Live || gpGlobals->time < g.next )
		return;
	g.next = gpGlobals->time + 0.5f;
	const int sites = tf_bot_map::SiteCount();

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
			g.planSite = tf_bot::PickAttackSite( d, sites, chooser ? chooser->Personality() : tf_bot::Personality::Normal, RANDOM_FLOAT( 0.0f, 0.9999f ));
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
	}
	if( planted )
		g.carrier = 0;
	g.fetcher = 0;
	if( haveBomb && kind == tf_bomb_vis::Kind::Dropped && bombEnt && nr > 0 )
	{
		float dist[33];
		int best = -1;
		for( int i = 0; i < nr; i++ )
		{
			dist[i] = PathDist( rebels[i]->pev->origin, tf_nav_world::NearestReachableNode( bombEnt->pev->origin, tf_bot_nav::kMask, nullptr ));
			if( dist[i] >= 0.0f && ( best < 0 || dist[i] < dist[best] ))
				best = i;
		}
		int pick = best;
		for( int i = 0; i < nr && best >= 0; i++ )
			if( rebels[i]->entindex() == g.lastFetcher && dist[i] >= 0.0f && tf_bot::ShouldFetch( dist[i], dist[best], true ))
				pick = i;		// the last fetcher keeps it unless another is nearer by 25 %
		if( pick >= 0 )
		{
			g.fetcher = rebels[pick]->entindex();
			g.lastFetcher = g.fetcher;		// the hysteresis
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
	for( int i = 0; i < ns; i++ )
	{
		const int idx = sf[i]->entindex();
		if( g.defend[idx] == -2 )
		{
			CTfBot *b = tf_bot_manager::Find( idx );
			g.defend[idx] = ( b && b->Personality() == tf_bot::Personality::Rusher ) ? -1 : dealt++ % sites;
		}
	}
	// once a Special Force player saw the planted bomb the team knows where it is for the rest of the round (a bomb does not move)
	g.bombKnown = planted && ( g.bombKnown || tf_bomb_vis::SpecialForceSees( tf_bomb_vis::Kind::Planted ));
	if( planted && g.bombKnown && bombEnt )
	{
		const int bn = tf_nav_world::NearestReachableNode( bombEnt->pev->origin, tf_bot_nav::kMask, nullptr );
		float dist[33];
		for( int i = 0; i < ns; i++ )
		{
			dist[i] = PathDist( sf[i]->pev->origin, bn );
			g.travel[sf[i]->entindex()] = dist[i] >= 0.0f ? dist[i] / 250.0f : 999.0f;
		}
		for( int i = 0; i < ns; i++ )
			g.defuser[sf[i]->entindex()] = tf_bot::AmongNearest( dist, ns, i, 2 );
	}
	else
		for( int i = 1; i < 33; i++ )
			g.defuser[i] = false;
	if( planted && !g.bombKnown )
	{
		for( int i = 0; i < ns; i++ )
		{
			float d[tf_bot::kMaxSites];
			for( int s = 0; s < sites; s++ )
				d[s] = PathDist( sf[i]->pev->origin, tf_bot_map::NodeNear( s, sf[i]->pev->origin ));
			const int pick = tf_bot::PickSearchSite( d, sites, g.searched );
			if( pick != g.searchSite[sf[i]->entindex()] )
				ALERT( at_aiconsole, "TFBOT search slot=%d site=%s\n", sf[i]->entindex(), tf_bot_map::SiteName( pick ));
			g.searchSite[sf[i]->entindex()] = pick;
			// a site is searched when every one of its nodes was scanned (stood at, looking at the site) without the bomb in view
			for( int s = 0; s < sites; s++ )
			{
				if( g.searched & ( 1u << s ))
					continue;
				const tf_bot::SiteNodes &sn = tf_bot_map::Nodes( s );
				const unsigned all = sn.count >= 32 ? 0xffffffffu : ( 1u << sn.count ) - 1u;
				if( sn.count > 0 && ( g.visited[s] & all ) == all )
				{
					g.searched |= 1u << s;
					ALERT( at_aiconsole, "TFBOT search slot=%d site=%s result=clear\n", sf[i]->entindex(), tf_bot_map::SiteName( s ));
				}
			}
		}
	}
	else if( planted && g.bombKnown && bombEnt )
	{
		static int s_loggedRound = -1;
		if( s_loggedRound != g.round )
		{
			s_loggedRound = g.round;
			for( int s = 0; s < sites; s++ )
				if( tf_bot_map::InZoneBox( s, bombEnt->pev->origin ))
					ALERT( at_aiconsole, "TFBOT search site=%s result=found\n", tf_bot_map::SiteName( s ));
		}
	}
}
