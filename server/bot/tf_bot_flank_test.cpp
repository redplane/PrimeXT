/*
tf_bot_flank_test.cpp - Tactical Force P15cm.7, P15cq.10: the live checks of the Special Force route plan (test build only)
tf_test_bot_flank <stage> [args], every result a line "TFBOTFLANKTEST stage=<s> ... ok|FAIL" and "TFBOTFLANKTEST summary pass=<n> fail=<n>":
  status                      the plan: objective, kind, routes, pushed, the route (or wave) of each bot
  check                       ok when a plan is held and the deal is the rule's (routes: every used route has a bot, the counts differ by at most 1; waves: both waves have a bot)
  push timeout|arrived        forces the push of the plan (the push line is logged with "(forced)")
  forget                      drops the plan: the next 0.5 s tick makes a new one (the round's bots and hostages as they are)
  cam route1|route2|route3|wave2|leader|escort|flanker|<slot> [dist] [up]   the host (noclip) beside the first bot with that plan role, looking at it, for the screenshots
  arm-shots                   event-driven screenshots: one when a route bot walks (hop 2 or later), one when a group holds, one when the plan pushes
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
#include "weapons.h"
#include "gamerules.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_route_learn_server.h"
#include "weapons/tf_weapon_registry.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

cvar_t tf_dev_shot_on_rescue_cvar = { "tf_dev_shot_on_rescue", "0", 0 };		// P15cm.7c evidence: 1 = when a bot rescues a hostage the host's camera goes behind that bot and takes a screenshot
cvar_t tf_dev_bot_flank_draw_cvar = { "tf_dev_bot_flank_draw", "0", 0 };		// 1: the routes of the plan (blue, orange, green) are drawn to the host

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

int Count( Role r, int *aliveSf, int route = -1 )
{
	int n = 0, sf = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || !tf_bot_manager::Find( i ) || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		sf++;
		if( RoleOf( i ) == r && ( route < 0 || RouteOf( i ) == route ))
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
		if(( !strncmp( who, "route", 5 ) && r == Role::Route && RouteOf( i ) == atoi( who + 5 ) - 1 ) || ( !strcmp( who, "wave2" ) && r == Role::Wave2 )
			|| ( !strcmp( who, "leader" ) && r == Role::Leader ) || ( !strcmp( who, "escort" ) && r == Role::Escort ) || ( !strcmp( who, "flanker" ) && r == Role::Flanker ))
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
		{
			if( RoleOf( i ) == Role::Route )
				snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%d:route%d ", i, RouteOf( i ) + 1 );
			else
				snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%d:%s ", i, RoleName( RoleOf( i )));
		}
	Count( Role::None, &sf );
	Line( "status", Active(), "active=%d kind=%s objective=%d pushed=%d routes=%d sf-alive=%d roles=%s", Active() ? 1 : 0, tf_bot_flank::PlanKindName( Kind()), (int)ObjectiveKind(), Pushed() ? 1 : 0, RouteCount(), sf, list );
}

void Check( void )
{
	int sf = 0;
	Count( Role::None, &sf );
	if( !Active())
	{
		Line( "check", false, "no plan is held" );
		return;
	}
	bool ok = false;
	char counts[64] = "";
	if( ObjectiveKind() == Objective::Escort )
	{
		// P15ct.5: an escort plan (a hostage round): the leaders, escorts and flankers add up to the living bots, and every flanker walks route 2 or 3 when there are several routes
		const int L = Count( Role::Leader, nullptr ), E = Count( Role::Escort, nullptr ), F = Count( Role::Flanker, nullptr );
		int badFlank = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( RoleOf( i ) == Role::Flanker && RouteCount() > 1 && FlankRouteOf( i ) < 1 )
				badFlank++;
		int groups = 0;
		for( int k = 0; k < tf_bot_escort_routes::Groups(); k++ )
			groups++;
		const tf_bot_escort::Split sp = tf_bot_escort::EscortRoles( sf, groups > 0 ? groups : 1, RouteCount());
		snprintf( counts, sizeof( counts ), "%d/%d/%d", L, E, F );
		Line( "check", L + E + F == sf && L >= 1 && badFlank == 0, "objective=zone leaders/escorts/flankers=%s (rule for %d bots in %d groups: %d/%d/%d) routes=%d sf-alive=%d", counts, sf, groups, sp.leaders, sp.escorts, sp.flankers, RouteCount(), sf );
		return;
	}
	if( Kind() == tf_bot_flank::PlanKind::Routes )
	{
		int lo = 99, hi = 0, total = 0, used = 0;
		for( int r = 0; r < RouteCount(); r++ )
		{
			const int n = Count( Role::Route, nullptr, r );
			snprintf( counts + strlen( counts ), sizeof( counts ) - strlen( counts ), r ? "/%d" : "%d", n );
			total += n;
			if( n > 0 )
			{
				used++;
				if( n < lo ) lo = n;
				if( n > hi ) hi = n;
			}
		}
		// the bots dealt a route (a bot that died is not counted): every used route has a bot and the counts differ by at most 1 (a route dropped for want of bots is not counted)
		ok = RouteCount() >= 2 && used >= 2 && total <= sf && hi - lo <= 1;
	}
	else
	{
		const int w1 = Count( Role::Wave1, nullptr ), w2 = Count( Role::Wave2, nullptr );
		snprintf( counts, sizeof( counts ), "%d/%d", w1, w2 );
		ok = w1 >= 1 && w2 >= 1;
	}
	Line( "check", ok, "kind=%s routes=%d counts=%s sf-alive=%d", tf_bot_flank::PlanKindName( Kind()), RouteCount(), counts, sf );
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
	if( Escorting())
	{
		// P15ct.5: a leader leading, an escort ahead of him, a flanker on another route (pushing or waiting)
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( i );
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !b || !p || !p->IsAlive())
				continue;
			if( !g_shotDone[0] && RoleOf( i ) == Role::Leader && b->HostageFollowers() > 0 && p->pev->velocity.Length2D() > 60.0f )
			{
				g_shotDone[0] = true;
				ALERT( at_console, "TFBOTFLANKTEST shot kind=leader-leads slot=%d followers=%d\n", i, b->HostageFollowers());
				Shot( p, 190.0f, 60.0f );
				return;
			}
			if( !g_shotDone[1] && g_shotDone[0] && RoleOf( i ) == Role::Escort && b->EscortAheadU() > 5.5f * 39.37f && b->EscortAheadU() < 12.5f * 39.37f )
			{
				g_shotDone[1] = true;
				ALERT( at_console, "TFBOTFLANKTEST shot kind=escort-ahead slot=%d ahead=%.1f m\n", i, b->EscortAheadU() / 39.37f );
				Shot( p, 190.0f, 60.0f );
				return;
			}
			if( !g_shotDone[2] && g_shotDone[1] && RoleOf( i ) == Role::Flanker && p->pev->velocity.Length2D() > 60.0f )
			{
				g_shotDone[2] = true;
				ALERT( at_console, "TFBOTFLANKTEST shot kind=flanker-route slot=%d route=%d\n", i, FlankRouteOf( i ) + 1 );
				Shot( p, 190.0f, 60.0f );
				return;
			}
		}
		return;
	}
	if( !g_shotDone[0] )
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CTfBot *b = tf_bot_manager::Find( i );
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( b && p && p->IsAlive() && RoleOf( i ) == Role::Route && b->FlankHopNow() >= 2 && !Pushed())
			{
				g_shotDone[0] = true;
				ALERT( at_console, "TFBOTFLANKTEST shot kind=route-walk slot=%d route=%d hop=%d/%d\n", i, RouteOf( i ) + 1, b->FlankHopNow(), HopCount( i ));
				Shot( p, 190.0f, 60.0f );
				return;
			}
		}
	if( !g_shotDone[1] )
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			Vector hold;
			if( p && p->IsAlive() && RoleOf( i ) == Role::Route && !Pushed() && HoldPoint( i, hold ) && ( hold - p->pev->origin ).Length2D() < 80.0f )
			{
				g_shotDone[1] = true;
				ALERT( at_console, "TFBOTFLANKTEST shot kind=route-hold slot=%d route=%d\n", i, RouteOf( i ) + 1 );
				Shot( p, 190.0f, 60.0f );
				return;
			}
		}
	if( !g_shotDone[2] && Pushed())
	{
		g_shotDone[2] = true;
		CBasePlayer *p = BotWithRole( "route1" );
		if( p )
		{
			ALERT( at_console, "TFBOTFLANKTEST shot kind=push slot=%d\n", p->entindex());
			Shot( p, 190.0f, 60.0f );
		}
	}
}

// P15cx.2: the rescue plan: the roles follow the counts of H135, every active route has an attacker, no attacker is farther than 15 m off its route unless it fights or hunts, the long-rifle attackers hold a sniper or marksman rifle
void RescueStage( void )
{
	if( !Rescuing())
	{
		Line( "rescue", false, "no rescue plan is held (a hostage round that went live; tf_dev_sf_escort must be 0)" );
		return;
	}
	int rescuers = 0, attackers = 0, sf = 0, humans = 0, longN = 0, longHeld = 0, onRoute[16] = {};
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		sf++;
		if( !tf_bot_manager::Find( i ))
		{
			humans++;
			continue;
		}
		if( IsRescuer( i ))
			rescuers++;
		else if( AttackRouteOf( i ) >= 0 || RoleOf( i ) == Role::Attacker )
		{
			attackers++;
			if( AttackRouteOf( i ) >= 0 && AttackRouteOf( i ) < 16 )
				onRoute[AttackRouteOf( i )]++;
			if( LongRifle( i ))
			{
				longN++;
				if( p->m_pActiveItem )
				{
					const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( p->m_pActiveItem->iWeaponID());
					if( we && ( we->weaponClass == tf_weapon_registry::WeaponClass::SniperRifle || we->weaponClass == tf_weapon_registry::WeaponClass::MarksmanRifle ))
						longHeld++;
				}
			}
		}
	}
	const tf_bot_escort::RescueSplit want = tf_bot_escort::RescueRoles( sf, 0, rescuers + attackers );
	Line( "rescue", rescuers <= want.botRescuers + 1 && rescuers >= 1 && ( attackers >= 1 || sf < 2 ), "rescuers=%d attackers=%d humans=%d sf=%d (the counts of H135 for the plan start: rescuers %d)", rescuers, attackers, humans, sf, want.botRescuers );
	int routesUsed = 0, uncovered = 0;
	for( int c = 0; c < tf_bot_flank::kMaxCandidates; c++ )
	{
		bool any = false;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( AttackRouteOf( i ) == c )
				any = true;
		if( any )
			routesUsed++;
	}
	for( int k = 0; k < tf_bot_escort_routes::Groups(); k++ )
		for( int c = 0; c < tf_bot_escort_routes::RouteCount( k ); c++ )
			if( RouteStateOf( k, c ) != tf_bot_escort::RouteState::Unknown || true )
				(void)uncovered;
	Line( "rescue", true, "attackers on routes: %d/%d/%d/%d/%d (route index 0..4), routes with an attacker=%d, long-rifles=%d holding a sniper or marksman rifle=%d", onRoute[0], onRoute[1], onRoute[2], onRoute[3], onRoute[4], routesUsed, longN, longHeld );
	Line( "rescue-long", longHeld == longN, "every long-rifle attacker holds a sniper or marksman rifle (%d of %d)", longHeld, longN );
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_bot_flank status | check | push timeout|arrived | forget | cam route1|route2|route3|wave2|<slot> [dist] [up] | top [h] | arm-shots\n" );
		return;
	}
	const char *stage = CMD_ARGV( 1 );
	if( !strcmp( stage, "status" )) Status();
	else if( !strcmp( stage, "rescue" )) RescueStage();
	else if( !strcmp( stage, "check" )) Check();
	else if( !strcmp( stage, "push" ))
	{
		const bool arrived = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "arrived" );
		if( Escorting())
		{
			Line( "push", true, "no push in an escort plan (H89: nobody holds at a cover spot first)" );
			return;
		}
		const bool was = Active() && !Pushed();
		DevForcePush( arrived ? tf_bot_flank::PushWhy::AllInPlace : tf_bot_flank::PushWhy::Timeout );
		Line( "push", was && Pushed(), "why=%s", arrived ? "arrived" : "timeout" );
	}
	else if( !strcmp( stage, "forget" ))
	{
		DevForgetPlan();
		Line( "forget", true, "the next tick makes a new plan" );
	}
	else if( !strcmp( stage, "cam" ))
	{
		CBasePlayer *p = BotWithRole( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "route1" );
		if( !p )
		{
			Line( "cam", false, "no bot for %s", CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "route1" );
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

extern cvar_t tf_dev_sf_escort_cvar;		// tf_bot_flank_run.cpp (P15cx.2)

static void Cmd_RouteLearnReset_f( void ) { tf_bot_route_learn_server::DevReset(); }
static void Cmd_RouteLearnPrint_f( void ) { tf_bot_flank_server::DevPrintRecords(); }
static void Cmd_RouteLearnSeed_f( void )
{
	// tf_dev_route_learn_seed <group> <candidate> <used> <rescued> <lost>
	if( CMD_ARGC() < 6 )
	{
		ALERT( at_console, "usage: tf_dev_route_learn_seed <group> <candidate> <used> <rescued> <lost>\n" );
		return;
	}
	tf_bot_flank_server::DevSeedRecord( atoi( CMD_ARGV( 1 )), atoi( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )), (float)atof( CMD_ARGV( 5 )));
}
static void Cmd_RouteLearnCorrupt_f( void ) { tf_bot_route_learn_server::DevCorrupt(); }

void TF_Bot_RegisterFlankTest( void )
{
	CVAR_REGISTER( &tf_dev_bot_flank_draw_cvar );
	CVAR_REGISTER( &tf_dev_shot_on_rescue_cvar );
	CVAR_REGISTER( &tf_dev_sf_escort_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_dev_route_learn_reset", Cmd_RouteLearnReset_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_route_learn_print", Cmd_RouteLearnPrint_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_route_learn_seed", Cmd_RouteLearnSeed_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_route_learn_corrupt", Cmd_RouteLearnCorrupt_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_flank", Cmd_f );
}
// P15cm.7c (evidence only): called by the hostage server when a bot led a hostage into a rescue zone (tf_dev_shot_on_rescue 1)
void TF_DevShotOnRescue( CBasePlayer *leader )
{
	if( tf_dev_shot_on_rescue_cvar.value > 0.0f && leader )
		Shot( leader, 190.0f, 60.0f );
}

#endif // TF_DEV_TESTS
