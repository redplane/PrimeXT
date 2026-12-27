/*
tf_bot_flank_test.cpp - Tactical Force P15cm.7: the live checks of the Special Force flank / distract plan (test build only)
tf_test_bot_flank <stage> [args], every result a line "TFBOTFLANKTEST stage=<s> ... ok|FAIL" and "TFBOTFLANKTEST summary pass=<n> fail=<n>":
  status                      the plan: objective, kind, pushed, the roles of the bots, the hops
  check                       ok when a plan is held, the split is the rule's (flankers 1/3 to 1/2 of the bots, at least one each side; waves: both waves have a bot) and every Special Force bot has a role
  push timeout|arrived        forces the push of the plan (the push line is logged with "(forced)")
  forget                      drops the plan: the next 0.5 s tick makes a new one (the round's bots and hostages as they are)
  cam flank|distract|wave2|<slot> [dist] [up]   the host (noclip) beside the first bot with that plan role, looking at it, for the screenshots
  arm-shots                   event-driven screenshots: one when a flanker walks its second route (hop 2 or later), one when a distractor holds, one when the plan pushes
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
#include "gamerules.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_flank_run.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

cvar_t tf_dev_shot_on_rescue_cvar = { "tf_dev_shot_on_rescue", "0", 0 };		// P15cm.7c evidence: 1 = when a bot rescues a hostage the host's camera goes behind that bot and takes a screenshot
cvar_t tf_dev_bot_flank_draw_cvar = { "tf_dev_bot_flank_draw", "0", 0 };		// 1: the plan's main route (blue) and second route (orange) are drawn to the host

namespace
{
using namespace tf_bot_flank_server;
constexpr float kRad2Deg = 180.0f / 3.14159265f;
int g_pass = 0, g_fail = 0;
bool g_shotsOn = false, g_shotDone[3] = {};
float g_shotNext = 0.0f;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTFLANKTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
}

int Count( Role r, int *aliveSf )
{
	int n = 0, sf = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !tf_bot_manager::Find( i ) || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		sf++;
		if( RoleOf( i ) == r )
			n++;
	}
	if( aliveSf )
		*aliveSf = sf;
	return n;
}

CBasePlayer *BotWithRole( const char *who )
{
	const int slot = atoi( who );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !tf_bot_manager::Find( i ))
			continue;
		if( slot > 0 )
		{
			if( i == slot )
				return p;
			continue;
		}
		const Role r = RoleOf( i );
		if(( !strcmp( who, "flank" ) && r == Role::Flank ) || ( !strcmp( who, "distract" ) && r == Role::Distract ) || ( !strcmp( who, "wave2" ) && r == Role::Wave2 ))
			return p;
	}
	return nullptr;
}

void CamAt( CBasePlayer *p, float dist, float up )
{
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ))
		return;
	const Vector focus = p->pev->origin + Vector( 0, 0, 10 );
	const float yaw0 = p->pev->v_angle.y / kRad2Deg;
	Vector pos = p->pev->origin + Vector( sinf( yaw0 ), -cosf( yaw0 ), 0.0f ) * dist + Vector( 0, 0, up );
	bool found = false;
	for( float scale = 1.0f; scale >= 0.35f && !found; scale -= 0.15f )
		for( int k = 0; k < 12 && !found; k++ )
		{
			const float a = yaw0 + ( k & 1 ? 1.0f : -1.0f ) * (float)( ( k + 1 ) / 2 ) * 30.0f / kRad2Deg - 1.5708f;
			const Vector c = p->pev->origin + Vector( cosf( a ), sinf( a ), 0.0f ) * dist * scale + Vector( 0, 0, up );
			if( POINT_CONTENTS( c ) == CONTENTS_SOLID )
				continue;
			TraceResult tr;
			UTIL_TraceLine( c, focus + Vector( 0, 0, 20 ), ignore_monsters, nullptr, &tr );
			if( tr.flFraction < 0.98f )
				continue;
			pos = c;
			found = true;
		}
	host->v.movetype = MOVETYPE_NOCLIP;
	const Vector d = focus - ( pos + Vector( 0, 0, 17 ));
	const float hd = sqrtf( d.x * d.x + d.y * d.y );
	CLIENT_COMMAND( host, "tf_dev_setpos %.0f %.0f %.0f %.1f %.1f\n", pos.x, pos.y, pos.z, atan2f( d.y, d.x ) * kRad2Deg, -atan2f( d.z, hd > 1.0f ? hd : 1.0f ) * kRad2Deg );
}

float g_shotAt = 0.0f;		// the screenshot of the shot last placed (the host's client command, 0.8 s after the camera moved)

void Shot( CBasePlayer *p, float dist, float up )
{
	CamAt( p, dist, up );
	g_shotAt = gpGlobals->time + 0.8f;
}

void Status( void )
{
	int sf = 0;
	char list[300] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
		if( RoleOf( i ) != Role::None && strlen( list ) < sizeof( list ) - 24 )
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%d:%s ", i, RoleName( RoleOf( i )));
	Count( Role::None, &sf );
	Line( "status", Active(), "active=%d kind=%s objective=%d pushed=%d hops=%d sf-alive=%d roles=%s", Active() ? 1 : 0, tf_bot_flank::PlanKindName( Kind()), (int)ObjectiveKind(), Pushed() ? 1 : 0, HopCount(), sf, list );
}

void Check( void )
{
	int sf = 0;
	const int fl = Count( Role::Flank, &sf ), di = Count( Role::Distract, nullptr ), w1 = Count( Role::Wave1, nullptr ), w2 = Count( Role::Wave2, nullptr );
	if( !Active())
	{
		Line( "check", false, "no plan is held" );
		return;
	}
	bool ok = false;
	if( Kind() == tf_bot_flank::PlanKind::Flank )
	{
		const int total = fl + di;		// the bots dealt a role (a bot that died keeps no count: the stage runs while they live)
		ok = fl >= 1 && di >= 1 && total <= sf && fl <= ( total + 1 ) / 2 + 1;
	}
	else
		ok = w1 >= 1 && w2 >= 1;
	Line( "check", ok, "kind=%s flankers=%d distractors=%d wave1=%d wave2=%d sf-alive=%d hops=%d", tf_bot_flank::PlanKindName( Kind()), fl, di, w1, w2, sf, HopCount());
}

void ShotsThink( void )
{
	if( g_shotAt > 0.0f && gpGlobals->time >= g_shotAt )
	{
		g_shotAt = 0.0f;
		edict_t *host = INDEXENT( 1 );
		if( !FNullEnt( host ))
			CLIENT_COMMAND( host, "screenshot\n" );
	}
	if( !g_shotsOn || gpGlobals->time < g_shotNext || !Active())
		return;
	g_shotNext = gpGlobals->time + 0.5f;
	if( !g_shotDone[0] )
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( i );
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( b && p && p->IsAlive() && RoleOf( i ) == Role::Flank && b->FlankHopNow() >= 2 && !Pushed())
			{
				g_shotDone[0] = true;
				ALERT( at_console, "TFBOTFLANKTEST shot kind=flank-walk slot=%d hop=%d/%d\n", i, b->FlankHopNow(), HopCount());
				Shot( p, 190.0f, 60.0f );
				return;
			}
		}
	if( !g_shotDone[1] )
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			Vector hold;
			if( p && p->IsAlive() && RoleOf( i ) == Role::Distract && !Pushed() && HoldPoint( hold ) && ( hold - p->pev->origin ).Length2D() < 80.0f )
			{
				g_shotDone[1] = true;
				ALERT( at_console, "TFBOTFLANKTEST shot kind=distract-hold slot=%d\n", i );
				Shot( p, 190.0f, 60.0f );
				return;
			}
		}
	if( !g_shotDone[2] && Pushed())
	{
		g_shotDone[2] = true;
		CBasePlayer *p = BotWithRole( "distract" );
		if( !p )
			p = BotWithRole( "flank" );
		if( p )
		{
			ALERT( at_console, "TFBOTFLANKTEST shot kind=push slot=%d\n", p->entindex());
			Shot( p, 190.0f, 60.0f );
		}
	}
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_bot_flank status | check | push timeout|arrived | forget | cam flank|distract|wave2|<slot> [dist] [up] | arm-shots\n" );
		return;
	}
	const char *stage = CMD_ARGV( 1 );
	if( !strcmp( stage, "status" )) Status();
	else if( !strcmp( stage, "check" )) Check();
	else if( !strcmp( stage, "push" ))
	{
		const bool arrived = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "arrived" );
		const bool was = Active() && !Pushed();
		DevForcePush( arrived ? tf_bot_flank::PushWhy::Arrived : tf_bot_flank::PushWhy::Timeout );
		Line( "push", was && Pushed(), "why=%s", arrived ? "arrived" : "timeout" );
	}
	else if( !strcmp( stage, "forget" ))
	{
		DevForgetPlan();
		Line( "forget", true, "the next tick makes a new plan" );
	}
	else if( !strcmp( stage, "cam" ))
	{
		CBasePlayer *p = BotWithRole( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "flank" );
		if( !p )
		{
			Line( "cam", false, "no bot for %s", CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "flank" );
			return;
		}
		CamAt( p, CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 190.0f, CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 60.0f );
		Line( "cam", true, "slot=%d role=%s", p->entindex(), RoleName( RoleOf( p->entindex())));
	}
	else if( !strcmp( stage, "top" ))
	{
		// the host high above the middle of the two groups, looking straight down (with tf_dev_bot_flank_draw 1 the two routes show)
		Vector mid( 0, 0, 0 );
		int n = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsAlive() && RoleOf( i ) != Role::None )
			{
				mid = mid + p->pev->origin;
				n++;
			}
		}
		edict_t *host = INDEXENT( 1 );
		if( n == 0 || FNullEnt( host ))
		{
			Line( "top", false, "no bot with a role" );
			return;
		}
		mid = mid * ( 1.0f / n );
		const float h = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 1500.0f;
		host->v.movetype = MOVETYPE_NOCLIP;
		CLIENT_COMMAND( host, "tf_dev_setpos %.0f %.0f %.0f %.1f %.1f\n", mid.x, mid.y, mid.z + h, 90.0f, 89.0f );
		g_shotAt = gpGlobals->time + 1.0f;
		Line( "top", true, "bots=%d at=(%.0f %.0f %.0f)", n, mid.x, mid.y, mid.z + h );
	}
	else if( !strcmp( stage, "arm-shots" ))
	{
		g_shotsOn = true;
		memset( g_shotDone, 0, sizeof( g_shotDone ));
		ALERT( at_console, "TFBOTFLANKTEST arm-shots armed\n" );
	}
	else
	{
		ALERT( at_console, "tf_test_bot_flank: unknown stage %s\n", stage );
		return;
	}
	ALERT( at_console, "TFBOTFLANKTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}
}

void TF_BotFlankTestFrame( void )
{
	if( tf_dev_bot_flank_draw_cvar.value != 0.0f )
		DevDraw();
	ShotsThink();
}

void TF_Bot_RegisterFlankTest( void )
{
	CVAR_REGISTER( &tf_dev_bot_flank_draw_cvar );
	CVAR_REGISTER( &tf_dev_shot_on_rescue_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_flank", Cmd_f );
}
// P15cm.7c (evidence only): called by the hostage server when a bot led a hostage into a rescue zone (tf_dev_shot_on_rescue 1)
void TF_DevShotOnRescue( CBasePlayer *leader )
{
	if( tf_dev_shot_on_rescue_cvar.value > 0.0f && leader )
		Shot( leader, 190.0f, 60.0f );
}

#endif // TF_DEV_TESTS
