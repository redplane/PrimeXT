/*
tf_bot_map.cpp - Tactical Force P15o phase C: bomb sites for the bots (see tf_bot_map.h)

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
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <stdio.h>

namespace
{
tf_bot::SiteBox g_box[tf_bot::kMaxSites];
tf_bot::SiteNodes g_nodes[tf_bot::kMaxSites];
char g_name[tf_bot::kMaxSites][8];
int g_count = 0;
#ifdef TF_DEV_TESTS
cvar_t tf_bot_sites_nogoals = { "tf_bot_sites_nogoals", "0", 0 };
#endif

tf_bot::Vec3 V3( const Vector &v ) { tf_bot::Vec3 r = { v.x, v.y, v.z }; return r; }
}

void tf_bot_map::RegisterCvars( void )
{
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_bot_sites_nogoals );
#endif
}

void tf_bot_map::LevelInit( void )
{
	g_count = 0;
	if( !tf_bot_nav::Available() || !g_pGameRules || !g_pGameRules->Mode() || !g_pGameRules->Mode()->KeepsBombSites())
		return;
	// the bomb targets in the radar's order: the entity order of the map (func_bomb_target, info_bomb_target, info_tf_objective)
	for( int i = 1; i < gpGlobals->maxEntities && g_count < tf_bot::kMaxSites; i++ )
	{
		edict_t *e = INDEXENT( i );
		if( FNullEnt( e ) || !e->v.classname )
			continue;
		const char *cn = STRING( e->v.classname );
		const bool brush = !strcmp( cn, "func_bomb_target" );
		if( !brush && strcmp( cn, "info_bomb_target" ) && strcmp( cn, "info_tf_objective" ))
			continue;
		Vector mins, maxs;
		if( brush )
		{
			mins = e->v.absmin;
			maxs = e->v.absmax;
		}
		else
		{
			mins = e->v.origin - Vector( 256, 256, 256 );
			maxs = e->v.origin + Vector( 256, 256, 256 );
		}
		const Vector c = ( mins + maxs ) * 0.5f;
		g_box[g_count].centre = V3( c );
		g_box[g_count].mins = V3( mins );
		g_box[g_count].maxs = V3( maxs );
		tf_bot::SiteName( g_count, nullptr, g_name[g_count] );
		g_count++;
	}
	if( g_count == 0 )
	{
		ALERT( at_console, "TFBOT sites none map=%s (bomb-defuse bots behave as classic)\n", STRING( gpGlobals->mapname ));
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	static tf_bot::NodePt pts[tf_nav::kMaxNodes];
	const int n = g.Count() < tf_nav::kMaxNodes ? g.Count() : tf_nav::kMaxNodes;
	for( int i = 0; i < n; i++ )
	{
		const tf_nav::Node &nd = g.At( i );
		pts[i].floor = nd.floor;
		pts[i].goal = ( nd.flags & tf_nav::kNodeGoal ) != 0;
		pts[i].camp = ( nd.flags & tf_nav::kNodeCamp ) != 0;
		pts[i].sniper = ( nd.flags & tf_nav::kNodeSniper ) != 0;
		pts[i].usable = tf_bot_nav::Component( i ) >= 0;
		pts[i].teamFlags = nd.flags & ( tf_nav::kNodeTerrorist | tf_nav::kNodeCounter );
	}
	int ignored[8];
	bool noGoals = false;
#ifdef TF_DEV_TESTS
	noGoals = tf_bot_sites_nogoals.value != 0.0f;
#endif
	const int ign = tf_bot::ClassifySites( g_box, g_count, pts, n, g_nodes, ignored, 8, noGoals );
	for( int k = 0; k < ign && k < 8; k++ )
		ALERT( at_console, "TFBOT sites ignored-goal node=%d\n", ignored[k] );
	char line[256];
	int len = snprintf( line, sizeof( line ), "TFBOT sites map=%s count=%d", STRING( gpGlobals->mapname ), g_count );
	int usable = 0;
	for( int s = 0; s < g_count && len < (int)sizeof( line ) - 40; s++ )
	{
		len += snprintf( line + len, sizeof( line ) - len, " %s=%d (%s%s)", g_name[s], g_nodes[s].count, g_nodes[s].source == tf_bot::SiteSource::Pwf ? "pwf" : ( g_nodes[s].source == tf_bot::SiteSource::Derived ? "derived" : "none" ), g_nodes[s].straight ? ", straight" : "" );
		if( g_nodes[s].count > 0 )
			usable++;
	}
	ALERT( at_console, "%s\n", line );
	if( usable == 0 )
	{
		ALERT( at_console, "TFBOT sites none usable (bomb-defuse bots behave as classic)\n" );
		g_count = 0;
	}
}

int tf_bot_map::SiteCount( void ) { return g_count; }
const char *tf_bot_map::SiteName( int i ) { return i >= 0 && i < g_count ? g_name[i] : "?"; }
const tf_bot::SiteNodes &tf_bot_map::Nodes( int i ) { return g_nodes[i >= 0 && i < tf_bot::kMaxSites ? i : 0]; }
Vector tf_bot_map::Centre( int i ) { return i >= 0 && i < g_count ? Vector( g_box[i].centre.x, g_box[i].centre.y, g_box[i].centre.z ) : g_vecZero; }

Vector tf_bot_map::Floor( int node )
{
	return tf_nav_world::Graph().Valid( node ) ? tf_nav_world::ToVector( tf_nav_world::Graph().At( node ).floor ) : g_vecZero;
}

int tf_bot_map::NodeNear( int site, const Vector &from )
{
	if( site < 0 || site >= g_count || g_nodes[site].count == 0 )
		return -1;
	int best = -1;
	float bd = 1e9f;
	for( int k = 0; k < g_nodes[site].count; k++ )
	{
		const float d = ( Floor( g_nodes[site].nodes[k] ) - from ).Length();
		if( d < bd )
		{
			bd = d;
			best = g_nodes[site].nodes[k];
		}
	}
	return best;
}

bool tf_bot_map::InZoneBox( int site, const Vector &p )
{
	return site >= 0 && site < g_count && tf_bot::InBox( g_box[site], V3( p ));
}

void tf_bot_map::NodeFlags( int node, bool &camp, bool &sniper, bool &teamT, bool &teamCt )
{
	camp = sniper = teamT = teamCt = false;
	if( !tf_nav_world::Graph().Valid( node ))
		return;
	const unsigned f = tf_nav_world::Graph().At( node ).flags;
	camp = ( f & tf_nav::kNodeCamp ) != 0;
	sniper = ( f & tf_nav::kNodeSniper ) != 0;
	teamT = ( f & tf_nav::kNodeTerrorist ) != 0;
	teamCt = ( f & tf_nav::kNodeCounter ) != 0;
}

int tf_bot_map::CampAround( const Vector &centre, int *out, int max )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	static tf_bot::NodePt pts[tf_nav::kMaxNodes];
	static float pd[tf_nav::kMaxNodes];
	static bool lc[tf_nav::kMaxNodes];
	const int n = g.Count() < tf_nav::kMaxNodes ? g.Count() : tf_nav::kMaxNodes;
	for( int i = 0; i < n; i++ )
	{
		const tf_nav::Node &nd = g.At( i );
		pts[i].floor = nd.floor;
		pts[i].camp = ( nd.flags & tf_nav::kNodeCamp ) != 0;
		pts[i].sniper = ( nd.flags & tf_nav::kNodeSniper ) != 0;
		pts[i].goal = false;
		pts[i].usable = tf_bot_nav::Component( i ) >= 0;
		pts[i].teamFlags = 0;
		const Vector f = tf_nav_world::ToVector( nd.floor );
		const float d = ( f - centre ).Length();
		pd[i] = d <= 1100.0f ? d * 1.3f : -1.0f;		// the path distance of the design is approximated by 1.3 x the straight one (no search per node)
		lc[i] = false;
		if( d >= tf_bot::kCampMinFallback && d <= tf_bot::kCampReach )
		{
			TraceResult tr;
			UTIL_TraceLine( f + Vector( 0, 0, 36 ), centre + Vector( 0, 0, 36 ), ignore_monsters, nullptr, &tr );
			lc[i] = tr.flFraction >= 0.97f;
		}
	}
	return tf_bot::CampCandidates( pts, pd, lc, n, V3( centre ), out, max );
}
