/*
tf_map_capacity_selftest.cpp - tf_map_capacity_selftest console command (Tactical Force P15ce.9)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises game_shared/tf_map_capacity.h: the spawn classes counted from a BSP entity lump and the players a map holds per game play.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_map_capacity.h"
#include <string.h>
#include <stdio.h>
#include <string>
#include <vector>

using namespace tf_map_capacity;
using tf_create_server::GamePlay;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void PutInt( std::vector<unsigned char> &b, size_t at, int v )
{
	for( int i = 0; i < 4; i++ ) b[at + i] = (unsigned char)(( (unsigned)v >> ( 8 * i )) & 255u );
}

// a BSP with a header (version, 15 lumps: the entity lump first, the rest empty) and the entity text (NUL-terminated) right after it
std::vector<unsigned char> MakeBsp( int version, const std::string &ents )
{
	const size_t header = 4 + 15 * 8;
	std::vector<unsigned char> b( header + ents.size() + 1, 0 );
	PutInt( b, 0, version );
	PutInt( b, 4, (int)header );
	PutInt( b, 8, (int)ents.size() + 1 );
	memcpy( &b[header], ents.c_str(), ents.size() + 1 );
	return b;
}

std::string Spot( const char *cls, const char *origin )
{
	return std::string( "{\n\"classname\" \"" ) + cls + "\"\n\"origin\" \"" + origin + "\"\n\"angles\" \"0 90 0\"\n}\n";
}

void TestCount( void )
{
	std::string e = "{\n\"classname\" \"worldspawn\"\n\"wad\" \"cs_dust.wad\"\n}\n";
	for( int i = 0; i < 3; i++ ) e += Spot( "info_player_deathmatch", ( std::to_string( 100 * ( i + 1 )) + " 20 30" ).c_str());
	for( int i = 0; i < 5; i++ ) e += Spot( "info_player_start", ( "40 " + std::to_string( 50 * ( i + 1 )) + " -8" ).c_str());
	e += Spot( "info_vip_start", "7 8 9" );
	e += Spot( "info_player_start", "0 0 0" );	// a spot at the origin is not counted
	e += Spot( "info_player_deathmatch", "0.0 0 0.00" );
	e += Spot( "weapon_ak47", "1 2 3" );	// another class
	SpawnCounts c = { 9, 9, 9, false };
	std::vector<unsigned char> b = MakeBsp( 30, e );
	Check( CountSpawns( b.data(), (int)b.size(), c ) && c.read && c.rebel == 3 && c.sf == 5 && c.vip == 1, "CountSpawns: a v30 header with 3 T, 5 CT and 1 VIP spots -> 3 / 5 / 1" );
	b = MakeBsp( 29, e );
	Check( CountSpawns( b.data(), (int)b.size(), c ) && c.rebel == 3 && c.sf == 5, "CountSpawns: version 29 reads the same" );
	b = MakeBsp( (int)( 'B' | ( 'S' << 8 ) | ( 'P' << 16 ) | ( '2' << 24 )), e );
	Check( CountSpawns( b.data(), (int)b.size(), c ) && c.rebel == 3 && c.sf == 5, "CountSpawns: a BSP2 header reads the same" );
	b = MakeBsp( (int)( '2' | ( 'P' << 8 ) | ( 'S' << 16 ) | ( 'B' << 24 )), e );
	Check( CountSpawns( b.data(), (int)b.size(), c ) && c.rebel == 3 && c.sf == 5, "CountSpawns: the extended 2PSB header reads the same" );

	// keys in any order, extra whitespace, other keys, no trailing newline, an entity without an origin
	const std::string odd = "{ \"origin\" \"16 32 48\"   \"targetname\" \"a\"\n  \"classname\" \"info_player_deathmatch\" }\n{\"classname\" \"info_player_start\"}\n{ \"classname\" \"info_player_start\" \"origin\" \" -1  2e1 3 \" }";
	b = MakeBsp( 30, odd );
	Check( CountSpawns( b.data(), (int)b.size(), c ) && c.rebel == 1 && c.sf == 1 && c.vip == 0, "CountSpawns: keys in any order, odd spacing, scientific notation; an entity with no origin is not counted" );
	b = MakeBsp( 30, "" );
	Check( CountSpawns( b.data(), (int)b.size(), c ) && c.read && c.rebel == 0 && c.sf == 0 && c.vip == 0, "CountSpawns: an entity lump with no entity (only the NUL) reads and counts 0" );
}

void TestRefusals( void )
{
	SpawnCounts c = { 5, 5, 5, true };
	std::vector<unsigned char> b = MakeBsp( 30, Spot( "info_player_start", "1 2 3" ));
	Check( !CountSpawns( nullptr, 100, c ) && !c.read && c.rebel == 0, "CountSpawns: nullptr -> false" );
	c.read = true;
	Check( !CountSpawns( b.data(), 11, c ) && !c.read, "CountSpawns: a header shorter than 12 bytes -> false" );
	std::vector<unsigned char> v99 = MakeBsp( 99, Spot( "info_player_start", "1 2 3" ));
	Check( !CountSpawns( v99.data(), (int)v99.size(), c ), "CountSpawns: version 99 -> false" );
	std::vector<unsigned char> past = b;
	PutInt( past, 8, 100000 );
	Check( !CountSpawns( past.data(), (int)past.size(), c ), "CountSpawns: a lump past the end of the file -> false" );
	std::vector<unsigned char> zero = b;
	PutInt( zero, 8, 0 );
	Check( !CountSpawns( zero.data(), (int)zero.size(), c ), "CountSpawns: a lump of length 0 -> false" );
	std::vector<unsigned char> neg = b;
	PutInt( neg, 4, -4 );
	Check( !CountSpawns( neg.data(), (int)neg.size(), c ), "CountSpawns: a negative offset -> false" );
	std::vector<unsigned char> negLen = b;
	PutInt( negLen, 8, -1 );
	Check( !CountSpawns( negLen.data(), (int)negLen.size(), c ), "CountSpawns: a negative length -> false" );
	std::vector<unsigned char> huge = b;
	PutInt( huge, 4, 0x7fffffff );
	PutInt( huge, 8, 0x7fffffff );
	Check( !CountSpawns( huge.data(), (int)huge.size(), c ), "CountSpawns: offset + length overflowing 32 bits -> false (no wrap)" );
	// a truncated text and a quote that never closes do not run past the lump
	std::string cut = "{ \"classname\" \"info_player_start\" \"origin\" \"1 2";
	std::vector<unsigned char> t = MakeBsp( 30, cut );
	CountSpawns( t.data(), (int)t.size(), c );
	Check( c.sf == 0, "CountSpawns: an unterminated value is not counted and does not run past the lump" );
}

void TestCapacity( void )
{
	const SpawnCounts s35 = { 3, 5, 0, true };
	Check( Capacity( GamePlay::Default, s35, 0 ) == 6, "Capacity: Default with 3 T and 5 CT spots -> 2 x min = 6" );
	Check( Capacity( GamePlay::TeamDeathmatch, s35, 24 ) == 24, "Capacity: Team Deathmatch with a spawn file of 24 points -> 24" );
	Check( Capacity( GamePlay::TeamDeathmatch, s35, 1 ) == 6 && Capacity( GamePlay::TeamDeathmatch, s35, 0 ) == 6, "Capacity: Team Deathmatch with 1 or 0 file points (below the minimum) -> as Default, 6" );
	Check( Capacity( GamePlay::FreeForAll, s35, 0 ) == 8, "Capacity: Free For All without a file, 3 + 5 spots -> 8" );
	Check( Capacity( GamePlay::FreeForAll, s35, 12 ) == 12 && Capacity( GamePlay::FreeForAll, s35, 2 ) == 2, "Capacity: Free For All with a file of 12 (or exactly the minimum 2) -> the file points" );
	const SpawnCounts big = { 40, 40, 0, true };
	Check( Capacity( GamePlay::Default, big, 0 ) == 32 && Capacity( GamePlay::FreeForAll, big, 0 ) == 32 && Capacity( GamePlay::TeamDeathmatch, big, 90 ) == 32, "Capacity: 40 / 40 spots or a 90-point file -> clamped to 32" );
	const SpawnCounts none = { 0, 0, 0, true };
	Check( Capacity( GamePlay::Default, none, 0 ) == 2 && Capacity( GamePlay::FreeForAll, none, 0 ) == 2, "Capacity: 0 / 0 spots -> the minimum 2" );
	const SpawnCounts lopsided = { 1, 9, 0, true };
	Check( Capacity( GamePlay::Default, lopsided, 0 ) == 2 && Capacity( GamePlay::FreeForAll, lopsided, 0 ) == 10, "Capacity: 1 T and 9 CT -> Default 2 (the smaller team decides), Free For All 10" );
	const SpawnCounts unread = { 0, 0, 0, false };
	Check( Capacity( GamePlay::Default, unread, 0 ) == 32 && Capacity( GamePlay::TeamDeathmatch, unread, 5 ) == 32 && Capacity( GamePlay::FreeForAll, unread, 5 ) == 32, "Capacity: an unread map -> 32 (no limit known)" );
	const SpawnCounts odd = { 9, 10, 0, true };
	Check( Capacity( GamePlay::Default, odd, 0 ) == 18 && Capacity( GamePlay::FreeForAll, odd, 0 ) == 19, "Capacity: Free For All 9 + 10 spots -> 19 (odd: offered as an extra item by the form)" );
	const SpawnCounts neg = { -3, 4, 0, true };
	Check( Capacity( GamePlay::Default, neg, 0 ) == 2, "Capacity: a negative count is read as 0" );
	Check( kMaxPlayers == 32 && kMinPlayers == 2 && kMaxPlayers == tf_create_server::kMaxPlayers && kMinPlayers == tf_create_server::kMinPlayers, "constants: 2 and 32, the same as the form's" );
}
}

static void MapCapacitySelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestCount();
	TestRefusals();
	TestCapacity();
	gEngfuncs.Con_Printf( "tf_map_capacity_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_MapCapacity_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_map_capacity_selftest", MapCapacitySelfTest_f );
}

#endif // TF_DEV_TESTS
