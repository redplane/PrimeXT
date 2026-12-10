/*
tf_locked_test.cpp - tf_test_locked console command (Tactical Force P15ax.3)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Runs on the ACTIVE rules class, so the same checks run in single-player (+map) and
multiplayer (listen server, +maxplayers 4). Every check prints one line: TFLOCKEDTEST <single-player|multiplayer> ok|FAIL <name>.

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
#include "gamerules/gamerules.h"
#include "tf_locked_server.h"
#include "tf_locked_rules.h"
#include <string.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	const char *side = ( g_pGameRules && g_pGameRules->IsMultiplayer()) ? "multiplayer" : "single-player";
	if( ok ) { g_passed++; ALERT( at_console, "TFLOCKEDTEST %s ok %s\n", side, name ); }
	else { g_failed++; ALERT( at_console, "TFLOCKEDTEST %s FAIL %s\n", side, name ); }
}

// a value that is not the locked one
const char *Wrong( const char *locked )
{
	return !strcmp( locked, "0" ) ? "1" : "0";
}

void Cmd_TestLocked_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFLOCKEDTEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	const int n = tf_locked_rules::Count();
	Check( n == 8, "the table has 8 rows" );

	// 1. every locked cvar is put back, with one change reported per cvar
	for( int i = 0; i < n; i++ )
		CVAR_SET_STRING( tf_locked_rules::At( i ).cvar, Wrong( tf_locked_rules::At( i ).value ));
	CVAR_SET_STRING( "mp_timelimit", "5" );	// a real value an operator would type
	const int fixed = tf_locked_server::Enforce( "test" );
	Check( fixed == n, "Enforce puts every wrong value back (one TFLOCKED line per cvar)" );
	bool allBack = true;
	for( int i = 0; i < n; i++ )
	{
		const tf_locked_rules::Row &r = tf_locked_rules::At( i );
		cvar_t *cv = CVAR_GET_POINTER( r.cvar );
		const bool same = cv && tf_locked_rules::SameValue( cv->string, r.value );
		if( !same )
			ALERT( at_console, "TFLOCKEDTEST detail %s=%s expected %s\n", r.cvar, cv && cv->string ? cv->string : "(none)", r.value );
		allBack = allBack && same;
	}
	Check( allBack, "every locked cvar reads its locked value afterwards (mp_footsteps 1, sv_aim 0, mp_falldamage 0, mp_forcerespawn 1, ...)" );
	Check( tf_locked_server::Enforce( "test" ) == 0, "a second call logs and changes nothing" );

	// 2. the same number in another spelling is not an attempt
	CVAR_SET_STRING( "mp_footsteps", "1.000000" );
	Check( tf_locked_server::Enforce( "test" ) == 0, "mp_footsteps 1.000000 is the locked value (no log line)" );

	// 3. the rules answer with the constants on the active rules class
	CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	if( pl )
	{
		pl->m_flFallVelocity = 900.0f;
		Check( g_pGameRules->FlPlayerFallDamage( pl ) == 10.0f, "fall damage is the flat 10, whatever the fall speed" );
		pl->m_flFallVelocity = 0.0f;
	}
	Check( g_pGameRules->AllowAutoTargetCrosshair() == FALSE, "auto crosshair is off" );
	Check( tf_locked_rules::kForceRespawn && tf_locked_rules::kFootsteps && !tf_locked_rules::kWeaponStay && !tf_locked_rules::kAutoCrosshair, "the rule constants are the locked values" );
	ALERT( at_console, "tf_test_locked: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Locked_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_locked", Cmd_TestLocked_f );
}

#endif // TF_DEV_TESTS
