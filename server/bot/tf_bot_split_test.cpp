/*
tf_bot_split_test.cpp - Tactical Force P15bb.4: the live checks of the bot team split (test build only)
tf_test_botsplit <stage> [args], every result a line "TFBOTSPLITTEST stage=<s> ... ok|FAIL":
  dump                                         the map's experience table (both teams, every target)
  inject <sf|rebel> <target> <event> <n>       adds events: death plant defuse explode attackednoplant escape vipkill (target: A, B, ... or 0, 1 ...)
  decide                                       the Special Force decision for the experience now and the living bots: ok when the counts add up to the bots
  deal                                         ok when every non-Rusher Special Force bot's DefendSite matches this round's allocation, and every Rebel of the split group has its second site
  vzone <x> <y> <z> <r>                        a virtual second escape zone for the decision only (as_ maps with one zone); vzone off removes it
  zones                                        the Rebel guards of a VIP round: each guard's zone and its distance to the zone centre
tf_dev_bot_vzone <x> <y> <z> <r>               the same as vzone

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
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_split.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

cvar_t tf_dev_bot_attack_even_cvar = { "tf_dev_bot_attack_even", "0", 0 };

namespace
{
void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[320];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTSPLITTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

int TargetArg( const char *a )
{
	if( a[0] >= 'A' && a[0] <= 'D' && !a[1] )
		return a[0] - 'A';
	return atoi( a );
}

void SetVZone( int argc )
{
	if( argc > 2 && !strcmp( CMD_ARGV( 2 ), "off" ))
	{
		tf_bot_map::SetVirtualZone( false, g_vecZero, 0.0f );
		Line( "vzone", true, "off" );
		return;
	}
	Vector c;
	float r = 128.0f;
	if( argc > 2 && !strcmp( CMD_ARGV( 2 ), "here" ))
	{
		// the virtual zone at the host's feet (a reachable spot on any map)
		CBasePlayer *h = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		if( !h )
			return;
		c = h->pev->origin;
		if( argc > 3 )
			r = (float)atof( CMD_ARGV( 3 ));
	}
	else if( argc < 6 )
	{
		ALERT( at_console, "usage: vzone <x> <y> <z> <r> | vzone here [r] | vzone off\n" );
		return;
	}
	else
	{
		c = Vector( (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )));
		r = (float)atof( CMD_ARGV( 5 ));
	}
	tf_bot_map::SetVirtualZone( true, c, r );
	Line( "vzone", tf_bot_map::VipZoneCount() >= 2, "zones=%d centre=%.0f,%.0f,%.0f", tf_bot_map::VipZoneCount(), c.x, c.y, c.z );
}

void Cmd_TestBotSplit_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_botsplit dump | inject <sf|rebel> <target> <event> <n> | decide | deal | vzone <x> <y> <z> <r> | zones\n" );
		return;
	}
	const char *stage = CMD_ARGV( 1 );
	tf_bot::TargetExperience &e = tf_bot_team::DevExperience();
	if( !strcmp( stage, "vzone" ))
	{
		SetVZone( CMD_ARGC());
		return;
	}
	if( !strcmp( stage, "dump" ))
	{
		for( int t = 0; t < e.targets; t++ )
		{
			const tf_bot::TeamExp &r = e.team[0][t], &s = e.team[1][t];
			Line( "dump", true, "target=%d rounds=%d loss-sf=%.2f loss-rebel=%.2f rebel(d=%.2f ed=%.2f pl=%.2f ex=%.2f np=%.2f vk=%.2f) sf(d=%.2f ed=%.2f df=%.2f esc=%.2f pr=%.2f)", t, e.rounds,
				tf_bot::LossScore( e, 1, t ), tf_bot::LossScore( e, 0, t ), r.deaths, r.enemyDeaths, r.plants, r.explosions, r.attackedNoPlant, r.vipKills, s.deaths, s.enemyDeaths, s.defuses, s.escapes, s.presence );
		}
		if( e.targets == 0 )
			Line( "dump", true, "no experience yet (a single target or no mission)" );
		return;
	}
	if( !strcmp( stage, "inject" ))
	{
		if( CMD_ARGC() < 6 )
		{
			ALERT( at_console, "usage: inject <sf|rebel> <target> <event> <n>\n" );
			return;
		}
		const int team = !strcmp( CMD_ARGV( 2 ), "sf" ) ? 1 : 0;
		const int target = TargetArg( CMD_ARGV( 3 ));
		const float n = (float)atof( CMD_ARGV( 5 ));
		int ev = -1;
		for( int i = 0; i <= (int)tf_bot::ExpEvent::VipKill; i++ )
			if( !_stricmp( CMD_ARGV( 4 ), tf_bot::ExpEventName( (tf_bot::ExpEvent)i )))
				ev = i;
		const bool ok = ev >= 0 && target >= 0 && target < e.targets;
		if( ok )
			tf_bot::AddEvent( e, team, target, (tf_bot::ExpEvent)ev, n );
		Line( "inject", ok, "team=%s target=%d event=%s n=%.1f loss-sf=%.2f loss-rebel=%.2f", team ? "sf" : "rebel", target, CMD_ARGV( 4 ), n, ok ? tf_bot::LossScore( e, 1, target ) : 0.0f, ok ? tf_bot::LossScore( e, 0, target ) : 0.0f );
		return;
	}
	if( !strcmp( stage, "decide" ))
	{
		int bots = 0;
		bool reach[tf_bot::kMaxSites];
		for( int i = 0; i < tf_bot::kMaxSites; i++ )
			reach[i] = true;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			CTfBot *b = tf_bot_manager::Find( i );
			if( p && p->IsPlayer() && p->IsAlive() && b && p->m_tfTeam == tf_teams::Team::SpecialForce && b->Personality() != tf_bot::Personality::Rusher )
				bots++;
		}
		tf_bot::DefenceIn in = { &e, 1, e.targets, reach, bots };
		const tf_bot::DefenceOut o = tf_bot::DecideDefence( in );
		int sum = 0;
		char al[96] = "";
		int len = 0;
		for( int t = 0; t < e.targets; t++ )
		{
			sum += o.count[t];
			len += snprintf( al + len, sizeof( al ) - len, "%s%d:%d", t ? "," : "", t, o.count[t] );
		}
		Line( "decide", e.targets > 0 && sum == bots, "mode=%s bots=%d alloc=%s top=%d", tf_bot::SplitModeName( o.mode ), bots, al, o.top );
		return;
	}
	if( !strcmp( stage, "deal" ))
	{
		int count[tf_bot::kMaxSites], n = 0;
		if( !tf_bot_team::DevAlloc( count, &n, true ))
		{
			Line( "deal", false, "no Special Force decision this round yet" );
			return;
		}
		int actual[tf_bot::kMaxSites] = {}, rushers = 0, second = 0, bad = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			CTfBot *b = tf_bot_manager::Find( i );
			if( !p || !p->IsPlayer() || !p->IsAlive() || !b )
				continue;
			if( p->m_tfTeam == tf_teams::Team::SpecialForce )
			{
				const int d = tf_bot_team::DefendSite( i );
				if( b->Personality() == tf_bot::Personality::Rusher )
					rushers++;
				else if( d >= 0 && d < n )
					actual[d]++;
			}
			else if( p->m_tfTeam == tf_teams::Team::Rebel )
			{
				const int a = tf_bot_team::DevAttackSite( i );
				if( a >= 0 )
				{
					second++;
					if( !tf_bot_team::BombKnown() && i != tf_bot_team::CarrierIndex() && i != tf_bot_team::Fetcher() && tf_bot_team::PlanSiteFor( i, false ) != a )
						bad++;
				}
			}
		}
		// rotation (the C4 nearZ a site) moves defenders: the check is made right after the live phase starts
		bool same = true;
		char al[96] = "", ac[96] = "";
		int l1 = 0, l2 = 0;
		for( int t = 0; t < n; t++ )
		{
			if( actual[t] != count[t] )
				same = false;
			l1 += snprintf( al + l1, sizeof( al ) - l1, "%s%d", t ? "," : "", count[t] );
			l2 += snprintf( ac + l2, sizeof( ac ) - l2, "%s%d", t ? "," : "", actual[t] );
		}
		// a dealt bot who has died since is not counted: the check holds when nobody is over his share and, with every bot alive, the counts are equal
		int want = 0, got = 0;
		bool under = true;
		for( int t = 0; t < n; t++ )
		{
			want += count[t];
			got += actual[t];
			if( actual[t] > count[t] )
				under = false;
		}
		if( got < want )
			same = under;
		Line( "deal", same && bad == 0, "alloc=%s dealt=%s rushers=%d rebel-second-group=%d", al, ac, rushers, second );
		return;
	}
	if( !strcmp( stage, "zones" ))
	{
		int guards = 0, nearZ = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			const int z = tf_bot_team::GuardZone( i );
			if( !p || !p->IsPlayer() || z < 0 )
				continue;
			guards++;
			const int zn = tf_bot_map::VipZoneNodeOf( z );
			const float d = zn >= 0 ? ( tf_bot_map::Floor( zn ) - p->pev->origin ).Length() : -1.0f;		// to the node the guard walks to
			if( p->IsAlive() && d >= 0.0f && d < 250.0f )
				nearZ++;
			ALERT( at_console, "TFBOTSPLITTEST stage=zones slot=%d zone=%d dist=%.0f alive=%d\n", i, z, d, p->IsAlive() ? 1 : 0 );
		}
		Line( "zones", guards > 0, "guards=%d nearZ=%d zones=%d", guards, nearZ, tf_bot_map::VipZoneCount());
		return;
	}
	ALERT( at_console, "tf_test_botsplit: unknown stage %s\n", stage );
}

void Cmd_VZone_f( void )
{
	if( CMD_ARGC() < 5 )
	{
		ALERT( at_console, "usage: tf_dev_bot_vzone <x> <y> <z> <r> | off\n" );
		return;
	}
	const Vector c( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )));
	tf_bot_map::SetVirtualZone( true, c, (float)atof( CMD_ARGV( 4 )));
	Line( "vzone", tf_bot_map::VipZoneCount() >= 2, "zones=%d", tf_bot_map::VipZoneCount());
}
}

void TF_Bot_RegisterSplitTest( void )
{
	CVAR_REGISTER( &tf_dev_bot_attack_even_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_botsplit", Cmd_TestBotSplit_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_vzone", Cmd_VZone_f );
}
#endif // TF_DEV_TESTS
