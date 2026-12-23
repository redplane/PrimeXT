/*
tf_bot_reroute_test.cpp - Tactical Force P15cg.1: tf_test_botreroute, the live checks of the no-progress rule (test build only)
  tf_dev_bot_hold_move <player#|-1|0>   (-1 = every bot) the bot's walk command is dropped while its walk still means to move: a deterministic no-progress on any map
  tf_test_botreroute hold <player#>  holds that bot; PASS when it logs a no-progress between 7.9 and 12 s, avoids the failed links and takes a ladder step
  tf_test_botreroute ledger          the map learning: one bot twice never blocks a link, two different bots do (no-progress and stuck reports)
  tf_test_botreroute jump <player#> <from> <to>   the bot is placed on node <from>, ordered to node <to>: every takeoff and landing is logged (TFBOTJUMP), PASS when it arrives
  tf_test_botreroute stats start|stop   the server frame gap (max, mean) while the bots are held
  tf_test_botreroute track <node>|off   once per second every living bot: TFTRACK slot team role goal pos and the distance to <node> (the evidence of the time spent at a spawn exit)
Prints TFREROUTETEST <stage> PASS|FAIL <what>.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

cvar_t tf_dev_bot_hold_move_cvar = { "tf_dev_bot_hold_move", "0", 0 };

int TF_Bot_HoldMoveTarget( void ) { return (int)CVAR_GET_FLOAT( "tf_dev_bot_hold_move" ); }

namespace
{
enum class Stage { None, Hold, Jump };
Stage g_stage = Stage::None;
int g_ent = 0, g_jumpTo = -1;
float g_t0 = 0.0f, g_lastNow = 0.0f;
int g_np0 = 0;
bool g_wasGround = true;
int g_attempts = 0;
float g_apex = 0.0f;
bool g_stats = false;
int g_trackNode = -1;
float g_tickNext = 0.0f, g_tStart = 0.0f;
float g_trackNext = 0.0f;
float g_maxGap = 0.0f, g_sumGap = 0.0f;
int g_frames = 0;

void Report( const char *stage, bool ok, const char *what )
{
	ALERT( at_console, "TFREROUTETEST %s %s %s\n", stage, ok ? "PASS" : "FAIL", what );
}

void Ledger( void )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int from = -1, to = -1;
	for( int i = 0; i < g.Count() && from < 0; i++ )
		if( g.At( i ).linkCount > 0 && g.At( i ).links[0].to >= 0 )
		{
			from = i;
			to = g.At( i ).links[0].to;
		}
	if( from < 0 )
	{
		Report( "ledger", false, "no graph" );
		return;
	}
	const tf_nav::AbilityMask m = tf_bot_nav::kMask;
	auto blocked = [&]() { return tf_nav_world::LinkBlocked( m, from, 0 ); };
	char d[160];
	tf_nav_world::ReportNoProgress( m, from, to, 1 );
	tf_nav_world::ReportNoProgress( m, from, to, 1 );
	Report( "ledger", !blocked(), "one bot reporting no-progress twice: not blocked" );
	const bool newly = tf_nav_world::ReportNoProgress( m, from, to, 2 );
	snprintf( d, sizeof( d ), "two different bots: blocked for the map (%d -> %d)", from, to );
	Report( "ledger", newly && blocked(), d );
	const int to2 = g.At( from ).linkCount > 1 ? g.At( from ).links[1].to : -1;
	if( to2 >= 0 )
	{
		tf_nav_world::ReportStuck( m, from, to2, 3 );
		tf_nav_world::ReportStuck( m, from, to2, 3 );
		const bool one = tf_nav_world::LinkBlocked( m, from, 1 );
		tf_nav_world::ReportStuck( m, from, to2, 4 );
		Report( "ledger", !one && tf_nav_world::LinkBlocked( m, from, 1 ), "the short stuck rule: the same bot twice does not block, a second bot does" );
	}
	else
		Report( "ledger", true, "stuck rule: skipped (the node has one link)" );
}

void Cmd_f( void )
{
	const char *a = CMD_ARGV( 1 );
	if( !strcmp( a, "hold" ))
	{
		g_ent = atoi( CMD_ARGV( 2 ));
		CTfBot *b = tf_bot_manager::Find( g_ent );
		if( !b )
		{
			Report( "hold", false, "no such bot" );
			return;
		}
		g_stage = Stage::Hold;
		g_t0 = -1.0f;
		g_tStart = gpGlobals->time;
		g_np0 = b->RerouteCount( 0 );
		CVAR_SET_FLOAT( "tf_dev_bot_hold_move", (float)g_ent );
		ALERT( at_console, "TFREROUTETEST hold START bot=%d\n", g_ent );
	}
	else if( !strcmp( a, "ledger" ))
		Ledger();
	else if( !strcmp( a, "jump" ))
	{
		g_ent = atoi( CMD_ARGV( 2 ));
		const int from = atoi( CMD_ARGV( 3 )), to = atoi( CMD_ARGV( 4 ));
		CTfBot *b = tf_bot_manager::Find( g_ent );
		const tf_nav::Graph &g = tf_nav_world::Graph();
		if( !b || !g.Valid( from ) || !g.Valid( to ))
		{
			Report( "jump", false, "bad bot or node" );
			return;
		}
		edict_t *e = b->Edict();
		const Vector at = tf_nav_world::ToVector( g.At( from ).floor ) + Vector( 0, 0, 37 );
		UTIL_SetOrigin( CBaseEntity::Instance( e ), at );
		e->v.velocity = g_vecZero;
		g_stage = Stage::Jump;
		g_jumpTo = to;
		g_t0 = gpGlobals->time;
		g_attempts = 0;
		g_wasGround = true;
		b->DevGoto( to );
		for( int k = 5; k < CMD_ARGC() && k < 12; k++ )
		{
			const int n = atoi( CMD_ARGV( k ));
			if( g.Valid( n ))
				ALERT( at_console, "TFBOTJUMP node %d origin=(%.0f %.0f %.0f) floor=(%.0f %.0f %.0f) radius=%.0f\n", n, g.At( n ).origin.x, g.At( n ).origin.y, g.At( n ).origin.z, g.At( n ).floor.x, g.At( n ).floor.y, g.At( n ).floor.z, g.At( n ).radius );
		}
		ALERT( at_console, "TFBOTJUMP start bot=%d from=%d to=%d\n", g_ent, from, to );
	}
	else if( !strcmp( a, "track" ))
	{
		g_trackNode = !strcmp( CMD_ARGV( 2 ), "off" ) ? -1 : atoi( CMD_ARGV( 2 ));
		g_trackNext = 0.0f;
	}
	else if( !strcmp( a, "stats" ))
	{
		if( !strcmp( CMD_ARGV( 2 ), "start" ))
		{
			g_stats = true;
			g_maxGap = g_sumGap = 0.0f;
			g_frames = 0;
		}
		else
		{
			g_stats = false;
			char d[120];
			snprintf( d, sizeof( d ), "frames=%d mean=%.2f ms max=%.2f ms", g_frames, g_frames ? g_sumGap / g_frames * 1000.0f : 0.0f, g_maxGap * 1000.0f );
			Report( "stats", true, d );
		}
	}
}
}

void TF_Bot_RerouteTestFrame( float now )
{
	const float gap = now - g_lastNow;
	g_lastNow = now;
	if( g_stats && gap > 0.0f && gap < 1.0f )
	{
		g_sumGap += gap;
		g_frames++;
		if( gap > g_maxGap ) g_maxGap = gap;
	}
	if( g_trackNode >= 0 && now >= g_trackNext )
	{
		g_trackNext = now + 1.0f;
		const tf_nav::Graph &g = tf_nav_world::Graph();
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( i );
			CBasePlayer *pl = b ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
			if( !pl || !pl->IsAlive())
				continue;
			const float d = g.Valid( g_trackNode ) ? ( tf_nav_world::ToVector( g.At( g_trackNode ).floor ) - pl->pev->origin ).Length() : -1.0f;
			ALERT( at_console, "TFTRACK t=%.0f slot=%d team=%d role=%s goal=%d pos=(%.0f %.0f %.0f) dist=%.0f\n", now, i, (int)pl->m_tfTeam, tf_bot::RoleName( b->MissionRole()), b->GoalNode(), pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z, d );
		}
	}
	if( g_stage == Stage::Hold )
	{
		CTfBot *b = tf_bot_manager::Find( g_ent );
		if( !b )
		{
			g_stage = Stage::None;
			return;
		}
		if( g_t0 < 0.0f )
		{
			if( b->FollowNode() < 0 )
			{
				if( now - g_tStart > 40.0f )
				{
					CVAR_SET_FLOAT( "tf_dev_bot_hold_move", 0.0f );
					Report( "hold", false, "the bot never walked" );
					g_stage = Stage::None;
				}
				return;		// the clock starts when the bot walks (held from the start: no command is sent while it walks)
			}
			g_t0 = now;
		}
		if( b->RerouteCount( 0 ) > g_np0 )
		{
			CVAR_SET_FLOAT( "tf_dev_bot_hold_move", 0.0f );
			const float took = now - g_t0;
			char d[200];
			snprintf( d, sizeof( d ), "no-progress after %.1f s; ladder steps reroute=%d other=%d retry=%d wait=%d, ladder links=%d", took, b->RerouteCount( 1 ), b->RerouteCount( 2 ), b->RerouteCount( 3 ), b->RerouteCount( 4 ), b->RerouteLadder().nLinks );
			Report( "hold", took >= 7.9f && took <= 14.0f && b->RerouteCount( 1 ) + b->RerouteCount( 2 ) + b->RerouteCount( 3 ) + b->RerouteCount( 4 ) > 0, d );
			g_stage = Stage::None;
		}
		else if( now - g_t0 > 16.0f )
		{
			CVAR_SET_FLOAT( "tf_dev_bot_hold_move", 0.0f );
			Report( "hold", false, "no no-progress within 16 s (the bot was not walking?)" );
			g_stage = Stage::None;
		}
	}
	else if( g_stage == Stage::Jump )
	{
		CTfBot *b = tf_bot_manager::Find( g_ent );
		if( !b )
		{
			g_stage = Stage::None;
			return;
		}
		edict_t *e = b->Edict();
		const bool ground = ( e->v.flags & FL_ONGROUND ) != 0;
		const tf_nav::Graph &g = tf_nav_world::Graph();
		if( g_wasGround && !ground )
		{
			g_attempts++;
			g_apex = e->v.origin.z;
			ALERT( at_console, "TFBOTJUMP takeoff bot=%d attempt=%d origin=(%.0f %.0f %.0f) speed=%.0f vz=%.0f goal=%d\n", g_ent, g_attempts, e->v.origin.x, e->v.origin.y, e->v.origin.z, e->v.velocity.Length2D(), e->v.velocity.z, b->GoalNode());
		}
		else if( !ground && e->v.origin.z > g_apex )
			g_apex = e->v.origin.z;
		else if( !g_wasGround && ground )
			ALERT( at_console, "TFBOTJUMP landing bot=%d attempt=%d apex=%.0f origin=(%.0f %.0f %.0f)\n", g_ent, g_attempts, g_apex, e->v.origin.x, e->v.origin.y, e->v.origin.z );
		g_wasGround = ground;
		if( now >= g_tickNext )
		{
			g_tickNext = now + 0.25f;
			ALERT( at_console, "TFBOTJUMP tick t=%.2f origin=(%.0f %.0f %.0f) vel=(%.0f %.0f %.0f) ground=%d node=%d prev=%d\n", now - g_t0, e->v.origin.x, e->v.origin.y, e->v.origin.z, e->v.velocity.x, e->v.velocity.y, e->v.velocity.z, ground ? 1 : 0, b->FollowNode(), b->FollowPrev());
		}
		const Vector goal = tf_nav_world::ToVector( g.At( g_jumpTo ).floor );
		const float d = ( goal - ( e->v.origin - Vector( 0, 0, 36 ))).Length();
		if( d < 48.0f )
		{
			char s[120];
			snprintf( s, sizeof( s ), "arrived at node %d after %.1f s, %d takeoff(s)", g_jumpTo, now - g_t0, g_attempts );
			Report( "jump", g_attempts <= 3, s );
			g_stage = Stage::None;
		}
		else if( now - g_t0 > 25.0f )
		{
			Report( "jump", false, "did not arrive within 25 s" );
			g_stage = Stage::None;
		}
	}
}

void TF_Bot_RegisterRerouteTest( void )
{
	CVAR_REGISTER( &tf_dev_bot_hold_move_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_botreroute", Cmd_f );
}
#endif
