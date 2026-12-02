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
#include "tf_teams.h"
#include "tf_weapon_data.h"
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

// P15c: the player teams (game_shared/tf_teams.h)
void TestTeamTables( void )
{
	using tf_teams::Team;
	Check( !strcmp( tf_teams::DisplayName( Team::Rebel ), "Rebel" ) && !strcmp( tf_teams::DisplayName( Team::SpecialForce ), "Special Force" ), "TeamTables: display names" );
	Check( !strcmp( tf_teams::ModelKey( Team::Rebel ), "terror" ) && !strcmp( tf_teams::ModelKey( Team::SpecialForce ), "sas" ), "TeamTables: model keys" );
	Check( !strcmp( tf_teams::ModelPath( Team::Rebel ), "models/player/terror/terror.mdl" ) && !strcmp( tf_teams::ModelPath( Team::SpecialForce ), "models/player/sas/sas.mdl" ), "TeamTables: model paths" );
	Check( !strcmp( tf_teams::SpawnClass( Team::Rebel ), "info_player_deathmatch" ) && !strcmp( tf_teams::SpawnClass( Team::SpecialForce ), "info_player_start" ), "TeamTables: spawn classes (Rebel on deathmatch, Special Force on start)" );
	bool none = true;
	const Team bad[] = { Team::Unassigned, (Team)3, (Team)-1, (Team)99 };
	for( Team t : bad )
		none = none && !*tf_teams::DisplayName( t ) && !tf_teams::ModelKey( t ) && !tf_teams::ModelPath( t ) && !tf_teams::SpawnClass( t );
	Check( none, "TeamTables: Unassigned and out-of-range values give an empty name and nullptr" );
	Check( tf_teams::FromInt( 1 ) == Team::Rebel && tf_teams::FromInt( 2 ) == Team::SpecialForce && tf_teams::FromInt( 0 ) == Team::Unassigned && tf_teams::FromInt( 3 ) == Team::Unassigned && tf_teams::FromInt( -4 ) == Team::Unassigned, "TeamTables: FromInt" );
	Check( tf_teams::FromDisplayName( "Rebel" ) == Team::Rebel && tf_teams::FromDisplayName( "special force" ) == Team::SpecialForce && tf_teams::FromDisplayName( "" ) == Team::Unassigned
		&& tf_teams::FromDisplayName( "Rebels" ) == Team::Unassigned && tf_teams::FromDisplayName( "Special" ) == Team::Unassigned && tf_teams::FromDisplayName( nullptr ) == Team::Unassigned, "TeamTables: FromDisplayName (case-insensitive, exact)" );
}

void TestAutoAssign( void )
{
	using tf_teams::Team;
	Check( tf_teams::AutoAssign( 0, 0 ) == Team::Rebel, "AutoAssign 0/0 -> Rebel" );
	Check( tf_teams::AutoAssign( 1, 0 ) == Team::SpecialForce, "AutoAssign 1/0 -> Special Force" );
	Check( tf_teams::AutoAssign( 0, 1 ) == Team::Rebel, "AutoAssign 0/1 -> Rebel" );
	Check( tf_teams::AutoAssign( 2, 2 ) == Team::Rebel, "AutoAssign 2/2 -> Rebel (a tie goes to Rebel)" );
	Check( tf_teams::AutoAssign( 3, 5 ) == Team::Rebel, "AutoAssign 3/5 -> Rebel" );
	Check( tf_teams::AutoAssign( 5, 3 ) == Team::SpecialForce, "AutoAssign 5/3 -> Special Force" );
	Check( tf_teams::AutoAssign( -2, -1 ) == Team::Rebel && tf_teams::AutoAssign( 2, -1 ) == Team::SpecialForce, "AutoAssign: negative counts are 0" );
}

void TestJoinArg( void )
{
	using tf_teams::Team;
	Team t = Team::Unassigned;
	bool autoPick = false;
	Check( tf_teams::FromJoinArg( "0", t, autoPick ) && autoPick, "JoinArg \"0\" -> auto" );
	t = Team::Unassigned;
	Check( tf_teams::FromJoinArg( "1", t, autoPick ) && !autoPick && t == Team::Rebel, "JoinArg \"1\" -> Rebel" );
	Check( tf_teams::FromJoinArg( "2", t, autoPick ) && !autoPick && t == Team::SpecialForce, "JoinArg \"2\" -> Special Force" );
	Check( tf_teams::FromJoinArg( " 1 ", t, autoPick ) && t == Team::Rebel, "JoinArg \" 1 \" (trimmed) -> Rebel" );
	t = Team::SpecialForce;
	bool invalid = !tf_teams::FromJoinArg( "3", t, autoPick ) && !tf_teams::FromJoinArg( "-1", t, autoPick ) && !tf_teams::FromJoinArg( "x", t, autoPick ) && !tf_teams::FromJoinArg( "", t, autoPick )
		&& !tf_teams::FromJoinArg( nullptr, t, autoPick ) && !tf_teams::FromJoinArg( "12", t, autoPick ) && !tf_teams::FromJoinArg( "1x", t, autoPick );
	Check( invalid && t == Team::SpecialForce, "JoinArg \"3\", \"-1\", \"x\", \"\", \"12\", \"1x\", nullptr -> invalid, the output untouched" );
}

void TestRelationship( void )
{
	using tf_teams::Team;
	Check( tf_teams::SameTeam( Team::Rebel, Team::Rebel ) && tf_teams::SameTeam( Team::SpecialForce, Team::SpecialForce ), "SameTeam: the same team" );
	Check( !tf_teams::SameTeam( Team::Rebel, Team::SpecialForce ) && !tf_teams::SameTeam( Team::SpecialForce, Team::Rebel ), "SameTeam: the other team" );
	Check( !tf_teams::SameTeam( Team::Unassigned, Team::Unassigned ) && !tf_teams::SameTeam( Team::Unassigned, Team::Rebel ) && !tf_teams::SameTeam( Team::SpecialForce, Team::Unassigned ), "SameTeam: Unassigned is never a teammate" );
}

// P15d: only a Rebel carries the C4 (CBombDefuseMode::CanHavePlayerItem reads this)
void TestC4Carry( void )
{
	using tf_teams::Team;
	Check( tf_teams::CanCarryC4( Team::Rebel ), "CanCarryC4: a Rebel carries the C4" );
	Check( !tf_teams::CanCarryC4( Team::SpecialForce ) && !tf_teams::CanCarryC4( Team::Unassigned ) && !tf_teams::CanCarryC4( (Team)7 ), "CanCarryC4: Special Force, an unassigned player and a bad value do not" );
}

void TestFriendlyFirePolicy( void )
{
	using tf_teams::Team;
	Check( !tf_teams::CanDamage( Team::Rebel, Team::Rebel, false, false ) && !tf_teams::CanDamage( Team::SpecialForce, Team::SpecialForce, false, false ), "CanDamage: teammates, friendly fire off -> no" );
	Check( tf_teams::CanDamage( Team::Rebel, Team::Rebel, true, false ), "CanDamage: teammates, friendly fire on -> yes" );
	Check( tf_teams::CanDamage( Team::Rebel, Team::SpecialForce, false, false ) && tf_teams::CanDamage( Team::SpecialForce, Team::Rebel, false, false ), "CanDamage: enemies -> yes" );
	Check( tf_teams::CanDamage( Team::Rebel, Team::Rebel, false, true ), "CanDamage: self or world -> yes" );
	Check( tf_teams::CanDamage( Team::Unassigned, Team::Unassigned, false, false ) && tf_teams::CanDamage( Team::Unassigned, Team::Rebel, false, false ), "CanDamage: an unassigned player hurts and is hurt" );
}

// P15c D6: data/players/<key>.json, the per-model back-weapon correction
void TestPlayerCorrectionParse( void )
{
	using namespace tf_weapon_data;
	PlayerCorrection c;
	const char good[] = "{ \"version\": 1, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0.5, -1, 2], \"angles\": [1, 2, 3] } }";
	ParseResult r = ParsePlayerCorrection( good, sizeof( good ) - 1, "sas", c );
	Check( r.ok && c.version == 1 && !strcmp( c.model, "sas" ) && c.origin[0] == 0.5f && c.origin[1] == -1.0f && c.origin[2] == 2.0f && c.angles[2] == 3.0f, "PlayerCorrection: a valid file parses" );
	r = ParsePlayerCorrection( good, sizeof( good ) - 1, "SAS", c );
	Check( r.ok, "PlayerCorrection: the model key is case-insensitive" );
	r = ParsePlayerCorrection( good, sizeof( good ) - 1, "terror", c );
	Check( !r.ok, "PlayerCorrection: another model key is refused" );
	r = ParsePlayerCorrection( good, sizeof( good ) - 1, nullptr, c );
	Check( !r.ok, "PlayerCorrection: no expected model is refused" );
	r = ParsePlayerCorrection( nullptr, 0, "sas", c );
	Check( !r.ok, "PlayerCorrection: an empty file is refused" );
	const char junk[] = "{ nope";
	r = ParsePlayerCorrection( junk, sizeof( junk ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: not JSON is refused" );
	const char arr[] = "[1]";
	r = ParsePlayerCorrection( arr, sizeof( arr ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: a top-level array is refused" );
	const char nov[] = "{ \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0,0], \"angles\": [0,0,0] } }";
	r = ParsePlayerCorrection( nov, sizeof( nov ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: no version is refused" );
	const char nobc[] = "{ \"version\": 1, \"model\": \"sas\" }";
	r = ParsePlayerCorrection( nobc, sizeof( nobc ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: no backCorrection is refused" );
	const char bado[] = "{ \"version\": 1, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0], \"angles\": [0,0,0] } }";
	r = ParsePlayerCorrection( bado, sizeof( bado ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: an origin of 2 numbers is refused" );
	const char bada[] = "{ \"version\": 1, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0,0], \"angles\": [0,0,999] } }";
	r = ParsePlayerCorrection( bada, sizeof( bada ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: an angle outside +-360 is refused" );
	const char newer[] = "{ \"version\": 7, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0,0], \"angles\": [0,0,0] }, \"extra\": 1 }";
	r = ParsePlayerCorrection( newer, sizeof( newer ) - 1, "sas", c );
	Check( r.ok && r.newerVersion, "PlayerCorrection: a newer version is read with the known keys" );
	PlayerCorrection none;
	Check( !LoadPlayerCorrection( nullptr, none ) && !LoadPlayerCorrection( "", none ) && !LoadPlayerCorrection( "no_such_model_key", none ), "LoadPlayerCorrection: no key, empty key or a missing file -> no correction" );
	// the shipped file: required when sas.mdl is installed (TestBackPenetration then needs it); terror needs none
	int len = 0;
	byte *f = gEngfuncs.COM_LoadFile( "models/player/sas/sas.mdl", 5, &len );
	if( f )
	{
		gEngfuncs.COM_FreeFile( f );
		PlayerCorrection sas;
		Check( LoadPlayerCorrection( "sas", sas ), "P15c data/players/sas.json exists and is valid (sas.mdl is installed)" );
	}
	else
		gEngfuncs.Con_Printf( "SKIP data/players/sas.json: sas.mdl is not installed\n" );
	Check( !LoadPlayerCorrection( "terror", none ), "P15c terror.mdl has no correction file (its Bomb bone is the anchor)" );
}

void TestModeSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestModeFromSetting();
	TestModeFromMapName();
	TestModeResolve();
	TestModeSingleplayer();
	TestBombSiteFilterList();
	TestTeamTables();
	TestAutoAssign();
	TestJoinArg();
	TestRelationship();
	TestFriendlyFirePolicy();
	TestC4Carry();	// P15d
	TestPlayerCorrectionParse();
	gEngfuncs.Con_Printf( "tf_mode_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Mode_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_mode_selftest", TestModeSelfTest_f );
}

#endif // TF_DEV_TESTS
