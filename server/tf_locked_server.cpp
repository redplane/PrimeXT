/*
tf_locked_server.cpp - Tactical Force P15ax.3: see tf_locked_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "gamerules/gamerules.h"
#include "tf_locked_server.h"
#include "tf_locked_rules.h"
#include <string.h>

namespace tf_locked_server
{
int Enforce( const char *when )
{
	const bool silent = when && !strcmp( when, "init" );
	int fixed = 0;
	for( int i = 0; i < tf_locked_rules::Count(); i++ )
	{
		const tf_locked_rules::Row &row = tf_locked_rules::At( i );
		cvar_t *cv = CVAR_GET_POINTER( row.cvar );
		if( !cv )
			continue;
		if( tf_locked_rules::SameValue( cv->string, row.value ))
			continue;
		if( !silent )
			ALERT( at_console, "TFLOCKED cvar=%s tried=\"%s\" kept=%s when=%s\n", row.cvar, cv->string ? cv->string : "", row.value, when ? when : "" );
		CVAR_SET_STRING( row.cvar, row.value );
		fixed++;
	}
	return fixed;
}

void LogServer( void )
{
	// P15ax.4: what the server was started with (the Create server form sets these cvars)
	const char *pw = CVAR_GET_STRING( "sv_password" );
	ALERT( at_console, "TFSERVER hostname=\"%s\" password=%s maxplayers=%d public=%d mode=%s target=%s\n", CVAR_GET_STRING( "hostname" ), ( pw && pw[0] && strcmp( pw, "none" )) ? "set" : "empty",
		(int)CVAR_GET_FLOAT( "maxplayers" ), (int)CVAR_GET_FLOAT( "public" ), CVAR_GET_STRING( "tf_mode" )[0] ? CVAR_GET_STRING( "tf_mode" ) : "default", CVAR_GET_STRING( "tf_rounds_target" ));
}

#ifdef TF_DEV_TESTS
static bool g_capture = false;
static int g_captured = 0;
void CaptureMatchEnd( bool on ) { g_capture = on; }
int CapturedMatchEnds( void ) { return g_captured; }
void ClearCapturedMatchEnds( void ) { g_captured = 0; }
#endif

void RequestMatchEnd( const char *who )
{
#ifdef TF_DEV_TESTS
	if( g_capture )
	{
		g_captured++;
		ALERT( at_console, "TFMATCH handover mode=%s captured=1\n", who ? who : "" );
		return;
	}
#endif
	ALERT( at_console, "TFMATCH handover mode=%s\n", who ? who : "" );
	if( g_pGameRules )
		g_pGameRules->EndMultiplayerGame();
}
}
