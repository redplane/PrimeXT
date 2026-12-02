/*
tf_mode_selftest.cpp - tf_mode_selftest console command (Tactical Force P15b)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the game mode resolution (game_shared/tf_game_mode.h) and the bomb-site filter list (weapons/tf_map_filter.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_game_mode.h"
#include "weapons/tf_map_filter.h"
#include <string.h>

using namespace tf_game_mode;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

// FromSetting: result tuple (defined, mode, known)
bool Setting( const char *value, Mode expectMode, bool expectKnown )
{
	Mode m = Mode::BombDefuse;
	bool known = false;
	bool defined = FromSetting( value, m, known );
	return defined && m == expectMode && known == expectKnown;
}

bool Undefined( const char *value )
{
	Mode m = Mode::BombDefuse;
	bool known = false;
	return !FromSetting( value, m, known ) && m == Mode::Classic && known;
}

void TestModeFromSetting( void )
{
	Check( Undefined( "" ) && Undefined( "  " ) && Undefined( "auto" ) && Undefined( "AUTO" ) && Undefined( " Auto\t" ) && Undefined( nullptr ),
		"FromSetting: empty, blank, auto, AUTO, nullptr are undefined" );
	Check( Setting( "classic", Mode::Classic, true ) && Setting( "dm", Mode::Classic, true ) && Setting( "ffa", Mode::Classic, true ) && Setting( "CLASSIC", Mode::Classic, true ),
		"FromSetting: classic, dm, ffa -> Classic" );
	Check( Setting( "de", Mode::BombDefuse, true ) && Setting( "DE", Mode::BombDefuse, true ) && Setting( "defuse", Mode::BombDefuse, true )
		&& Setting( "bomb", Mode::BombDefuse, true ) && Setting( "bombdefuse", Mode::BombDefuse, true ) && Setting( "  de  ", Mode::BombDefuse, true ),
		"FromSetting: de, DE, defuse, bomb, bombdefuse -> BombDefuse (trimmed)" );
	Check( Setting( "xyz", Mode::Classic, false ) && Setting( "d", Mode::Classic, false ) && Setting( "defuses", Mode::Classic, false ) && Setting( "de x", Mode::Classic, false ),
		"FromSetting: unknown words -> Classic, not known (prefixes and extensions do not match)" );
}

bool Map( const char *map, Mode expect, Missing expectMissing )
{
	Missing missing = Missing::Escape;	// must be overwritten
	Mode m = FromMapName( map, missing );
	return m == expect && missing == expectMissing;
}

void TestModeFromMapName( void )
{
	Check( Map( "de_dust2_cz", Mode::BombDefuse, Missing::None ) && Map( "DE_Aztec", Mode::BombDefuse, Missing::None ), "FromMapName: de_ -> BombDefuse (case-insensitive)" );
	Check( Map( "cs_office", Mode::Classic, Missing::Hostage ) && Map( "as_oilrig", Mode::Classic, Missing::Vip ) && Map( "es_trinity", Mode::Classic, Missing::Escape ),
		"FromMapName: cs_ / as_ / es_ -> Classic with the missing mode named" );
	Check( Map( "fy_dust_c11", Mode::Classic, Missing::None ) && Map( "aim_map", Mode::Classic, Missing::None ) && Map( "awp_india", Mode::Classic, Missing::None )
		&& Map( "dm_x", Mode::Classic, Missing::None ) && Map( "ka_x", Mode::Classic, Missing::None ), "FromMapName: fy_ aim_ awp_ dm_ ka_ -> Classic" );
	Check( Map( "de", Mode::Classic, Missing::None ) && Map( "dex_", Mode::Classic, Missing::None ) && Map( "", Mode::Classic, Missing::None )
		&& Map( nullptr, Mode::Classic, Missing::None ) && Map( "maps/de_x", Mode::Classic, Missing::None ) && Map( "d", Mode::Classic, Missing::None ),
		"FromMapName: no underscore, no prefix, empty, nullptr, a path -> Classic/None" );
}

bool Res( const char *setting, const char *map, bool mp, Mode mode, Source source, Missing missing, bool downgraded )
{
	Resolution r = Resolve( setting, map, mp );
	return r.mode == mode && r.source == source && r.missing == missing && r.spDowngraded == downgraded;
}

void TestModeResolve( void )
{
	Check( Res( "classic", "de_x", true, Mode::Classic, Source::Setting, Missing::None, false ), "Resolve: classic on de_x -> Classic/setting (the setting wins)" );
	Check( Res( "de", "fy_x", true, Mode::BombDefuse, Source::Setting, Missing::None, false ), "Resolve: de on fy_x -> BombDefuse/setting (the setting wins)" );
	Check( Res( "", "de_x", true, Mode::BombDefuse, Source::Prefix, Missing::None, false ) && Res( "auto", "de_x", true, Mode::BombDefuse, Source::Prefix, Missing::None, false ),
		"Resolve: undefined, de_x -> BombDefuse/prefix" );
	Check( Res( "", "cs_x", true, Mode::Classic, Source::Prefix, Missing::Hostage, false ), "Resolve: undefined, cs_x -> Classic/prefix with Missing::Hostage" );
	Check( Res( "", "fy_x", true, Mode::Classic, Source::Default, Missing::None, false ) && Res( nullptr, nullptr, true, Mode::Classic, Source::Default, Missing::None, false ),
		"Resolve: no prefix row (or no map) -> Classic/default" );
	Check( Res( "bogus", "de_x", true, Mode::Classic, Source::SettingUnknown, Missing::None, false ), "Resolve: unknown setting on de_x -> Classic/setting-unknown" );
	Check( !strcmp( Name( Mode::Classic ), "classic" ) && !strcmp( Name( Mode::BombDefuse ), "bomb-defuse" ) && !strcmp( Name( (Mode)9 ), "" ), "Name: exact strings, out of range is empty" );
	Check( !strcmp( SourceName( Source::Default ), "default" ) && !strcmp( SourceName( Source::Prefix ), "prefix" ) && !strcmp( SourceName( Source::Setting ), "setting" )
		&& !strcmp( SourceName( Source::SettingUnknown ), "setting-unknown" ) && !strcmp( SourceName( (Source)9 ), "" ), "SourceName: exact strings, out of range is empty" );
	Check( !strcmp( MissingName( Missing::None ), "" ) && !strcmp( MissingName( Missing::Hostage ), "hostage" ) && !strcmp( MissingName( Missing::Vip ), "vip" )
		&& !strcmp( MissingName( Missing::Escape ), "escape" ) && !strcmp( MissingName( (Missing)9 ), "" ), "MissingName: exact strings, out of range is empty" );
	Check( KeepsBombSites( Mode::BombDefuse ) && !KeepsBombSites( Mode::Classic ) && !KeepsBombSites( (Mode)9 ), "KeepsBombSites: BombDefuse only" );
}

void TestModeSingleplayer( void )
{
	Check( Res( "", "de_dust2_cz", false, Mode::Classic, Source::Prefix, Missing::None, true ), "Singleplayer: de_dust2_cz, undefined -> Classic, downgraded, source prefix" );
	Check( Res( "de", "fy_x", false, Mode::Classic, Source::Setting, Missing::None, true ), "Singleplayer: de on fy_x -> Classic, downgraded, source setting" );
	Check( Res( "classic", "de_x", false, Mode::Classic, Source::Setting, Missing::None, false ), "Singleplayer: classic on de_x -> Classic, not downgraded" );
	Check( Res( "", "fy_x", false, Mode::Classic, Source::Default, Missing::None, false ) && Res( "", "cs_x", false, Mode::Classic, Source::Prefix, Missing::Hostage, false ),
		"Singleplayer: classic maps are the same as in multiplayer" );
	Check( Res( "", "de_x", true, Mode::BombDefuse, Source::Prefix, Missing::None, false ) && Res( "de", "fy_x", true, Mode::BombDefuse, Source::Setting, Missing::None, false ),
		"Multiplayer: BombDefuse is never downgraded" );
}

void TestBombSiteFilterList( void )
{
	using namespace tf_map_filter;
	Check( IsBombSiteClass( "func_bomb_target", false ) && IsBombSiteClass( "INFO_BOMB_TARGET", false ) && IsBombSiteClass( "info_bomb_target", true ),
		"IsBombSiteClass: func_bomb_target and info_bomb_target (case-insensitive), at any time" );
	Check( !IsBombSiteClass( "weapon_c4", false ) && IsBombSiteClass( "weapon_c4", true ) && IsBombSiteClass( "WEAPON_C4", true ), "IsBombSiteClass: weapon_c4 only while the map loads" );
	const char *keep[] = { "func_buyzone", "func_hostage_rescue", "info_hostage_rescue", "hostage_entity", "func_vip_safetyzone", "info_vip_start",
		"func_escapezone", "info_map_parameters", "info_tf_objective", "", "func_bomb_target2", "weapon_c4x" };
	bool allKept = true;
	for( const char *c : keep )
		if( IsBombSiteClass( c, true ) || IsBombSiteClass( c, false ))
			allKept = false;
	Check( allKept && !IsBombSiteClass( nullptr, true ), "IsBombSiteClass: buyzone, hostage, vip, escape, map parameters, objective, empty, nullptr and near-names are not bomb sites" );

	bool table = true;
	const char *cls[] = { "func_bomb_target", "info_bomb_target", "weapon_c4", "func_buyzone" };
	for( const char *c : cls )
		for( int keeps = 0; keeps < 2; keeps++ )
			for( int loading = 0; loading < 2; loading++ )
			{
				bool isSite = IsBombSiteClass( c, loading != 0 );
				bool expect = !keeps && isSite;
				if( ShouldRemove( c, keeps != 0, loading != 0 ) != expect )
					table = false;
			}
	Check( table, "ShouldRemove: truth table over class x keepsBombSites x mapLoading" );
	Check( !ShouldRemove( "func_bomb_target", true, true ) && ShouldRemove( "func_bomb_target", false, false ) && !ShouldRemove( "weapon_c4", false, false ) && ShouldRemove( "weapon_c4", false, true ),
		"ShouldRemove: bomb defuse keeps everything; classic removes func_bomb_target always, weapon_c4 only while loading" );

	ResetCounters();
	NoteBombSiteRemoved( "func_bomb_target" ); NoteBombSiteRemoved( "FUNC_BOMB_TARGET" ); NoteBombSiteRemoved( "info_bomb_target" ); NoteBombSiteRemoved( "weapon_c4" );
	NoteBombSiteRemoved( "func_buyzone" ); NoteBombSiteRemoved( nullptr );
	Check( BombSiteRemoved( BombSiteKind::FuncBombTarget ) == 2 && BombSiteRemoved( BombSiteKind::InfoBombTarget ) == 1 && BombSiteRemoved( BombSiteKind::WeaponC4 ) == 1
		&& BombSiteRemoved( (BombSiteKind)7 ) == 0, "NoteBombSiteRemoved: per-class counters, other names ignored, out of range is 0" );
	ResetCounters();
	Check( BombSiteRemoved( BombSiteKind::FuncBombTarget ) == 0 && BombSiteRemoved( BombSiteKind::InfoBombTarget ) == 0 && BombSiteRemoved( BombSiteKind::WeaponC4 ) == 0, "ResetCounters clears the bomb-site counters" );
	const bool wasLoading = LoadingMapEntities();
	SetLoadingMapEntities( true );
	bool on = LoadingMapEntities();
	SetLoadingMapEntities( false );
	bool off = !LoadingMapEntities();
	SetLoadingMapEntities( wasLoading );
	Check( on && off, "LoadingMapEntities: set and cleared" );
}

void TestModeSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestModeFromSetting();
	TestModeFromMapName();
	TestModeResolve();
	TestModeSingleplayer();
	TestBombSiteFilterList();
	gEngfuncs.Con_Printf( "tf_mode_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Mode_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_mode_selftest", TestModeSelfTest_f );
}

#endif // TF_DEV_TESTS
