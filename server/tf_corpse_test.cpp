/*
tf_corpse_test.cpp - tf_test_corpse (Tactical Force P15bm.1)
Compiled only when TF_DEV_TESTS is defined. Usage: tf_test_corpse            (needs a living player 1; leaves 5 body copies of him in the ring)
                                                   tf_test_corpse check      (about 3 s after the first step: the timed copy is hidden)
Checks the mode's CorpseStayTime (5 in team deathmatch / free-for-all, < 0 elsewhere), that a timed copy gets its think, that a reused ring slot
loses the older timer, and that the timed copy gets EF_NODRAW. Prints TFCORPSETEST PASS|FAIL <what> and a summary line.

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
#include "gamerules/tf_mode.h"
#include "tf_game_mode.h"
#include <math.h>

extern CBaseEntity *CopyToBodyQue( CBaseEntity *pCorpse, float hideAt );

namespace
{
int g_passed, g_failed;
EHANDLE g_timed;
float g_timedHideAt;
Vector g_timedOrigin;

void Check( bool ok, const char *what )
{
	( ok ? g_passed : g_failed )++;
	ALERT( at_console, "TFCORPSETEST %s %s\n", ok ? "PASS" : "FAIL", what );
}

void Summary( void )
{
	ALERT( at_console, "TFCORPSETEST summary passed=%d failed=%d\n", g_passed, g_failed );
}

void Cmd_TestCorpse_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules || !g_pGameRules->IsMultiplayer() )
	{
		ALERT( at_console, "tf_test_corpse: multiplayer only (single-player makes no player body copy)\n" );
		return;
	}
	if( CMD_ARGC() > 1 && !strcmp( CMD_ARGV( 1 ), "check" ))
	{
		CBaseEntity *t = g_timed;
		if( !t )
		{
			ALERT( at_console, "tf_test_corpse check: run tf_test_corpse first\n" );
			return;
		}
		Check( gpGlobals->time >= g_timedHideAt, "the check runs after the hide time" );
		if( ( t->pev->origin - g_timedOrigin ).Length() > 16.0f )
		{
			// a death in the meantime took the slot over (4-slot ring): its own timer rules now
			ALERT( at_console, "TFCORPSETEST SKIP the timed slot was reused by a later death (ring of 4), run the test again\n" );
			Summary();
			return;
		}
		Check(( t->pev->effects & EF_NODRAW ) != 0, "the timed copy is hidden (EF_NODRAW) once its time has passed" );
		Check( t->pev->nextthink == 0.0f, "the hidden copy has no pending think" );
		Summary();
		return;
	}
	CBaseEntity *pl = UTIL_PlayerByIndex( 1 );
	if( !pl || !pl->IsPlayer() || !pl->IsAlive() )
	{
		ALERT( at_console, "tf_test_corpse: needs a living player 1\n" );
		return;
	}
	ITfGameMode *mode = g_pGameRules->Mode();
	const bool timedMode = mode->Kind() == tf_game_mode::Mode::TeamDeathmatch || mode->Kind() == tf_game_mode::Mode::FreeForAll;
	Check( timedMode ? mode->CorpseStayTime() == 5.0f : mode->CorpseStayTime() < 0.0f, timedMode ? "CorpseStayTime is 5 s in team deathmatch / free-for-all" : "CorpseStayTime is negative (bodies stay) in this mode" );

	// a timed copy, then three keep-copies, then the 4th keep-copy reuses the first slot
	CBaseEntity *first = CopyToBodyQue( pl, gpGlobals->time + 1.0f );
	Check( first && fabsf( first->pev->nextthink - ( gpGlobals->time + 1.0f )) < 0.01f && !( first->pev->effects & EF_NODRAW ), "a timed copy is visible and has its think at the hide time" );
	CBaseEntity *slots[4] = { first, NULL, NULL, NULL };
	for( int i = 1; i < 4; i++ )
		slots[i] = CopyToBodyQue( pl, -1.0f );
	CBaseEntity *reused = CopyToBodyQue( pl, -1.0f );
	Check( reused == first, "the fourth copy after it reuses the same ring slot" );
	Check( reused && reused->pev->nextthink == 0.0f && !( reused->pev->effects & EF_NODRAW ), "the reused slot lost the older timer and is visible" );

	// a timed copy for the delayed step
	g_timed = CopyToBodyQue( pl, gpGlobals->time + 2.0f );
	g_timedHideAt = gpGlobals->time + 2.0f;
	g_timedOrigin = g_timed ? g_timed->pev->origin : g_vecZero;
	ALERT( at_console, "tf_test_corpse: run 'tf_test_corpse check' in 3 s\n" );
	Summary();
}
}

void TF_Corpse_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_corpse", Cmd_TestCorpse_f );
}

#else
void TF_Corpse_RegisterTest( void ) {}
#endif
