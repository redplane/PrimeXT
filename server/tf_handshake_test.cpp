/*
tf_handshake_test.cpp - tf_test_handshake console command (Tactical Force P15ax.5)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Server-side check of the published handshake cvars and of the connect check, on the ACTIVE rules class
(single-player and multiplayer). Every check prints one line: TFHANDSHAKETEST <single-player|multiplayer> ok|FAIL <name>.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_handshake_server.h"
#include "tf_gungame_server.h"
#include "tf_handshake.h"
#include "tf_zombie_type_server.h"
#include <string.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	const char *side = ( g_pGameRules && g_pGameRules->IsMultiplayer()) ? "multiplayer" : "single-player";
	if( ok ) { g_passed++; ALERT( at_console, "TFHANDSHAKETEST %s ok %s\n", side, name ); }
	else { g_failed++; ALERT( at_console, "TFHANDSHAKETEST %s FAIL %s\n", side, name ); }
}

const char *Cv( const char *name ) { return CVAR_GET_STRING( name ); }

void Cmd_TestHandshake_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFHANDSHAKETEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	// 1. the six published cvars
	const tf_game_mode::Mode mode = tf_mode::Active() ? tf_mode::Active()->Kind() : tf_game_mode::Mode::Classic;
	const char *want = tf_handshake::GameplayName( tf_handshake::GameplayFor( mode ));
	Check( !strcmp( Cv( "sv_tf_handshake" ), "1" ), "sv_tf_handshake is 1" );
	Check( !strcmp( Cv( "sv_tf_version" ), "1.2.0" ) && !strcmp( Cv( "sv_tf_client_min" ), "1.2.0" ) && !strcmp( Cv( "sv_tf_client_below" ), "2.0.0" ), "version 1.2.0, accepts 1.2.0 to below 2.0.0" );
	Check( !strcmp( Cv( "sv_tf_gameplay" ), want ), "sv_tf_gameplay names the game play really running" );
	Check( strlen( Cv( "sv_tf_id" )) == 16, "sv_tf_id has 16 characters" );
	char line[512];
	snprintf( line, sizeof( line ), "\\sv_tf_handshake\\%s\\sv_tf_version\\%s\\sv_tf_client_min\\%s\\sv_tf_client_below\\%s\\sv_tf_gameplay\\%s\\sv_tf_id\\%s", Cv( "sv_tf_handshake" ), Cv( "sv_tf_version" ),
		Cv( "sv_tf_client_min" ), Cv( "sv_tf_client_below" ), Cv( "sv_tf_gameplay" ), Cv( "sv_tf_id" ));
	tf_handshake::Answer a;
	Check( tf_handshake::ParseAnswer( line, a ), "the published values parse as a valid answer" );

	// 2. an operator change is put back
	CVAR_SET_STRING( "sv_tf_gameplay", "Free for all" );
	CVAR_SET_STRING( "sv_tf_version", "9.9.9" );
	tf_handshake_server::Reassert();
	Check( !strcmp( Cv( "sv_tf_gameplay" ), want ) && !strcmp( Cv( "sv_tf_version" ), "1.2.0" ), "a hand-set sv_tf_gameplay and sv_tf_version are put back" );

	// 2b. P15cr.5: sv_tf_zombie_type follows the type of the running Zombie match (empty in every other game play) and is put back when changed by hand
	const char *wantType = mode == tf_game_mode::Mode::Zombie ? tf_zombie_type::Word( tf_zombie_type_server::MatchType()) : "";
	Check( !strcmp( Cv( "sv_tf_zombie_type" ), wantType ), "sv_tf_zombie_type follows tf_zombie_type_server::MatchType() in a Zombie match, empty otherwise" );
	CVAR_SET_STRING( "sv_tf_zombie_type", "mix-by-hand" );
	tf_handshake_server::Reassert();
	Check( !strcmp( Cv( "sv_tf_zombie_type" ), wantType ), "a hand-set sv_tf_zombie_type is put back" );
	{
		char lineZ[640];
		snprintf( lineZ, sizeof( lineZ ), "%s\\sv_tf_zombie\\%s\\sv_tf_zombie_type\\%s", line, Cv( "sv_tf_zombie" ), Cv( "sv_tf_zombie_type" ));
		tf_handshake::Answer az;
		Check( tf_handshake::ParseAnswer( lineZ, az ) && !strcmp( tf_handshake::DisplayLabel( az ), mode == tf_game_mode::Mode::Zombie ? ( std::string( "Zombie (" ) + tf_zombie_type::Label( tf_zombie_type_server::MatchType()) + ")" ).c_str() : tf_handshake::DisplayName( az )), "the published values give the server list label" );
	}

	// 2c. P15cz.3: sv_tf_deathmatch_type follows the resolved kind of a Team Deathmatch / Free For All match (empty in every other game play) and is put back when changed by hand
	const bool dmMode = mode == tf_game_mode::Mode::TeamDeathmatch || mode == tf_game_mode::Mode::FreeForAll;
	const char *wantDm = dmMode ? tf_deathmatch_type::Word( tf_gungame_server::MatchType()) : "";
	Check( !strcmp( Cv( "sv_tf_deathmatch_type" ), wantDm ), "sv_tf_deathmatch_type follows tf_gungame_server::MatchType() in a Team Deathmatch / Free For All match, empty otherwise" );
	CVAR_SET_STRING( "sv_tf_deathmatch_type", "random" );
	tf_handshake_server::Reassert();
	Check( !strcmp( Cv( "sv_tf_deathmatch_type" ), wantDm ), "a hand-set sv_tf_deathmatch_type is put back (the list never shows random)" );
	{
		char lineD[640];
		snprintf( lineD, sizeof( lineD ), "%s\\sv_tf_deathmatch_type\\%s", line, Cv( "sv_tf_deathmatch_type" ));
		tf_handshake::Answer ad;
		const bool gun = dmMode && tf_gungame_server::MatchType() == tf_deathmatch_type::DeathmatchType::GunGame;
		Check( tf_handshake::ParseAnswer( lineD, ad ) && !strcmp( tf_handshake::DisplayLabel( ad ), gun ? ( std::string( tf_handshake::DisplayName( ad )) + " (Gun game)" ).c_str() : tf_handshake::DisplayName( ad )), "the published kind gives the server list label" );
	}

	// 2d. P15dc.2: sv_tf_gungame_order follows the order of a running Gun game match (empty otherwise) and is put back when changed by hand; the server list label names it
	const bool gunNow = dmMode && tf_gungame_server::MatchType() == tf_deathmatch_type::DeathmatchType::GunGame;
	const char *wantOrder = gunNow ? tf_gungame_order::Word( tf_gungame_server::MatchOrder()) : "";
	Check( !strcmp( Cv( "sv_tf_gungame_order" ), wantOrder ), "sv_tf_gungame_order follows tf_gungame_server::MatchOrder() in a Gun game match, empty otherwise" );
	CVAR_SET_STRING( "sv_tf_gungame_order", "by-hand" );
	tf_handshake_server::Reassert();
	Check( !strcmp( Cv( "sv_tf_gungame_order" ), wantOrder ), "a hand-set sv_tf_gungame_order is put back" );
	{
		char lineO[700];
		snprintf( lineO, sizeof( lineO ), "%s", line );
		if( Cv( "sv_tf_deathmatch_type" )[0] )	// an empty value would break the info string
			snprintf( lineO + strlen( lineO ), sizeof( lineO ) - strlen( lineO ), "\\sv_tf_deathmatch_type\\%s", Cv( "sv_tf_deathmatch_type" ));
		if( Cv( "sv_tf_gungame_order" )[0] )
			snprintf( lineO + strlen( lineO ), sizeof( lineO ) - strlen( lineO ), "\\sv_tf_gungame_order\\%s", Cv( "sv_tf_gungame_order" ));
		tf_handshake::Answer ao;
		Check( tf_handshake::ParseAnswer( lineO, ao ) && !strcmp( tf_handshake::DisplayLabel( ao ), gunNow ? ( std::string( tf_handshake::DisplayName( ao )) + " (Gun game, " + tf_gungame_order::Label( tf_gungame_server::MatchOrder()) + ")" ).c_str() : tf_handshake::DisplayName( ao )), "the published order gives the server list label (Gun game, <order>) in a Gun game match, the plain name otherwise" );
	}

	// 3. the connect check (the pure path): a client with no / bad / old / new version
	const tf_version::Range r = tf_handshake_server::ServerRange();
	char reason[128];
	Check( tf_handshake::CheckClient( "1.2.0", r ) == tf_version::Verdict::Accepted, "1.2.0 is accepted" );
	Check( tf_handshake::CheckClient( "1.0.0", r ) == tf_version::Verdict::TooOld && tf_handshake::RefuseReason( tf_version::Verdict::TooOld, "1.0.0", r, reason, 128 ) > 0 && strstr( reason, "too old" ) && strstr( reason, "1.0.0" ) && strstr( reason, "1.2.0" ), "1.0.0 (a client built before P15dc) is refused as too old, the text names 1.0.0 and 1.2.0 (P15dc.2)" );
	Check( tf_handshake::CheckClient( "0.9.0", r ) == tf_version::Verdict::TooOld && tf_handshake::RefuseReason( tf_version::Verdict::TooOld, "0.9.0", r, reason, 128 ) > 0 && strstr( reason, "too old" ) && strstr( reason, "0.9.0" ) && strstr( reason, "1.2.0" ), "0.9.0 is refused as too old, both versions named" );
	Check( tf_handshake::CheckClient( "2.0.0", r ) == tf_version::Verdict::TooNew && tf_handshake::RefuseReason( tf_version::Verdict::TooNew, "2.0.0", r, reason, 128 ) > 0 && strstr( reason, "too new" ) && strstr( reason, "2.0.0" ), "2.0.0 is refused as too new, both versions named" );
	Check( tf_handshake::CheckClient( "", r ) == tf_version::Verdict::Malformed && tf_handshake::CheckClient( "abc", r ) == tf_version::Verdict::Malformed, "no or malformed version is refused" );

	// 4. CheckConnect: a fake client is not checked; a null edict is accepted
	edict_t *bot = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !bot; i++ )
	{
		edict_t *e = INDEXENT( i );
		if( e && !e->free && ( e->v.flags & FL_FAKECLIENT ))
			bot = e;
	}
	if( bot )
		Check( tf_handshake_server::CheckConnect( bot, reason ) && reason[0] == '\0', "a bot is not checked" );
	Check( tf_handshake_server::CheckConnect( nullptr, reason ), "a null edict is accepted" );
	ALERT( at_console, "tf_test_handshake: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Handshake_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_handshake", Cmd_TestHandshake_f );
}

#endif // TF_DEV_TESTS
