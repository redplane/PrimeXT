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
#include "weapons/tf_speed.h"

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
};
Board g;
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
bool tf_bot_team::BombKnown( void ) { return g.bombKnown; }

bool tf_bot_team::CampUsed( int node, int byIdx )
{
	for( int i = 1; i < 33; i++ )
		if( i != byIdx && g.camp[i] == node )
			return true;
	return false;
}

void tf_bot_team::Reset( void )
{
	g_recent[0] = g_recent[1] = -1;
	g = Board();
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
			g.planSite = tf_bot::PickAttackSite( d, sites, chooser ? chooser->Personality() : tf_bot::Personality::Normal, sfNear, g_recent, RANDOM_FLOAT( 0.0f, 0.9999f ), wts );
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
	if( !planted && haveBomb && sites > 1 )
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
