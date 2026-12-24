/*
tf_player_body_selftest.cpp - tf_player_body_selftest console command (Tactical Force P15ci.7)
Compiled only when TF_DEV_TESTS is defined. Exercises game_shared/tf_player_body.h: the client forces the helmet body only on the stock player model, never on a Tactical Force one
(a zombie drawn with body 1 wore the C4 backpack).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_player_body.h"

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void PlayerBodySelfTest_f( void )
{
	g_passed = g_failed = 0;
	Check( tf_player_body::ForcesHelmet( "models/player.mdl" ), "ForcesHelmet: the stock Half-Life player model keeps the helmet hack" );
	Check( !tf_player_body::ForcesHelmet( "models/player/zombie/zombie.mdl" ), "ForcesHelmet: the zombie keeps the body it was sent (no C4 backpack)" );
	Check( !tf_player_body::ForcesHelmet( "models/player/terror/terror.mdl" ), "ForcesHelmet: terror keeps its body" );
	Check( !tf_player_body::ForcesHelmet( "models/player/sas/sas.mdl" ), "ForcesHelmet: sas keeps its body" );
	Check( !tf_player_body::ForcesHelmet( "models/player/vip/vip.mdl" ), "ForcesHelmet: vip keeps its body" );
	Check( !tf_player_body::ForcesHelmet( "models/player/gordon/gordon.mdl" ) && !tf_player_body::ForcesHelmet( "models/player/helmet/helmet.mdl" ), "ForcesHelmet: any other player model keeps its body" );
	Check( !tf_player_body::ForcesHelmet( "" ) && !tf_player_body::ForcesHelmet( nullptr ), "ForcesHelmet: an empty or missing name forces nothing" );
	gEngfuncs.Con_Printf( "tf_player_body_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

}

void TF_PlayerBody_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_player_body_selftest", PlayerBodySelfTest_f );
}
#endif
