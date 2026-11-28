/*
tf_weapons_selftest.cpp - tf_weapons_selftest console command (Tactical Force P11a)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case
and a summary line. Exercises the pure data in game_shared/weapons/tf_map_filter.cpp. P11b..P11d add cases.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "weapons/tf_map_filter.h"
#include <string.h>

using namespace tf_map_filter;

static int g_passed, g_failed;

static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static bool EqNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
		if( tolower( (unsigned char)*a ) != tolower( (unsigned char)*b ))
			return false;
	return *a == *b;
}

static void TestFind( void )
{
	// every listed row, through the same X-macro that generates the exports and the list
	int found = 0, weapons = 0, ammo = 0;
	bool allRight = true;
#define TF_TEST_ROW( name, knd ) \
	{ const RemovedClass *r = Find( #name ); \
	  if( r && r->kind == RemovedKind::knd && !strcmp( r->classname, #name )) found++; else allRight = false; \
	  if( RemovedKind::knd == RemovedKind::HLWeapon ) weapons++; \
	  if( RemovedKind::knd == RemovedKind::HLAmmo ) ammo++; }
	TF_REMOVED_HL_CLASSNAMES( TF_TEST_ROW )
#undef TF_TEST_ROW
	Check( allRight && found == Count(), "Find: every listed classname found with the right kind" );
	Check( weapons == 17 && ammo == 13, "Find: 17 weapons and 13 ammo rows" );

	const RemovedClass *mixed = Find( "WEAPON_9mmHandgun" );
	Check( mixed && mixed->kind == RemovedKind::HLWeapon, "Find: mixed case WEAPON_9mmHandgun" );
	Check( Find( "WEAPON_9MMHANDGUN" ) != NULL && Find( "Ammo_357" ) != NULL, "Find: upper case and Ammo_357" );

	const RemovedClass *suit = Find( "item_suit" ), *battery = Find( "item_battery" ), *suitMixed = Find( "ITEM_Suit" );
	Check( suit && suit->kind == RemovedKind::HEVItem && battery && battery->kind == RemovedKind::HEVItem, "Find: item_suit and item_battery are HEVItem" );
	Check( suitMixed && suitMixed->kind == RemovedKind::HEVItem, "Find: mixed case ITEM_Suit" );
	int hev = 0;
	for( int i = 0; i < Count(); i++ )
		if( At( i )->kind == RemovedKind::HEVItem )
			hev++;
	Check( hev == 2, "Find: exactly 2 HEVItem rows" );

	const char *kept[] = { "monster_tripmine", "monster_snark", "func_tankrocket", "rpg_rocket", "weaponbox", "cycler_weapon",
		"weapon_question", "monster_human_grunt", "item_healthkit", "item_longjump", "item_antidote", "item_security", "item_generic", "func_recharge", "func_healthcharger", "weapon_hkusp", "ammo_45acp", "weapon_9mm", "weapon_9mmhandgunx" };
	bool allKept = true;
	for( int i = 0; i < (int)( sizeof( kept ) / sizeof( kept[0] )); i++ )
		if( Find( kept[i] ) != NULL )
			allKept = false;
	Check( allKept, "Find: kept names (world entities, NPCs, TF names, near misses) -> nullptr" );
	Check( Find( "" ) == NULL && Find( NULL ) == NULL, "Find: empty and nullptr -> nullptr" );
}

static void TestCountAndAt( void )
{
	Check( Count() == 32, "Count == 32 (17 weapons, 13 ammo, 2 HEV items)" );
	Check( At( 0 ) != NULL && At( Count() - 1 ) != NULL, "At: first and last rows" );
	Check( At( -1 ) == NULL && At( Count() ) == NULL, "At: out of range -> nullptr" );
}

static void TestCounters( void )
{
	ResetCounters();
	Check( RemovedCount( RemovedKind::HLWeapon ) == 0 && RemovedCount( RemovedKind::HLAmmo ) == 0
		&& RemovedCount( RemovedKind::HEVItem ) == 0 && RemovedTotal() == 0, "counters: reset gives 0 / 0 / 0" );
	NoteRemoved( RemovedKind::HLWeapon );
	NoteRemoved( RemovedKind::HLWeapon );
	NoteRemoved( RemovedKind::HLAmmo );
	Check( RemovedCount( RemovedKind::HLWeapon ) == 2 && RemovedCount( RemovedKind::HLAmmo ) == 1
		&& RemovedCount( RemovedKind::HEVItem ) == 0 && RemovedTotal() == 3, "counters: 2 weapons, 1 ammo, 0 HEV, total 3" );
	NoteRemoved( RemovedKind::HEVItem );
	Check( RemovedCount( RemovedKind::HEVItem ) == 1, "counters: HEVItem counted" );
	NoteRemoved( RemovedKind::HEVItem );
	Check( RemovedCount( RemovedKind::HEVItem ) == 2 && RemovedTotal() == 5, "counters: two HEV items counted, total 5" );
	NoteRemoved( (RemovedKind)99 );
	NoteRemoved( (RemovedKind)-1 );
	Check( RemovedTotal() == 5 && RemovedCount( (RemovedKind)99 ) == 0, "counters: out-of-range kind ignored" );
	ResetCounters();
	Check( RemovedTotal() == 0, "counters: reset again gives 0" );
}

static void TestIntegrity( void )
{
	bool unique = true, prefix = true, kindMatches = true;
	for( int i = 0; i < Count(); i++ )
	{
		const RemovedClass *a = At( i );
		for( int j = i + 1; j < Count(); j++ )
			if( EqNoCase( a->classname, At( j )->classname ))
				unique = false;
		bool isWeapon = !strncmp( a->classname, "weapon_", 7 ), isAmmo = !strncmp( a->classname, "ammo_", 5 ), isItem = !strncmp( a->classname, "item_", 5 );
		if( !isWeapon && !isAmmo && !isItem )
			prefix = false;
		if(( isWeapon && a->kind != RemovedKind::HLWeapon ) || ( isAmmo && a->kind != RemovedKind::HLAmmo ) || ( isItem && a->kind != RemovedKind::HEVItem ))
			kindMatches = false;
	}
	Check( unique, "list integrity: no duplicate names (case-insensitive)" );
	Check( prefix, "list integrity: every name starts with weapon_, ammo_ or item_" );
	Check( kindMatches, "list integrity: kind matches the prefix" );
}

static void WeaponsSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestFind();
	TestCountAndAt();
	TestCounters();
	TestIntegrity();
	gEngfuncs.Con_Printf( "tf_weapons_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_Weapons_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_weapons_selftest", WeaponsSelfTest_f );
}

#endif // TF_DEV_TESTS
