/*
tf_vip_test.cpp - Tactical Force P15ba.1: tf_test_vip and tf_dev_vip_draw (test build only)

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
#include "tf_vip_test.h"
#include "tf_vip_zone.h"
#include "weapons.h"
#include "gamerules/tf_vip_mode.h"

#ifdef TF_DEV_TESTS
static cvar_t tf_dev_vip_draw_cvar = { "tf_dev_vip_draw", "0", 0 };	// 1: the escape zone boxes drawn as beams, refreshed once a second

static void Cmd_TestVip_f( void )
{
	const char *what = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "status";
	const char *mode = g_pGameRules && g_pGameRules->Mode() ? tf_game_mode::Name( g_pGameRules->Mode()->Kind()) : "none";
	if( !strcmp( what, "zone" ))
	{
		Vector mn, mx;
		const int n = tf_vip_zone::Count();
		for( int i = 0; i < n; i++ )
			if( tf_vip_zone::Bounds( i, mn, mx ))
				ALERT( at_console, "TFVIP zone %d mins=(%.0f %.0f %.0f) maxs=(%.0f %.0f %.0f)\n", i, mn.x, mn.y, mn.z, mx.x, mx.y, mx.z );
		if( n == 0 )
			ALERT( at_console, "TFVIP zone none\n" );
	}
	else if( !strcmp( what, "start" ))
	{
		CBaseEntity *s = tf_vip_zone::Start();
		if( s )
			ALERT( at_console, "TFVIP start origin=(%.0f %.0f %.0f)\n", s->pev->origin.x, s->pev->origin.y, s->pev->origin.z );
		else
			ALERT( at_console, "TFVIP start none\n" );
	}
	else if( !strcmp( what, "status" ))
	{
		ALERT( at_console, "TFVIP status mode=%s zones=%d starts=%d map=%s\n", mode, tf_vip_zone::Count(), tf_vip_zone::StartCount(), STRING( gpGlobals->mapname ));
		if( !tf_vip_mode::RunTestStage( what ))
			ALERT( at_console, "TFVIPTEST %s status: ok mode=%s (no VIP round, no VIP)\n", gpGlobals->maxClients > 1 ? "multiplayer" : "single-player", mode );
	}
	else if( !tf_vip_mode::RunTestStage( what ))
		ALERT( at_console, "TFVIPTEST %s %s: FAIL not a VIP round (mode=%s)\n", gpGlobals->maxClients > 1 ? "multiplayer" : "single-player", what, mode );
}

// box beams: the 12 edges of every zone, sent to the listen-server host once a second (a beam lives 1.2 s)
static void DrawBox( edict_t *host, const Vector &mn, const Vector &mx )
{
	const Vector c[8] = { Vector( mn.x, mn.y, mn.z ), Vector( mx.x, mn.y, mn.z ), Vector( mx.x, mx.y, mn.z ), Vector( mn.x, mx.y, mn.z ),
		Vector( mn.x, mn.y, mx.z ), Vector( mx.x, mn.y, mx.z ), Vector( mx.x, mx.y, mx.z ), Vector( mn.x, mx.y, mx.z ) };
	const int e[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
	for( int i = 0; i < 12; i++ )
	{
		MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, nullptr, host );
			WRITE_BYTE( TE_BEAMPOINTS );
			WRITE_COORD( c[e[i][0]].x ); WRITE_COORD( c[e[i][0]].y ); WRITE_COORD( c[e[i][0]].z );
			WRITE_COORD( c[e[i][1]].x ); WRITE_COORD( c[e[i][1]].y ); WRITE_COORD( c[e[i][1]].z );
			WRITE_SHORT( g_sModelIndexLaser );
			WRITE_BYTE( 0 );	// frame start
			WRITE_BYTE( 10 );	// framerate
			WRITE_BYTE( 12 );	// life (0.1 s units)
			WRITE_BYTE( 8 );	// width
			WRITE_BYTE( 0 );	// noise
			WRITE_BYTE( 80 ); WRITE_BYTE( 255 ); WRITE_BYTE( 80 );	// green
			WRITE_BYTE( 255 );	// brightness
			WRITE_BYTE( 10 );	// speed
		MESSAGE_END();
	}
}
#endif

namespace tf_vip_test
{
void Think( void )
{
#ifdef TF_DEV_TESTS
	static float s_next = 0.0f;
	if( tf_dev_vip_draw_cvar.value == 0.0f || gpGlobals->time < s_next || IS_DEDICATED_SERVER())
		return;
	s_next = gpGlobals->time + 1.0f;
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ) || !( host->v.flags & FL_CLIENT ))
		return;
	Vector mn, mx;
	for( int i = 0; tf_vip_zone::Bounds( i, mn, mx ); i++ )
		DrawBox( host, mn, mx );
#endif
}

void Register( void )
{
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_vip_draw_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_vip", Cmd_TestVip_f );
#endif
}
}
