/*
tf_ghost_selftest.cpp - tf_ghost_selftest console command (Tactical Force P15cf.2)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure Ghost rules (game_shared/tf_ghost_rules.h) against the Create server map rule. P15cf.6 to P15cf.8 add to it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_ghost_rules.h"
#include "tf_create_server.h"
#include "tf_game_mode.h"

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestMapRule( void )
{
	const char *const maps[] = { "de_dust2_cz", "DE_Nuke", "cs_office", "CS_Italy", "as_oilrig", "AS_x", "fy_iceworld", "aim_map", "crossfire", "tf_arena", "", nullptr };
	const bool want[] = { true, true, true, true, true, true, false, false, false, false, false, false };
	bool ok = true, agree = true;
	for( int i = 0; i < 12; i++ )
	{
		ok = ok && tf_ghost_rules::MapAllowsGhost( maps[i] ) == want[i];
		agree = agree && tf_ghost_rules::MapAllowsGhost( maps[i] ) == tf_create_server::MapFits( tf_create_server::GamePlay::Ghost, maps[i] );
	}
	Check( ok, "MapAllowsGhost: de_ cs_ as_ (any case) yes; fy_ aim_ others empty nullptr no" );
	Check( agree, "MapAllowsGhost agrees with MapFits( Ghost ) over 12 names" );
}

// Ghost's round rules per map prefix: the mission of the prefix, the same as Default (decision 15)
void TestMissions( void )
{
	using namespace tf_game_mode;
	Check( Resolve( "ghost", "de_x", true ).mode == Mode::BombDefuse && Resolve( "", "de_x", true ).mode == Mode::BombDefuse, "Ghost on de_: the Default bomb defuse mission" );
	Check( Resolve( "ghost", "as_x", true ).mode == Mode::VipAssassination && Resolve( "", "as_x", true ).mode == Mode::VipAssassination, "Ghost on as_: the Default VIP mission" );
	Check( Resolve( "ghost", "cs_x", true ).mode == Mode::Elimination && Resolve( "", "cs_x", true ).mode == Mode::Elimination, "Ghost on cs_: elimination as Default" );
	Check( PlaysTeamRounds( Resolve( "ghost", "de_x", true ).mode ) && PlaysTeamRounds( Resolve( "ghost", "as_x", true ).mode ) && PlaysTeamRounds( Resolve( "ghost", "cs_x", true ).mode ), "Ghost plays team rounds on every fitting map" );
}

void GhostSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestMapRule();
	TestMissions();
	gEngfuncs.Con_Printf( "tf_ghost_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Ghost_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_ghost_selftest", GhostSelfTest_f );
}

#endif // TF_DEV_TESTS
