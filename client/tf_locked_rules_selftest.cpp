/*
tf_locked_rules_selftest.cpp - tf_locked_rules_selftest console command (Tactical Force P15ax.3)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises game_shared/tf_locked_rules.h, the best-of-N rules of tf_round_rules.h and game_shared/tf_next_map.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_locked_rules.h"
#include "tf_next_map.h"
#include "tf_round_rules.h"
#include <string.h>

using namespace tf_locked_rules;
namespace rr = tf_round_rules;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestTable( void )
{
	static const char *const want[][2] = { { "mp_falldamage", "0" }, { "mp_weaponstay", "0" }, { "mp_forcerespawn", "1" }, { "mp_footsteps", "1" },
		{ "mp_autocrosshair", "0" }, { "mp_fraglimit", "0" }, { "mp_timelimit", "0" }, { "sv_aim", "0" } };
	bool ok = Count() == 8;
	for( int i = 0; ok && i < 8; i++ )
		ok = !strcmp( At( i ).cvar, want[i][0] ) && !strcmp( At( i ).value, want[i][1] );
	Check( ok, "table: exactly the 8 rows of the design, in order, with their values" );
	Check( !strcmp( At( -1 ).cvar, "mp_falldamage" ) && !strcmp( At( 99 ).cvar, "mp_falldamage" ), "table: At out of range gives the first row" );
	Check( Find( "MP_Footsteps" ) && !strcmp( Find( "MP_Footsteps" )->value, "1" ) && Find( "sv_aim" ) && !Find( "mp_friendlyfire" ) && !Find( nullptr ), "table: Find is case-insensitive, nullptr for an unlocked cvar and for nullptr" );
	Check( kFallDamage == 10.0f && !kWeaponStay && kForceRespawn && kFootsteps && !kAutoCrosshair, "table: the rule constants match the rows" );
}

void TestSameValue( void )
{
	Check( SameValue( "1", "1" ) && SameValue( "1.0", "1" ) && SameValue( "1.000000", "1" ) && SameValue( "0", "0.0" ), "SameValue: 1 = 1.0 = 1.000000, 0 = 0.0" );
	Check( !SameValue( "0", "0.5" ) && !SameValue( "1", "0" ) && !SameValue( "0.5", "0" ), "SameValue: different numbers differ" );
	Check( !SameValue( "1", "" ) && !SameValue( "", "1" ) && !SameValue( "", "" ), "SameValue: an empty text is never equal" );
	Check( !SameValue( nullptr, "1" ) && !SameValue( "1", nullptr ) && !SameValue( nullptr, nullptr ), "SameValue: nullptr is never equal" );
	Check( SameValue( "abc", "abc" ) && !SameValue( "abc", "abd" ) && !SameValue( "abc", "1" ), "SameValue: text that is not a number compares as text" );
}

void TestRoundTarget( void )
{
	bool valid;
	static const char *const good[] = { "5", "7", "9", "11", "13", "9.0" };
	static const int goodN[] = { 5, 7, 9, 11, 13, 9 };
	bool all = true;
	for( int i = 0; i < 6; i++ )
		all = all && rr::RoundTarget( good[i], valid ) == goodN[i] && valid;
	Check( all, "RoundTarget: 5, 7, 9, 11, 13 and 9.0 are valid" );
	static const char *const bad[] = { "", "0", "3", "8", "15", "abc", "-9", "9x", "12" };
	all = rr::RoundTarget( nullptr, valid ) == 9 && !valid;
	for( const char *b : bad )
		all = all && rr::RoundTarget( b, valid ) == 9 && !valid;
	Check( all, "RoundTarget: nullptr, empty, 0, 3, 8, 15, abc, -9, 9x, 12 use 9 and are invalid" );
	Check( rr::WinsNeeded( 5 ) == 3 && rr::WinsNeeded( 7 ) == 4 && rr::WinsNeeded( 9 ) == 5 && rr::WinsNeeded( 11 ) == 6 && rr::WinsNeeded( 13 ) == 7, "WinsNeeded: 3, 4, 5, 6, 7" );
}

bool Is( const rr::MatchEnd &m, bool over, rr::Winner w, rr::MatchWhy why ) { return m.over == over && m.winner == w && m.why == why; }

void TestCheckMatch( void )
{
	using W = rr::Winner;
	using Y = rr::MatchWhy;
	Check( Is( rr::CheckMatch( 5, 0, 5, 9 ), true, W::Rebel, Y::Majority ), "CheckMatch 9: 5-0 after 5 rounds: Rebel by majority" );
	Check( Is( rr::CheckMatch( 0, 5, 5, 9 ), true, W::SpecialForce, Y::Majority ), "CheckMatch 9: 0-5 after 5 rounds: Special Force by majority" );
	Check( Is( rr::CheckMatch( 4, 4, 8, 9 ), false, W::None, Y::None ), "CheckMatch 9: 4-4 after 8 rounds: not over" );
	Check( Is( rr::CheckMatch( 4, 4, 9, 9 ), true, W::Draw, Y::Rounds ), "CheckMatch 9: 4-4 after 9 rounds (one drawn round): a drawn match" );
	Check( Is( rr::CheckMatch( 4, 3, 9, 9 ), true, W::Rebel, Y::Rounds ), "CheckMatch 9: 4-3 after 9 rounds (two drawn): Rebel by rounds" );
	Check( Is( rr::CheckMatch( 3, 4, 9, 9 ), true, W::SpecialForce, Y::Rounds ), "CheckMatch 9: 3-4 after 9 rounds: Special Force by rounds" );
	Check( Is( rr::CheckMatch( 4, 3, 7, 9 ), false, W::None, Y::None ), "CheckMatch 9: 4-3 after 7 rounds: not over" );
	Check( Is( rr::CheckMatch( 3, 2, 5, 5 ), true, W::Rebel, Y::Majority ), "CheckMatch 5: 3-2 after 5: Rebel by majority" );
	Check( Is( rr::CheckMatch( 2, 2, 5, 5 ), true, W::Draw, Y::Rounds ), "CheckMatch 5: 2-2 after 5: a drawn match" );
	Check( Is( rr::CheckMatch( 0, 0, 5, 5 ), true, W::Draw, Y::Rounds ), "CheckMatch 5: 0-0 after 5 (all drawn rounds): a drawn match" );
	bool never = true;
	for( int target : { 5, 7, 9, 11, 13 } )
		for( int a = 0; a <= target; a++ )
			for( int b = 0; a + b <= target; b++ )
				never = never && rr::CheckMatch( a, b, target, target ).over;
	Check( never, "CheckMatch: every score with `target` rounds played is over (a match never lasts more than N rounds)" );
	Check( !strcmp( rr::MatchWhyName( Y::Majority ), "majority" ) && !strcmp( rr::MatchWhyName( Y::Rounds ), "rounds" ) && !strcmp( rr::MatchWhyName( Y::None ), "" ), "MatchWhyName: majority, rounds, empty" );
}

void TestKind( void )
{
	using tf_next_map::Kind;
	Check( Kind( "de_dust2" ) == "de_" && Kind( "DE_Nuke" ) == "de_" && Kind( "maps/de_aztec.bsp" ) == "de_" && Kind( "maps" "\\" "de_inferno.BSP" ) == "de_", "Kind: de_ maps (letter case, path and .bsp ignored)" );
	Check( Kind( "aim_map" ) == "aim_" && Kind( "fy_pool_day" ) == "fy_" && Kind( "awp_india" ) == "awp_" && Kind( "cs_office" ) == "cs_", "Kind: aim_, fy_ (first underscore only), awp_, cs_" );
	Check( Kind( "crossfire" ).empty() && Kind( "_test" ).empty() && Kind( "datacore" ).empty() && Kind( "" ).empty() && Kind( nullptr ).empty(), "Kind: no prefix gives the empty kind (crossfire, _test, datacore, empty, nullptr)" );
	Check( tf_next_map::BaseName( "Maps/De_Dust2.BSP" ) == "de_dust2" && tf_next_map::BaseName( nullptr ).empty(), "BaseName: lower-cased, no path, no .bsp" );
}

bool g_refuse1 = false, g_refuse2 = false;
bool ValidFn( const char *map, void * )
{
	if( g_refuse1 && !strcmp( map, "de_nuke" )) return false;
	if( g_refuse2 && ( !strcmp( map, "de_nuke" ) || !strcmp( map, "de_aztec" ))) return false;
	return true;
}

void TestChoose( void )
{
	const std::vector<std::string> inst = { "de_dust2", "de_nuke", "de_aztec", "fy_snow", "crossfire" };
	int dust = 0, nuke = 0, aztec = 0, other = 0;
	bool never = true;
	for( unsigned seed = 0; seed < 300; seed++ )
	{
		const tf_next_map::Pick p = tf_next_map::Choose( inst, "de_dust2", nullptr, nullptr, seed );
		if( p.next == "de_nuke" ) nuke++;
		else if( p.next == "de_aztec" ) aztec++;
		else if( p.next == "de_dust2" ) dust++;
		else other++;
		never = never && !p.sameMap && p.candidates == 2 && p.skipped == 0;
	}
	Check( dust == 0 && other == 0 && never, "Choose: de_dust2 never picks itself or another kind; two candidates, none skipped" );
	Check( nuke >= 100 && aztec >= 100, "Choose: the two candidates are picked fairly (seeds 0..299, at least 100 each)" );
	tf_next_map::Pick p = tf_next_map::Choose( inst, "fy_snow", nullptr, nullptr, 7 );
	Check( p.next == "fy_snow" && p.sameMap && p.candidates == 0, "Choose: the only map of its kind restarts itself" );
	p = tf_next_map::Choose( inst, "crossfire", nullptr, nullptr, 3 );
	Check( p.next == "crossfire" && p.sameMap, "Choose: a map with no prefix has no other map of its kind (crossfire)" );
	g_refuse1 = true; g_refuse2 = false;
	bool aztecOnly = true;
	for( unsigned seed = 0; seed < 20; seed++ )
	{
		p = tf_next_map::Choose( inst, "de_dust2", ValidFn, nullptr, seed );
		aztecOnly = aztecOnly && p.next == "de_aztec" && p.skipped == 1 && p.candidates == 1 && !p.sameMap;
	}
	Check( aztecOnly, "Choose: with de_nuke refused the pick is always de_aztec, skipped 1" );
	g_refuse1 = false; g_refuse2 = true;
	p = tf_next_map::Choose( inst, "de_dust2", ValidFn, nullptr, 5 );
	Check( p.next == "de_dust2" && p.sameMap && p.skipped == 2 && p.candidates == 0, "Choose: with both refused the current map restarts" );
	g_refuse1 = g_refuse2 = false;
	p = tf_next_map::Choose( { "de_dust2" }, "DE_DUST2", nullptr, nullptr, 1 );
	Check( p.next == "de_dust2" && p.sameMap, "Choose: DE_DUST2 and de_dust2 are the same map (case ignored)" );
	p = tf_next_map::Choose( { "maps/de_dust2.bsp", "maps/de_nuke.bsp" }, "de_dust2", nullptr, nullptr, 0 );
	Check( p.next == "de_nuke", "Choose: engine list entries (maps/<name>.bsp) are reduced to the map name" );
	p = tf_next_map::Choose( {}, "de_dust2", nullptr, nullptr, 0 );
	Check( p.next == "de_dust2" && p.sameMap, "Choose: an empty list restarts the current map" );
}

void LockedSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestTable();
	TestSameValue();
	TestRoundTarget();
	TestCheckMatch();
	TestKind();
	TestChoose();
	gEngfuncs.Con_Printf( "tf_locked_rules_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Locked_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_locked_rules_selftest", LockedSelfTest_f );
}

#endif // TF_DEV_TESTS
