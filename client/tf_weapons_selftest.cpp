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
#include "weapons/tf_ammo.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_loadout.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/hk_usp.h"
#include "weapons/tf_accuracy.h"
#include <string.h>
#include <math.h>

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

static bool Near( float a, float b, float eps = 0.0001f ) { return fabsf( a - b ) <= eps; }

// ---- P11c: ammo types, ballistics, loadout, asset paths, semi-auto latch ----

static void TestAmmo( void )
{
	const tf_ammo::AmmoType *a = tf_ammo::ByName( "45acp" ), *b = tf_ammo::ByName( "45ACP" );
	Check( a && a == b && a->id == 16 && a->maxCarry == 100 && a->pickupAmount == 12 && !strcmp( a->pickupClass, "ammo_45acp" )
		&& !strcmp( a->displayName, ".45 ACP" ), "tf_ammo::ByName 45acp / 45ACP -> id 16, max 100, pickup 12, ammo_45acp, .45 ACP" );
	Check( tf_ammo::ByName( "9mm" ) == NULL && tf_ammo::ByName( "buckshot" ) == NULL && tf_ammo::ByName( "" ) == NULL
		&& tf_ammo::ByName( NULL ) == NULL, "tf_ammo::ByName unknown, empty and nullptr -> nullptr" );
	const tf_ammo::AmmoType *byId = tf_ammo::ById( 16 );
	Check( byId && !strcmp( byId->name, "45acp" ), "tf_ammo::ById 16 -> 45acp" );
	bool noneElse = true;
	const int others[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 17, 32, -1 };
	for( int i = 0; i < (int)( sizeof( others ) / sizeof( others[0] )); i++ )
		if( tf_ammo::ById( others[i] ) != NULL )
			noneElse = false;
	Check( noneElse, "tf_ammo::ById 0, 1..12 (old HL range), 15, 17, 32, -1 -> nullptr" );

	bool integrity = tf_ammo::Count() > 0;
	for( int i = 0; i < tf_ammo::Count(); i++ )
	{
		const tf_ammo::AmmoType &t = tf_ammo::At( i );
		if( t.id < tf_ammo::kFirstTFAmmoId || t.id >= MAX_AMMO_SLOTS || t.maxCarry <= 0 || strncmp( t.pickupClass, "ammo_", 5 ) != 0
			|| tf_map_filter::Find( t.pickupClass ) != NULL )
			integrity = false;
		for( int j = i + 1; j < tf_ammo::Count(); j++ )
			if( t.id == tf_ammo::At( j ).id || !strcmp( t.name, tf_ammo::At( j ).name ))
				integrity = false;
	}
	Check( integrity, "tf_ammo table integrity: ids in [16, 32), unique, ammo_ pickups not on the map filter list, max > 0" );
}

static void TestBallistics( void )
{
	const tf_ballistics::BulletDef *d = tf_ballistics::GetBulletDef( BULLET_PLAYER_45ACP );
	Check( d && d->baseDamage == 34 && Near( d->rangeModifier, 0.79f ) && Near( d->maxDistance, 4096.0f ), "GetBulletDef 45ACP -> 34 / 0.79 / 4096" );
	Check( tf_ballistics::GetBulletDef( BULLET_PLAYER_9MM ) == NULL && tf_ballistics::GetBulletDef( BULLET_NONE ) == NULL
		&& tf_ballistics::GetBulletDef( -1 ) == NULL && tf_ballistics::GetBulletDef( 999 ) == NULL, "GetBulletDef 9MM, NONE, -1, 999 -> nullptr" );
	if( !d )
		return;
	Check( tf_ballistics::DamageAtDistance( *d, 0 ) == 34 && tf_ballistics::DamageAtDistance( *d, 250 ) == 30
		&& tf_ballistics::DamageAtDistance( *d, 500 ) == 26 && tf_ballistics::DamageAtDistance( *d, 1000 ) == 21, "DamageAtDistance 0 / 250 / 500 / 1000 -> 34 / 30 / 26 / 21" );
	Check( tf_ballistics::DamageAtDistance( *d, 2000 ) == 13 && tf_ballistics::DamageAtDistance( *d, 4096 ) == 4
		&& tf_ballistics::DamageAtDistance( *d, -100 ) == 34, "DamageAtDistance 2000 / 4096 / negative -> 13 / 4 / 34" );

	using namespace tf_ballistics;
	Check( Near( PlayerHitgroupMultiplier( kHitGeneric ), 1.0f ) && Near( PlayerHitgroupMultiplier( kHitHead ), 4.0f )
		&& Near( PlayerHitgroupMultiplier( kHitChest ), 1.0f ) && Near( PlayerHitgroupMultiplier( kHitStomach ), 1.25f ), "PlayerHitgroupMultiplier generic 1, head 4, chest 1, stomach 1.25" );
	Check( Near( PlayerHitgroupMultiplier( kHitLeftArm ), 1.0f ) && Near( PlayerHitgroupMultiplier( kHitRightArm ), 1.0f )
		&& Near( PlayerHitgroupMultiplier( kHitLeftLeg ), 0.75f ) && Near( PlayerHitgroupMultiplier( kHitRightLeg ), 0.75f )
		&& Near( PlayerHitgroupMultiplier( 10 ), 1.0f ), "PlayerHitgroupMultiplier arms 1, legs 0.75, unknown 10 -> 1" );
}

static void TestLoadoutAndPaths( void )
{
	int count = 0;
	const tf_loadout::LoadoutItem *items = tf_loadout::DefaultLoadout( count );
	Check( count == 1 && items && !strcmp( items[0].classname, "weapon_hkusp" ) && !strcmp( items[0].ammoName, "45acp" )
		&& items[0].reserveAmmo == 24 && tf_ammo::ByName( items[0].ammoName ) != NULL, "DefaultLoadout: weapon_hkusp, 45acp, 24; the ammo resolves" );

	Check( !strcmp( TF_WEAPON_MODEL( "hk-usp", "v" ), "models/weapons/hk-usp/v_hk-usp.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( "hk-usp" ), "weapons/hk-usp/hk-usp.wav" )
		&& !strcmp( TF_WEAPON_SOUND( "hk-usp", "dryfire" ), "weapons/hk-usp/dryfire_hk-usp.wav" )
		&& !strcmp( TF_AMMO_MODEL( "45acp" ), "models/ammo/45acp/w_45acp.mdl" ), "asset path macros expand as the convention says" );
	Check( sizeof( TF_WEAPON_MODEL( "hk-usp", "v" )) < 64 && sizeof( TF_WEAPON_MODEL( "hk-usp", "p" )) < 64 && sizeof( TF_WEAPON_MODEL( "hk-usp", "w" )) < 64
		&& sizeof( TF_WEAPON_FIRE_SOUND( "hk-usp" )) < 64 && sizeof( TF_WEAPON_SOUND( "hk-usp", "dryfire" )) < 64
		&& sizeof( TF_AMMO_MODEL( "45acp" )) < 64 && sizeof( "models/ammo/45acp/w_45acpT.mdl" ) < 64, "every USP and ammo path is shorter than MAX_QPATH (64), including the T.mdl name" );
	Check( HKUSP_DRAW == 6 && HKUSP_INSPECT == 7 && HKUSP_SHOOT_EMPTY == 4 && WEAPON_HKUSP == 16, "hkusp_e order guards the addon model sequences" );
	Check( tf_map_filter::Find( "weapon_hkusp" ) == NULL && tf_map_filter::Find( "ammo_45acp" ) == NULL, "Find: weapon_hkusp and ammo_45acp are not filtered" );
	Check( tf_accuracy::GetProfile( WEAPON_HKUSP ) != NULL, "the USP has an accuracy profile" );
}

static void TestSemiAutoLatch( void )
{
	using tf_semiauto::NextTriggerLatch;
	Check( NextTriggerLatch( 0, true, true ) == 1, "latch: pressed and fired -> 1" );
	Check( NextTriggerLatch( 1, true, false ) == 1, "latch: still held after the 0.15 s cycle, no shot -> stays 1" );
	Check( NextTriggerLatch( 0, true, false ) == 0, "latch: held, never fired -> 0 (a fresh press may fire)" );
	Check( NextTriggerLatch( 1, false, false ) == 0 && NextTriggerLatch( 0, false, false ) == 0, "latch: released -> 0 from 1 and from 0" );
	Check( NextTriggerLatch( 0, false, true ) == 1, "latch: a scripted shot without the button still latches" );
	// a hold of many frames then release and press again: exactly one shot per press
	int latch = 0, shots = 0;
	for( int frame = 0; frame < 100; frame++ )
	{
		bool fired = ( latch == 0 );	// what ItemPostFrame does when the weapon is ready
		if( fired )
			shots++;
		latch = NextTriggerLatch( latch, true, fired );
	}
	latch = NextTriggerLatch( latch, false, false );
	for( int frame = 0; frame < 100; frame++ )
	{
		bool fired = ( latch == 0 );
		if( fired )
			shots++;
		latch = NextTriggerLatch( latch, true, fired );
	}
	Check( shots == 2, "latch: two presses, each held for 100 frames -> exactly 2 shots" );
}

// ---- P11d: slot rules, death drop choice, reserve ammo assignment, stay time ----

static void TestSlotRules( void )
{
	using namespace tf_loadout;
	const SlotRule *p = GetSlotRule( 0 ), *s = GetSlotRule( 1 ), *m = GetSlotRule( 2 ), *g = GetSlotRule( 3 ), *e = GetSlotRule( 4 );
	Check( p && p->slot == Slot::Primary && p->maxItems == 1 && p->droppable && p->dropOnDeath, "GetSlotRule 0 -> Primary, max 1, droppable" );
	Check( s && s->slot == Slot::Secondary && s->maxItems == 1 && s->droppable && s->dropOnDeath, "GetSlotRule 1 -> Secondary, max 1, droppable" );
	Check( m && m->slot == Slot::Melee && !m->droppable && !m->dropOnDeath, "GetSlotRule 2 -> Melee, not droppable" );
	Check( g && g->slot == Slot::Grenade && g->maxItems == 4 && !g->droppable, "GetSlotRule 3 -> Grenade, max 4" );
	Check( e && e->slot == Slot::Equipment && e->maxItems == 1 && e->droppable && e->dropOnDeath, "GetSlotRule 4 -> Equipment, droppable" );
	Check( GetSlotRule( -1 ) == NULL && GetSlotRule( 5 ) == NULL && GetSlotRule( 99 ) == NULL, "GetSlotRule -1, 5, 99 -> nullptr" );

	Check( CanCarry( 0, 0 ) == PickupDecision::Allow && CanCarry( 0, 1 ) == PickupDecision::DenySlotFull, "CanCarry Primary: 0 allows, 1 denies" );
	Check( CanCarry( 1, 0 ) == PickupDecision::Allow && CanCarry( 1, 1 ) == PickupDecision::DenySlotFull, "CanCarry Secondary: 0 allows, 1 denies" );
	Check( CanCarry( 3, 3 ) == PickupDecision::Allow && CanCarry( 3, 4 ) == PickupDecision::DenySlotFull, "CanCarry Grenade: 3 allows, 4 denies" );
	Check( CanCarry( 99, 10 ) == PickupDecision::Allow && CanCarry( -1, 10 ) == PickupDecision::Allow, "CanCarry unknown slot -> Allow" );

	Check( CanDrop( 0 ) && CanDrop( 1 ) && CanDrop( 4 ), "CanDrop slots 0, 1, 4 -> true" );
	Check( !CanDrop( 2 ) && !CanDrop( 3 ), "CanDrop slots 2, 3 -> false" );
	Check( CanDrop( 99 ) && CanDrop( -1 ), "CanDrop unknown slot -> true" );
}

static bool SameInts( const int *a, int na, const int *b, int nb )
{
	if( na != nb )
		return false;
	for( int i = 0; i < na; i++ )
		if( a[i] != b[i] )
			return false;
	return true;
}

static void TestDeathDrops( void )
{
	using tf_loadout::ChooseDeathDrops;
	int out[8];
	int n;
	{ const int in[] = { 1 }; const int ex[] = { 0 }; n = ChooseDeathDrops( in, 1, out, 8 ); Check( SameInts( out, n, ex, 1 ), "ChooseDeathDrops {1} -> [0]" ); }
	{ const int in[] = { 0, 1 }; const int ex[] = { 0, 1 }; n = ChooseDeathDrops( in, 2, out, 8 ); Check( SameInts( out, n, ex, 2 ), "ChooseDeathDrops {0, 1} -> [0, 1]" ); }
	{ const int in[] = { 1, 0 }; const int ex[] = { 1, 0 }; n = ChooseDeathDrops( in, 2, out, 8 ); Check( SameInts( out, n, ex, 2 ), "ChooseDeathDrops {1, 0} -> [1, 0] (the primary first)" ); }
	{ const int in[] = { 2 }; n = ChooseDeathDrops( in, 1, out, 8 ); Check( n == 0, "ChooseDeathDrops {2} (melee) -> []" ); }
	{ n = ChooseDeathDrops( NULL, 0, out, 8 ); Check( n == 0, "ChooseDeathDrops {} -> []" ); }
	{ const int in[] = { 3, 1 }; const int ex[] = { 1 }; n = ChooseDeathDrops( in, 2, out, 8 ); Check( SameInts( out, n, ex, 1 ), "ChooseDeathDrops {3, 1} -> [1]" ); }
	{ const int in[] = { 0, 1, 4 }; const int ex[] = { 0, 1, 2 }; n = ChooseDeathDrops( in, 3, out, 8 ); Check( SameInts( out, n, ex, 3 ), "ChooseDeathDrops {0, 1, 4} -> [0, 1, 2]" ); }
	{ const int in[] = { 0, 1 }; const int ex[] = { 0 }; n = ChooseDeathDrops( in, 2, out, 1 ); Check( SameInts( out, n, ex, 1 ), "ChooseDeathDrops maxOut 1 with {0, 1} -> [0]" ); }
	{ const int in[] = { 1, 0 }; const int ex[] = { 1 }; n = ChooseDeathDrops( in, 2, out, 1 ); Check( SameInts( out, n, ex, 1 ), "ChooseDeathDrops maxOut 1 with {1, 0} keeps the highest priority (the primary, index 1)" ); }
	{ const int in[] = { 1, 99, 0 }; const int ex[] = { 2, 0, 1 }; n = ChooseDeathDrops( in, 3, out, 8 ); Check( SameInts( out, n, ex, 3 ), "ChooseDeathDrops an unknown slot drops last" ); }
}

static void TestReserveAmmoAndStayTime( void )
{
	using tf_loadout::AssignReserveAmmo;
	bool c[4];
	{ const int a[] = { 16 }; AssignReserveAmmo( a, 1, c ); Check( c[0], "AssignReserveAmmo {16} -> {true}" ); }
	{ const int a[] = { -1, 16 }; AssignReserveAmmo( a, 2, c ); Check( !c[0] && c[1], "AssignReserveAmmo {-1, 16} -> {false, true}" ); }
	{ const int a[] = { 16, 16 }; AssignReserveAmmo( a, 2, c ); Check( c[0] && !c[1], "AssignReserveAmmo {16, 16} -> {true, false}" ); }
	{ const int a[] = { 7, 16 }; AssignReserveAmmo( a, 2, c ); Check( c[0] && c[1], "AssignReserveAmmo {7, 16} -> {true, true}" ); }
	{ c[0] = true; AssignReserveAmmo( NULL, 0, c ); const int a[] = { 16 }; AssignReserveAmmo( a, 0, c ); Check( c[0], "AssignReserveAmmo count 0 writes nothing" ); }

	using tf_loadout::ClampStayTime;
	Check( ClampStayTime( -5.0f ) == 0.0f && ClampStayTime( -0.0f ) == 0.0f && ClampStayTime( 0.0f ) == 0.0f, "ClampStayTime -5, -0.0, 0 -> 0 (never expire)" );
	Check( ClampStayTime( (float)nan( "" )) == 0.0f, "ClampStayTime NaN -> 0" );
	Check( ClampStayTime( 10.0f ) == 10.0f && ClampStayTime( 3600.0f ) == 3600.0f && ClampStayTime( 9999.0f ) == 3600.0f, "ClampStayTime 10 -> 10, 3600 -> 3600, 9999 -> 3600" );
}

static void WeaponsSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestFind();
	TestCountAndAt();
	TestCounters();
	TestIntegrity();
	TestAmmo();
	TestBallistics();
	TestLoadoutAndPaths();
	TestSemiAutoLatch();
	TestSlotRules();
	TestDeathDrops();
	TestReserveAmmoAndStayTime();
	gEngfuncs.Con_Printf( "tf_weapons_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_Weapons_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_weapons_selftest", WeaponsSelfTest_f );
}

#endif // TF_DEV_TESTS
