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
#include "tf_weather_choice.h"
#include "bot/tf_bot_profile.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>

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
	Check( all && PlayersFromSaved( "3" ) == 8 && PlayersFromSaved( "34" ) == 8 && PlayersFromSaved( "" ) == 8 && PlayersFromSaved( "abc" ) == 8 && PlayersFromSaved( nullptr ) == 8,
		"PlayersFromSaved: 2..32 even kept; 3, 34, empty, abc, nullptr -> 8" );
	Check( kDefaultTarget == 9 && kDefaultPlayers == 8, "defaults: target 9, players 8" );
}

// P15ce.9: up to 32 players, never more than the map holds
void TestPlayers32( void )
{
	bool even = kPlayerCount == 16 && kPlayers[0] == 2 && kPlayers[kPlayerCount - 1] == 32;
	for( int i = 0; i < kPlayerCount; i++ ) even = even && kPlayers[i] == 2 * ( i + 1 );
	Check( even && kMinPlayers == 2 && kMaxPlayers == 32 && kDefaultPlayers == 8, "kPlayers: every even count 2 to 32 (16 values), default 8" );
	Check( PlayersFromSaved( "18" ) == 18 && PlayersFromSaved( "32" ) == 32 && PlayersFromSaved( "34" ) == 8 && PlayersFromSaved( "3" ) == 8 && PlayersFromSaved( "19" ) == 8, "PlayersFromSaved: 18 and 32 kept; 34, 3 and 19 -> 8" );
	Check( PlayersWanted( "19" ) == 19 && PlayersWanted( "2" ) == 2 && PlayersWanted( "32" ) == 32 && PlayersWanted( "1" ) == 8 && PlayersWanted( "33" ) == 8 && PlayersWanted( "x" ) == 8 && PlayersWanted( nullptr ) == 8 && PlayersWanted( "" ) == 8,
		"PlayersWanted: any whole 2..32 (an odd map maximum saved earlier), else 8" );
	Check( PlayersFor( 32, 20 ) == 20 && PlayersFor( 32, 19 ) == 19 && PlayersFor( 8, 20 ) == 8 && PlayersFor( 16, 2 ) == 2 && PlayersFor( 20, 20 ) == 20, "PlayersFor: min( wanted, capacity )" );
	Form f = { "r", Mode::Default, "de_dust2", 9, 18, "" };
	StartPlan p;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.players == 18, "Plan: 18 players are kept" );
	f.players = 3; f.capacity = 0;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.players == 8, "Plan: 3 players with no capacity known falls back to 8 (unchanged)" );
	f.players = 32; f.capacity = 20;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.players == 20, "Plan: 32 players on a map that holds 20 become 20" );
	f.players = 19; f.capacity = 19;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.players == 19, "Plan: the odd capacity 19 is a valid count when it is the map's capacity" );
	f.players = 19; f.capacity = 0;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.players == 8, "Plan: 19 with no capacity is not a count of the list: 8" );
	f.players = 12; f.capacity = 19;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.players == 12, "Plan: 12 on a map that holds 19 stays 12" );
	f.players = 5; f.capacity = 19;
	Check( Plan( f, true, p ) == StartCheck::Ok && p.players == 8, "Plan: 5 (not the capacity, not in the list) falls back to 8" );
	GameForm g;
	g.room = "r"; g.play = GamePlay::Default; g.map = "de_dust2"; g.target = 9; g.players = 24; g.password = ""; g.roundTime = "2:30"; g.kills = 0; g.matchMinutes = 10; g.fillBots = true; g.botDifficulty = 1;
	g.capacity = 18;
	GamePlan gp;
	bool ok = PlanGame( g, true, gp ) == StartCheck::Ok && gp.base.players == 18;
	std::string quota;
	for( const Setting &s : gp.settings ) if( s.name == "tf_bot_quota" ) quota = s.value;
	Check( ok && quota == "18", "PlanGame: 24 players on a map of 18 -> maxplayers 18 and tf_bot_quota 18 with Fill" );
	g.capacity = 0; g.players = 32;
	Check( PlanGame( g, true, gp ) == StartCheck::Ok && gp.base.players == 32, "PlanGame: 32 players kept when no capacity is known" );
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

// ---- P15bs.1 ----
void TestGamePlays( void )
{
	Check( !strcmp( GamePlayName( GamePlay::Default ), "Default" ) && !strcmp( GamePlayName( GamePlay::TeamDeathmatch ), "Team Deathmatch" ) && !strcmp( GamePlayName( GamePlay::FreeForAll ), "Free For All" )
		&& !strcmp( GamePlayName( GamePlay::Ghost ), "Ghost" ) && !strcmp( GamePlayName( GamePlay::Zombie ), "Zombie" ) && !strcmp( GamePlayName( GamePlay::Count ), "" ) && !strcmp( GamePlayName( (GamePlay)9 ), "" ) && (int)GamePlay::Count == 5,
		"GamePlayName: the five labels (P15cf.2: Ghost, P15ci.1: Zombie), empty out of range" );
	bool ok = true;
	for( int i = 0; i < (int)GamePlay::Count; i++ )
	{
		GamePlay g = GamePlay::FreeForAll;
		ok = ok && GamePlayFromSaved( GamePlayName( (GamePlay)i ), g ) && g == (GamePlay)i;
	}
	GamePlay g = GamePlay::Default;
	ok = ok && GamePlayFromSaved( "FREE FOR ALL", g ) && g == GamePlay::FreeForAll && GamePlayFromSaved( "free for all", g ) && g == GamePlay::FreeForAll
		&& GamePlayFromSaved( "team deathmatch", g ) && g == GamePlay::TeamDeathmatch;
	Check( ok, "GamePlayFromSaved: each label, any case" );
	ok = true;
	const char *const oldLabels[] = { "Bomb Defuse", "TEAM ROUNDS", "VIP Assassination" };
	for( const char *l : oldLabels )
	{
		g = GamePlay::FreeForAll;
		ok = ok && GamePlayFromSaved( l, g ) && g == GamePlay::Default;
	}
	Check( ok, "GamePlayFromSaved: the P15bs.1 round labels migrate to Default" );
	g = GamePlay::FreeForAll;
	Check( !GamePlayFromSaved( "", g ) && g == GamePlay::Default && ( g = GamePlay::FreeForAll, !GamePlayFromSaved( nullptr, g )) && g == GamePlay::Default
		&& ( g = GamePlay::FreeForAll, !GamePlayFromSaved( "junk", g )) && g == GamePlay::Default, "GamePlayFromSaved: empty, nullptr and junk give Default and false" );
	Check( IsRoundBased( GamePlay::Default ) && !IsRoundBased( GamePlay::TeamDeathmatch ) && !IsRoundBased( GamePlay::FreeForAll ), "IsRoundBased: only Default" );
	Check( ModeFor( GamePlay::Default ) == Mode::Default && ModeFor( GamePlay::TeamDeathmatch ) == Mode::TeamDeathmatch && ModeFor( GamePlay::FreeForAll ) == Mode::FreeForAll && kDefaultGamePlay == GamePlay::Default,
		"ModeFor: Default, TDM, FFA; default game play Default" );
}

// P15cf.2: the fourth game play
const Setting *Find( const GamePlan &p, const char *name );
bool Is( const GamePlan &p, const char *name, const char *value );
void TestGhostPlay( void )
{
	GamePlay g = GamePlay::Default;
	Check( GamePlayFromSaved( "ghost", g ) && g == GamePlay::Ghost && GamePlayFromSaved( "GHOST", g ) && g == GamePlay::Ghost && GamePlayFromSaved( "Ghost", g ) && g == GamePlay::Ghost,
		"Ghost: GamePlayFromSaved reads the saved label in any case" );
	g = GamePlay::Ghost;
	Check( GamePlayFromSaved( "Default", g ) && g == GamePlay::Default && GamePlayFromSaved( "Team Deathmatch", g ) && g == GamePlay::TeamDeathmatch && GamePlayFromSaved( "Free For All", g ) && g == GamePlay::FreeForAll,
		"Ghost: the three old saved values load as before" );
	Check( !strcmp( ModeName( Mode::Ghost ), "Ghost" ) && !strcmp( ModeSetting( Mode::Ghost ), "ghost" ) && ModeFor( GamePlay::Ghost ) == Mode::Ghost, "Ghost: mode name, setting ghost, ModeFor" );
	Mode m = Mode::Default;
	Check( ModeFromSaved( "Ghost", m ) && m == Mode::Ghost, "Ghost: ModeFromSaved" );
	Check( IsRoundBased( GamePlay::Ghost ), "Ghost: round based" );
	Check( RoundsActive( Mode::Ghost, "de_x" ) && RoundsActive( Mode::Ghost, "CS_office" ) && RoundsActive( Mode::Ghost, "as_oilrig" ) && !RoundsActive( Mode::Ghost, "fy_x" )
		&& !RoundsActive( Mode::Ghost, "aim_x" ) && !RoundsActive( Mode::Ghost, "crossfire" ) && !RoundsActive( Mode::Ghost, nullptr ) && RoundsActive( Mode::Default, "fy_x" ), "Ghost: RoundsActive de_ cs_ as_ only" );
	const char *const fit[] = { "de_dust2_cz", "CS_office", "as_oilrig", "DE_Nuke" };
	const char *const nofit[] = { "fy_iceworld", "aim_map", "crossfire", "tf_arena", "es_x", "", nullptr };
	bool ok = true;
	for( const char *m2 : fit ) ok = ok && MapFits( GamePlay::Ghost, m2 );
	for( const char *m2 : nofit ) ok = ok && !MapFits( GamePlay::Ghost, m2 );
	Check( ok, "Ghost: MapFits de_ cs_ as_ (any case) yes; fy_ aim_ others empty nullptr no" );
	GameForm f = { "Ghosts", GamePlay::Ghost, "de_dust2_cz", 7, 8, "", "2:20", 100, 10, true, 2 };
	GamePlan p;
	ok = PlanGame( f, true, p ) == StartCheck::Ok && p.settings.size() == 8 && p.roundSeconds == 140 && p.play == GamePlay::Ghost;
	const char *const names[8] = { "tf_mode", "tf_rounds_target", "mp_roundtime", "tf_bot_quota_mode", "tf_bot_quota", "tf_bot_auto_kick", "tf_bot_difficulty", "tf_spectate_mode" };
	for( size_t i = 0; ok && i < 8; i++ ) ok = p.settings[i].name == names[i];
	Check( ok && Is( p, "tf_mode", "ghost" ) && Is( p, "tf_rounds_target", "7" ) && fabs( atof( p.settings[2].value.c_str()) * 60.0 - 140.0 ) < 0.01 && p.base.modeSetting == "ghost"
		&& !Find( p, "mp_tdm_killlimit" ) && !Find( p, "mp_ffa_fraglimit" ), "Ghost: PlanGame sends tf_mode ghost and the Default round settings" );
	f.roundTime = "9:01";
	Check( PlanGame( f, true, p ) == StartCheck::BadRoundTime, "Ghost: PlanGame checks the round time" );
	f.roundTime = "2:30"; f.map = "fy_x";
	Check( PlanGame( f, true, p ) == StartCheck::MapNotForPlay, "Ghost: PlanGame on an fy_ map is MapNotForPlay" );
	f.map = "cs_office";
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_mode", "ghost" ), "Ghost: PlanGame on a cs_ map is Ok" );
}

void TestGamePlayFromOld( void )
{
	Check( GamePlayFromOld( "Team Deathmatch" ) == GamePlay::TeamDeathmatch && GamePlayFromOld( "Free for all" ) == GamePlay::FreeForAll, "GamePlayFromOld: Team Deathmatch and Free for all keep their game play" );
	Check( GamePlayFromOld( "Default" ) == GamePlay::Default && GamePlayFromOld( "" ) == GamePlay::Default && GamePlayFromOld( nullptr ) == GamePlay::Default && GamePlayFromOld( "junk" ) == GamePlay::Default,
		"GamePlayFromOld: Default, empty, nullptr and unknown are Default" );
}

void TestMapFits( void )
{
	const GamePlay all[] = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll };
	struct Row { const char *map; bool fits[3]; };
	const Row rows[] = {
		{ "de_dust2_cz", { true, true, true } }, { "DE_Nuke", { true, true, true } },
		{ "cs_office", { true, true, true } }, { "fy_dust_c11", { true, false, false } }, { "AIM_map", { true, false, false } },
		{ "as_oilrig", { true, true, true } }, { "crossfire", { false, false, false } }, { "es_x", { false, false, false } }, { "tf_arena", { false, false, false } },
		{ "", { false, false, false } }, { nullptr, { false, false, false } } };
	bool ok = true;
	for( const Row &r : rows )
		for( int i = 0; i < 3; i++ )
			ok = ok && MapFits( all[i], r.map ) == r.fits[i];
	Check( ok, "MapFits: Default de_ as_ cs_ fy_ aim_ only, TDM and FFA de_ cs_ as_ only (P15cd.1), empty and nullptr none" );
	Check( !MapFits( GamePlay::Count, "de_x" ), "MapFits: out of range game play fits nothing" );
}

void TestRoundTime( void )
{
	struct Ok { const char *t; int s; };
	const Ok oks[] = { { "2:30", 150 }, { " 3:00 ", 180 }, { "02:30", 150 }, { "1:00", 60 }, { "9:00", 540 }, { "3", 180 }, { "", 150 }, { nullptr, 150 }, { "1:45", 105 }, { "   ", 150 } };
	bool ok = true;
	for( const Ok &o : oks )
	{
		int s = -1;
		ok = ok && ParseRoundTime( o.t, s ) == RoundTimeCheck::Ok && s == o.s;
	}
	Check( ok, "ParseRoundTime: 2:30, ' 3:00 ', 02:30, 1:00, 9:00, 3, empty, nullptr, 1:45 are Ok" );
	ok = true;
	for( const char *t : { "2:5", "2:60", "2:3a", "abc", ":30", "2:", "1:00:00", "-2:30", "2.5", "123" } )
	{
		int s = 77;
		ok = ok && ParseRoundTime( t, s ) == RoundTimeCheck::BadFormat && s == 77;
	}
	Check( ok, "ParseRoundTime: 2:5, 2:60, 2:3a, abc, :30, 2:, 1:00:00, -2:30, 2.5, 123 are BadFormat, seconds untouched" );
	ok = true;
	for( const char *t : { "0:59", "9:01", "10", "0" } )
	{
		int s = 77;
		ok = ok && ParseRoundTime( t, s ) == RoundTimeCheck::OutOfRange && s == 77;
	}
	Check( ok, "ParseRoundTime: 0:59, 9:01, 10, 0 are OutOfRange, seconds untouched" );
	Check( FormatRoundTime( 150 ) == "2:30" && FormatRoundTime( 60 ) == "1:00" && FormatRoundTime( 545 ) == "9:05", "FormatRoundTime: 2:30, 1:00, 9:05" );
	Check( RoundTimeSetting( 150 ) == "2.5" && RoundTimeSetting( 180 ) == "3" && RoundTimeSetting( 60 ) == "1" && fabs( atof( RoundTimeSetting( 140 ).c_str()) * 60.0 - 140.0 ) < 0.01, "RoundTimeSetting: 2.5, 3, 1 and 140 s within 0.01" );
}

void TestLimitsAndBots( void )
{
	Check( kTdmKills[0] == 50 && kTdmKills[1] == 100 && kTdmKills[2] == 150 && kDefaultTdmKills == 100 && kFfaKills[0] == 15 && kFfaKills[1] == 30 && kFfaKills[2] == 60 && kDefaultFfaKills == 30
		&& kMatchMinutes[0] == 10 && kMatchMinutes[1] == 15 && kMatchMinutes[2] == 30 && kDefaultMatchMinutes == 10, "limits: TDM 50/100/150, FFA 15/30/60, time 10/15/30 and the defaults" );
	bool ok = true;
	for( int v : kTdmKills ) ok = ok && TdmKillsFromSaved( std::to_string( v ).c_str()) == v;
	for( int v : kFfaKills ) ok = ok && FfaKillsFromSaved( std::to_string( v ).c_str()) == v;
	for( int v : kMatchMinutes ) ok = ok && MatchMinutesFromSaved( std::to_string( v ).c_str()) == v;
	Check( ok, "*FromSaved: every listed value is kept" );
	Check( TdmKillsFromSaved( "30" ) == 100 && TdmKillsFromSaved( "" ) == 100 && TdmKillsFromSaved( nullptr ) == 100 && TdmKillsFromSaved( "100x" ) == 100
		&& FfaKillsFromSaved( "100" ) == 30 && FfaKillsFromSaved( "" ) == 30 && FfaKillsFromSaved( nullptr ) == 30 && FfaKillsFromSaved( "30x" ) == 30
		&& MatchMinutesFromSaved( "20" ) == 10 && MatchMinutesFromSaved( "" ) == 10 && MatchMinutesFromSaved( nullptr ) == 10 && MatchMinutesFromSaved( "15x" ) == 10, "*FromSaved: unlisted, empty, nullptr and 100x give the default" );
	Check( !strcmp( BotDifficultyName( 0 ), "Easy" ) && !strcmp( BotDifficultyName( 1 ), "Normal" ) && !strcmp( BotDifficultyName( 2 ), "Hard" ) && !strcmp( BotDifficultyName( 3 ), "Expert" ) && !strcmp( BotDifficultyName( 4 ), "" ) && !strcmp( BotDifficultyName( -1 ), "" ),
		"BotDifficultyName: Easy Normal Hard Expert, empty out of range" );
	Check( BotDifficultyFromSaved( "0" ) == 0 && BotDifficultyFromSaved( "3" ) == 3 && BotDifficultyFromSaved( "4" ) == 1 && BotDifficultyFromSaved( "-1" ) == 1 && BotDifficultyFromSaved( "" ) == 1 && BotDifficultyFromSaved( nullptr ) == 1 && BotDifficultyFromSaved( "hard" ) == 1,
		"BotDifficultyFromSaved: 0..3 kept, else Normal" );
	ok = true;
	for( int d = 0; d < kBotDifficultyCount; d++ )
	{
		tf_bot::Difficulty x = tf_bot::Difficulty::Normal;
		ok = ok && tf_bot::ParseDifficulty( std::to_string( d ).c_str(), x ) && (int)x == d && !_stricmp( tf_bot::Name( x ), BotDifficultyName( d ));
	}
	Check( ok, "bot difficulty agrees with tf_bot::ParseDifficulty and tf_bot::Name" );
}

const Setting *Find( const GamePlan &p, const char *name )
{
	for( const Setting &s : p.settings )
		if( s.name == name ) return &s;
	return nullptr;
}

bool Is( const GamePlan &p, const char *name, const char *value )
{
	const Setting *s = Find( p, name );
	return s && s->value == value;
}

void TestPlanGame( void )
{
	GameForm f = { "My room", GamePlay::Default, "de_dust2_cz", 7, 8, "", "2:20", 100, 10, true, 2 };
	GamePlan p;
	bool ok = PlanGame( f, true, p ) == StartCheck::Ok && p.settings.size() == 8 && p.roundSeconds == 140;
	const char *const names[8] = { "tf_mode", "tf_rounds_target", "mp_roundtime", "tf_bot_quota_mode", "tf_bot_quota", "tf_bot_auto_kick", "tf_bot_difficulty", "tf_spectate_mode" };
	for( size_t i = 0; ok && i < 8; i++ ) ok = p.settings[i].name == names[i];
	Check( ok && Is( p, "tf_mode", "" ) && Is( p, "tf_rounds_target", "7" ) && fabs( atof( p.settings[2].value.c_str()) * 60.0 - 140.0 ) < 0.01 && Is( p, "tf_bot_quota_mode", "fill" ) && Is( p, "tf_bot_quota", "8" ) && Is( p, "tf_bot_difficulty", "2" )
		&& !Find( p, "mp_tdm_killlimit" ) && !Find( p, "mp_ffa_fraglimit" ), "PlanGame: Default settings in order, no limits" );
	StartPlan base;
	Form bf = { f.room, Mode::Default, f.map, f.target, f.players, f.password };
	Check( Plan( bf, true, base ) == StartCheck::Ok && p.base.hostname == base.hostname && p.base.map == base.map && p.base.players == base.players && p.base.target == base.target && p.base.modeSetting == base.modeSetting, "PlanGame: base equals Plan of ModeFor( play )" );

	f.play = GamePlay::TeamDeathmatch; f.map = "de_x"; f.kills = 150; f.matchMinutes = 15; f.fillBots = false; f.roundTime = "abc";
	ok = PlanGame( f, true, p ) == StartCheck::Ok;
	Check( ok && Is( p, "tf_mode", "tdm" ) && Is( p, "mp_tdm_killlimit", "150" ) && Is( p, "mp_tdm_timelimit", "15" ) && Is( p, "tf_bot_quota", "0" ) && Is( p, "tf_bot_quota_mode", "normal" )
		&& !Find( p, "mp_roundtime" ) && !Find( p, "tf_rounds_target" ) && !Find( p, "mp_ffa_fraglimit" ), "PlanGame: TDM settings, bots off, a bad round time ignored" );
	f.play = GamePlay::FreeForAll; f.kills = 60; f.matchMinutes = 30;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_mode", "ffa" ) && Is( p, "mp_ffa_fraglimit", "60" ) && Is( p, "mp_ffa_timelimit", "30" ) && !Find( p, "mp_tdm_killlimit" ), "PlanGame: FFA settings" );
	f.kills = 100; f.matchMinutes = 12;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "mp_ffa_fraglimit", "30" ) && Is( p, "mp_ffa_timelimit", "10" ), "PlanGame: FFA kills and minutes outside their lists fall back to 30 and 10" );
	f.play = GamePlay::TeamDeathmatch; f.kills = 30;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "mp_tdm_killlimit", "100" ), "PlanGame: TDM kills outside its list fall back to 100" );
	{
		GameForm bad = f;	// P15cd.1: Team Deathmatch and Free For All refuse an fy_ / aim_ / other map
		bad.map = "fy_x";
		const bool tdmRefused = PlanGame( bad, true, p ) == StartCheck::MapNotForPlay;
		bad.play = GamePlay::FreeForAll;
		bad.map = "aim_y";
		Check( tdmRefused && PlanGame( bad, true, p ) == StartCheck::MapNotForPlay, "PlanGame: TDM on fy_x and FFA on aim_y are MapNotForPlay (P15cd.1)" );
	}

	f = { "r", GamePlay::Default, "de_x", 9, 8, "", "", 100, 10, false, 9 };
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.roundSeconds == 150 && Is( p, "mp_roundtime", "0" ) && Is( p, "tf_bot_difficulty", "1" ), "PlanGame: an empty round time is 2:30 (sent as 0 = the mode's default, P15cm.7), a difficulty outside the list is Normal" );
	f.map = "cs_office";
	Check( PlanGame( f, false, p ) == StartCheck::NoMap, "PlanGame: not installed is NoMap before MapNotForPlay" );
	f.map = "";
	Check( PlanGame( f, true, p ) == StartCheck::NoMap, "PlanGame: no map is NoMap" );
	f.map = "crossfire";
	Check( PlanGame( f, true, p ) == StartCheck::MapNotForPlay, "PlanGame: Default on crossfire is MapNotForPlay" );
	f.map = "de_x"; f.password = "a b"; f.roundTime = "9:01";
	Check( PlanGame( f, true, p ) == StartCheck::BadPassword, "PlanGame: BadPassword comes before BadRoundTime" );
	f.map = "as_oilrig"; f.password = "";
	Check( PlanGame( f, true, p ) == StartCheck::BadRoundTime, "PlanGame: Default on as_oilrig with 9:01 is BadRoundTime" );
	f.roundTime = "9:00";
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.roundSeconds == 540 && Is( p, "mp_roundtime", "9" ), "PlanGame: Default on as_oilrig with 9:00 is Ok" );
	f.roundTime = "2:30"; f.target = 5;
	for( const char *m : { "cs_office", "fy_x" } )
	{
		f.map = m;
		// P15cm.7 (H45, human 2026-12-27): a typed 2:30 is explicit on a hostage map (its default is 5:00), the default on fy_x (sent as 0)
		Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_mode", "" ) && Is( p, "tf_rounds_target", "5" ) && Is( p, "mp_roundtime", !strcmp( m, "cs_office" ) ? "2.5" : "0" ) && p.roundSeconds == 150, "PlanGame: Default on a cs_ or fy_ map is Ok with the round settings" );
	}
}

// P15cm.7 (H45, human 2026-12-27): a hostage rescue round defaults to 5:00, every other mode keeps its own default
void TestHostageRoundTime( void )
{
	Check( kDefaultHostageRoundSeconds == 300 && DefaultRoundSecondsFor( GamePlay::Default, "cs_office" ) == 300 && DefaultRoundSecondsFor( GamePlay::Ghost, "CS_italy" ) == 300, "round time: Default and Ghost on a cs_ map default to 5:00" );
	Check( DefaultRoundSecondsFor( GamePlay::Default, "de_dust2" ) == 150 && DefaultRoundSecondsFor( GamePlay::Default, "fy_x" ) == 150 && DefaultRoundSecondsFor( GamePlay::Default, "as_oilrig" ) == 150 && DefaultRoundSecondsFor( GamePlay::Ghost, "de_x" ) == 150, "round time: bomb, fy_ and as_ maps keep 2:30" );
	Check( DefaultRoundSecondsFor( GamePlay::TeamDeathmatch, "cs_office" ) == 150 && DefaultRoundSecondsFor( GamePlay::FreeForAll, "cs_office" ) == 150 && DefaultRoundSecondsFor( GamePlay::Zombie, "cs_office" ) == 180 && DefaultRoundSecondsFor( GamePlay::Default, nullptr ) == 150 && DefaultRoundSecondsFor( GamePlay::Default, "" ) == 150, "round time: TDM and FFA 2:30, Zombie 3:00 on any map, no map 2:30" );
	GameForm f = { "r", GamePlay::Default, "cs_office", 9, 8, "", "", 100, 10, false, 9 };
	GamePlan p;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.roundSeconds == 300 && Is( p, "mp_roundtime", "0" ), "PlanGame: an empty field on a cs_ map is 5:00, sent as 0 (the mode's default)" );
	f.roundTime = "5:00";
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.roundSeconds == 300 && Is( p, "mp_roundtime", "0" ), "PlanGame: a typed 5:00 on a cs_ map is the default" );
	f.roundTime = "4:00";
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.roundSeconds == 240 && Is( p, "mp_roundtime", "4" ), "PlanGame: a typed 4:00 on a cs_ map wins and is sent" );
	f.play = GamePlay::Ghost; f.roundTime = "";
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.roundSeconds == 300 && Is( p, "mp_roundtime", "0" ), "PlanGame: Ghost on a cs_ map is 5:00 too" );
	f.map = "de_x";
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.roundSeconds == 150 && Is( p, "mp_roundtime", "0" ), "PlanGame: Ghost on a de_ map is 2:30" );
	f.play = GamePlay::TeamDeathmatch; f.map = "cs_office";
	Check( PlanGame( f, true, p ) == StartCheck::Ok && !Find( p, "mp_roundtime" ), "PlanGame: TDM on a cs_ map sends no round time" );
}

// P15ca.15: the Spectate drop-down
void TestSpectate( void )
{
	Check( !strcmp( SpectateName( Spectate::TeamLocked ), "Team locked" ) && !strcmp( SpectateName( Spectate::InterTeamLocked ), "Inter-team locked" ) && !strcmp( SpectateName( Spectate::FreeLook ), "Free look" ) && !strcmp( SpectateName( Spectate::Count ), "" ), "SpectateName: the three labels, Count is empty" );
	Check( !strcmp( SpectateSetting( Spectate::TeamLocked ), "team" ) && !strcmp( SpectateSetting( Spectate::InterTeamLocked ), "all" ) && !strcmp( SpectateSetting( Spectate::FreeLook ), "free" ) && !strcmp( SpectateSetting( Spectate::Count ), "team" ), "SpectateSetting: team, all, free; Count is team" );
	Check( kDefaultSpectate == Spectate::TeamLocked, "the default is Team locked" );
	Check( SpectateFromSaved( "Free look" ) == Spectate::FreeLook && SpectateFromSaved( "inter-team locked" ) == Spectate::InterTeamLocked && SpectateFromSaved( "TEAM LOCKED" ) == Spectate::TeamLocked, "SpectateFromSaved: names, any case" );
	Check( SpectateFromSaved( "free" ) == Spectate::FreeLook && SpectateFromSaved( "ALL" ) == Spectate::InterTeamLocked && SpectateFromSaved( "team" ) == Spectate::TeamLocked, "SpectateFromSaved: settings, any case" );
	Check( SpectateFromSaved( "" ) == Spectate::TeamLocked && SpectateFromSaved( nullptr ) == Spectate::TeamLocked && SpectateFromSaved( "roam" ) == Spectate::TeamLocked && SpectateFromSaved( "Free  look" ) == Spectate::TeamLocked, "SpectateFromSaved: empty, null and junk are Team locked" );
	const GamePlay plays[3] = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll };
	const char *const maps[3] = { "de_dust2_cz", "de_x", "de_x" };
	const Spectate all[3] = { Spectate::TeamLocked, Spectate::InterTeamLocked, Spectate::FreeLook };
	bool ok = true;
	for( int g = 0; g < 3; g++ )
		for( int s = 0; s < 3; s++ )
		{
			GameForm f = { "r", plays[g], maps[g], 5, 8, "", "2:30", 100, 10, false, 1 };
			f.spectate = all[s];
			GamePlan p;
			ok = ok && PlanGame( f, true, p ) == StartCheck::Ok && !p.settings.empty() && p.settings.back().name == "tf_spectate_mode" && p.settings.back().value == SpectateSetting( all[s] ) && p.spectate == all[s];
		}
	Check( ok, "PlanGame: every game play carries tf_spectate_mode with the chosen value as its last setting" );
	GameForm f = { "r", GamePlay::Default, "de_dust2_cz", 5, 8, "", "2:30", 100, 10, false, 1 };
	GamePlan p;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_spectate_mode", "team" ), "PlanGame: the default form sets team" );
	f.spectate = Spectate::Count;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_spectate_mode", "team" ) && p.spectate == Spectate::TeamLocked, "PlanGame: an out-of-range choice is Team locked" );
}

// P15ca.21: the "Auto kick bot when real player joins" box becomes tf_bot_auto_kick
void TestAutoKickSetting( void )
{
	GameForm f = { "r", GamePlay::Default, "de_dust2_cz", 5, 8, "", "2:30", 100, 10, true, 1 };
	GamePlan p;
	Check( f.autoKickBots == true, "AutoKick: a form built without the field has it on" );
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_bot_auto_kick", "1" ) && p.autoKickBots, "AutoKick: fill on, box on -> 1" );
	f.autoKickBots = false;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_bot_auto_kick", "0" ) && !p.autoKickBots, "AutoKick: fill on, box off -> 0" );
	f.fillBots = false;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_bot_auto_kick", "1" ) && p.autoKickBots, "AutoKick: fill off, hidden box off -> 1" );
	f.autoKickBots = true;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && Is( p, "tf_bot_auto_kick", "1" ) && p.autoKickBots, "AutoKick: fill off, hidden box on -> 1" );
	const GamePlay plays[3] = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll };
	const char *const maps[3] = { "de_dust2_cz", "de_x", "de_x" };
	bool ok = true;
	for( int g = 0; g < 3; g++ )
	{
		GameForm h = { "r", plays[g], maps[g], 5, 8, "", "2:30", 100, 10, true, 1 };
		GamePlan q;
		ok = ok && PlanGame( h, true, q ) == StartCheck::Ok && q.settings.size() >= 4;
		if( !ok ) break;
		size_t k = 0;
		while( k < q.settings.size() && q.settings[k].name != "tf_bot_quota" ) k++;
		ok = ok && k + 2 < q.settings.size()
			&& q.settings[k + 1].name == "tf_bot_auto_kick" && q.settings[k + 2].name == "tf_bot_difficulty" && q.settings.back().name == "tf_spectate_mode";
	}
	Check( ok, "AutoKick: after tf_bot_quota and before tf_bot_difficulty in every game play, spectate still last" );
}

// P15ck.8: the Weather and Time of day rows
using tf_weather_choice::HostKind;
using tf_weather_choice::HostTime;
void TestWeatherRows( void )
{
	// the lists
	const GamePlay all[3] = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll };
	bool ok = true;
	for( GamePlay g : all )
	{
		const std::vector<HostKind> ks = WeatherKindsFor( g );
		const std::vector<HostTime> ts = WeatherTimesFor( g );
		ok = ok && ks.size() == 7 && ts.size() == 5
			&& ks[0] == HostKind::Random && ks[1] == HostKind::Off && ks[2] == HostKind::Clear && ks[3] == HostKind::Rain && ks[4] == HostKind::Snow && ks[5] == HostKind::Fog && ks[6] == HostKind::Storm
			&& ts[0] == HostTime::Random && ts[1] == HostTime::Original && ts[2] == HostTime::Dawn && ts[3] == HostTime::Dusk && ts[4] == HostTime::Night;
	}
	Check( ok, "Weather: Default, Team Deathmatch and Free For All offer 7 kinds (Random, Off, Clear, Rain, Snow, Fog, Thunderstorm) and 5 times (Random, Original, Dawn, Dusk, Night)" );
	const GamePlay dark[2] = { GamePlay::Ghost, GamePlay::Zombie };
	ok = true;
	for( GamePlay g : dark )
	{
		const std::vector<HostKind> ks = WeatherKindsFor( g );
		const std::vector<HostTime> ts = WeatherTimesFor( g );
		ok = ok && ks.size() == 6 && ks[0] == HostKind::Random && ks[1] == HostKind::Off && ks[2] == HostKind::Clear && ks[3] == HostKind::Rain && ks[4] == HostKind::Fog && ks[5] == HostKind::Storm
			&& ts.size() == 3 && ts[0] == HostTime::Random && ts[1] == HostTime::Dusk && ts[2] == HostTime::Night
			&& !WeatherOffered( g, HostKind::Snow ) && !WeatherOffered( g, HostTime::Original ) && !WeatherOffered( g, HostTime::Dawn );
	}
	Check( ok, "Weather: Ghost and Zombie offer Random, Off, Clear, Rain, Fog, Thunderstorm and Random, Dusk, Night (no Snow, Original, Dawn)" );
	Check( !strcmp( tf_weather_choice::Label( HostKind::Storm ), "Thunderstorm" ) && !strcmp( tf_weather_choice::Label( HostTime::Night ), "Night" ), "Weather: the row labels come from tf_weather_choice" );

	// the plan: every combination, settings unchanged
	GameForm f = { "Weather", GamePlay::Default, "de_dust2_cz", 5, 8, "", "2:30", 100, 10, true, 1 };
	Check( f.weather == HostKind::Random && f.weatherTime == HostTime::Random, "Weather: a form built without the rows is Random / Random" );
	GamePlan p;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.weather.size() == 2 && p.weather[0].name == "tf_weather" && p.weather[0].value == "random" && p.weather[1].name == "tf_weather_time" && p.weather[1].value == "random",
		"Weather: the default form sends tf_weather random and tf_weather_time random, in that order" );
	Check( p.settings.size() == 8 && p.settings.back().name == "tf_spectate_mode" && !Find( p, "tf_weather" ) && !Find( p, "tf_weather_time" ), "Weather: `settings` keeps its 8 names with tf_spectate_mode last" );
	ok = true;
	for( int k = 0; k < (int)HostKind::Count; k++ )
		for( int t = 0; t < (int)HostTime::Count; t++ )
		{
			f.weather = (HostKind)k;
			f.weatherTime = (HostTime)t;
			ok = ok && PlanGame( f, true, p ) == StartCheck::Ok && p.weather.size() == 2
				&& p.weather[0].value == tf_weather_choice::SettingWord( (HostKind)k ) && p.weather[1].value == tf_weather_choice::SettingWord( (HostTime)t ) && p.settings.size() == 8;
		}
	Check( ok, "Weather: PlanGame sends the setting word of every kind and every time (Default)" );
	f.weather = HostKind::Off; f.weatherTime = HostTime::Night;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.weather[0].value == "off" && p.weather[1].value == "night", "Weather: Off still sends both settings (the time is kept)" );
	f.weather = HostKind::Rain;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.weather[0].value == "rain" && p.weather[1].value == "night", "Weather: Rain + Night -> rain, night" );
	f.weather = HostKind::Storm;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.weather[0].value == "storm", "Weather: Thunderstorm is the word storm" );
	// every game play fills the plan
	ok = true;
	const GamePlay plays[5] = { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll, GamePlay::Ghost, GamePlay::Zombie };
	for( GamePlay g : plays )
	{
		GameForm h = { "r", g, "de_dust2_cz", 5, 8, "", "2:30", 100, 10, true, 1 };
		h.weather = HostKind::Fog; h.weatherTime = HostTime::Dusk;
		ok = ok && PlanGame( h, true, p ) == StartCheck::Ok && p.weather.size() == 2 && p.weather[0].value == "fog" && p.weather[1].value == "dusk" && p.settings.size() >= 5;
	}
	Check( ok, "Weather: PlanGame fills the weather settings for all five game plays" );
	// a choice the game play does not offer is sent as Random
	GameForm gf = { "g", GamePlay::Ghost, "de_dust2_cz", 5, 8, "", "2:30", 100, 10, true, 1 };
	gf.weather = HostKind::Snow; gf.weatherTime = HostTime::Dawn;
	Check( PlanGame( gf, true, p ) == StartCheck::Ok && p.weather[0].value == "random" && p.weather[1].value == "random", "Weather: Ghost with Snow and Dawn sends random, random" );
	gf.play = GamePlay::Zombie; gf.weather = HostKind::Storm; gf.weatherTime = HostTime::Original;
	Check( PlanGame( gf, true, p ) == StartCheck::Ok && p.weather[0].value == "storm" && p.weather[1].value == "random", "Weather: Zombie keeps Thunderstorm and drops Original" );
	// the failed plans leave the weather alone
	f.map = "";
	Check( PlanGame( f, true, p ) == StartCheck::NoMap, "Weather: a plan with no map is still NoMap" );

	// saved values
	Check( WeatherKindFromSaved( "rain" ) == HostKind::Rain && WeatherKindFromSaved( "STORM" ) == HostKind::Storm && WeatherKindFromSaved( " snow " ) == HostKind::Snow && WeatherKindFromSaved( "off" ) == HostKind::Off
		&& WeatherKindFromSaved( "clear" ) == HostKind::Clear && WeatherKindFromSaved( "fog" ) == HostKind::Fog && WeatherKindFromSaved( "random" ) == HostKind::Random, "WeatherKindFromSaved: every word, letter case and spaces" );
	Check( WeatherTimeFromSaved( "night" ) == HostTime::Night && WeatherTimeFromSaved( "Dusk" ) == HostTime::Dusk && WeatherTimeFromSaved( "dawn" ) == HostTime::Dawn && WeatherTimeFromSaved( "ORIGINAL" ) == HostTime::Original && WeatherTimeFromSaved( "random" ) == HostTime::Random,
		"WeatherTimeFromSaved: every word and letter case" );
	Check( WeatherKindFromSaved( "" ) == HostKind::Random && WeatherKindFromSaved( nullptr ) == HostKind::Random && WeatherKindFromSaved( "blizzard" ) == HostKind::Random && WeatherKindFromSaved( "Thunderstorm" ) == HostKind::Random,
		"WeatherKindFromSaved: empty, nullptr and junk (an older menu) are Random" );
	Check( WeatherTimeFromSaved( "" ) == HostTime::Random && WeatherTimeFromSaved( nullptr ) == HostTime::Random && WeatherTimeFromSaved( "midnight" ) == HostTime::Random, "WeatherTimeFromSaved: empty, nullptr and junk are Random" );

	// fitting
	HostKind k = HostKind::Snow;
	HostTime t = HostTime::Dawn;
	Check( FitWeatherToPlay( GamePlay::Ghost, k, t ) && k == HostKind::Random && t == HostTime::Random, "FitWeatherToPlay: a saved snow and dawn with Ghost selected fall back to Random" );
	k = HostKind::Snow; t = HostTime::Original;
	Check( FitWeatherToPlay( GamePlay::Zombie, k, t ) && k == HostKind::Random && t == HostTime::Random, "FitWeatherToPlay: snow and original with Zombie selected fall back to Random" );
	k = HostKind::Rain; t = HostTime::Night;
	Check( !FitWeatherToPlay( GamePlay::Ghost, k, t ) && k == HostKind::Rain && t == HostTime::Night, "FitWeatherToPlay: rain and night stay in Ghost" );
	k = HostKind::Snow; t = HostTime::Original;
	Check( !FitWeatherToPlay( GamePlay::Default, k, t ) && k == HostKind::Snow && t == HostTime::Original, "FitWeatherToPlay: nothing changes for Default" );
	k = HostKind::Snow; t = HostTime::Night;
	Check( FitWeatherToPlay( GamePlay::Ghost, k, t ) && k == HostKind::Random && t == HostTime::Night, "FitWeatherToPlay: only the row that is not offered changes" );
	Check( !WeatherTimeActive( HostKind::Off ) && WeatherTimeActive( HostKind::Random ) && WeatherTimeActive( HostKind::Clear ) && WeatherTimeActive( HostKind::Storm ), "WeatherTimeActive: only Off greys Time of day" );
}

// P15co.5: the Bot chat row
void TestCreateServerBotChat( void )
{
	Check( BotChatFromSaved( "on" ) == BotChat::On && BotChatFromSaved( "plans" ) == BotChat::PlansOnly && BotChatFromSaved( "off" ) == BotChat::Off, "BotChat: the saved words" );
	Check( BotChatFromSaved( " OFF " ) == BotChat::Off && BotChatFromSaved( "Plans" ) == BotChat::PlansOnly && BotChatFromSaved( "Team plans only" ) == BotChat::PlansOnly, "BotChat: letter case, spaces and the label" );
	Check( BotChatFromSaved( nullptr ) == BotChat::On && BotChatFromSaved( "" ) == BotChat::On && BotChatFromSaved( "loud" ) == BotChat::On, "BotChat: nullptr, empty and unknown (an older menu) are On" );
	Check( !strcmp( BotChatLabel( BotChat::On ), "On" ) && !strcmp( BotChatLabel( BotChat::PlansOnly ), "Team plans only" ) && !strcmp( BotChatLabel( BotChat::Off ), "Off" ) && !BotChatLabel( BotChat::Count )[0], "BotChat: labels" );
	Check( !strcmp( BotChatWord( BotChat::On ), "on" ) && !strcmp( BotChatWord( BotChat::PlansOnly ), "plans" ) && !strcmp( BotChatWord( BotChat::Off ), "off" ) && !BotChatWord( BotChat::Count )[0], "BotChat: words" );
	GameForm f = { "Chat", GamePlay::Default, "de_dust2_cz", 5, 8, "", "2:30", 100, 10, true, 1 };
	Check( f.botChat == BotChat::On, "BotChat: a form built without the row is On" );
	GamePlan base;
	Check( PlanGame( f, true, base ) == StartCheck::Ok && base.botChat.name == "tf_bot_chat" && base.botChat.value == "on", "BotChat: the default form sends tf_bot_chat on" );
	bool ok = true;
	for( int i = 0; i < (int)BotChat::Count; i++ )
	{
		f.botChat = (BotChat)i;
		GamePlan p;
		if( PlanGame( f, true, p ) != StartCheck::Ok || p.botChat.name != "tf_bot_chat" || p.botChat.value != BotChatWord( (BotChat)i )
			|| p.settings.size() != base.settings.size() || p.weather.size() != 2 ) ok = false;
		for( size_t k = 0; k < p.settings.size(); k++ )
			if( p.settings[k].name != base.settings[k].name || ( p.settings[k].value != base.settings[k].value )) ok = false;
	}
	Check( ok, "BotChat: every value sends its word and leaves `settings` (count, order, values) and `weather` unchanged" );
	f.botChat = BotChat::Off;
	ok = true;
	for( int g = 0; g < (int)GamePlay::Count; g++ )
	{
		f.play = (GamePlay)g;
		f.map = "de_dust2_cz";
		GamePlan p;
		if( PlanGame( f, true, p ) != StartCheck::Ok || p.botChat.value != "off" ) ok = false;
	}
	Check( ok, "BotChat: Off is sent for all five game plays (also with Fill with bots off)" );
	f.fillBots = false; f.botChat = BotChat::PlansOnly;
	GamePlan p2;
	Check( PlanGame( f, true, p2 ) == StartCheck::Ok && p2.botChat.value == "plans", "BotChat: sent with Fill with bots off (bots can be added by command)" );
	f.botChat = (BotChat)77;
	Check( PlanGame( f, true, p2 ) == StartCheck::Ok && p2.botChat.value == "on", "BotChat: an out-of-range value is On" );
	f.map = ""; f.botChat = BotChat::Off;
	Check( PlanGame( f, true, p2 ) == StartCheck::NoMap, "BotChat: a plan with no map is still NoMap" );
}

// P15cz.3: the Sub game play row (Default / Gun game / Random)
void TestDeathmatchTypeRow( void )
{
	using tf_deathmatch_type::DeathmatchType;
	Check( DeathmatchTypeRowShown( GamePlay::TeamDeathmatch ) && DeathmatchTypeRowShown( GamePlay::FreeForAll ) && !DeathmatchTypeRowShown( GamePlay::Default ) && !DeathmatchTypeRowShown( GamePlay::Ghost ) && !DeathmatchTypeRowShown( GamePlay::Zombie ), "DeathmatchTypeRow: shown only for Team Deathmatch and Free For All" );
	Check( tf_deathmatch_type::FromSaved( "" ) == DeathmatchType::Default && tf_deathmatch_type::FromSaved( nullptr ) == DeathmatchType::Default && tf_deathmatch_type::FromSaved( "bogus" ) == DeathmatchType::Default, "DeathmatchTypeRow: nothing saved or an unknown word is Default" );
	Check( tf_deathmatch_type::FromSaved( "gungame" ) == DeathmatchType::GunGame && tf_deathmatch_type::FromSaved( "random" ) == DeathmatchType::Random, "DeathmatchTypeRow: the saved words" );
	GameForm f = { "T", GamePlay::TeamDeathmatch, "de_dust2_cz", 5, 8, "", "3:00", 100, 10, true, 1 };
	Check( f.deathmatchType == DeathmatchType::Default, "DeathmatchTypeRow: a form built without the row is Default" );
	GamePlan base;
	Check( PlanGame( f, true, base ) == StartCheck::Ok && base.deathmatchType.name == "tf_deathmatch_type" && base.deathmatchType.value == "default", "DeathmatchTypeRow: the default Team Deathmatch form sends tf_deathmatch_type default" );
	f.deathmatchType = DeathmatchType::GunGame;
	GamePlan p;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.deathmatchType.value == "gungame", "DeathmatchTypeRow: Team Deathmatch with Gun game sends gungame" );
	f.play = GamePlay::FreeForAll; f.deathmatchType = DeathmatchType::Random;
	GamePlan pf;
	Check( PlanGame( f, true, pf ) == StartCheck::Ok && pf.deathmatchType.value == "random", "DeathmatchTypeRow: Free For All with Random sends random" );
	bool ok = true;
	for( int g = 0; g < (int)GamePlay::Count; g++ )
	{
		f.play = (GamePlay)g;
		f.deathmatchType = DeathmatchType::GunGame;
		GamePlan q;
		const bool shown = f.play == GamePlay::TeamDeathmatch || f.play == GamePlay::FreeForAll;
		if( PlanGame( f, true, q ) != StartCheck::Ok || q.deathmatchType.value != ( shown ? "gungame" : "default" )) ok = false;
	}
	Check( ok, "DeathmatchTypeRow: Default, Ghost and Zombie forms send default whatever the row holds (kept while hidden)" );
	f.play = GamePlay::TeamDeathmatch;
	f.deathmatchType = (DeathmatchType)77;
	GamePlan bad;
	Check( PlanGame( f, true, bad ) == StartCheck::Ok && bad.deathmatchType.value == "default", "DeathmatchTypeRow: an out-of-range kind is Default" );
	f.deathmatchType = DeathmatchType::Random;
	GamePlan r1;
	f.play = GamePlay::TeamDeathmatch;
	PlanGame( f, true, r1 );
	f.deathmatchType = DeathmatchType::Default;
	GamePlan r2;
	PlanGame( f, true, r2 );
	ok = r1.settings.size() == r2.settings.size() && r1.settings.size() == 8 && r1.settings.back().name == "tf_spectate_mode" && r1.weather.size() == 2 && r1.zombieType.value == "classic";
	for( size_t k = 0; ok && k < r1.settings.size(); k++ )
		if( r1.settings[k].name != r2.settings[k].name || r1.settings[k].value != r2.settings[k].value ) ok = false;
	Check( ok, "DeathmatchTypeRow: the kind leaves `settings` (8 names, spectate last), `weather` and the Zombie type unchanged" );
}

// P15dc.2 (D2.1): the Weapon order row (Sequential / Random) under the Sub game play row
void TestGunGameOrderRow( void )
{
	using tf_deathmatch_type::DeathmatchType;
	using tf_gungame_order::Order;
	bool shownOk = true;
	for( int g = 0; g < (int)GamePlay::Count; g++ )
		for( int t = 0; t < (int)DeathmatchType::Count; t++ )
		{
			const bool want = ( g == (int)GamePlay::TeamDeathmatch || g == (int)GamePlay::FreeForAll ) && t != (int)DeathmatchType::Default;
			if( GunGameOrderRowShown( (GamePlay)g, (DeathmatchType)t ) != want )
				shownOk = false;
		}
	Check( shownOk, "GunGameOrderRow: shown for Team Deathmatch and Free For All with Gun game or Random, hidden with Default and for Default, Ghost and Zombie" );
	Check( tf_gungame_order::FromSaved( "" ) == Order::Random && tf_gungame_order::FromSaved( nullptr ) == Order::Random && tf_gungame_order::FromSaved( "bogus" ) == Order::Random && tf_gungame_order::FromSaved( "sequential" ) == Order::Sequential, "GunGameOrderRow: nothing saved or an unknown word is Random" );
	GameForm f = { "T", GamePlay::TeamDeathmatch, "de_dust2_cz", 5, 8, "", "3:00", 100, 10, true, 1 };
	Check( f.gungameOrder == Order::Random, "GunGameOrderRow: a form built without the row is Random" );
	f.deathmatchType = DeathmatchType::GunGame;
	f.gungameOrder = Order::Sequential;
	GamePlan p;
	Check( PlanGame( f, true, p ) == StartCheck::Ok && p.gungameOrder.name == "tf_gungame_order" && p.gungameOrder.value == "sequential", "GunGameOrderRow: a Team Deathmatch Gun game form with Sequential sends tf_gungame_order sequential" );
	f.play = GamePlay::FreeForAll; f.deathmatchType = DeathmatchType::Random; f.gungameOrder = Order::Random;
	GamePlan pf;
	Check( PlanGame( f, true, pf ) == StartCheck::Ok && pf.gungameOrder.value == "random", "GunGameOrderRow: a Free For All Random form with Random sends random" );
	f.play = GamePlay::FreeForAll; f.deathmatchType = DeathmatchType::Random; f.gungameOrder = Order::Sequential;
	GamePlan pr;
	Check( PlanGame( f, true, pr ) == StartCheck::Ok && pr.gungameOrder.value == "sequential", "GunGameOrderRow: Random sub game play keeps the chosen order (it applies if Random draws Gun game)" );
	f.play = GamePlay::TeamDeathmatch; f.deathmatchType = DeathmatchType::Default; f.gungameOrder = Order::Sequential;
	GamePlan pd;
	Check( PlanGame( f, true, pd ) == StartCheck::Ok && pd.gungameOrder.value == "random", "GunGameOrderRow: a Default sub game play hides the row: random is sent (the saved Sequential is kept by the menu)" );
	bool ok = true;
	for( int g = 0; g < (int)GamePlay::Count; g++ )
	{
		f.play = (GamePlay)g; f.deathmatchType = DeathmatchType::GunGame; f.gungameOrder = Order::Sequential;
		GamePlan q;
		const bool shown = f.play == GamePlay::TeamDeathmatch || f.play == GamePlay::FreeForAll;
		if( PlanGame( f, true, q ) != StartCheck::Ok || q.gungameOrder.value != ( shown ? "sequential" : "random" )) ok = false;
	}
	Check( ok, "GunGameOrderRow: Default, Ghost (and Zombie) forms send random whatever the row holds" );
	f.play = GamePlay::TeamDeathmatch; f.deathmatchType = DeathmatchType::GunGame; f.gungameOrder = (Order)77;
	GamePlan bad;
	Check( PlanGame( f, true, bad ) == StartCheck::Ok && bad.gungameOrder.value == "random", "GunGameOrderRow: an out-of-range order is Random" );
	f.gungameOrder = Order::Sequential;
	GamePlan s1;
	PlanGame( f, true, s1 );
	f.gungameOrder = Order::Random;
	GamePlan s2;
	PlanGame( f, true, s2 );
	ok = s1.settings.size() == s2.settings.size() && s1.settings.size() == 8 && s1.settings.back().name == "tf_spectate_mode" && s1.weather.size() == 2 && s1.deathmatchType.value == "gungame";
	for( size_t k = 0; ok && k < s1.settings.size(); k++ )
		if( s1.settings[k].name != s2.settings[k].name || s1.settings[k].value != s2.settings[k].value ) ok = false;
	Check( ok, "GunGameOrderRow: the order leaves `settings` (8 names, spectate last), `weather` and the kind unchanged" );
}

// P15cr.5: the Zombie type row
void TestZombieTypeRow( void )
{
	Check( ZombieTypeRowShown( GamePlay::Zombie ) && !ZombieTypeRowShown( GamePlay::Default ) && !ZombieTypeRowShown( GamePlay::TeamDeathmatch ) && !ZombieTypeRowShown( GamePlay::FreeForAll ) && !ZombieTypeRowShown( GamePlay::Ghost ), "ZombieTypeRow: shown only for Zombie" );
	Check( tf_zombie_type::FromSaved( nullptr ) == tf_zombie_type::ZombieType::Classic && tf_zombie_type::FromSaved( "" ) == tf_zombie_type::ZombieType::Classic && tf_zombie_type::FromSaved( "bogus" ) == tf_zombie_type::ZombieType::Classic, "ZombieTypeRow: nothing saved (an older menu) is Classic" );
	Check( tf_zombie_type::FromSaved( "survivor" ) == tf_zombie_type::ZombieType::Survivor && tf_zombie_type::FromSaved( "Mix" ) == tf_zombie_type::ZombieType::Mix, "ZombieTypeRow: the saved words" );
	GameForm f = { "Z", GamePlay::Zombie, "zm_test", 5, 8, "", "3:00", 100, 10, true, 1 };
	Check( f.zombieType == tf_zombie_type::ZombieType::Classic, "ZombieTypeRow: a form built without the row is Classic" );
	GamePlan base;
	f.map = "de_dust2_cz";
	Check( PlanGame( f, true, base ) == StartCheck::Ok && base.zombieType.name == "tf_zombie_type" && base.zombieType.value == "classic", "ZombieTypeRow: the default Zombie form sends tf_zombie_type classic" );
	bool ok = true;
	for( int t = 0; t < (int)tf_zombie_type::ZombieType::Count; t++ )
	{
		f.zombieType = (tf_zombie_type::ZombieType)t;
		GamePlan p;
		if( PlanGame( f, true, p ) != StartCheck::Ok || p.zombieType.name != "tf_zombie_type" || p.zombieType.value != tf_zombie_type::Word( (tf_zombie_type::ZombieType)t )
			|| p.settings.size() != base.settings.size() || p.weather.size() != 2 || p.botChat.name != "tf_bot_chat" ) ok = false;
		for( size_t k = 0; k < p.settings.size(); k++ )
			if( p.settings[k].name != base.settings[k].name || p.settings[k].value != base.settings[k].value ) ok = false;
	}
	Check( ok, "ZombieTypeRow: every type sends its word and leaves `settings` (8 names, spectate last), `weather` and `botChat` unchanged" );
	f.zombieType = tf_zombie_type::ZombieType::Survivor;
	ok = true;
	for( int g = 0; g < (int)GamePlay::Count; g++ )
	{
		f.play = (GamePlay)g;
		f.map = "de_dust2_cz";
		GamePlan p;
		const bool zombie = f.play == GamePlay::Zombie;
		if( PlanGame( f, true, p ) != StartCheck::Ok || p.zombieType.value != ( zombie ? "survivor" : "classic" )) ok = false;
	}
	Check( ok, "ZombieTypeRow: Survivor is sent for Zombie, every other game play sends classic" );
	f.play = GamePlay::Zombie;
	f.zombieType = (tf_zombie_type::ZombieType)77;
	GamePlan p2;
	Check( PlanGame( f, true, p2 ) == StartCheck::Ok && p2.zombieType.value == "classic", "ZombieTypeRow: an out-of-range type is Classic" );
	f.map = "de_dust2_cz"; f.zombieType = tf_zombie_type::ZombieType::Nemesis;
	GamePlan pn;
	Check( PlanGame( f, true, pn ) == StartCheck::Ok && pn.zombieType.value == "nemesis" && tf_zombie_type::FromSaved( "mix" ) == tf_zombie_type::ZombieType::Mix && (int)tf_zombie_type::ZombieType::Mix == 3 && tf_zombie_type::FromSaved( "nemesis" ) == tf_zombie_type::ZombieType::Nemesis, "ZombieTypeRow: Nemesis sends tf_zombie_type nemesis; saved mix is index 3 (P15cs.5)" );
	f.map = ""; f.zombieType = tf_zombie_type::ZombieType::Mix;
	Check( PlanGame( f, true, p2 ) == StartCheck::NoMap, "ZombieTypeRow: a plan with no map is still NoMap" );
}

void CreateServerSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestZombieTypeRow();	// P15cr.5
	TestDeathmatchTypeRow();	// P15cz.3
	TestGunGameOrderRow();	// P15dc.2
	TestModes();
	TestDefaultPlay();
	TestSaved();
	TestPlayers32();
	TestRoomName();
	TestPassword();
	TestPlan();
	TestGamePlays();
	TestGamePlayFromOld();
	TestGhostPlay();	// P15cf.2
	TestMapFits();
	TestRoundTime();
	TestLimitsAndBots();
	TestPlanGame();
	TestHostageRoundTime();
	TestSpectate();
	TestAutoKickSetting();
	TestWeatherRows();	// P15ck.8
	TestCreateServerBotChat();	// P15co.5
	gEngfuncs.Con_Printf( "tf_create_server_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_CreateServer_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_create_server_selftest", CreateServerSelfTest_f );
}

#endif // TF_DEV_TESTS
