/*
tf_create_server_selftest.cpp - tf_create_server_selftest console command (Tactical Force P15ax.4)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises game_shared/tf_create_server.h (the rules of the Create server form).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_create_server.h"
#include <string.h>

using namespace tf_create_server;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestModes( void )
{
	Check( !strcmp( ModeName( Mode::Default ), "Default" ) && !strcmp( ModeName( Mode::TeamDeathmatch ), "Team Deathmatch" ) && !strcmp( ModeName( Mode::FreeForAll ), "Free for all" ) && !strcmp( ModeName( (Mode)9 ), "" ),
		"ModeName: Default, Team Deathmatch, Free for all, empty out of range" );
	Check( !strcmp( ModeSetting( Mode::Default ), "" ) && !strcmp( ModeSetting( Mode::TeamDeathmatch ), "tdm" ) && !strcmp( ModeSetting( Mode::FreeForAll ), "ffa" ), "ModeSetting: \"\", tdm, ffa" );
	Mode m = Mode::FreeForAll;
	bool ok = ModeFromSaved( "Default", m ) && m == Mode::Default;
	ok = ok && ModeFromSaved( "Team Deathmatch", m ) && m == Mode::TeamDeathmatch;
	ok = ok && ModeFromSaved( "Free for all", m ) && m == Mode::FreeForAll;
	Check( ok, "ModeFromSaved: the three names" );
	m = Mode::FreeForAll;
	Check( !ModeFromSaved( "", m ) && m == Mode::Default && !ModeFromSaved( "junk", m ) && m == Mode::Default && !ModeFromSaved( nullptr, m ) && m == Mode::Default && !ModeFromSaved( "default", m ),
		"ModeFromSaved: empty, junk, nullptr and a wrong case give Default and false" );
}

void TestDefaultPlay( void )
{
	Check( DefaultPlayFor( "de_dust2" ) == DefaultPlay::BombDefuse && DefaultPlayFor( "DE_Nuke" ) == DefaultPlay::BombDefuse, "DefaultPlayFor: de_dust2 and DE_Nuke are bomb defuse" );
	bool dm = true;
	for( const char *m : { "es_trinity", "awp_map", "crossfire", "", "_test" } )
		dm = dm && DefaultPlayFor( m ) == DefaultPlay::Deathmatch;
	Check( dm && DefaultPlayFor( nullptr ) == DefaultPlay::Deathmatch, "DefaultPlayFor: es_, awp_, no prefix, empty, nullptr are deathmatch (as_ is VIP rounds since P15ba.1)" );
	Check( DefaultPlayFor( "cs_office" ) == DefaultPlay::TeamRounds && DefaultPlayFor( "CS_Italy" ) == DefaultPlay::TeamRounds, "DefaultPlayFor: cs_ maps are team rounds (P15az.7)" );
	Check( DefaultPlayFor( "fy_dust_c11" ) == DefaultPlay::MeleeTeamRounds && DefaultPlayFor( "AIM_map" ) == DefaultPlay::MeleeTeamRounds, "DefaultPlayFor: fy_ and AIM_ are team rounds with the melee-only spawn (P15az.7)" );
	Check( !strcmp( DefaultPlayLabel( DefaultPlay::BombDefuse ), "bomb defuse" ) && !strcmp( DefaultPlayLabel( DefaultPlay::Deathmatch ), "deathmatch" )
		&& !strcmp( DefaultPlayLabel( DefaultPlay::MeleeTeamRounds ), "team rounds, melee only" ) && !strcmp( DefaultPlayLabel( DefaultPlay::TeamRounds ), "team rounds" )
		&& !strcmp( DefaultPlayLabel( (DefaultPlay)9 ), "" ), "DefaultPlayLabel: the four texts, empty out of range" );
	char buf[64];
	Check( MapEntry( "de_dust2", buf, sizeof( buf )) == 21 && !strcmp( buf, "de_dust2: bomb defuse" ) && MapEntry( "fy_dust_c11", buf, sizeof( buf )) > 0 && !strcmp( buf, "fy_dust_c11: team rounds, melee only" )
		&& MapEntry( "cs_office", buf, sizeof( buf )) > 0 && !strcmp( buf, "cs_office: team rounds" )
		&& MapEntry( "crossfire", buf, sizeof( buf )) > 0 && !strcmp( buf, "crossfire: deathmatch" ), "MapEntry: <map>: <what Default plays>" );
	char tiny[8];
	Check( MapEntry( "de_dust2", tiny, sizeof( tiny )) == 0 && tiny[0] == '\0' && MapEntry( "x", nullptr, 4 ) == 0 && MapEntry( "x", buf, 0 ) == 0, "MapEntry: a buffer that is too small gives 0 and an empty text" );
	Check( RoundsActive( Mode::Default, "de_dust2" ) && RoundsActive( Mode::Default, "cs_office" ) && RoundsActive( Mode::Default, "fy_x" ) && RoundsActive( Mode::Default, "AIM_x" )
		&& !RoundsActive( Mode::TeamDeathmatch, "de_dust2" ) && !RoundsActive( Mode::TeamDeathmatch, "fy_x" ) && !RoundsActive( Mode::FreeForAll, "de_dust2" ) && !RoundsActive( Mode::Default, "" )
		&& !RoundsActive( Mode::Default, "crossfire" ) && RoundsActive( Mode::Default, "as_x" ), "RoundsActive: only Default on a de_, fy_, aim_, cs_ or as_ map (P15az.7, P15ba.1)" );
}

void TestSaved( void )
{
	bool all = true;
	for( int t : kTargets ) all = all && TargetFromSaved( std::to_string( t ).c_str()) == t;
	Check( all && TargetFromSaved( "8" ) == 9 && TargetFromSaved( "3" ) == 9 && TargetFromSaved( "" ) == 9 && TargetFromSaved( "abc" ) == 9 && TargetFromSaved( nullptr ) == 9 && TargetFromSaved( "9x" ) == 9,
		"TargetFromSaved: 5 7 9 11 13 kept; 8, 3, empty, abc, 9x, nullptr -> 9" );
	all = true;
	for( int p : kPlayers ) all = all && PlayersFromSaved( std::to_string( p ).c_str()) == p;
	Check( all && PlayersFromSaved( "3" ) == 8 && PlayersFromSaved( "18" ) == 8 && PlayersFromSaved( "" ) == 8 && PlayersFromSaved( "abc" ) == 8 && PlayersFromSaved( nullptr ) == 8,
		"PlayersFromSaved: 2..16 even kept; 3, 18, empty, abc, nullptr -> 8" );
	Check( kDefaultTarget == 9 && kDefaultPlayers == 8, "defaults: target 9, players 8" );
}

void TestRoomName( void )
{
	Check( RoomName( "" ) == "Tactical Force" && RoomName( "   " ) == "Tactical Force" && RoomName( nullptr ) == "Tactical Force" && RoomName( "\t\x01" ) == "Tactical Force", "RoomName: empty, spaces, nullptr, only control characters -> Tactical Force" );
	Check( RoomName( "  My room  " ) == "My room" && RoomName( "My  room" ) == "My  room", "RoomName: trimmed at both ends, inner spaces kept" );
	Check( RoomName( "a\\b\"c" ) == "a b c" && RoomName( "a\tb" ) == "ab", "RoomName: backslash and quote become a space, a tab is removed" );
	const std::string forty( 40, 'x' );
	Check( RoomName( forty.c_str()) == std::string( 32, 'x' ), "RoomName: 40 bytes cut to 32" );
	Check( RoomName( std::string( 32, 'y' ).c_str()) == std::string( 32, 'y' ), "RoomName: exactly 32 bytes kept" );
	const std::string utf = std::string( 30, 'z' ) + "\xC3\xA9" + "tail";	// the 2-byte character sits at bytes 31-32 (1-based)
	Check( RoomName( utf.c_str()) == std::string( 30, 'z' ) + "\xC3\xA9", "RoomName: a character that ends exactly at byte 32 is kept" );
	const std::string utf2 = std::string( 31, 'z' ) + "\xC3\xA9" + "tail";	// bytes 32-33: would be cut in two
	Check( RoomName( utf2.c_str()) == std::string( 31, 'z' ), "RoomName: a 2-byte character across byte 32 is cut before it" );
	Check( RoomName( ( std::string( 31, 'a' ) + " bbbb" ).c_str()) == std::string( 31, 'a' ), "RoomName: spaces left at the cut are trimmed" );
}

void TestPassword( void )
{
	Check( CheckPassword( "" ) == PasswordCheck::Ok && CheckPassword( nullptr ) == PasswordCheck::Ok && CheckPassword( "abc!#9" ) == PasswordCheck::Ok && CheckPassword( std::string( 32, 'p' ).c_str()) == PasswordCheck::Ok,
		"CheckPassword: empty, nullptr, abc!#9 and 32 characters are Ok" );
	Check( CheckPassword( std::string( 33, 'p' ).c_str()) == PasswordCheck::TooLong, "CheckPassword: 33 characters are too long" );
	Check( CheckPassword( "a b" ) == PasswordCheck::BadChar && CheckPassword( "a\\b" ) == PasswordCheck::BadChar && CheckPassword( "a\"b" ) == PasswordCheck::BadChar
		&& CheckPassword( "a;b" ) == PasswordCheck::BadChar && CheckPassword( "\xC3\xA9" ) == PasswordCheck::BadChar && CheckPassword( "a\tb" ) == PasswordCheck::BadChar, "CheckPassword: space, backslash, quote, semicolon, non-ASCII, tab are refused" );
	Check( CheckPassword( ( std::string( 40, 'p' ) + " " ).c_str()) == PasswordCheck::BadChar, "CheckPassword: a bad character is reported before the length" );
}

void TestPlan( void )
{
	Form f = { "  My room ", Mode::Default, "de_dust2", 5, 4, "abc" };
	StartPlan p;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.hostname == "My room" && p.password == "abc" && p.modeSetting.empty() && p.map == "de_dust2" && p.target == 5 && p.players == 4, "Plan: a full form gives the plan" );
	f.mode = Mode::TeamDeathmatch;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.modeSetting == "tdm", "Plan: Team Deathmatch gives tdm" );
	f.mode = Mode::FreeForAll; f.room = "";
	Check( Plan( f, true, p ) == StartCheck::Ok && p.modeSetting == "ffa" && p.hostname == "Tactical Force", "Plan: Free for all gives ffa, an empty room gives Tactical Force" );
	Check( Plan( f, false, p ) == StartCheck::NoMap, "Plan: a map that is not installed is NoMap" );
	f.map = "";
	Check( Plan( f, true, p ) == StartCheck::NoMap, "Plan: no map is NoMap" );
	f.map = "de_dust2"; f.password = "a b";
	Check( Plan( f, true, p ) == StartCheck::BadPassword, "Plan: a bad password is BadPassword" );
	Check( Plan( f, false, p ) == StartCheck::NoMap, "Plan: NoMap comes before BadPassword" );
	f.password = ""; f.target = 8; f.players = 3;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.target == 9 && p.players == 8 && p.password.empty(), "Plan: a target or player count outside the lists falls back to 9 and 8" );
}

void CreateServerSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestModes();
	TestDefaultPlay();
	TestSaved();
	TestRoomName();
	TestPassword();
	TestPlan();
	gEngfuncs.Con_Printf( "tf_create_server_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_CreateServer_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_create_server_selftest", CreateServerSelfTest_f );
}

#endif // TF_DEV_TESTS
