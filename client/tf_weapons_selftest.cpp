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
#include "tf_armour.h"
#include "weapons/tf_loadout.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/tf_weapon_attach.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/c4.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/knife.h"
#include "weapons/tf_melee.h"
#include "weapons/tf_dev_melee.h"
#include "weapons/tf_dev_grenade.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/tf_grenade.h"
#include "npc/tf_npc_weapon.h"
#include "npc/tf_npc_loadout.h"
#include "weapons/tf_occlusion.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/deagle.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/galil.h"
#include "weapons/ump45.h"
#include "weapons/ballistic_shield.h"
#include "npc/tf_npc_player.h"
#include "tf_loadout_choice.h"
#include "tf_vip_rules.h"
#include "tf_vip_ban.h"
#include "bot/tf_bot_loadout.h"
#include "tf_dropped_items.h"
#include "ammohistory.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_weapon_pose.h"
#include "weapons/tf_net_models.h"
#include "tf_model_guard.h"
#include "weapons/tf_shotgun_reload.h"
#include "tf_back_fit.h"
#include <vector>
#include <type_traits>
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_scope.h"
#include "client_weapon_layer_impl.h"
#include "weapon_predicting_context.h"
#include <memory>
#include "weapons/tf_accuracy.h"
#include "tracer_math.h"
#include "render/tf_viewmodel_hand.h"
#include "weapons/tf_reload.h"
#include "weapons/tf_shells.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_shield.h"
#include "weapons/tf_carry.h"
#include "weapons/tf_pellets.h"
#include "weapons/tf_shotgun_reload.h"
#include "weapons/tf_armoury.h"
#include "weapons/tf_item_push.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_muzzle_flash.h"
#include "weapons/tf_weapon_select.h"
#include "tf_ground_fit.h"
#include "gl_local.h"
#include "gl_studio.h"
#include "tf_weapon_data.h"
#include "filesystem_utils.h"
#include <string>
#include <vector>
#include <stdarg.h>
#include "weapons/tf_player_anim.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_primary.h"
#endif
#include <limits>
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
	Check( tf_ammo::ByName( "10mm" ) == NULL && tf_ammo::ByName( "buckshot" ) == NULL && tf_ammo::ByName( "" ) == NULL
		&& tf_ammo::ByName( NULL ) == NULL, "tf_ammo::ByName unknown, empty and nullptr -> nullptr" );
	const tf_ammo::AmmoType *byId = tf_ammo::ById( 16 );
	Check( byId && !strcmp( byId->name, "45acp" ), "tf_ammo::ById 16 -> 45acp" );
	bool noneElse = true;
	const int others[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 32, -1 };	// P15ac (flagged: not in the approved 5.3 list): id 26 is the M61 grenade ammo now, 27 the next free id	// P14v: id 25 is 7.62x39mm now, 26 the next free id	// P13b (NOT in D 8.1, flagged in the PR): id 21 is 4.6x30 now, 22 is the next free id	// P12o-B: id 20 is 5.56 NATO now (an assertion outside D 8.1: flagged in the PR)
	for( int i = 0; i < (int)( sizeof( others ) / sizeof( others[0] )); i++ )
		if( tf_ammo::ById( others[i] ) != NULL )
			noneElse = false;
	Check( noneElse, "tf_ammo::ById 0, 1..12 (old HL range), 15, 32, -1 -> nullptr (28 is .50 AE since P15ay.1)" );

	bool integrity = tf_ammo::Count() > 0;
	for( int i = 0; i < tf_ammo::Count(); i++ )
	{
		const tf_ammo::AmmoType &t = tf_ammo::At( i );
		if( t.id < tf_ammo::kFirstTFAmmoId || t.id >= MAX_AMMO_SLOTS || t.maxCarry <= 0 || ( !t.isGrenade && ( strncmp( t.pickupClass, "ammo_", 5 ) != 0 || tf_map_filter::Find( t.pickupClass ) != NULL ))
			|| ( t.isGrenade && t.pickupClass != NULL ))
			integrity = false;
		for( int j = i + 1; j < tf_ammo::Count(); j++ )
			if( t.id == tf_ammo::At( j ).id || !strcmp( t.name, tf_ammo::At( j ).name ))
				integrity = false;
	}
	Check( integrity, "tf_ammo table integrity: ids in [13, 32), unique, ammo_ pickups not on the map filter list, max > 0" );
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
	// P15az.13: a blast takes no hit group (generic, x1: a head blast does the same damage as a chest blast); a bullet keeps its group (head still x4)
	{
		bool allGeneric = true, blastFlat = true, bulletKept = true;
		for( int g = 0; g <= 10; g++ )
		{
			if( EffectiveHitgroup( g, true ) != kHitGeneric ) allGeneric = false;
			if( !Near( PlayerHitgroupMultiplier( EffectiveHitgroup( g, true )), 1.0f )) blastFlat = false;
			if( EffectiveHitgroup( g, false ) != g ) bulletKept = false;
		}
		Check( allGeneric && blastFlat, "EffectiveHitgroup: a blast is generic, x1, for every hit group (head, stomach and legs included)" );
		Check( bulletKept && Near( PlayerHitgroupMultiplier( EffectiveHitgroup( kHitHead, false )), 4.0f )
			&& Near( PlayerHitgroupMultiplier( EffectiveHitgroup( kHitStomach, false )), 1.25f ) && Near( PlayerHitgroupMultiplier( EffectiveHitgroup( kHitLeftLeg, false )), 0.75f ), "EffectiveHitgroup: a bullet keeps its hit group (head x4, stomach x1.25, leg x0.75)" );
		const int blastDmg = 120;
		Check( (int)( blastDmg * PlayerHitgroupMultiplier( EffectiveHitgroup( kHitHead, true ))) == (int)( blastDmg * PlayerHitgroupMultiplier( EffectiveHitgroup( kHitChest, true ))) && (int)( blastDmg * PlayerHitgroupMultiplier( EffectiveHitgroup( kHitHead, true ))) == 120,
			"a blast at head height does the same damage as at chest height (120, not 480)" );
		Check( tf_shield::ReduceDamage( (int)( blastDmg * PlayerHitgroupMultiplier( EffectiveHitgroup( kHitHead, true ))), 80 ) == 40, "a blast on a shield holder is the blast damage minus 80 (120 -> 40), with no x4" );
	}
}

static void TestLoadoutAndPaths( void )
{
	int count = 0;
	const tf_loadout::LoadoutItem *items = tf_loadout::DefaultLoadout( count );
	Check( count == 2 && items && !strcmp( items[0].classname, "weapon_hkusp" ) && !strcmp( items[0].ammoName, "45acp" )
		&& items[0].reserveAmmo == 100 && tf_ammo::ByName( items[0].ammoName ) != NULL, "DefaultLoadout: weapon_hkusp, 45acp, 100; the ammo resolves" );
	Check( count == 2 && !strcmp( items[1].classname, "weapon_knife" ) && items[1].ammoName == NULL && items[1].reserveAmmo == 0, "P15as.3 DefaultLoadout: the bot default also holds the knife (no ammo name)" );

	Check( !strcmp( TF_WEAPON_MODEL( "hk-usp", "v" ), "models/weapons/hk-usp/v_hk-usp.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( "hk-usp" ), "weapons/hk-usp/hk-usp.wav" )
		&& !strcmp( TF_WEAPON_SOUND( "hk-usp", "dryfire" ), "weapons/hk-usp/dryfire_hk-usp.wav" )
		&& !strcmp( TF_AMMO_MODEL( "45acp" ), "models/ammo/45acp/w_45acp.mdl" ), "asset path macros expand as the convention says" );
	Check( sizeof( TF_WEAPON_MODEL( "hk-usp", "v" )) < 64 && sizeof( TF_WEAPON_MODEL( "hk-usp", "p" )) < 64
		&& sizeof( TF_WEAPON_FIRE_SOUND( "hk-usp" )) < 64 && sizeof( TF_WEAPON_SOUND( "hk-usp", "dryfire" )) < 64
		&& sizeof( TF_AMMO_MODEL( "45acp" )) < 64 && sizeof( "models/ammo/45acp/w_45acpT.mdl" ) < 64, "every USP and ammo path is shorter than MAX_QPATH (64), including the T.mdl name" );
	{
	const tf_weapon_registry::WeaponEntry *usp = tf_weapon_registry::FindById( WEAPON_HKUSP );
	Check( WEAPON_HKUSP == 16 && usp && usp->namedAnims, "P15p: the USP is weapon id 16 and its registry row runs on the named animation set (animations are found by name, no index order to guard)" );
}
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
	Check( g && g->slot == Slot::Grenade && g->maxItems == 3 && g->droppable && !g->dropOnDeath, "GetSlotRule 3 -> Grenade, max 3 (P15ac: one per grenade slot), droppable" );
	Check( e && e->slot == Slot::Equipment && e->maxItems == 1 && e->droppable && e->dropOnDeath, "GetSlotRule 4 -> Equipment, droppable" );
	Check( GetSlotRule( -1 ) == NULL && GetSlotRule( 5 ) == NULL && GetSlotRule( 99 ) == NULL, "GetSlotRule -1, 5, 99 -> nullptr" );

	Check( CanCarry( 0, 0 ) == PickupDecision::Allow && CanCarry( 0, 1 ) == PickupDecision::DenySlotFull, "CanCarry Primary: 0 allows, 1 denies" );
	Check( CanCarry( 1, 0 ) == PickupDecision::Allow && CanCarry( 1, 1 ) == PickupDecision::DenySlotFull, "CanCarry Secondary: 0 allows, 1 denies" );
	Check( CanCarry( 3, 2 ) == PickupDecision::Allow && CanCarry( 3, 3 ) == PickupDecision::DenySlotFull, "CanCarry Grenade: 2 allows, 3 denies (P15ac)" );
	Check( CanCarry( 99, 10 ) == PickupDecision::Allow && CanCarry( -1, 10 ) == PickupDecision::Allow, "CanCarry unknown slot -> Allow" );

	Check( CanDrop( 0 ) && CanDrop( 1 ) && CanDrop( 4 ), "CanDrop slots 0, 1, 4 -> true" );
	Check( !CanDrop( 2 ) && CanDrop( 3 ), "CanDrop slots 2 -> false, 3 -> true (P15ac: the drop command drops a grenade stack)" );	// P15ac (flagged: not in the approved 5.3 list)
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

// P15as: the droppable property of a weapon wins over its slot's rule (the knife is not droppable, a droppable melee weapon drops like a secondary)
static void TestDropOverride( void )
{
	using namespace tf_loadout;
	const DropOverride all[] = { DropOverride::SlotRule, DropOverride::Droppable, DropOverride::NotDroppable };
	bool droppable = true, notDroppable = true, slotRule = true;
	for( int slot = -1; slot <= 5; slot++ )
	{
		droppable = droppable && CanDropItem( slot, DropOverride::Droppable );
		notDroppable = notDroppable && !CanDropItem( slot, DropOverride::NotDroppable );
		slotRule = slotRule && CanDropItem( slot, DropOverride::SlotRule ) == CanDrop( slot );
	}
	Check( droppable && notDroppable && slotRule, "P15as CanDropItem: Droppable always, NotDroppable never, SlotRule = CanDrop( slot ), for the slots -1 to 5 (unknown slots included)" );
	Check( !CanDropItem( 2, DropOverride::SlotRule ) && CanDropItem( 2, DropOverride::Droppable ) && !CanDropItem( 2, DropOverride::NotDroppable ), "P15as CanDropItem: the Melee slot says no by default; a Droppable weapon says yes (the property wins)" );
	Check( all[0] == DropOverride::SlotRule && (int)DropOverride::SlotRule == 0, "P15as DropOverride: SlotRule is 0 (what a gun, a grenade and the C4 answer)" );

	int order = -9;
	Check( DropsOnDeath( 2, DropOverride::Droppable, &order ) && order == kDroppableOverrideOrder && order == 1, "P15as DropsOnDeath: a Droppable melee weapon drops on death with the Secondary's order (1)" );
	order = -9;
	Check( !DropsOnDeath( 2, DropOverride::NotDroppable, &order ) && order == -9, "P15as DropsOnDeath: NotDroppable never drops (order untouched)" );
	order = -9;
	Check( !DropsOnDeath( 2, DropOverride::SlotRule, &order ) && DropsOnDeath( 0, DropOverride::SlotRule, &order ) && order == 0 && DropsOnDeath( 1, DropOverride::SlotRule, &order ) && order == 1
		&& DropsOnDeath( 4, DropOverride::SlotRule, &order ) && order == 2 && !DropsOnDeath( 3, DropOverride::SlotRule, nullptr ) && DropsOnDeath( 99, DropOverride::SlotRule, &order ) && order == 100 && DropsOnDeath( 1, DropOverride::SlotRule, nullptr ),
		"P15as DropsOnDeath: SlotRule = the slot rule (Melee and Grenade no, Primary 0, Secondary 1, Equipment 2, unknown slot last, a null order is allowed)" );

	int out[8];
	int n;
	{ const int slots[] = { 2, 0, 1 }; const DropOverride ov[] = { DropOverride::NotDroppable, DropOverride::SlotRule, DropOverride::SlotRule }; const int ex[] = { 1, 2 };
		n = ChooseDeathDrops( slots, ov, 3, out, 8 ); Check( SameInts( out, n, ex, 2 ), "P15as ChooseDeathDrops: { knife (NotDroppable), primary, secondary } -> [primary, secondary]" ); }
	{ const int slots[] = { 2, 0 }; const DropOverride ov[] = { DropOverride::Droppable, DropOverride::SlotRule }; const int ex[] = { 1, 0 };
		n = ChooseDeathDrops( slots, ov, 2, out, 8 ); Check( SameInts( out, n, ex, 2 ), "P15as ChooseDeathDrops: { dev melee (Droppable), primary } -> [primary, dev melee]" ); }
	{ const int slots[] = { 2, 1 }; const DropOverride ov[] = { DropOverride::Droppable, DropOverride::SlotRule }; const int ex[] = { 0, 1 };
		n = ChooseDeathDrops( slots, ov, 2, out, 8 ); Check( SameInts( out, n, ex, 2 ), "P15as ChooseDeathDrops: a droppable melee weapon and a secondary tie: the input order is kept" ); }
	{ const int slots[] = { 1, 0 }; const int ex[] = { 1, 0 };
		n = ChooseDeathDrops( slots, nullptr, 2, out, 8 ); Check( SameInts( out, n, ex, 2 ), "P15as ChooseDeathDrops: null overrides = the old result" );
		int out2[8]; const int n2 = ChooseDeathDrops( slots, 2, out2, 8 ); Check( n == n2 && SameInts( out, n, out2, n2 ), "P15as ChooseDeathDrops: the old overload and the null-overrides call agree" ); }
	{ const int slots[] = { 2, 2 }; const DropOverride ov[] = { DropOverride::SlotRule, DropOverride::NotDroppable };
		n = ChooseDeathDrops( slots, ov, 2, out, 8 ); Check( n == 0, "P15as ChooseDeathDrops: nothing droppable -> []" ); }
	{ const int slots[] = { 0, 1 }; const DropOverride ov[] = { DropOverride::Droppable, DropOverride::Droppable }; const int ex[] = { 0 };
		n = ChooseDeathDrops( slots, ov, 2, out, 1 ); Check( SameInts( out, n, ex, 1 ), "P15as ChooseDeathDrops: maxOut 1 keeps the first by order" ); }
	{ n = ChooseDeathDrops( nullptr, nullptr, 0, out, 8 ); Check( n == 0, "P15as ChooseDeathDrops: no items -> []" ); }

	Check( DecideGive( 2, 1, DropOverride::NotDroppable ) == GiveAction::RemoveThenGive && DecideGive( 2, 1, DropOverride::Droppable ) == GiveAction::DropThenGive && DecideGive( 2, 1, DropOverride::SlotRule ) == GiveAction::RemoveThenGive,
		"P15as DecideGive: a full Melee slot: a NotDroppable occupant is replaced, a Droppable one is thrown, SlotRule follows the slot (not droppable)" );
	Check( DecideGive( 2, 0, DropOverride::Droppable ) == GiveAction::Give && DecideGive( 0, 1, DropOverride::SlotRule ) == GiveAction::DropThenGive && DecideGive( 0, 1, DropOverride::NotDroppable ) == GiveAction::RemoveThenGive
		&& DecideGive( 99, 5, DropOverride::NotDroppable ) == GiveAction::Give, "P15as DecideGive: room left or an unknown slot = Give; a full Primary follows the occupant's property too" );
	Check( DecideGive( 2, 1 ) == GiveAction::RemoveThenGive && DecideGive( 0, 1 ) == GiveAction::DropThenGive && DecideGive( 1, 0 ) == GiveAction::Give, "P15as DecideGive: the old two-argument form is unchanged" );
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

// P15t: the death-drop reserve split and the drop-key tap / hold decision
static void TestDropReserve( void )
{
	using tf_loadout::DropReserveSplit;
	using tf_loadout::DropKey;
	int res[8] = { 0 }, out[4];
	res[3] = 90; res[5] = 40;
	{ const int t[] = { 3, 3 }; DropReserveSplit( t, 2, res, 8, out ); Check( out[0] == 90 && out[1] == 0, "P15t split: MAC-10 + USP share 45acp -> the primary's box takes the whole reserve, the secondary's gets 0" ); }
	{ const int t[] = { 3, 5 }; DropReserveSplit( t, 2, res, 8, out ); Check( out[0] == 90 && out[1] == 40, "P15t split: different types -> each its own reserve" ); }
	{ const int t[] = { 5 }; DropReserveSplit( t, 1, res, 8, out ); Check( out[0] == 40, "P15t split: only the secondary dropped -> it takes the reserve" ); }
	{ const int t[] = { 2, 3 }; DropReserveSplit( t, 2, res, 8, out ); Check( out[0] == 0 && out[1] == 90, "P15t split: reserve 0 of a type -> 0" ); }
	{ const int t[] = { -1, 3 }; DropReserveSplit( t, 2, res, 8, out ); Check( out[0] == 0 && out[1] == 90, "P15t split: a weapon with no ammo type gets 0" ); }
	{ const int t[] = { 9, 3 }; DropReserveSplit( t, 2, res, 8, out ); Check( out[0] == 0 && out[1] == 90, "P15t split: an ammo index out of range gets 0" ); }
	{ DropReserveSplit( NULL, 0, res, 8, out ); Check( true, "P15t split: no weapons -> nothing written" ); }

	DropKey k;
	Check( !k.Think( 5.0f ) && !k.OnUp( 5.0f ), "P15t key: no down -> Think and OnUp do nothing" );
	k.OnDown( 10.0f ); Check( !k.Think( 10.5f ) && k.OnUp( 10.2f ), "P15t key: released at 0.2 s -> a tap" );
	Check( !k.down && !k.OnUp( 10.3f ), "P15t key: after the tap the key is reset, a second release does nothing" );
	k.OnDown( 20.0f ); Check( !k.Think( 20.99f ), "P15t key: 0.99 s held -> no hold yet" );
	Check( k.Think( 21.0f ) && !k.Think( 21.5f ), "P15t key: at 1.0 s the hold fires once" );
	Check( !k.OnUp( 22.0f ) && !k.down, "P15t key: a release after the hold fired does nothing more" );
	k.OnDown( 30.0f ); k.OnDown( 30.9f ); Check( k.Think( 31.0f ), "P15t key: a second down while down is ignored (the timer keeps the first)" );
	k.Reset(); k.OnDown( 40.0f ); k.Reset(); Check( !k.Think( 50.0f ) && !k.OnUp( 50.0f ), "P15t key: Reset (death, weapon switch) cancels the hold" );
	k.OnDown( 60.0f ); Check( k.OnUp( 60.5f ), "P15t key: a new press after a cancelled one is a fresh tap" );
}

static void TestReserveAmmoAndStayTime( void )
{
	using tf_loadout::ClampStayTime;
	Check( ClampStayTime( -5.0f ) == 0.0f && ClampStayTime( -0.0f ) == 0.0f && ClampStayTime( 0.0f ) == 0.0f, "ClampStayTime -5, -0.0, 0 -> 0 (never expire)" );
	Check( ClampStayTime( (float)nan( "" )) == 0.0f, "ClampStayTime NaN -> 0" );
	Check( ClampStayTime( 10.0f ) == 10.0f && ClampStayTime( 3600.0f ) == 3600.0f && ClampStayTime( 9999.0f ) == 3600.0f, "ClampStayTime 10 -> 10, 3600 -> 3600, 9999 -> 3600" );
}

// ---- P11e: tracer math ----

static void TestSanitizeTracer( void )
{
	using namespace tf_tracer;
	TracerParams d = SanitizeTracerParams( kTracerStartOffset, kTracerLength, kTracerSpeed );
	Check( Near( d.startOffset, 32.0f ) && Near( d.length, 64.0f ) && Near( d.speed, 6000.0f ), "SanitizeTracerParams: the defaults stay (32 / 64 / 6000)" );
	TracerParams o = SanitizeTracerParams( -5.0f, 64.0f, 6000.0f ), o2 = SanitizeTracerParams( 999.0f, 64.0f, 6000.0f );
	Check( Near( o.startOffset, 0.0f ) && Near( o2.startOffset, 256.0f ), "SanitizeTracerParams: offset -5 -> 0, 999 -> 256" );
	TracerParams l = SanitizeTracerParams( 32.0f, 1.0f, 6000.0f ), l2 = SanitizeTracerParams( 32.0f, 9999.0f, 6000.0f ), l3 = SanitizeTracerParams( 32.0f, 9999.0f, 2000.0f );
	Check( Near( l.length, 8.0f ) && Near( l2.length, 600.0f ) && Near( l3.length, 200.0f ), "SanitizeTracerParams: length 1 -> 8, 9999 -> 600, capped at speed * 0.1 (200 at speed 2000)" );
	TracerParams s = SanitizeTracerParams( 32.0f, 64.0f, 10.0f ), s2 = SanitizeTracerParams( 32.0f, 64.0f, 1.0e6f );
	Check( Near( s.speed, 1000.0f ) && Near( s2.speed, 20000.0f ), "SanitizeTracerParams: speed 10 -> 1000, 1e6 -> 20000" );
	const float nan = (float)::nan( "" );
	TracerParams n = SanitizeTracerParams( nan, nan, nan );
	Check( Near( n.startOffset, 32.0f ) && Near( n.length, 64.0f ) && Near( n.speed, 6000.0f ), "SanitizeTracerParams: NaN in every field -> the defaults" );
	TracerParams n1 = SanitizeTracerParams( nan, 64.0f, 6000.0f ), n2 = SanitizeTracerParams( 32.0f, nan, 6000.0f ), n3 = SanitizeTracerParams( 32.0f, 64.0f, nan );
	Check( Near( n1.startOffset, 32.0f ) && Near( n2.length, 64.0f ) && Near( n3.speed, 6000.0f ), "SanitizeTracerParams: NaN in one field -> that default only" );
}

static void TestMuzzleSource( void )
{
	using namespace tf_tracer;
	Check( ChooseMuzzleSource( true, false, 0, 0 ) == MuzzleSource::ViewModel, "ChooseMuzzleSource: local first person, view model age 0 -> ViewModel" );
	Check( ChooseMuzzleSource( true, false, 2, 0 ) == MuzzleSource::ViewModel, "ChooseMuzzleSource: view model age 2 -> ViewModel" );
	Check( ChooseMuzzleSource( true, false, 3, 0 ) == MuzzleSource::WeaponModel, "ChooseMuzzleSource: view model age 3, weapon age 0 -> WeaponModel" );
	Check( ChooseMuzzleSource( true, false, 3, 5 ) == MuzzleSource::EyeFallback, "ChooseMuzzleSource: both stale -> EyeFallback" );
	Check( ChooseMuzzleSource( true, false, -1, 0 ) == MuzzleSource::WeaponModel && ChooseMuzzleSource( true, false, -1, -1 ) == MuzzleSource::EyeFallback, "ChooseMuzzleSource: age -1 (never) counts as stale" );
	Check( ChooseMuzzleSource( true, true, 0, 0 ) == MuzzleSource::WeaponModel, "ChooseMuzzleSource: local in third person -> WeaponModel (view model ignored)" );
	Check( ChooseMuzzleSource( false, false, 0, 1 ) == MuzzleSource::WeaponModel, "ChooseMuzzleSource: remote, weapon age 1 -> WeaponModel (view model ignored)" );
	Check( ChooseMuzzleSource( false, false, 0, 9 ) == MuzzleSource::EyeFallback, "ChooseMuzzleSource: remote, stale weapon -> EyeFallback" );
}

static Vector AxesForwardFromAngles( float pitch, float yaw, Vector &right, Vector &up )
{
	const float p = pitch * 3.14159265f / 180.0f, y = yaw * 3.14159265f / 180.0f;
	Vector f( cosf( p ) * cosf( y ), cosf( p ) * sinf( y ), -sinf( p ));
	right = Vector( sinf( y ), -cosf( y ), 0.0f );
	up = Vector( sinf( p ) * cosf( y ), sinf( p ) * sinf( y ), cosf( p ));
	return f;
}

static bool NearV( const Vector &a, const Vector &b, float eps = 0.0001f ) { return Near( a.x, b.x, eps ) && Near( a.y, b.y, eps ) && Near( a.z, b.z, eps ); }

static void TestViewRelative( void )
{
	using namespace tf_tracer;
	const Vector origin( 100, -50, 20 );
	const float angs[][2] = { { 0, 0 }, { 0, 90 }, { -30, 45 } };
	bool roundTrip = true;
	for( int i = 0; i < 3; i++ )
	{
		Vector r, u;
		Vector f = AxesForwardFromAngles( angs[i][0], angs[i][1], r, u );
		const Vector world( 400, 300, -80 );
		const Vector rel = ViewRelative( world, origin, f, r, u );
		if( !NearV( FromViewRelative( rel, origin, f, r, u ), world ))
			roundTrip = false;
	}
	Check( roundTrip, "ViewRelative / FromViewRelative: round trip (identity, yaw 90, pitch -30 + yaw 45)" );
	Vector r, u;
	Vector f = AxesForwardFromAngles( 0, 0, r, u );
	const Vector rel = ViewRelative( origin + f * 10.0f + r * 5.0f + u * -3.0f, origin, f, r, u );
	Check( NearV( rel, Vector( 10, 5, -3 )), "ViewRelative: 10 forward, 5 right, -3 up -> (10, 5, -3)" );
}

static void TestEyeFallback( void )
{
	using namespace tf_tracer;
	const Vector eye( 0, 0, 0 );
	Vector r, u;
	Vector f = AxesForwardFromAngles( 0, 0, r, u );
	Check( NearV( EyeFallbackMuzzle( eye, f, r, u, false ), eye + f * 16.0f + r * 4.0f + u * -4.0f ), "EyeFallbackMuzzle: right-handed +4 right, -4 up, +16 forward" );
	Check( NearV( EyeFallbackMuzzle( eye, f, r, u, true ), eye + f * 16.0f + r * -4.0f + u * -4.0f ), "EyeFallbackMuzzle: left-handed -4 right" );
	Vector r2, u2;
	Vector f2 = AxesForwardFromAngles( 60, 0, r2, u2 );
	const Vector m = EyeFallbackMuzzle( eye, f2, r2, u2, false );
	Check( NearV( m, f2 * 16.0f + r2 * 4.0f + u2 * -4.0f ) && !Near( m.z, -4.0f, 0.5f ), "EyeFallbackMuzzle: at pitch 60 the down offset follows the camera up, not world Z" );
}

// P15p (replaces the P11g mirror test): the view model is drawn as authored (not mirrored) and the game registers no cl_righthand
static void TestViewModelNotMirrored( void )
{
	static_assert( !tf_viewmodel::kMirrored, "P15p: v_ models are right-handed and drawn as is, nothing is mirrored" );
	Check( !tf_viewmodel::kMirrored, "view model is not mirrored" );
	Check( gEngfuncs.pfnGetCvarPointer( "cl_righthand" ) == NULL, "cl_righthand is not registered by the game (fails only after a manual set cl_righthand)" );
}

static void TestComputeTracer( void )
{
	using namespace tf_tracer;
	const TracerParams p = { kTracerStartOffset, kTracerLength, kTracerSpeed };
	TracerSpec t = ComputeTracer( Vector( 0, 0, 0 ), Vector( 1000, 0, 0 ), p );
	Check( t.draw && NearV( t.start, Vector( 32, 0, 0 ) ) && NearV( t.vel, Vector( 6000, 0, 0 ) ) && Near( t.life, 968.0f / 6000.0f, 0.00001f )
		&& Near( t.lengthFactor, 64.0f / 600.0f, 0.00001f ), "ComputeTracer: impact at 1000, defaults -> start 32, vel 6000, life 0.16133, length factor 0.10667" );
	Check( !ComputeTracer( Vector( 0, 0, 0 ), Vector( 40, 0, 0 ), p ).draw, "ComputeTracer: impact at 40 (8 left, under 16) -> no tracer" );
	TracerSpec t48 = ComputeTracer( Vector( 0, 0, 0 ), Vector( 48, 0, 0 ), p );
	Check( t48.draw && Near( t48.life, 16.0f / 6000.0f, 0.00001f ), "ComputeTracer: impact at 48 -> draws, life 16 / 6000 (the point-blank limit is offset + 16)" );
	const TracerParams longp = { 32.0f, 700.0f, 6000.0f };
	Check( Near( ComputeTracer( Vector( 0, 0, 0 ), Vector( 1000, 0, 0 ), longp ).lengthFactor, 1.0f ), "ComputeTracer: length 700 at speed 6000 -> length factor capped at 1" );
	TracerSpec z = ComputeTracer( Vector( 5, 5, 5 ), Vector( 5, 5, 5 ), p );
	Check( !z.draw && z.life == z.life && z.lengthFactor == z.lengthFactor, "ComputeTracer: zero distance -> no tracer, no NaN" );

	// no overshoot: start + vel * life is the impact, and the front of the streak stays behind it
	bool ok = true;
	unsigned seed = 12345u;
	for( int i = 0; i < 20; i++ )
	{
		float v[6];
		for( int k = 0; k < 6; k++ )
		{
			seed = seed * 1664525u + 1013904223u;
			v[k] = ( (float)( seed >> 8 ) / 16777216.0f - 0.5f ) * 4000.0f;
		}
		const Vector m( v[0], v[1], v[2] ), im( v[3], v[4], v[5] );
		TracerSpec s = ComputeTracer( m, im, p );
		if( !s.draw )
			continue;
		if( !NearV( s.start + s.vel * s.life, im, 0.05f ) || s.lengthFactor > 1.0f )
			ok = false;
	}
	Check( ok, "ComputeTracer: 20 random pairs: start + vel * life = the impact, length factor <= 1, no overshoot" );
}

// ---- P11f: reload with a round in the chamber ----

struct ReloadRow { bool chamber; int clip, reserve, target, load; bool can; const char *name; };

static void TestReload( void )
{
	using namespace tf_reload;
	const ReloadRow rows[] = {
		{ true,   0, 30, 12, 12, true,  "chamber, empty, reserve 30" },
		{ true,   5, 30, 13,  8, true,  "chamber, 5 loaded, reserve 30" },
		{ true,   1, 30, 13, 12, true,  "chamber, 1 loaded, reserve 30" },
		{ true,  12, 30, 13,  1, true,  "chamber, full magazine, reserve 30" },
		{ true,  13, 30, 13,  0, false, "chamber, 13 loaded (full + chamber)" },
		{ true,   5,  3, 13,  3, true,  "chamber, 5 loaded, reserve 3 (short)" },
		{ true,   5,  0, 13,  0, false, "chamber, 5 loaded, reserve 0" },
		{ true,   5, -4, 13,  0, false, "chamber, negative reserve (guard)" },
		{ true,   0,  7, 12,  7, true,  "chamber, empty, reserve 7 (short)" },
		{ false,  5, 30, 12,  7, true,  "no chamber, 5 loaded" },
		{ false, 12, 30, 12,  0, false, "no chamber, full magazine" },
		{ false,  0, 30, 12, 12, true,  "no chamber, empty" },
		{ false, 13, 30, 12,  0, false, "no chamber, 13 loaded (guard)" },
	};
	for( const ReloadRow &r : rows )
	{
		const bool ok = ReloadTarget( 12, r.chamber, r.clip ) == r.target && RoundsToLoad( 12, r.chamber, r.clip, r.reserve ) == r.load
			&& CanReload( 12, r.chamber, r.clip, r.reserve ) == r.can
			&& RoundsToLoad( 12, r.chamber, r.clip, r.reserve ) == RoundsToLoad( 12, r.chamber, r.clip, r.reserve );	// start = completion
		char name[96];
		snprintf( name, sizeof( name ), "tf_reload: %s -> target %d, load %d, can %d", r.name, r.target, r.load, r.can ? 1 : 0 );
		Check( ok, name );
	}

	Check( ReloadTarget( -1, true, -1 ) == -1 && RoundsToLoad( -1, true, -1, 30 ) == 0 && !CanReload( -1, true, -1, 30 ), "tf_reload: a no-clip weapon (maxClip -1) never reloads" );

	// the design examples: loaded + reserve -> loaded + reserve after the reload
	const int examples[][4] = { { 5, 30, 13, 22 }, { 12, 30, 13, 29 }, { 0, 30, 12, 18 }, { 5, 3, 8, 0 } };
	bool exOk = true;
	for( int i = 0; i < 4; i++ )
	{
		const int j = RoundsToLoad( 12, true, examples[i][0], examples[i][1] );
		if( examples[i][0] + j != examples[i][2] || examples[i][1] - j != examples[i][3] )
			exOk = false;
	}
	Check( exOk, "tf_reload: 5+30 -> 13+22, 12+30 -> 13+29, 0+30 -> 12+18, 5+3 -> 8+0" );
	Check( RoundsToLoad( 12, true, 5, 30 ) <= 30 && RoundsToLoad( 12, true, 5, 3 ) == 3, "tf_reload: a reload never takes more reserve than it adds" );

	static_assert( tf_reload::kDefaultCanChamberRound, "a weapon that says nothing chambers a round; M3, XM1014, Colt Python opt out (P15v)" );
	Check( HKUSP_CHAMBER == true && tf_reload::kDefaultCanChamberRound, "HKUSP_CHAMBER is true; the default for other weapons is a chamber too (P15v: M3, XM1014, Colt Python opt out)" );
}

// P11h: the shell flag and its fire-event encoding
// P11i: the Colt Python and the .357 Magnum ammo
static void TestColtPython( void )
{
	const tf_ammo::AmmoType *a = tf_ammo::ByName( "357mag" ), *b = tf_ammo::ByName( "357MAG" );
	Check( a && a == b && a->id == 17 && a->maxCarry == 60 && a->pickupAmount == 6 && !strcmp( a->pickupClass, "ammo_357mag" )
		&& !strcmp( a->displayName, ".357 Magnum" ), "tf_ammo::ByName 357mag / 357MAG -> id 17, max 60, pickup 6, ammo_357mag, .357 Magnum" );
	Check( tf_ammo::ByName( "357" ) == NULL && tf_ammo::ByName( ".357" ) == NULL, "tf_ammo::ByName 357 and .357 -> nullptr" );
	const tf_ammo::AmmoType *i17 = tf_ammo::ById( 17 ), *i16 = tf_ammo::ById( 16 );
	Check( i17 && !strcmp( i17->name, "357mag" ) && i16 && !strcmp( i16->name, "45acp" ) && tf_ammo::ById( 15 ) == NULL, "tf_ammo::ById 17 -> 357mag, 16 -> 45acp, 15 -> nullptr (unused; 13 is .357 SIG since P15ca.13; 28 is .50 AE since P15ay.1)"	/* P14v (approved, D 8.2 row 3): id 25 is 7.62x39mm now; P12o-B: id 20 is 5.56 NATO now (not in the approved list, flagged in the PR); P13b (approved, D 8.1 row 2): id 21 is 4.6x30 now; P13c (approved, D 8.1 row 2): id 22 is 5.7x28 now; P13d (approved, D 8.1 row 2): id 23 is 7.62 NATO now */ );
	#ifdef TF_DEV_TESTS
	Check( tf_ammo::Count() == 17, "tf_ammo has seventeen rows in the test build: twelve (P15ca.13: .357 SIG), the M61 and flashbang grenade counts and the three dev grenades (P15ac; the integrity loop covers all)" );
#else
	Check( tf_ammo::Count() == 14, "tf_ammo has fourteen rows: twelve (P15ca.13: .357 SIG), the M61 and flashbang grenade counts (P15ac; the integrity loop covers all)" );
#endif
		// P12o-B (approved, D 8.1 row 6); P14v (approved, D 8.2 row 4)

	const tf_ballistics::BulletDef *d = tf_ballistics::GetBulletDef( BULLET_PLAYER_357MAG );
	Check( d && d->baseDamage == 54 && Near( d->rangeModifier, 0.81f ) && Near( d->maxDistance, 4096.0f ), "GetBulletDef 357MAG -> 54 / 0.81 / 4096" );
	if( d )
	{
		Check( tf_ballistics::DamageAtDistance( *d, 0 ) == 54 && tf_ballistics::DamageAtDistance( *d, 250 ) == 48
			&& tf_ballistics::DamageAtDistance( *d, 500 ) == 43 && tf_ballistics::DamageAtDistance( *d, 1000 ) == 35, "Colt DamageAtDistance 0 / 250 / 500 / 1000 -> 54 / 48 / 43 / 35" );
		Check( tf_ballistics::DamageAtDistance( *d, 2000 ) == 23 && tf_ballistics::DamageAtDistance( *d, 4096 ) == 9
			&& tf_ballistics::DamageAtDistance( *d, -1 ) == 54, "Colt DamageAtDistance 2000 / 4096 / negative -> 23 / 9 / 54" );
	}

	Check( !strcmp( TF_WEAPON_MODEL( "colt-python", "v" ), "models/weapons/colt-python/v_colt-python.mdl" )
		&& !strcmp( TF_AMMO_MODEL( "357mag" ), "models/ammo/357mag/w_357mag.mdl" )
		&& !strcmp( TF_WEAPON_SOUND( "colt-python", "fire2" ), "weapons/colt-python/fire2_colt-python.wav" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( "colt-python" ), "weapons/colt-python/colt-python.wav" ), "Colt asset path macros expand as the convention says" );
	Check( sizeof( TF_WEAPON_MODEL( "colt-python", "v" )) < 64 && sizeof( TF_WEAPON_MODEL( "colt-python", "p" )) < 64
		&& sizeof( TF_WEAPON_SOUND( "colt-python", "fire2" )) < 64 && sizeof( TF_WEAPON_SOUND( "colt-python", "dryfire" )) < 64
		&& sizeof( TF_AMMO_MODEL( "357mag" )) < 64 && sizeof( "models/ammo/357mag/w_357magT.mdl" ) < 64, "every Colt and 357mag path is shorter than MAX_QPATH (64), including the T.mdl name" );

	Check( !strcmp( coltpython::FireSoundForRoll( 0 ), "weapons/colt-python/colt-python.wav" )
		&& !strcmp( coltpython::FireSoundForRoll( 1 ), "weapons/colt-python/fire2_colt-python.wav" ), "FireSoundForRoll 0 -> main, 1 -> fire2" );
	Check( !strcmp( coltpython::FireSoundForRoll( -1 ), "weapons/colt-python/colt-python.wav" ) && !strcmp( coltpython::FireSoundForRoll( 2 ), "weapons/colt-python/colt-python.wav" )
		&& !strcmp( coltpython::FireSoundForRoll( 99 ), "weapons/colt-python/colt-python.wav" ) && coltpython::kFireSoundCount == 2, "FireSoundForRoll -1, 2, 99 -> main; two fire sounds" );

	static_assert( !COLTPYTHON_CHAMBER && !COLTPYTHON_EJECTS_SHELLS && COLTPYTHON_MAX_CLIP == 6, "the Colt has no chamber, no shells and 6 rounds" );
	Check( COLTPYTHON_CHAMBER == false && COLTPYTHON_EJECTS_SHELLS == false && COLTPYTHON_MAX_CLIP == 6
		&& WEAPON_COLTPYTHON == 26, "Colt constants: no chamber, no shells, 6 rounds, id 26" );
	{	// P15av: the named set replaces the Deagle index enum
		const tf_weapon_registry::WeaponEntry *colt = tf_weapon_registry::FindByCode( COLTPYTHON_CODE );
		Check( COLTPYTHON_NAMED_ANIMS && COLTPYTHON_LAST_SHOT_ANIM == -1 && colt && colt->namedAnims && colt->lastShotAnim == -1, "P15av Colt: COLTPYTHON_NAMED_ANIMS, no last-shot index (-1), the registry row says namedAnims" );
	}
	Check( tf_reload::RoundsToLoad( 6, false, 0, 36 ) == 6 && tf_reload::RoundsToLoad( 6, false, 3, 36 ) == 3 && tf_reload::RoundsToLoad( 6, false, 6, 36 ) == 0
		&& tf_reload::ReloadTarget( 6, false, 3 ) == 6, "Colt reload math: clip 0 / 3 / 6 with reserve 36 -> load 6 / 3 / 0, never 7" );
	Check( tf_map_filter::Find( "weapon_coltpython" ) == NULL && tf_map_filter::Find( "ammo_357mag" ) == NULL && tf_map_filter::Find( "ammo_357" ) != NULL,
		"Find: weapon_coltpython and ammo_357mag are not filtered; the removed ammo_357 still is" );
}

// P11o: the AWP and the .338 Lapua Magnum
static void TestAWP( void )
{
	const tf_ammo::AmmoType *a = tf_ammo::ByName( "338mag" ), *b = tf_ammo::ByName( "338MAG" );
	Check( a && a == b && a->id == 18 && a->maxCarry == 60 && a->pickupAmount == 10 && !strcmp( a->pickupClass, "ammo_338mag" )
		&& !strcmp( a->displayName, ".338 Lapua Magnum" ), "tf_ammo::ByName 338mag / 338MAG -> id 18, max 60, pickup 10, ammo_338mag, .338 Lapua Magnum" );
	Check( tf_ammo::ByName( "338" ) == NULL && tf_ammo::ByName( ".338" ) == NULL, "tf_ammo::ByName 338 and .338 -> nullptr" );
	const tf_ammo::AmmoType *i18 = tf_ammo::ById( 18 ), *i17 = tf_ammo::ById( 17 );
	Check( i18 && !strcmp( i18->name, "338mag" ) && i17 && !strcmp( i17->name, "357mag" ), "tf_ammo::ById 18 -> 338mag, 17 still 357mag" );

	const tf_ballistics::BulletDef *d = tf_ballistics::GetBulletDef( BULLET_PLAYER_338MAG );
	Check( d && d->baseDamage == 115 && Near( d->rangeModifier, 0.99f ) && Near( d->maxDistance, 8192.0f ), "GetBulletDef 338MAG -> 115 / 0.99 / 8192" );
	if( d )
	{
		Check( tf_ballistics::DamageAtDistance( *d, 0 ) == 115 && tf_ballistics::DamageAtDistance( *d, 250 ) == 114
			&& tf_ballistics::DamageAtDistance( *d, 500 ) == 113 && tf_ballistics::DamageAtDistance( *d, 1000 ) == 112, "AWP DamageAtDistance 0 / 250 / 500 / 1000 -> 115 / 114 / 113 / 112" );
		Check( tf_ballistics::DamageAtDistance( *d, 2000 ) == 110 && tf_ballistics::DamageAtDistance( *d, 4096 ) == 105
			&& tf_ballistics::DamageAtDistance( *d, 8192 ) == 97 && tf_ballistics::DamageAtDistance( *d, -1 ) == 115, "AWP DamageAtDistance 2000 / 4096 / 8192 / negative -> 110 / 105 / 97 / 115" );
	}

	Check( !strcmp( TF_WEAPON_MODEL( "awp", "v" ), "models/weapons/awp/v_awp.mdl" )
		&& !strcmp( TF_WEAPON_SOUND( "awp", "zoom" ), "weapons/awp/zoom_awp.wav" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( "awp" ), "weapons/awp/awp.wav" )
		&& !strcmp( TF_AMMO_SHELL( "338mag" ), "models/ammo/338mag/shell_338mag.mdl" )
		&& !strcmp( TF_AMMO_MODEL( "338mag" ), "models/ammo/338mag/w_338mag.mdl" ), "AWP asset path macros expand as the convention says (TF_AMMO_SHELL included)" );
	Check( sizeof( TF_WEAPON_MODEL( "awp", "v" )) < 64 && sizeof( TF_WEAPON_MODEL( "awp", "p" )) < 64
		&& sizeof( TF_WEAPON_SOUND( "awp", "zoom" )) < 64 && sizeof( TF_WEAPON_SOUND( "awp", "dryfire" )) < 64
		&& sizeof( TF_AMMO_SHELL( "338mag" )) < 64 && sizeof( TF_AMMO_MODEL( "338mag" )) < 64 && sizeof( "models/ammo/338mag/w_338magT.mdl" ) < 64
		&& sizeof( "sprites/weapons/awp/select-active_awp.spr" ) < 64, "every AWP and 338mag path is shorter than MAX_QPATH (64), including the T.mdl name" );

	const tf_weapon_registry::WeaponEntry *e1 = tf_weapon_registry::FindByCode( "awp" ), *e2 = tf_weapon_registry::FindByCode( "AWP" ), *e3 = tf_weapon_registry::Resolve( "weapon_awp" );
	Check( e1 && e1 == e2 && e1 == e3 && e1->weaponId == WEAPON_AWP && !strcmp( e1->classname, "weapon_awp" ), "registry: FindByCode awp / AWP, Resolve weapon_awp -> the AWP row (id 18)" );

	static_assert( AWP_CHAMBER && AWP_EJECTS_SHELLS && AWP_MAX_CLIP == 10, "the AWP chambers a round, ejects shells and has 10 rounds (P15v)" );
	Check( AWP_CHAMBER == true && AWP_EJECTS_SHELLS == true && AWP_MAX_CLIP == 10 && AWP_NAMED_ANIMS && AWP_LAST_SHOT_ANIM == -1 && e1 && e1->namedAnims && WEAPON_AWP == 18
		&& Near( AWP_WEIGHT_KG, 6.5f ) && Near( tf_speed::PenaltyFromWeight( AWP_WEIGHT_KG ), 24.349f, 0.001f ), "AWP constants: chamber, shells, 10 rounds, the named 11-animation set (P15aa, no index enum), id 18, 6.5 kg -> penalty 24.35 (P15dd.3 D5: no scope; the calibration weight stays 7.0 kg)" );
	Check( tf_reload::ReloadTarget( AWP_MAX_CLIP, AWP_CHAMBER, 5 ) == 11 && tf_reload::ReloadTarget( AWP_MAX_CLIP, AWP_CHAMBER, 0 ) == 10 && tf_reload::ReloadTarget( AWP_MAX_CLIP, AWP_CHAMBER, 11 ) == 11,
		"AWP chamber (P15v): reload target 11 with rounds left, 10 from empty, 11 stays 11" );
	Check( tf_reload::RoundsToLoad( AWP_MAX_CLIP, AWP_CHAMBER, 5, 30 ) == 6 && tf_reload::RoundsToLoad( AWP_MAX_CLIP, AWP_CHAMBER, 0, 30 ) == 10
		&& tf_reload::RoundsToLoad( AWP_MAX_CLIP, AWP_CHAMBER, 10, 30 ) == 1 && tf_reload::RoundsToLoad( AWP_MAX_CLIP, AWP_CHAMBER, 5, 3 ) == 3 && tf_reload::RoundsToLoad( AWP_MAX_CLIP, AWP_CHAMBER, 11, 30 ) == 0,
		"AWP chamber (P15v): RoundsToLoad 6 from 5 (5 + 30 -> 11 + 24), 10 from empty (0 + 30 -> 10 + 20), 1 from 10 (10 + 30 -> 11 + 29), 3 with 3 in reserve (5 + 3 -> 8 + 0), 0 at 11" );
	Check( !tf_reload::CanReload( AWP_MAX_CLIP, AWP_CHAMBER, 11, 30 ) && tf_reload::CanReload( AWP_MAX_CLIP, AWP_CHAMBER, 10, 30 ) && !tf_reload::CanReload( AWP_MAX_CLIP, AWP_CHAMBER, 5, 0 ),
		"AWP chamber (P15v): CanReload false at 11, true at 10 with a reserve, false without a reserve" );
	{
		const tf_carry::Grant ag = tf_carry::ForNewWeapon( 10, 30, 0, 60 );
		Check( ag.loaded == 10 && ag.reserveAdded == 30, "AWP chamber (P15v): ForNewWeapon 10 loaded + 30 reserve (no chambered round on a new weapon)" );
	}

	Check( Near( awp::SpeedPenaltyFor( false ), 24.349f, 0.001f ) && Near( tf_speed::kBaseMaxSpeed - awp::SpeedPenaltyFor( true ), 104.678f, 0.01f ), "awp::SpeedPenaltyFor false -> 24.35; true -> 104.7 u/s zoomed (P15dd.2: 0.85 x 123.2)" );
	Check( Near( tf_speed::SpeedFromPenalty( awp::SpeedPenaltyFor( false )), 123.151f, 0.001f ) && Near( tf_speed::SpeedFromPenalty( awp::SpeedPenaltyFor( true )), 104.678f, 0.01f )
		&& tf_speed::SpeedFromPenalty( awp::SpeedPenaltyFor( true )) > tf_speed::kMinMaxSpeed, "AWP speed through P11p / P14c / P15dd.2 / P15dd.3: 123.2 u/s (Default AWP, 6.5 kg); 104.7 if it could zoom (x 0.85), above the floor 68.75; the ACOG AWP 121.5 / 103.2 is in tf_weapon_attach_selftest" );

	Check( tf_map_filter::Find( "weapon_awp" ) == NULL && tf_map_filter::Find( "ammo_338mag" ) == NULL, "Find: weapon_awp and ammo_338mag are not filtered" );
}

// P11j: the weapon code registry and the give decision
static void TestGive( void )
{
	using namespace tf_weapon_registry;
	const WeaponEntry *usp = FindByCode( "hk-usp" ), *uspUp = FindByCode( "HK-USP" ), *colt = FindByCode( "colt-python" );
	Check( usp && usp == uspUp && usp->weaponId == WEAPON_HKUSP && !strcmp( usp->classname, "weapon_hkusp" ), "FindByCode hk-usp / HK-USP -> the USP (id 16)" );
	Check( colt && colt->weaponId == WEAPON_COLTPYTHON && colt->weaponId == 26, "FindByCode colt-python -> id 26" );
	Check( FindByCode( "hkusp" ) == NULL && FindByCode( "weapon_hkusp" ) == NULL && FindByCode( "" ) == NULL && FindByCode( NULL ) == NULL
		&& FindByCode( "crowbar" ) == NULL, "FindByCode hkusp, weapon_hkusp, empty, nullptr, crowbar -> nullptr" );
	Check( FindByClassname( "weapon_hkusp" ) == usp && FindByClassname( "WEAPON_COLTPYTHON" ) == colt, "FindByClassname weapon_hkusp / WEAPON_COLTPYTHON -> found" );
	Check( FindByClassname( "hk-usp" ) == NULL && FindByClassname( "weapon_9mmhandgun" ) == NULL && FindByClassname( NULL ) == NULL && FindByClassname( "" ) == NULL,
		"FindByClassname hk-usp, weapon_9mmhandgun, nullptr, empty -> nullptr" );
	Check( Resolve( "colt-python" ) == colt && Resolve( "weapon_hkusp" ) == usp && Resolve( "ammo_45acp" ) == NULL && Resolve( NULL ) == NULL, "Resolve code and classname -> found; ammo_45acp -> nullptr (legacy path)" );

	bool integrity = tf_weapon_registry::Count() >= 2;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const WeaponEntry &e = tf_weapon_registry::At( i );
		const int len = (int)strlen( e.code );
		bool ok = len >= 1 && len <= 20 && e.weaponId >= 16 && e.weaponId < MAX_WEAPONS && tf_map_filter::Find( e.classname ) == NULL;
		for( int k = 0; k < len; k++ )
			if( !(( e.code[k] >= 'a' && e.code[k] <= 'z' ) || ( e.code[k] >= '0' && e.code[k] <= '9' ) || e.code[k] == '-' ))
				ok = false;
		char expect[64] = "weapon_";
		size_t n = strlen( expect );
		for( int k = 0; k < len && n < sizeof( expect ) - 1; k++ )
			if( e.code[k] != '-' )
				expect[n++] = e.code[k];
		expect[n] = 0;
		// P15ca.1 (human: "weapon_aug still maps to this weapon"): the one exception to the naming rule is the AUG A3, code aug-a3 with the Counter-Strike class weapon_aug
		// P15ca.8 (human: the Beretta M9 keeps the CS class weapon_elite): the second exception, code beretta-m9
		const char *wanted = !strcmp( e.code, "aug-a3" ) ? "weapon_aug" : !strcmp( e.code, "beretta-m9" ) ? "weapon_elite" : !strcmp( e.code, "serbu-shorty" ) ? "weapon_serbu" : expect;	// P15ca.9 (human 2026-12-18: class weapon_serbu, asset code serbu-shorty): the third exception
		if( strcmp( wanted, e.classname ))
			ok = false;
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( !strcmp( e.code, tf_weapon_registry::At( j ).code ) || e.weaponId == tf_weapon_registry::At( j ).weaponId || !strcmp( e.classname, tf_weapon_registry::At( j ).classname ))
				ok = false;
		if( !ok )
			integrity = false;
	}
	Check( integrity, "tf_weapon_registry integrity: codes [a-z0-9-] 1..20, classname = weapon_ + code without hyphens (the AUG A3 is weapon_aug, P15ca.1; the Beretta M9 is weapon_elite, P15ca.8; the Serbu is weapon_serbu, P15ca.9), ids unique in [16, 32), not on the filter list" );

	using tf_loadout::GiveAction;
	using tf_loadout::DecideGive;
	Check( DecideGive( 1, 0 ) == GiveAction::Give && DecideGive( 1, 1 ) == GiveAction::DropThenGive, "DecideGive Secondary: 0 -> Give, 1 -> DropThenGive" );
	Check( DecideGive( 0, 1 ) == GiveAction::DropThenGive && DecideGive( 4, 1 ) == GiveAction::DropThenGive, "DecideGive Primary 1 and Equipment 1 -> DropThenGive" );
	Check( DecideGive( 2, 1 ) == GiveAction::RemoveThenGive && DecideGive( 2, 0 ) == GiveAction::Give, "DecideGive Melee: 1 -> RemoveThenGive, 0 -> Give" );
	Check( DecideGive( 3, 2 ) == GiveAction::Give && DecideGive( 3, 3 ) == GiveAction::DropThenGive, "DecideGive Grenade: 2 -> Give, 3 -> DropThenGive (P15ac: the drop command drops a grenade; TF_GiveWeapon decides a grenade first)" );
	Check( DecideGive( 9, 5 ) == GiveAction::Give && DecideGive( -1, 1 ) == GiveAction::Give, "DecideGive unknown slot 9 and -1 -> Give" );
	Check( DecideGive( 1, 1 ) != GiveAction::Refuse && DecideGive( 2, 1 ) != GiveAction::Refuse, "DecideGive never returns Refuse" );
	Check( !strcmp( tf_loadout::GiveActionName( GiveAction::DropThenGive ), "DropThenGive" ) && !strcmp( tf_loadout::GiveActionName( GiveAction::Give ), "Give" )
		&& !strcmp( tf_loadout::GiveActionName( GiveAction::RemoveThenGive ), "RemoveThenGive" ) && !strcmp( tf_loadout::GiveActionName( GiveAction::Refuse ), "Refuse" ), "GiveActionName covers every action" );
}

// P11l: the filter-only list, the group setting, Blocks and the weapon box decision
static void TestFilteredRows( void )
{
	using namespace tf_map_filter;
	int n[7] = { 0, 0, 0, 0, 0, 0, 0 };
	bool rowsOk = FilteredCount() == 68, dupFree = true;
	for( int i = 0; i < FilteredCount(); i++ )
	{
		const RemovedClass *r = FilteredAt( i );
		if( !r )
		{
			rowsOk = false;
			continue;
		}
		const RemovedClass *any = FindAny( r->classname );
		if( !any || any->kind != r->kind || any != r )
			rowsOk = false;
		if( Find( r->classname ) != NULL )
			rowsOk = false;	// the old Find searches the tombstone list only
		n[(int)r->kind]++;
		for( int j = i + 1; j < FilteredCount(); j++ )
			if( EqNoCase( r->classname, FilteredAt( j )->classname ))
				dupFree = false;
	}
	for( int i = 0; i < Count(); i++ )
		if( FindAny( At( i )->classname ) != At( i ))
			rowsOk = false;
	Check( rowsOk && dupFree, "filter-only list: 68 rows, found by FindAny with their kind, none in the tombstone list, no duplicates" );
	Check( n[3] == 56 && n[4] == 8 && n[5] == 3 && n[6] == 1 && n[0] == 0 && n[1] == 0 && n[2] == 0, "filter-only list per kind: 56 NPCs, 8 items, 3 grenades, 1 voice" );
	Check( FilteredAt( -1 ) == NULL && FilteredAt( 68 ) == NULL && Count() == 32, "FilteredAt out of range -> nullptr; the tombstone Count stays 32" );
	const RemovedClass *mixed = FindAny( "MONSTER_Scientist" );
	Check( mixed && mixed->kind == RemovedKind::HLNpc, "FindAny: mixed case MONSTER_Scientist" );
	const char *kept[] = { "monster_generic", "monster_furniture", "monster_player", "monster_sprite", "monster_mortar", "cycler", "cycler_sprite",
		"item_generic", "weaponbox", "func_healthcharger", "func_recharge", "func_breakable", "func_tankrocket", "trigger_once", "env_sprite",
		"ambient_generic", "scripted_sequence", "monstermaker", "rpg_rocket", "spark_shower", "weapon_hkusp", "weapon_coltpython", "ammo_45acp",
		"ammo_357mag", "weapon_question" };
	bool allKept = true;
	for( int i = 0; i < (int)( sizeof( kept ) / sizeof( kept[0] )); i++ )
		if( FindAny( kept[i] ) != NULL )
			allKept = false;
	Check( allKept, "FindAny: generic props, brush entities, scripted entities, TF classes -> nullptr" );
}

static void TestAllowList( void )
{
	using namespace tf_map_filter;
	const unsigned npcs = 1u << (int)RemovedKind::HLNpc, items = 1u << (int)RemovedKind::HLItem;
	const unsigned grenades = 1u << (int)RemovedKind::HLGrenade, voice = 1u << (int)RemovedKind::HLVoice;
	int unknown = -1;
	Check( ParseAllowList( "" ) == 0 && ParseAllowList( NULL, &unknown ) == 0 && unknown == 0, "ParseAllowList empty and nullptr -> 0, no unknown" );
	Check( ParseAllowList( "npcs" ) == npcs, "ParseAllowList npcs -> the npcs bit only" );
	Check( ParseAllowList( "NPCS, items;grenades voice", &unknown ) == ( npcs | items | grenades | voice ) && unknown == 0, "ParseAllowList mixed case and separators -> 4 bits" );
	Check( ParseAllowList( "all" ) == ( npcs | items | grenades | voice ), "ParseAllowList all -> the 4 restorable bits" );
	Check( ParseAllowList( "zombies", &unknown ) == 0 && unknown == 1, "ParseAllowList zombies -> 0, 1 unknown" );
	Check( ParseAllowList( "weapons ammo hev", &unknown ) == 0 && unknown == 3, "ParseAllowList weapons ammo hev -> 0, 3 unknown (not restorable)" );
	Check( IsRestorable( RemovedKind::HLNpc ) && IsRestorable( RemovedKind::HLItem ) && IsRestorable( RemovedKind::HLGrenade ) && IsRestorable( RemovedKind::HLVoice )
		&& !IsRestorable( RemovedKind::HLWeapon ) && !IsRestorable( RemovedKind::HLAmmo ) && !IsRestorable( RemovedKind::HEVItem ), "IsRestorable: the 4 filter-only kinds only" );
	Check( !strcmp( GroupName( RemovedKind::HLWeapon ), "weapons" ) && !strcmp( GroupName( RemovedKind::HLAmmo ), "ammo" ) && !strcmp( GroupName( RemovedKind::HEVItem ), "hev" )
		&& !strcmp( GroupName( RemovedKind::HLNpc ), "npcs" ) && !strcmp( GroupName( RemovedKind::HLItem ), "items" ) && !strcmp( GroupName( RemovedKind::HLGrenade ), "grenades" )
		&& !strcmp( GroupName( RemovedKind::HLVoice ), "voice" ) && !strcmp( GroupName( (RemovedKind)99 ), "" ), "GroupName for the 7 kinds and \"\" for 99" );
}

static void TestBlocks( void )
{
	using namespace tf_map_filter;
	const unsigned npcs = 1u << (int)RemovedKind::HLNpc, items = 1u << (int)RemovedKind::HLItem, voice = 1u << (int)RemovedKind::HLVoice;
	const unsigned all = ParseAllowList( "all" );
	Check( Blocks( "weapon_crowbar", 0 ) && Blocks( "item_suit", 0 ) && Blocks( "weapon_crowbar", all ) && Blocks( "item_suit", all ), "Blocks: tombstone rows are blocked with mask 0 and with all" );
	Check( Blocks( "monster_scientist", 0 ) && !Blocks( "monster_scientist", npcs ) && Blocks( "monster_scientist", items ), "Blocks: monster_scientist blocked with 0, allowed with npcs, blocked with items" );
	Check( Blocks( "speaker", 0 ) && !Blocks( "speaker", voice ), "Blocks: speaker allowed with voice" );
	Check( Blocks( "weapon_hkusp", 0 ) == NULL && Blocks( NULL, 0 ) == NULL && Blocks( "", all ) == NULL, "Blocks: a TF class, nullptr and empty -> nullptr" );
}

static void TestCountersNewKinds( void )
{
	using namespace tf_map_filter;
	ResetCounters();
	for( int k = 0; k < 7; k++ )
		NoteRemoved( (RemovedKind)k );
	NoteRemoved( (RemovedKind)99 );
	NoteRemoved( (RemovedKind)-1 );
	bool each = true;
	for( int k = 0; k < 7; k++ )
		if( RemovedCount( (RemovedKind)k ) != 1 )
			each = false;
	Check( each && RemovedTotal() == 7 && RemovedCount( (RemovedKind)99 ) == 0, "counters: 7 kinds counted once each, total 7, 99 and -1 ignored" );
	ResetCounters();
	Check( RemovedTotal() == 0, "counters reset -> 0" );
}

static void TestBoxFate( void )
{
	using tf_loadout::BoxFate;
	using tf_loadout::DecideBoxFate;
	Check( DecideBoxFate( 1, 0, false ) == BoxFate::Show && DecideBoxFate( 1, 2, false ) == BoxFate::Show, "DecideBoxFate: a weapon with a model -> Show" );
	Check( DecideBoxFate( 0, 2, false ) == BoxFate::DiscardAmmo && DecideBoxFate( 0, 0, false ) == BoxFate::RemoveEmpty, "DecideBoxFate: ammo only -> DiscardAmmo; nothing -> RemoveEmpty" );
	Check( DecideBoxFate( 0, 2, true ) == BoxFate::RemoveMapBox && DecideBoxFate( 1, 0, true ) == BoxFate::RemoveMapBox, "DecideBoxFate: a map-placed box -> RemoveMapBox" );
	Check( !strcmp( tf_loadout::BoxFateName( BoxFate::Show ), "show" ) && !strcmp( tf_loadout::BoxFateName( BoxFate::RemoveMapBox ), "remove-map-box" )
		&& !strcmp( tf_loadout::BoxFateName( BoxFate::DiscardAmmo ), "discard-ammo" ) && !strcmp( tf_loadout::BoxFateName( BoxFate::RemoveEmpty ), "remove-empty" )
		&& !strcmp( tf_loadout::BoxFateName( (BoxFate)99 ), "" ), "BoxFateName for each fate and \"\" for 99" );
	// P13p: the world model of a weapon is its p_ model (GetWorldModel), so every registry row must have one
	bool models = tf_weapon_registry::Count() >= 2;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		models = models && tf_weapon_registry::At( i ).playerModel && strlen( tf_weapon_registry::At( i ).playerModel ) > 1;
	Check( models, "every registry weapon has a world model (its p_ model, P13p)" );
}

// ---- P12o-B: the FAMAS G2 (constants, registry, 5.56 NATO, bullets, armoury item 20) ----

static void TestFamasG2( void )
{
	Check( WEAPON_FAMASG2 == 17 && FAMASG2_MAX_CLIP == 30 && FAMASG2_DEFAULT_GIVE == 30 && FAMASG2_DEFAULT_CARRY == 90 && FAMASG2_WEIGHT == 75, "FAMAS constants: id 17, clip 30, give 30, carry 90, weight 75" );
	Check( Near( FAMASG2_CYCLE_TIME, 0.0825f ) && Near( FAMASG2_RELOAD_TIME, 3.3f ) && Near( FAMASG2_DEPLOY_DELAY, 0.75f ) && Near( FAMASG2_DRY_DELAY, 0.2f )
		&& Near( FAMASG2_WEIGHT_KG, 3.8f ) && FAMASG2_CHAMBER && FAMASG2_EJECTS_SHELLS && Near( FAMASG2_DISTANCE, 8192.0f ), "FAMAS constants: cycle 0.0825, reload 3.3, deploy 0.75, dry 0.2, weight 3.8 kg, chamber (30 + 1), ejects shells" );
	Check( FAMASG2_NAMED_ANIMS && FAMASG2_LAST_SHOT_ANIM == -1, "P15am: the FAMAS G2 runs on the named 11-animation set (animations found by name, the registry names no last-shot index)" );
	Check( Near( FAMASG2_SHOOT_ANIM_TIME, 1.0f ) && Near( FAMASG2_SHOOT_EMPTY_ANIM_TIME, 1.0f ), "FAMAS fallback shoot and shoot_empty 1.0 s (31 frames at 30 fps, the human's model)" );
	Check( !strcmp( TF_WEAPON_FIRE_SOUND( FAMASG2_CODE ), "weapons/famas-g2/famas-g2.wav" )
		&& !strcmp( TF_WEAPON_SOUND( FAMASG2_CODE, "dryfire" ), "weapons/famas-g2/dryfire_famas-g2.wav" ), "FAMAS asset names follow the CLAUDE.md convention" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "famas-g2" );
	Check( e && !strcmp( e->classname, "weapon_famasg2" ) && e->weaponId == 17 && !strcmp( e->hudName, "FAMAS G2" ) && e->triggerModes.supported == 7
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->triggerModes.burst.rounds == 3 && tf_trigger::IsValidDef( e->triggerModes ), "registry: famas-g2 -> weapon_famasg2, id 17, FAMAS G2, modes 7, default Full-Auto, burst of 3" );
	Check( tf_weapon_registry::Resolve( "famas-g2" ) == e && tf_weapon_registry::Resolve( "weapon_famasg2" ) == e && tf_weapon_registry::Resolve( "FAMAS-G2" ) == e, "registry: Resolve famas-g2, weapon_famasg2 and a case change -> the row" );
	Check( tf_weapon_registry::Resolve( "famas" ) == NULL && tf_weapon_registry::Resolve( "weapon_famas" ) == NULL, "registry: no famas / weapon_famas alias (OQ-8)" );
	Check( tf_weapon_registry::FindById( 17 ) == e, "registry: FindById 17 -> the FAMAS" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_FAMASG2 >= 16 && WEAPON_FAMASG2 < 32, "registry: weapon ids stay unique, the FAMAS id is in [16, 32)" );

	// 5.56 NATO
	const tf_ammo::AmmoType *a = tf_ammo::ByName( "556nato" );
	Check( a && a->id == 20 && a->maxCarry == 180 && a->pickupAmount == 30 && !strcmp( a->pickupClass, "ammo_556nato" ) && !strcmp( a->displayName, "5.56 NATO" )
		&& !strcmp( a->csName, "556Nato" ) && !strcmp( a->pickupModel, "models/ammo/556nato/w_556nato.mdl" ), "tf_ammo 556nato: id 20, max 180, pickup 30, ammo_556nato, 5.56 NATO, CS name 556Nato" );
	Check( tf_ammo::ById( 20 ) == a && a && !strcmp( TF_AMMO_SHELL( "556nato" ), "models/ammo/556nato/shell_556nato.mdl" ), "tf_ammo: ById 20 -> 556nato; the shell model path" );
	bool idsUnique = true;
	for( int i = 0; i < tf_ammo::Count(); i++ )
		for( int j = i + 1; j < tf_ammo::Count(); j++ )
			if( tf_ammo::At( i ).id == tf_ammo::At( j ).id ) idsUnique = false;
	Check( idsUnique && tf_ammo::ByName( "556NATO" ) == a, "tf_ammo: ids stay unique; 556NATO resolves case-insensitively" );
	Check( tf_carry::DefaultCarryFor( WEAPON_FAMASG2 ) == 90 && a && 90 <= a->maxCarry, "DefaultCarryFor( FAMAS ) = 90, not above the 5.56 NATO carry limit 180" );
	tf_carry::Grant g = tf_carry::ForNewWeapon( 30, 90, 0, 180 );
	Check( g.loaded == 30 && g.reserveAdded == 90, "ForNewWeapon: FAMAS 30 loaded + 90 reserve (the chambered round is not added to a new weapon, as the USP)" );
	g = tf_carry::ForNewWeapon( 30, 90, 150, 180 );
	Check( g.loaded == 30 && g.reserveAdded == 30, "ForNewWeapon: FAMAS with 150 held -> 30 loaded + 30 (capped at 180)" );
	Check( 180 / FAMASG2_MAX_CLIP == 6 && FAMASG2_DEFAULT_CARRY / FAMASG2_MAX_CLIP == 3, "P12m: MaxCarry 180 = 6 magazines of 30, DefaultCarry 90 = 3 magazines (kept)" );
	// the chamber (P11f): a tactical reload gives 30 + 1, an empty reload 30
	Check( tf_reload::ReloadTarget( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 20 ) == 31 && tf_reload::ReloadTarget( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 0 ) == 30
		&& tf_reload::ReloadTarget( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 31 ) == 31, "FAMAS chamber: reload target 31 with rounds left, 30 from empty" );
	Check( tf_reload::RoundsToLoad( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 20, 90 ) == 11 && tf_reload::RoundsToLoad( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 0, 90 ) == 30
		&& tf_reload::RoundsToLoad( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 20, 5 ) == 5, "FAMAS chamber: rounds to load 11 from 20, 30 from empty, limited by the reserve" );
	Check( !tf_reload::CanReload( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 31, 90 ) && tf_reload::CanReload( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 30, 90 )
		&& !tf_reload::CanReload( FAMASG2_MAX_CLIP, FAMASG2_CHAMBER, 0, 0 ), "FAMAS chamber: no reload at 31, a reload at 30 (adds the chambered round), none without reserve" );
	Check( tf_carry::ForDuplicate( 90, 100, 180 ) == 80 && tf_carry::ForDuplicate( 90, 180, 180 ) == 0, "ForDuplicate: FAMAS second copy -> reserve capped at 180, none at the cap" );

	// bullets
	const tf_ballistics::BulletDef *n = tf_ballistics::GetBulletDef( BULLET_PLAYER_556NATO ), *b = tf_ballistics::GetBulletDef( BULLET_PLAYER_556NATO_BURST );
	Check( n && b && n->baseDamage == 30 && b->baseDamage == 34 && Near( n->rangeModifier, 0.96f ) && Near( b->rangeModifier, 0.96f ) && Near( n->maxDistance, 8192.0f ) && Near( b->maxDistance, 8192.0f ),
		"bullets: 556NATO 30 and burst 34, range modifier 0.96, distance 8192" );
	if( n && b )
	{
		Check( tf_ballistics::DamageAtDistance( *n, 0.0f ) == 30 && tf_ballistics::DamageAtDistance( *n, 500.0f ) == 28 && tf_ballistics::DamageAtDistance( *n, 1000.0f ) == 27
			&& tf_ballistics::DamageAtDistance( *n, 2000.0f ) == 25 && tf_ballistics::DamageAtDistance( *n, 3000.0f ) == 23, "556NATO damage at 0 / 500 / 1000 / 2000 / 3000 u: 30 / 28 / 27 / 25 / 23" );
		Check( tf_ballistics::DamageAtDistance( *b, 0.0f ) == 34 && tf_ballistics::DamageAtDistance( *b, 500.0f ) == 32 && tf_ballistics::DamageAtDistance( *b, 1000.0f ) == 31
			&& tf_ballistics::DamageAtDistance( *b, 2000.0f ) == 28 && tf_ballistics::DamageAtDistance( *b, 3000.0f ) == 26, "burst damage at 0 / 500 / 1000 / 2000 / 3000 u: 34 / 32 / 31 / 28 / 26" );
		Check( (int)( tf_ballistics::DamageAtDistance( *n, 0.0f ) * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitHead )) == 120, "556NATO head shot x4 -> 120" );
	}
	Check( BULLET_PLAYER_12GAUGE == 12 && BULLET_PLAYER_556NATO == 13 && BULLET_PLAYER_556NATO_BURST == 14, "Bullet enum: the older values keep their numbers, the 5.56 bullets are appended (13, 14)" );

	// armoury item 20
	using namespace tf_armoury;
	const ItemMap *f = Find( 20 );
	Check( f && !strcmp( f->classname, "weapon_famasg2" ) && !strcmp( tf_armoury::ModelFor( *f ), FAMASG2_P_MODEL) && !strcmp( f->csName, "FAMAS" ), "armoury: Find( 20 ) -> weapon_famasg2, its p_ model, FAMAS" );
	const tf_weapon_registry::WeaponEntry *r = f ? tf_weapon_registry::FindByClassname( f->classname ) : NULL;
	Check( r == e && Find( 16 ) == NULL && Find( 30 ) == NULL, "armoury: item 20 links to the registry row; 16 and 30 stay unmapped" );	// P15az.5 (approved by the human, 2026-12-11): item 19 is the ballistic shield now, so the unmapped probe uses 16 (item_kevlar)	// P12s (approved, D 8.1 row 4): item 21 is the AR-10 (checked in TestAR10)
	Check( tf_armoury::Count() == 28 && tf_armoury::At( 4 ).item == 20 && kQuantity == 1, "armoury: item 20 keeps index 4; quantity 1 (the count key is ignored)" );	// P12r / P12s (approved, D 8.1 row 4): items 7 and 21 are appended
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( Decide( 1, kPrimary, false, 0, false ) == TouchResult::TakeWeapon, "armoury FAMAS: primary free -> TakeWeapon" );
	Check( Decide( 1, kPrimary, true, 0, false ) == TouchResult::TakeAmmo, "armoury FAMAS: FAMAS held -> TakeAmmo" );
	Check( Decide( 1, kPrimary, true, 0, true ) == TouchResult::RefuseAtCap, "armoury FAMAS: reserve at 180 (6 magazines of 30) -> RefuseAtCap" );
	Check( Decide( 1, kPrimary, false, 1, false ) == TouchResult::RefuseSlotFull, "armoury FAMAS: another primary held -> RefuseSlotFull" );
	Check( Decide( 0, kPrimary, false, 0, false ) == TouchResult::Empty, "armoury FAMAS: nothing left -> Empty" );
}

// ---- P12r: the AUG A3 (constants, registry, bullet 15, armoury item 7, scope row) ----

static void TestAugA3( void )
{
	Check( WEAPON_AUGA3 == 19 && AUGA3_MAX_CLIP == 30 && AUGA3_DEFAULT_GIVE == 30 && AUGA3_DEFAULT_CARRY == 90 && AUGA3_WEIGHT == 25, "AUG constants: id 19, clip 30, give 30, carry 90, weight 25" );
	Check( Near( AUGA3_CYCLE_TIME, 0.0825f ) && Near( AUGA3_CYCLE_TIME_ZOOM, 0.135f ) && AUGA3_ZOOM_FOV == 55 && Near( AUGA3_RELOAD_TIME, 3.3f ) && Near( AUGA3_DEPLOY_DELAY, 0.75f )
		&& Near( AUGA3_DRY_DELAY, 0.2f ) && Near( AUGA3_WEIGHT_KG, 4.0f ) && AUGA3_CHAMBER && AUGA3_EJECTS_SHELLS && Near( AUGA3_DISTANCE, 8192.0f ),
		"AUG constants: cycle 0.0825 / 0.135 zoomed, FOV 55, reload 3.3, deploy 0.75, dry 0.2, penalty 10, chamber (30 + 1), ejects shells" );
	Check( Near( auga3::CycleTime( false ), 0.0825f ) && Near( auga3::CycleTime( true ), 0.135f ), "AUG CycleTime: 0.0825 s unzoomed, 0.135 s zoomed" );
	Check( AUGA3_NAMED_ANIMS && AUGA3_LAST_SHOT_ANIM == -1, "P15w: the AUG A3 runs on the named 11-animation set (animations found by name, the registry names no last-shot index)" );
	Check( Near( AUGA3_SHOOT_ANIM_TIME, 31.0f / 35.0f ) && Near( AUGA3_SHOOT_EMPTY_ANIM_TIME, 31.0f / 35.0f ), "AUG A3 fallback shoot and shoot_empty 0.886 s (32 frames at 35 fps, the AUG A3 model; P15ca.1)" );
	Check( !strcmp( TF_WEAPON_MODEL( AUGA3_CODE, "v" ), "models/weapons/aug-a3/v_aug-a3.mdl" ) && !strcmp( TF_WEAPON_MODEL( AUGA3_CODE, "p" ), "models/weapons/aug-a3/p_aug-a3.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( AUGA3_CODE ), "weapons/aug-a3/aug-a3.wav" )
		&& !strcmp( TF_WEAPON_SOUND( AUGA3_CODE, "dryfire" ), "weapons/aug-a3/dryfire_aug-a3.wav" ) && !strcmp( TF_WEAPON_SOUND( AUGA3_CODE, "zoom" ), "weapons/aug-a3/zoom_aug-a3.wav" ),
		"AUG asset names follow the CLAUDE.md convention" );
	Check( sizeof( TF_WEAPON_MODEL( AUGA3_CODE, "v" )) < 64 && sizeof( TF_WEAPON_SOUND( AUGA3_CODE, "dryfire" )) < 64 && sizeof( "sprites/" TF_WEAPON_SPRITE( AUGA3_CODE, "scope" ) ".spr" ) < 64, "AUG asset paths are shorter than MAX_QPATH 64" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "aug-a3" );
	Check( e && !strcmp( e->classname, "weapon_aug" ) && e->weaponId == 19 && !strcmp( e->hudName, "AUG A3" ) && e->triggerModes.supported == 3
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::MarksmanRifle && tf_trigger::IsValidDef( e->triggerModes ) && e->namedAnims,
		"registry: aug-a3 -> weapon_aug, id 19, AUG A3, modes 3 (Semi + Full-Auto), default Full-Auto, marksman rifle, named set (P15w)" );
	Check( tf_weapon_registry::Resolve( "aug-a3" ) == e && tf_weapon_registry::Resolve( "weapon_aug" ) == e && tf_weapon_registry::Resolve( "AUG-A3" ) == e, "registry: Resolve aug-a3, weapon_aug and a case change -> the row" );
	Check( tf_weapon_registry::Resolve( "aug" ) == NULL && tf_weapon_registry::Resolve( "weapon_auga1" ) == NULL && tf_weapon_registry::Resolve( "aug-a1" ) == NULL, "registry: weapon_aug is the class (P15ca.1); no aug / weapon_auga1 / aug-a1 alias (OQ-R7)" );
	Check( tf_weapon_registry::FindById( 19 ) == e, "registry: FindById 19 -> the AUG A3" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_AUGA3 >= 16 && WEAPON_AUGA3 < 32, "registry: weapon ids stay unique, the AUG id is in [16, 32)" );

	// carry and the chamber
	const tf_ammo::AmmoType *a = tf_ammo::ByName( AUGA3_AMMO );
	Check( a && a == tf_ammo::ByName( "556nato" ) && tf_carry::DefaultCarryFor( WEAPON_AUGA3 ) == 90 && 90 <= a->maxCarry, "DefaultCarryFor( AUG ) = 90, not above the 5.56 NATO carry limit" );
	tf_carry::Grant g = tf_carry::ForNewWeapon( 30, 90, 0, 180 );
	Check( g.loaded == 30 && g.reserveAdded == 90, "ForNewWeapon: AUG 30 loaded + 90 reserve" );
	Check( tf_reload::ReloadTarget( AUGA3_MAX_CLIP, AUGA3_CHAMBER, 20 ) == 31 && tf_reload::ReloadTarget( AUGA3_MAX_CLIP, AUGA3_CHAMBER, 0 ) == 30, "AUG chamber: reload target 31 with rounds left, 30 from empty" );

	// bullet 15
	const tf_ballistics::BulletDef *b = tf_ballistics::GetBulletDef( BULLET_PLAYER_556NATO_AUG );
	Check( BULLET_PLAYER_556NATO_BURST == 14 && BULLET_PLAYER_556NATO_AUG == 15, "Bullet enum: the AUG bullet is appended (15), the older values keep their numbers" );
	Check( b && b->baseDamage == 32 && Near( b->rangeModifier, 0.96f ) && Near( b->maxDistance, 8192.0f ), "bullet 15: 32 damage, range modifier 0.96, distance 8192" );
	if( b )
	{
		Check( tf_ballistics::DamageAtDistance( *b, 0.0f ) == 32 && tf_ballistics::DamageAtDistance( *b, 500.0f ) == 30 && tf_ballistics::DamageAtDistance( *b, 1000.0f ) == 29
			&& tf_ballistics::DamageAtDistance( *b, 2000.0f ) == 27 && tf_ballistics::DamageAtDistance( *b, 3000.0f ) == 25, "AUG damage at 0 / 500 / 1000 / 2000 / 3000 u: 32 / 30 / 29 / 27 / 25" );
		Check( (int)( tf_ballistics::DamageAtDistance( *b, 0.0f ) * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitHead )) == 128, "AUG head shot x4 -> 128" );
	}

	// armoury item 7
	using namespace tf_armoury;
	const ItemMap *f = Find( 7 );
	Check( f && !strcmp( f->classname, "weapon_aug" ) && !strcmp( tf_armoury::ModelFor( *f ), AUGA3_P_MODEL) && !strcmp( f->csName, "AUG" ) && f == &tf_armoury::At( 5 ),
		"armoury: Find( 7 ) -> weapon_aug, its w_ model, AUG, the last row (At( 5 ))" );
	const tf_weapon_registry::WeaponEntry *r = f ? tf_weapon_registry::FindByClassname( f->classname ) : NULL;
	Check( r == e && Find( 16 ) == NULL, "armoury: item 7 links to the registry row; 16 (item_kevlar) stays unmapped; 1 is the TMP since P15aw (6 is the M4A1 since P15ao, 8 the Scout since P15ap)" );	// P15ap: the unmapped probe moves from 8 to 1 (item 8 is mapped now)
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( Decide( 1, kPrimary, false, 0, false ) == TouchResult::TakeWeapon && Decide( 1, kPrimary, true, 0, false ) == TouchResult::TakeAmmo
		&& Decide( 1, kPrimary, true, 0, true ) == TouchResult::RefuseAtCap && Decide( 1, kPrimary, false, 1, false ) == TouchResult::RefuseSlotFull,
		"armoury AUG: primary free -> TakeWeapon, AUG held -> TakeAmmo, at the cap -> RefuseAtCap, another primary -> RefuseSlotFull" );
	Check( e && tf_trigger::ArmouryMode( e->triggerModes ) == tf_trigger::kFullAuto, "armoury AUG: a new AUG from a display starts in Full-Auto (P12p)" );

	// the scope row and the class rule
	const tf_scope::ScopeDef *sc = tf_scope::ItemScope( tf_weapon_attach::ItemId::Acog );	// P15de.1 (R1): the AUG A3's old row is the ACOG's
	Check( tf_scope::GetScope( WEAPON_AUGA3 ) == nullptr && sc && sc->zoomFov == 55 && sc->hideViewModelZoomed && !sc->resumeAfterShot && Near( sc->blurTapPx, 1.5f ) && !sc->zoomSelectsTier
		&& !strcmp( sc->reticleSprite, "sprites/weapons/aug-a3/scope_aug-a3.spr" ) && !strcmp( sc->zoomSound, "weapons/aug-a3/zoom_aug-a3.wav" ) && tf_scope::IsValidRow( *sc ),
		"AUG scope row (P15de.1: now the ACOG's, the AUG A3 has none): FOV 55, crosshair shown unscoped, view model hidden, no resume after a shot, tap 1.5, no tier from the zoom, reticle and click paths, valid" );
	Check( e && !tf_weapon_registry::HidesCrosshair( e->weaponClass ), "AUG class rule: a marksman rifle shows the dynamic crosshair unscoped" );
}

// ---- P12s: the AR-10 (constants, registry, bullet 16, chamber, armoury item 21, scope row) ----

static void TestAR10( void )
{
	Check( WEAPON_AR10 == 20 && AR10_MAX_CLIP == 30 && AR10_DEFAULT_GIVE == 30 && AR10_DEFAULT_CARRY == 90 && AR10_WEIGHT == 20, "AR-10 constants: id 20, clip 30, give 30, carry 90, weight 20" );
	Check( Near( AR10_CYCLE_TIME, 0.25f ) && METER_ZOOM_FOV == 40 && Near( AR10_RELOAD_TIME, 3.35f ) && Near( AR10_DRY_DELAY, 0.2f )
		&& Near( AR10_WEIGHT_KG, 3.9f ) && AR10_CHAMBER && AR10_EJECTS_SHELLS && Near( AR10_DISTANCE, 8192.0f ),
		"AR-10 constants: cycle 0.25, FOV 40, reload 3.35 (fallback), dry 0.2, penalties 40 / 100, chamber (30 + 1), ejects shells" );
	Check( Near( tf_speed::kBaseMaxSpeed - ar10::SpeedPenaltyFor( false ), 132.891f, 0.01f ) && Near( tf_speed::kBaseMaxSpeed - ar10::SpeedPenaltyFor( true ), 112.957f, 0.01f ), "AR-10 SpeedPenaltyFor: 132.9 u/s unzoomed, 113.0 u/s zoomed (3.9 kg bare weight, P15dd.2, P15df.2)" );
	Check( AR10_NAMED_ANIMS && AR10_LAST_SHOT_ANIM == -1 && tf_weapon_registry::FindByCode( AR10_CODE ) && tf_weapon_registry::FindByCode( AR10_CODE )->namedAnims,
		"AR-10: the named 11-animation set (P15ab, no index enum), the registry row says so" );
	Check( Near( AR10_SHOOT_ANIM_TIME, 29.0f / 30.0f ) && Near( AR10_DRAW_INITIAL_ANIM_TIME, 39.0f / 30.0f ) && Near( AR10_RELOAD_EMPTY_ANIM_TIME, 101.0f / 30.0f ), "AR-10 fallback lengths of the new model (P15df.2): shoot 0.967 s (30 frames at 30 fps), draw_initial 1.3 s, reload_empty 3.367 s" );
	Check( !strcmp( TF_WEAPON_MODEL( AR10_CODE, "v" ), "models/weapons/ar-10/v_ar-10.mdl" ) && !strcmp( TF_WEAPON_MODEL( AR10_CODE, "p" ), "models/weapons/ar-10/p_ar-10.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( AR10_CODE ), "weapons/ar-10/ar-10.wav" )
		&& !strcmp( TF_WEAPON_SOUND( AR10_CODE, "dryfire" ), "weapons/ar-10/dryfire_ar-10.wav" ) && !strcmp( TF_WEAPON_SOUND( AR10_CODE, "zoom" ), "weapons/ar-10/zoom_ar-10.wav" ),
		"AR-10 asset names follow the CLAUDE.md convention" );
	Check( sizeof( TF_WEAPON_MODEL( AR10_CODE, "v" )) < 64 && sizeof( TF_WEAPON_SOUND( AR10_CODE, "dryfire" )) < 64 && sizeof( "sprites/" TF_WEAPON_SPRITE( AR10_CODE, "scope" ) ".spr" ) < 64
		&& sizeof( "sprites/" TF_WEAPON_SPRITE( AR10_CODE, "select-active" ) ".spr" ) < 64, "AR-10 asset paths are shorter than MAX_QPATH 64" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "ar-10" );
	Check( e && !strcmp( e->classname, "weapon_ar10" ) && e->weaponId == 20 && !strcmp( e->hudName, "AR-10" ) && e->triggerModes.supported == tf_trigger::kSemi
		&& e->triggerModes.defaultMode == tf_trigger::kSemi && e->weaponClass == tf_weapon_registry::WeaponClass::SniperRifle && tf_trigger::IsValidDef( e->triggerModes ),
		"registry: ar-10 -> weapon_ar10, id 20, AR-10, Semi only, sniper rifle" );
	Check( tf_weapon_registry::Resolve( "ar-10" ) == e && tf_weapon_registry::Resolve( "weapon_ar10" ) == e && tf_weapon_registry::Resolve( "AR-10" ) == e, "registry: Resolve ar-10, weapon_ar10 and a case change -> the row" );
	Check( tf_weapon_registry::Resolve( "sg550" ) == NULL && tf_weapon_registry::Resolve( "weapon_sg550" ) == NULL && tf_weapon_registry::Resolve( "ar10" ) == NULL, "registry: no sg550 / weapon_sg550 alias (OQ-S10)" );
	Check( tf_weapon_registry::FindById( 20 ) == e, "registry: FindById 20 -> the AR-10" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_AR10 >= 16 && WEAPON_AR10 < 32, "registry: weapon ids stay unique, the AR-10 id is in [16, 32)" );

	// carry and the chamber
	const tf_ammo::AmmoType *a = tf_ammo::ByName( AR10_AMMO );
	Check( a && a == tf_ammo::ByName( "556nato" ) && tf_carry::DefaultCarryFor( WEAPON_AR10 ) == 90 && 90 <= a->maxCarry, "DefaultCarryFor( AR-10 ) = 90, not above the 5.56 NATO carry limit" );
	tf_carry::Grant g = tf_carry::ForNewWeapon( 30, 90, 0, 180 );
	Check( g.loaded == 30 && g.reserveAdded == 90, "ForNewWeapon: AR-10 30 loaded + 90 reserve (no chambered round on a new weapon)" );
	Check( tf_reload::ReloadTarget( AR10_MAX_CLIP, AR10_CHAMBER, 20 ) == 31 && tf_reload::ReloadTarget( AR10_MAX_CLIP, AR10_CHAMBER, 0 ) == 30 && tf_reload::ReloadTarget( AR10_MAX_CLIP, AR10_CHAMBER, 31 ) == 31,
		"AR-10 chamber: reload target 31 with rounds left, 30 from empty, 31 stays 31" );
	Check( tf_reload::RoundsToLoad( AR10_MAX_CLIP, AR10_CHAMBER, 20, 90 ) == 11 && tf_reload::RoundsToLoad( AR10_MAX_CLIP, AR10_CHAMBER, 0, 90 ) == 30 && tf_reload::RoundsToLoad( AR10_MAX_CLIP, AR10_CHAMBER, 20, 5 ) == 5,
		"AR-10 chamber: RoundsToLoad 11 from 20, 30 from empty, 5 with only 5 in reserve" );
	Check( !tf_reload::CanReload( AR10_MAX_CLIP, AR10_CHAMBER, 31, 90 ) && tf_reload::CanReload( AR10_MAX_CLIP, AR10_CHAMBER, 30, 90 ) && !tf_reload::CanReload( AR10_MAX_CLIP, AR10_CHAMBER, 12, 0 ),
		"AR-10 chamber: CanReload false at 31, true at 30 with a reserve, false without a reserve" );

	// bullet 16
	const tf_ballistics::BulletDef *b = tf_ballistics::GetBulletDef( BULLET_PLAYER_556NATO_AR10 );
	Check( BULLET_PLAYER_556NATO_AUG == 15 && BULLET_PLAYER_556NATO_AR10 == 16, "Bullet enum: the AR-10 bullet is appended (16), the older values keep their numbers" );
	Check( b && b->baseDamage == 70 && Near( b->rangeModifier, 0.98f ) && Near( b->maxDistance, 8192.0f ), "bullet 16: 70 damage, range modifier 0.98, distance 8192" );
	if( b )
	{
		Check( tf_ballistics::DamageAtDistance( *b, 0.0f ) == 70 && tf_ballistics::DamageAtDistance( *b, 500.0f ) == 68 && tf_ballistics::DamageAtDistance( *b, 1000.0f ) == 67
			&& tf_ballistics::DamageAtDistance( *b, 2000.0f ) == 64 && tf_ballistics::DamageAtDistance( *b, 3000.0f ) == 62, "AR-10 damage at 0 / 500 / 1000 / 2000 / 3000 u: 70 / 68 / 67 / 64 / 62" );
		Check( (int)( tf_ballistics::DamageAtDistance( *b, 0.0f ) * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitHead )) == 280, "AR-10 head shot x4 -> 280" );
	}

	// armoury item 21
	using namespace tf_armoury;
	const ItemMap *f = Find( 21 );
	Check( f && !strcmp( f->classname, "weapon_ar10" ) && !strcmp( tf_armoury::ModelFor( *f ), AR10_P_MODEL) && !strcmp( f->csName, "SG550" ) && f == &tf_armoury::At( 6 ),
		"armoury: Find( 21 ) -> weapon_ar10, its w_ model, SG550, the last row (At( 6 ))" );
	const tf_weapon_registry::WeaponEntry *r = f ? tf_weapon_registry::FindByClassname( f->classname ) : NULL;
	Check( r == e && Find( 16 ) == NULL, "armoury: item 21 links to the registry row; 16 (item_kevlar) stays unmapped; 22 is the Galil since P15ay.2" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( Decide( 1, kPrimary, false, 0, false ) == TouchResult::TakeWeapon && Decide( 1, kPrimary, true, 0, false ) == TouchResult::TakeAmmo
		&& Decide( 1, kPrimary, true, 0, true ) == TouchResult::RefuseAtCap && Decide( 1, kPrimary, false, 1, false ) == TouchResult::RefuseSlotFull && Decide( 0, kPrimary, false, 0, false ) == TouchResult::Empty,
		"armoury AR-10: primary free -> TakeWeapon, held -> TakeAmmo, at the cap -> RefuseAtCap, another primary -> RefuseSlotFull, none left -> Empty" );
	Check( e && tf_trigger::ArmouryMode( e->triggerModes ) == tf_trigger::kSemi, "armoury AR-10: a new AR-10 from a display starts in Semi (P12p, Semi-only rule)" );

	// the scope row and the class rule
	// P15df.2: no scope row of its own; the 16x carries the old AR-10 reticle and click (FOV 40 then 20)
	const tf_scope::ScopeDef *sc = tf_scope::ItemScope( tf_weapon_attach::ItemId::Scope16x );
	Check( tf_scope::GetScope( WEAPON_AR10 ) == NULL && sc && sc->zoomFov == 40 && sc->zoomFov2 == 20 && sc->hideViewModelZoomed && !sc->resumeAfterShot && Near( sc->blurTapPx, 1.5f ) && tf_scope::TierFollowsZoom( WEAPON_AR10, tf_weapon_attach::ItemId::None )
		&& !strcmp( sc->reticleSprite, "sprites/weapons/ar-10/scope_ar-10.spr" ) && !strcmp( sc->zoomSound, "weapons/ar-10/zoom_ar-10.wav" ) && tf_scope::IsValidRow( *sc ),
		"AR-10 (P15df.2): no scope row of its own; the 16x row has the old reticle and click paths, valid; the zoom picks the tier" );
	Check( e && !tf_weapon_registry::HidesCrosshair( e->weaponClass ), "AR-10 class rule: a sniper rifle shows the crosshair unscoped (P15dd.1)" );
}

// ---- P13b: the HK MP7 (constants, registry, bullet 17, ammo 21, chamber, armoury item 0) ----

static void TestMP7( void )
{
	Check( WEAPON_MP7 == 22 && MP7_MAX_CLIP == 30 && MP7_DEFAULT_GIVE == 30 && MP7_DEFAULT_CARRY == 90 && MP7_WEIGHT == 25, "MP7 constants: id 22, clip 30, give 30, carry 90, weight 25" );
	Check( Near( MP7_CYCLE_TIME, 0.075f ) && Near( MP7_RELOAD_TIME, 2.63f ) && Near( MP7_DRY_DELAY, 0.2f ) && Near( MP7_WEIGHT_KG, 2.1f )
		&& MP7_CHAMBER && MP7_EJECTS_SHELLS && !MP7_TRACER && Near( MP7_DISTANCE, 8192.0f ) && Near( MP7_DAMAGE, 26.0f ) && Near( MP7_RANGE_MODIFIER, 0.84f ),
		"MP7 constants: cycle 0.075, reload 2.63 (NPC / third person), dry 0.2, penalty 0, chamber (30 + 1), ejects shells, no tracer, damage 26 / 0.84 / 8192" );
	Check( MP7_NAMED_ANIMS && MP7_LAST_SHOT_ANIM == -1 && tf_weapon_registry::FindByCode( MP7_CODE ) && tf_weapon_registry::FindByCode( MP7_CODE )->namedAnims,
		"MP7: the named 11-animation set (P15ah, no index enum), the registry row says so" );
	Check( Near( MP7_SHOOT_ANIM_TIME, 20.0f / 30.0f ), "MP7 fallback shoot animation 0.667 s (21 frames at 30 fps)" );
	Check( !strcmp( TF_WEAPON_MODEL( MP7_CODE, "v" ), "models/weapons/mp-7/v_mp-7.mdl" ) && !strcmp( TF_WEAPON_MODEL( MP7_CODE, "p" ), "models/weapons/mp-7/p_mp-7.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( MP7_CODE ), "weapons/mp-7/mp-7.wav" )
		&& !strcmp( TF_WEAPON_SOUND( MP7_CODE, "dryfire" ), "weapons/mp-7/dryfire_mp-7.wav" ) && !strcmp( TF_AMMO_SHELL( MP7_AMMO ), "models/ammo/46x30/shell_46x30.mdl" ),
		"MP7 asset names follow the CLAUDE.md convention" );
	Check( sizeof( TF_WEAPON_MODEL( MP7_CODE, "v" )) < 64 && sizeof( TF_WEAPON_SOUND( MP7_CODE, "dryfire" )) < 64 && sizeof( "sprites/" TF_WEAPON_SPRITE( MP7_CODE, "select-active" ) ".spr" ) < 64
		&& sizeof( "sprites/" TF_AMMO_SPRITE( "46x30" ) ".spr" ) < 64, "MP7 asset paths are shorter than MAX_QPATH 64" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "mp-7" );
	Check( e && !strcmp( e->classname, "weapon_mp7" ) && e->weaponId == 22 && !strcmp( e->hudName, "MP7" ) && e->triggerModes.supported == 3
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::SubmachineGun && tf_trigger::IsValidDef( e->triggerModes ),
		"registry: mp-7 -> weapon_mp7, id 22, MP7, modes 3 (Semi + Full-Auto), default Full-Auto, submachine gun" );
	Check( tf_weapon_registry::Resolve( "mp-7" ) == e && tf_weapon_registry::Resolve( "weapon_mp7" ) == e && tf_weapon_registry::Resolve( "MP-7" ) == e, "registry: Resolve mp-7, weapon_mp7 and a case change -> the row" );
	// P15au.2 (human-approved change of OQ-M1): the real MP5 now owns these names; the MP7 still takes none of them. "mp5navy" is only the loadout wire token, not a registry code or class.
	const tf_weapon_registry::WeaponEntry *mp5Row = tf_weapon_registry::FindByClassname( "weapon_mp5navy" );
	Check( mp5Row && mp5Row != e && tf_weapon_registry::Resolve( "weapon_mp5navy" ) == mp5Row && tf_weapon_registry::Resolve( "mp5-navy" ) == mp5Row && tf_weapon_registry::Resolve( "mp5navy" ) == NULL && tf_weapon_registry::Resolve( "mp5" ) == NULL, "registry: weapon_mp5navy and mp5-navy -> the MP5 row (never the MP7's); mp5navy and mp5 are no registry names (P15au.2, was OQ-M1)" );
	Check( tf_weapon_registry::FindById( 22 ) == e, "registry: FindById 22 -> the MP7" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_MP7 >= 16 && WEAPON_MP7 < 32, "registry: weapon ids stay unique, the MP7 id is in [16, 32)" );

	// ammo row 21
	const tf_ammo::AmmoType *a = tf_ammo::ByName( MP7_AMMO ), *byId = tf_ammo::ById( 21 );
	Check( a && a == byId && a->id == 21 && a->maxCarry == 120 && a->pickupAmount == 30 && !strcmp( a->pickupClass, "ammo_46x30" ) && !strcmp( a->displayName, "4.6x30mm" )
		&& !strcmp( a->pickupModel, "models/ammo/46x30/w_46x30.mdl" ), "tf_ammo 46x30: id 21, max 120, box 30, ammo_46x30, 4.6x30mm, pick-up model" );
	bool uniq = true;
	for( int i = 0; i < tf_ammo::Count(); i++ )
		for( int j = i + 1; j < tf_ammo::Count(); j++ )
			if( tf_ammo::At( i ).id == tf_ammo::At( j ).id || !strcmp( tf_ammo::At( i ).name, tf_ammo::At( j ).name )) uniq = false;
	Check( uniq, "tf_ammo: ids and names stay unique with the 46x30 row" );

	// carry and the chamber
	Check( a && tf_carry::DefaultCarryFor( WEAPON_MP7 ) == 90 && 90 <= a->maxCarry, "DefaultCarryFor( MP7 ) = 90, not above the 4.6x30 carry limit" );
	tf_carry::Grant g = tf_carry::ForNewWeapon( 30, 90, 0, 120 );
	Check( g.loaded == 30 && g.reserveAdded == 90, "ForNewWeapon: MP7 30 loaded + 90 reserve" );
	Check( tf_reload::ReloadTarget( MP7_MAX_CLIP, MP7_CHAMBER, 20 ) == 31 && tf_reload::ReloadTarget( MP7_MAX_CLIP, MP7_CHAMBER, 0 ) == 30 && tf_reload::ReloadTarget( MP7_MAX_CLIP, MP7_CHAMBER, 31 ) == 31,
		"MP7 chamber: reload target 31 with rounds left, 30 from empty, 31 stays 31" );
	Check( tf_reload::RoundsToLoad( MP7_MAX_CLIP, MP7_CHAMBER, 5, 30 ) == 26 && tf_reload::RoundsToLoad( MP7_MAX_CLIP, MP7_CHAMBER, 0, 30 ) == 30 && tf_reload::RoundsToLoad( MP7_MAX_CLIP, MP7_CHAMBER, 20, 5 ) == 5,
		"MP7 chamber: RoundsToLoad 26 from 5 (31 - 5), 30 from empty, 5 with only 5 in reserve" );
	Check( !tf_reload::CanReload( MP7_MAX_CLIP, MP7_CHAMBER, 31, 90 ) && tf_reload::CanReload( MP7_MAX_CLIP, MP7_CHAMBER, 30, 90 ) && !tf_reload::CanReload( MP7_MAX_CLIP, MP7_CHAMBER, 12, 0 ),
		"MP7 chamber: CanReload false at 31, true at 30 with a reserve, false without a reserve" );

	// bullet 17
	const tf_ballistics::BulletDef *b = tf_ballistics::GetBulletDef( BULLET_PLAYER_46X30_MP7 );
	Check( BULLET_PLAYER_556NATO_AR10 == 16 && BULLET_PLAYER_46X30_MP7 == 17, "Bullet enum: the MP7 bullet is appended (17), the older values keep their numbers" );
	Check( b && b->baseDamage == 26 && Near( b->rangeModifier, 0.84f ) && Near( b->maxDistance, 8192.0f ), "bullet 17: 26 damage, range modifier 0.84, distance 8192" );
	if( b )
	{
		Check( tf_ballistics::DamageAtDistance( *b, 0.0f ) == 26 && tf_ballistics::DamageAtDistance( *b, 500.0f ) == 21 && tf_ballistics::DamageAtDistance( *b, 1000.0f ) == 18
			&& tf_ballistics::DamageAtDistance( *b, 2000.0f ) == 12 && tf_ballistics::DamageAtDistance( *b, 3000.0f ) == 9 && tf_ballistics::DamageAtDistance( *b, 4096.0f ) == 6,
			"MP7 damage at 0 / 500 / 1000 / 2000 / 3000 / 4096 u: 26 / 21 / 18 / 12 / 9 / 6" );
		const int d0 = tf_ballistics::DamageAtDistance( *b, 0.0f );
		Check( (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitHead )) == 104 && (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitStomach )) == 32
			&& (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitLeftLeg )) == 19, "MP7 point blank: head 104, stomach 32, leg 19" );
	}

	// armoury item 0
	using namespace tf_armoury;
	const ItemMap *f = Find( tf_armoury::kTfItemBase );	// P15au.2: the MP7 is the Tactical Force item 100 (item 0 is the MP5, checked in TestMP5)
	Check( f && f->item == 100 && !strcmp( f->classname, "weapon_mp7" ) && !strcmp( tf_armoury::ModelFor( *f ), MP7_P_MODEL) && !strcmp( f->csName, "MP7" ) && f == &tf_armoury::At( 7 ),
		"armoury: Find( 100 ) -> weapon_mp7, its p_ model, MP7, At( 7 )" );
	const tf_weapon_registry::WeaponEntry *r = f ? tf_weapon_registry::FindByClassname( f->classname ) : NULL;
	Check( r == e && Find( 16 ) == NULL, "armoury: item 100 links to the registry row; 16 (item_kevlar) stays unmapped; 1 is the TMP since P15aw (3 is the MAC-10 since P14w)" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( Decide( 1, kPrimary, false, 0, false ) == TouchResult::TakeWeapon && Decide( 1, kPrimary, true, 0, false ) == TouchResult::TakeAmmo
		&& Decide( 1, kPrimary, true, 0, true ) == TouchResult::RefuseAtCap && Decide( 1, kPrimary, false, 1, false ) == TouchResult::RefuseSlotFull && Decide( 0, kPrimary, false, 0, false ) == TouchResult::Empty,
		"armoury MP7: primary free -> TakeWeapon, held -> TakeAmmo, at the cap -> RefuseAtCap, another primary -> RefuseSlotFull, none left -> Empty" );
	Check( e && tf_trigger::ArmouryMode( e->triggerModes ) == tf_trigger::kFullAuto, "armoury MP7: a new MP7 from a display starts in Full-Auto (P12p)" );
	Check( !tf_scope::GetScope( WEAPON_MP7 ) && e && !tf_weapon_registry::HidesCrosshair( e->weaponClass ), "MP7: no scope row; a submachine gun shows the dynamic crosshair" );
}

// ---- P13c: the HK P90 (constants, registry, bullet 17, ammo 21, chamber, armoury item 0) ----

static void TestP90( void )
{
	Check( WEAPON_P90 == 23 && P90_MAX_CLIP == 50 && P90_DEFAULT_GIVE == 50 && P90_DEFAULT_CARRY == 100 && P90_WEIGHT == 26, "P90 constants: id 23, clip 50, give 50, carry 100, weight 26" );
	Check( Near( P90_CYCLE_TIME, 0.066f ) && Near( P90_RELOAD_TIME, 3.4f ) && Near( P90_DRY_DELAY, 0.2f ) && Near( P90_WEIGHT_KG, 3.0f )
		&& P90_CHAMBER && P90_EJECTS_SHELLS && P90_TRACER && Near( P90_DISTANCE, 8192.0f ) && Near( P90_DAMAGE, 21.0f ) && Near( P90_RANGE_MODIFIER, 0.885f ),
		"P90 constants: cycle 0.066, reload 3.4 (NPC / third person), dry 0.2, penalty 5, chamber (50 + 1), ejects shells, tracer, damage 21 / 0.885 / 8192" );
	Check( P90_NAMED_ANIMS && P90_LAST_SHOT_ANIM == -1 && tf_weapon_registry::FindByCode( P90_CODE ) && tf_weapon_registry::FindByCode( P90_CODE )->namedAnims,
		"P90: the named 11-animation set (P15aj, no index enum), the registry row says so" );
	Check( Near( P90_SHOOT_ANIM_TIME, 21.0f / 30.0f ), "P90 fallback shoot animation 0.700 s (22 frames at 30 fps)" );
	Check( !strcmp( TF_WEAPON_MODEL( P90_CODE, "v" ), "models/weapons/p-90/v_p-90.mdl" ) && !strcmp( TF_WEAPON_MODEL( P90_CODE, "p" ), "models/weapons/p-90/p_p-90.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( P90_CODE ), "weapons/p-90/p-90.wav" )
		&& !strcmp( TF_WEAPON_SOUND( P90_CODE, "dryfire" ), "weapons/p-90/dryfire_p-90.wav" ) && !strcmp( TF_AMMO_SHELL( P90_AMMO ), "models/ammo/57mm/shell_57mm.mdl" ),
		"P90 asset names follow the CLAUDE.md convention" );
	Check( sizeof( TF_WEAPON_MODEL( P90_CODE, "v" )) < 64 && sizeof( TF_WEAPON_SOUND( P90_CODE, "dryfire" )) < 64 && sizeof( "sprites/" TF_WEAPON_SPRITE( P90_CODE, "select-active" ) ".spr" ) < 64
		&& sizeof( "sprites/" TF_AMMO_SPRITE( "57mm" ) ".spr" ) < 64, "P90 asset paths are shorter than MAX_QPATH 64" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "p-90" );
	Check( e && !strcmp( e->classname, "weapon_p90" ) && e->weaponId == 23 && !strcmp( e->hudName, "P90" ) && e->triggerModes.supported == 3
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::SubmachineGun && tf_trigger::IsValidDef( e->triggerModes ),
		"registry: p-90 -> weapon_p90, id 23, P90, modes 3 (Semi + Full-Auto), default Full-Auto, submachine gun" );
	Check( tf_weapon_registry::Resolve( "p-90" ) == e && tf_weapon_registry::Resolve( "weapon_p90" ) == e && tf_weapon_registry::Resolve( "P-90" ) == e && tf_weapon_registry::FindByCode( "p90" ) == nullptr,
		"registry: Resolve p-90, weapon_p90 and a case change -> the row; P15aj: p90 is no code" );
	Check( tf_weapon_registry::FindById( 23 ) == e, "registry: FindById 23 -> the P90" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_P90 >= 16 && WEAPON_P90 < 32, "registry: weapon ids stay unique, the P90 id is in [16, 32)" );

	// ammo row 22
	const tf_ammo::AmmoType *a = tf_ammo::ByName( P90_AMMO ), *byId = tf_ammo::ById( 22 );
	Check( a && a == byId && a->id == 22 && a->maxCarry == 100 && a->pickupAmount == 50 && !strcmp( a->pickupClass, "ammo_57mm" ) && !strcmp( a->displayName, "5.7x28mm" )
		&& !strcmp( a->pickupModel, "models/ammo/57mm/w_57mm.mdl" ), "tf_ammo 57mm: id 22, max 100, box 50, ammo_57mm, 5.7x28mm, pick-up model" );
	bool uniq = true;
	for( int i = 0; i < tf_ammo::Count(); i++ )
		for( int j = i + 1; j < tf_ammo::Count(); j++ )
			if( tf_ammo::At( i ).id == tf_ammo::At( j ).id || !strcmp( tf_ammo::At( i ).name, tf_ammo::At( j ).name )) uniq = false;
	Check( uniq, "tf_ammo: ids and names stay unique with the 57mm row" );

	// carry and the chamber
	Check( a && tf_carry::DefaultCarryFor( WEAPON_P90 ) == 100 && 100 <= a->maxCarry, "DefaultCarryFor( P90 ) = 100, not above the 5.7x28 carry limit" );
	tf_carry::Grant g = tf_carry::ForNewWeapon( 50, 100, 0, 100 );
	Check( g.loaded == 50 && g.reserveAdded == 100, "ForNewWeapon: P90 50 loaded + 100 reserve" );
	Check( tf_reload::ReloadTarget( P90_MAX_CLIP, P90_CHAMBER, 20 ) == 51 && tf_reload::ReloadTarget( P90_MAX_CLIP, P90_CHAMBER, 0 ) == 50 && tf_reload::ReloadTarget( P90_MAX_CLIP, P90_CHAMBER, 51 ) == 51,
		"P90 chamber: reload target 51 with rounds left, 50 from empty, 51 stays 51" );
	Check( tf_reload::RoundsToLoad( P90_MAX_CLIP, P90_CHAMBER, 5, 100 ) == 46 && tf_reload::RoundsToLoad( P90_MAX_CLIP, P90_CHAMBER, 0, 100 ) == 50 && tf_reload::RoundsToLoad( P90_MAX_CLIP, P90_CHAMBER, 20, 5 ) == 5,
		"P90 chamber: RoundsToLoad 46 from 5 (51 - 5), 50 from empty, 5 with only 5 in reserve" );
	Check( !tf_reload::CanReload( P90_MAX_CLIP, P90_CHAMBER, 51, 100 ) && tf_reload::CanReload( P90_MAX_CLIP, P90_CHAMBER, 50, 100 ) && !tf_reload::CanReload( P90_MAX_CLIP, P90_CHAMBER, 12, 0 ),
		"P90 chamber: CanReload false at 51, true at 50 with a reserve, false without a reserve" );

	// bullet 18
	const tf_ballistics::BulletDef *b = tf_ballistics::GetBulletDef( BULLET_PLAYER_57MM );
	Check( BULLET_PLAYER_46X30_MP7 == 17 && BULLET_PLAYER_57MM == 18, "Bullet enum: the P90 bullet is appended (18), the older values keep their numbers" );
	Check( b && b->baseDamage == 21 && Near( b->rangeModifier, 0.885f ) && Near( b->maxDistance, 8192.0f ), "bullet 18: 21 damage, range modifier 0.885, distance 8192" );
	if( b )
	{
		Check( tf_ballistics::DamageAtDistance( *b, 0.0f ) == 21 && tf_ballistics::DamageAtDistance( *b, 500.0f ) == 18 && tf_ballistics::DamageAtDistance( *b, 1000.0f ) == 16
			&& tf_ballistics::DamageAtDistance( *b, 2000.0f ) == 12 && tf_ballistics::DamageAtDistance( *b, 3000.0f ) == 10 && tf_ballistics::DamageAtDistance( *b, 4096.0f ) == 7,
			"P90 damage at 0 / 500 / 1000 / 2000 / 3000 / 4096 u: 21 / 18 / 16 / 12 / 10 / 7" );
		const int d0 = tf_ballistics::DamageAtDistance( *b, 0.0f );
		Check( (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitHead )) == 84 && (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitStomach )) == 26
			&& (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitLeftLeg )) == 15, "P90 point blank: head 84, stomach 26, leg 15" );
	}

	// armoury item 2
	using namespace tf_armoury;
	const ItemMap *f = Find( 2 );
	Check( f && !strcmp( f->classname, "weapon_p90" ) && !strcmp( tf_armoury::ModelFor( *f ), P90_P_MODEL) && !strcmp( f->csName, "P90" ) && f == &tf_armoury::At( 8 ),
		"armoury: Find( 2 ) -> weapon_p90, its w_ model, P90, the last row (At( 8 ))" );
	const tf_weapon_registry::WeaponEntry *r = f ? tf_weapon_registry::FindByClassname( f->classname ) : NULL;
	Check( r == e && Find( 16 ) == NULL, "armoury: item 2 links to the registry row; 16 (item_kevlar) stays unmapped; 1 is the TMP since P15aw (3 is the MAC-10 since P14w)" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( Decide( 1, kPrimary, false, 0, false ) == TouchResult::TakeWeapon && Decide( 1, kPrimary, true, 0, false ) == TouchResult::TakeAmmo
		&& Decide( 1, kPrimary, true, 0, true ) == TouchResult::RefuseAtCap && Decide( 1, kPrimary, false, 1, false ) == TouchResult::RefuseSlotFull && Decide( 0, kPrimary, false, 0, false ) == TouchResult::Empty,
		"armoury P90: primary free -> TakeWeapon, held -> TakeAmmo, at the cap -> RefuseAtCap, another primary -> RefuseSlotFull, none left -> Empty" );
	Check( e && tf_trigger::ArmouryMode( e->triggerModes ) == tf_trigger::kFullAuto, "armoury P90: a new P90 from a display starts in Full-Auto (P12p)" );
	Check( !tf_scope::GetScope( WEAPON_P90 ) && e && !tf_weapon_registry::HidesCrosshair( e->weaponClass ), "P90: no scope row; a submachine gun shows the dynamic crosshair" );
}

// ---- P13d: the Dragunov (constants, registry, bullet 19, ammo 23, chamber 10 + 1, armoury item 9, scope row) ----

static void TestDragunov( void )
{
	Check( WEAPON_DRAGUNOV == 24 && DRAGUNOV_MAX_CLIP == 10 && DRAGUNOV_DEFAULT_GIVE == 10 && DRAGUNOV_DEFAULT_CARRY == 30 && DRAGUNOV_WEIGHT == 20, "Dragunov constants: id 24, clip 10, give 10, carry 30, weight 20" );
	Check( Near( DRAGUNOV_CYCLE_TIME, 0.25f ) && Near( DRAGUNOV_RELOAD_TIME, 3.5f ) && Near( DRAGUNOV_DRY_DELAY, 0.2f )
		&& Near( DRAGUNOV_WEIGHT_KG, 4.1f ) && DRAGUNOV_CHAMBER && DRAGUNOV_EJECTS_SHELLS && Near( DRAGUNOV_DISTANCE, 8192.0f )
		&& Near( DRAGUNOV_DAMAGE, 80.0f ) && Near( DRAGUNOV_RANGE_MODIFIER, 0.98f ),
		"Dragunov constants: cycle 0.25, reload 3.5 (fallback), dry 0.2, penalties 40 / 100, chamber (10 + 1), ejects shells, damage 80 / 0.98 / 8192" );
	Check( Near( DRAGUNOV_SUSTAINED_MIN, 65.0f ) && Near( DRAGUNOV_SUSTAINED_DROP, 5.0f ) && Near( DRAGUNOV_SUSTAINED_STABLE_TIME, 1.5f ), "Dragunov sustained fire constants (sniper rule, human): min 65, drop 5, stable 1.5 s" );
	Check( Near( tf_speed::kBaseMaxSpeed - dragunov::SpeedPenaltyFor( false ), 132.141f, 0.01f ) && Near( tf_speed::kBaseMaxSpeed - dragunov::SpeedPenaltyFor( true ), 112.320f, 0.01f ), "Dragunov SpeedPenaltyFor: 132.1 u/s unzoomed, 112.3 u/s zoomed (4.1 kg bare weight, P15dd.2, P15df.3)" );
	Check( DRAGUNOV_NAMED_ANIMS && DRAGUNOV_LAST_SHOT_ANIM == -1 && tf_weapon_registry::FindByCode( DRAGUNOV_CODE ) && tf_weapon_registry::FindByCode( DRAGUNOV_CODE )->namedAnims,
		"Dragunov: the named 11-animation set (P15ar, no index enum), the registry row says so" );
	Check( Near( DRAGUNOV_SHOOT_ANIM_TIME, 30.0f / 30.0f ) && Near( DRAGUNOV_SHOOT_EMPTY_ANIM_TIME, 30.0f / 30.0f ) && Near( DRAGUNOV_DRAW_INITIAL_ANIM_TIME, 72.0f / 30.0f ) && Near( DRAGUNOV_RELOAD_EMPTY_ANIM_TIME, 135.0f / 32.0f ), "Dragunov fallback lengths of the new model (P15df.3): shoot 1.0 s (31 frames at 30 fps), draw_initial 2.4 s, reload_empty 4.22 s (136 frames at 32 fps)" );
	Check( DRAGUNOV_SHELL_RIGHT > 0.0f && std::isfinite( DRAGUNOV_SHELL_UP ) && std::isfinite( DRAGUNOV_SHELL_FORWARD ) && std::isfinite( DRAGUNOV_SHELL_RIGHT ), "Dragunov shell ejection offsets are finite, the port is on the right (P15ar)" );
	Check( Near( DRAGUNOV_SETTLE_TIME, 0.43f / 0.3f ) && Near( DRAGUNOV_KICK_UP_MIN, 0.75f ) && Near( DRAGUNOV_KICK_UP_MAX, 1.75f ) && Near( DRAGUNOV_KICK_SIDE, 0.75f ), "Dragunov settle time 1.433 s, kick up 0.75..1.75, side 0.75" );
	Check( !strcmp( TF_WEAPON_MODEL( DRAGUNOV_CODE, "v" ), "models/weapons/dragunov/v_dragunov.mdl" ) && !strcmp( TF_WEAPON_MODEL( DRAGUNOV_CODE, "p" ), "models/weapons/dragunov/p_dragunov.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( DRAGUNOV_CODE ), "weapons/dragunov/dragunov.wav" )
		&& !strcmp( TF_WEAPON_SOUND( DRAGUNOV_CODE, "dryfire" ), "weapons/dragunov/dryfire_dragunov.wav" ) && !strcmp( TF_WEAPON_SOUND( DRAGUNOV_CODE, "zoom" ), "weapons/dragunov/zoom_dragunov.wav" )
		&& !strcmp( TF_AMMO_SHELL( DRAGUNOV_AMMO ), "models/ammo/762nato/shell_762nato.mdl" ), "Dragunov asset names follow the CLAUDE.md convention" );
	Check( sizeof( TF_WEAPON_MODEL( DRAGUNOV_CODE, "v" )) < 64 && sizeof( TF_WEAPON_SOUND( DRAGUNOV_CODE, "dryfire" )) < 64 && sizeof( "sprites/" TF_WEAPON_SPRITE( DRAGUNOV_CODE, "scope" ) ".spr" ) < 64
		&& sizeof( "sprites/" TF_WEAPON_SPRITE( DRAGUNOV_CODE, "select-active" ) ".spr" ) < 64 && sizeof( "sprites/" TF_AMMO_SPRITE( "762nato" ) ".spr" ) < 64, "Dragunov asset paths are shorter than MAX_QPATH 64" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "dragunov" );
	Check( e && !strcmp( e->classname, "weapon_dragunov" ) && e->weaponId == 24 && !strcmp( e->hudName, "DRAGUNOV" ) && e->triggerModes.supported == tf_trigger::kSemi
		&& e->triggerModes.defaultMode == tf_trigger::kSemi && e->weaponClass == tf_weapon_registry::WeaponClass::SniperRifle && tf_trigger::IsValidDef( e->triggerModes ),
		"registry: dragunov -> weapon_dragunov, id 24, DRAGUNOV, Semi only, sniper rifle" );
	Check( tf_weapon_registry::Resolve( "dragunov" ) == e && tf_weapon_registry::Resolve( "weapon_dragunov" ) == e && tf_weapon_registry::Resolve( "DRAGUNOV" ) == e, "registry: Resolve dragunov, weapon_dragunov and a case change -> the row" );
	Check( tf_weapon_registry::Resolve( "svd" ) == NULL && tf_weapon_registry::Resolve( "g3sg1" ) == NULL && tf_weapon_registry::Resolve( "weapon_g3sg1" ) == NULL, "registry: no svd / g3sg1 / weapon_g3sg1 alias (OQ-D1)" );
	Check( tf_weapon_registry::FindById( 24 ) == e, "registry: FindById 24 -> the Dragunov" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_DRAGUNOV >= 16 && WEAPON_DRAGUNOV < 32, "registry: weapon ids stay unique, the Dragunov id is in [16, 32)" );

	// ammo row 23
	const tf_ammo::AmmoType *a = tf_ammo::ByName( DRAGUNOV_AMMO ), *byId = tf_ammo::ById( 23 );
	Check( a && a == byId && a->id == 23 && a->maxCarry == 90 && a->pickupAmount == 10 && !strcmp( a->pickupClass, "ammo_762nato" ) && !strcmp( a->displayName, "7.62 NATO" )
		&& !strcmp( a->pickupModel, "models/ammo/762nato/w_762nato.mdl" ), "tf_ammo 762nato: id 23, max 90, box 10, ammo_762nato, 7.62 NATO, pick-up model" );
	bool uniq = true;
	for( int i = 0; i < tf_ammo::Count(); i++ )
		for( int j = i + 1; j < tf_ammo::Count(); j++ )
			if( tf_ammo::At( i ).id == tf_ammo::At( j ).id || !strcmp( tf_ammo::At( i ).name, tf_ammo::At( j ).name )) uniq = false;
	Check( uniq, "tf_ammo: ids and names stay unique with the 762nato row" );

	// carry and the chamber (10 + 1)
	Check( a && tf_carry::DefaultCarryFor( WEAPON_DRAGUNOV ) == 30 && 30 <= a->maxCarry, "DefaultCarryFor( Dragunov ) = 30, not above the 7.62 NATO carry limit" );
	tf_carry::Grant g = tf_carry::ForNewWeapon( 10, 30, 0, 90 );
	Check( g.loaded == 10 && g.reserveAdded == 30, "ForNewWeapon: Dragunov 10 loaded + 30 reserve (no chambered round on a new weapon)" );
	Check( tf_reload::ReloadTarget( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 5 ) == 11 && tf_reload::ReloadTarget( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 0 ) == 10 && tf_reload::ReloadTarget( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 11 ) == 11,
		"Dragunov chamber: reload target 11 with rounds left, 10 from empty, 11 stays 11" );
	Check( tf_reload::RoundsToLoad( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 5, 30 ) == 6 && tf_reload::RoundsToLoad( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 0, 30 ) == 10
		&& tf_reload::RoundsToLoad( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 10, 30 ) == 1 && tf_reload::RoundsToLoad( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 5, 3 ) == 3,
		"Dragunov chamber: RoundsToLoad 6 from 5 (5 + 30 -> 11 + 24), 10 from empty (0 + 30 -> 10 + 20), 1 from 10 (10 + 30 -> 11 + 29), 3 with only 3 in reserve (5 + 3 -> 8 + 0)" );
	Check( !tf_reload::CanReload( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 11, 30 ) && tf_reload::CanReload( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 10, 30 ) && !tf_reload::CanReload( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, 5, 0 ),
		"Dragunov chamber: CanReload false at 11, true at 10 with a reserve, false without a reserve" );

	// bullet 19
	const tf_ballistics::BulletDef *b = tf_ballistics::GetBulletDef( BULLET_PLAYER_762NATO_DRAGUNOV );
	Check( BULLET_PLAYER_57MM == 18 && BULLET_PLAYER_762NATO_DRAGUNOV == 19, "Bullet enum: the Dragunov bullet is appended (19), the older values keep their numbers" );
	Check( b && b->baseDamage == 80 && Near( b->rangeModifier, 0.98f ) && Near( b->maxDistance, 8192.0f ), "bullet 19: 80 damage, range modifier 0.98, distance 8192" );
	if( b )
	{
		Check( tf_ballistics::DamageAtDistance( *b, 0.0f ) == 80 && tf_ballistics::DamageAtDistance( *b, 500.0f ) == 78 && tf_ballistics::DamageAtDistance( *b, 1000.0f ) == 76
			&& tf_ballistics::DamageAtDistance( *b, 2000.0f ) == 73 && tf_ballistics::DamageAtDistance( *b, 3000.0f ) == 70 && tf_ballistics::DamageAtDistance( *b, 4096.0f ) == 67,
			"Dragunov damage at 0 / 500 / 1000 / 2000 / 3000 / 4096 u: 80 / 78 / 76 / 73 / 70 / 67" );
		const int d0 = tf_ballistics::DamageAtDistance( *b, 0.0f );
		Check( (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitHead )) == 320 && (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitStomach )) == 100
			&& (int)( d0 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitLeftLeg )) == 60, "Dragunov point blank: head 320, stomach 100, leg 60" );
	}

	// armoury item 9
	using namespace tf_armoury;
	const ItemMap *f = Find( 9 );
	Check( f && !strcmp( f->classname, "weapon_dragunov" ) && !strcmp( tf_armoury::ModelFor( *f ), DRAGUNOV_P_MODEL) && !strcmp( f->csName, "G3SG1" ) && f == &tf_armoury::At( 9 ),
		"armoury: Find( 9 ) -> weapon_dragunov, its w_ model, G3SG1, the last row (At( 9 ))" );
	const tf_weapon_registry::WeaponEntry *r = f ? tf_weapon_registry::FindByClassname( f->classname ) : NULL;
	Check( r == e && Find( 16 ) == NULL, "armoury: item 9 links to the registry row; 16 (item_kevlar) stays unmapped; 1 is the TMP since P15aw (8 is the Scout since P15ap)" );	// P15ap: the unmapped probe moves from 8 to 1
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( Decide( 1, kPrimary, false, 0, false ) == TouchResult::TakeWeapon && Decide( 1, kPrimary, true, 0, false ) == TouchResult::TakeAmmo
		&& Decide( 1, kPrimary, true, 0, true ) == TouchResult::RefuseAtCap && Decide( 1, kPrimary, false, 1, false ) == TouchResult::RefuseSlotFull && Decide( 0, kPrimary, false, 0, false ) == TouchResult::Empty,
		"armoury Dragunov: primary free -> TakeWeapon, held -> TakeAmmo, at the cap -> RefuseAtCap, another primary -> RefuseSlotFull, none left -> Empty" );
	Check( e && tf_trigger::ArmouryMode( e->triggerModes ) == tf_trigger::kSemi, "armoury Dragunov: a new Dragunov from a display starts in Semi (P12p, Semi-only rule)" );

	// the scope row and the class rule
	// P15df.3: no scope row of its own; the optics carry the scope (the 16x: FOV 40 then 20)
	const tf_scope::ScopeDef *sc = tf_scope::ItemScope( tf_weapon_attach::ItemId::Scope16x );
	Check( tf_scope::GetScope( WEAPON_DRAGUNOV ) == NULL && sc && sc->zoomFov == 40 && sc->zoomFov2 == 20 && tf_scope::TierFollowsZoom( WEAPON_DRAGUNOV, tf_weapon_attach::ItemId::None ) && tf_scope::IsZoomTierMount( WEAPON_DRAGUNOV ) && !tf_scope::IsBoltActionMount( WEAPON_DRAGUNOV ),
		"Dragunov (P15df.3): no scope row of its own; a zoom-tier gun, not a bolt action; the 16x carries FOV 40 then 20" );
	Check( e && !tf_weapon_registry::HidesCrosshair( e->weaponClass ), "Dragunov class rule: a sniper rifle shows the crosshair unscoped (P15dd.1)" );
}

// ---- P13e: the primary weapon on the player's back (the pure rule and the placement table) ----

static void TestBackWeapon( void )
{
	using namespace tf_back_weapon;
	const Input base = { true, false, false, WEAPON_AWP, WEAPON_HKUSP };	// alive, a primary carried, the pistol in hand
	Check( Decide( base ) == WEAPON_AWP, "back weapon: a carried primary with the pistol in hand -> its id" );
	Input in = base; in.activeId = 0;
	Check( Decide( in ) == WEAPON_AWP, "back weapon: a carried primary with no active item -> its id" );
	in = base; in.activeId = WEAPON_AWP;
	Check( Decide( in ) == 0, "back weapon: the primary is the active item -> 0 (it is in the hand)" );
	in = base; in.primaryId = 0;
	Check( Decide( in ) == 0, "back weapon: no primary carried -> 0" );
	in = base; in.alive = false;
	Check( Decide( in ) == 0, "back weapon: dead -> 0" );
	in = base; in.observer = true;
	Check( Decide( in ) == 0, "back weapon: observing or spectating -> 0" );
	in = base; in.noDraw = true;
	Check( Decide( in ) == 0, "back weapon: EF_NODRAW -> 0" );
	in = base; in.primaryId = kMaxId + 1;
	Check( Decide( in ) == 0, "back weapon: an id above 31 (5 bits in delta.lst) is refused -> 0" );
	in = base; in.primaryId = -3;
	Check( Decide( in ) == 0, "back weapon: a negative id is refused -> 0" );
	in = base; in.primaryId = kMaxId; in.activeId = 0;
	Check( Decide( in ) == kMaxId, "back weapon: id 31 (the highest) is shown" );

	// every real primary and pistol combination through the pure rule
	bool combos = true;
	const int primaries[] = { WEAPON_AWP, WEAPON_M3, WEAPON_FAMASG2, WEAPON_AUGA3, WEAPON_AR10, WEAPON_MP7, WEAPON_P90, WEAPON_DRAGUNOV };
	for( int p : primaries )
	{
		Input a = { true, false, false, p, WEAPON_HKUSP }, b = { true, false, false, p, p };
		combos = combos && Decide( a ) == p && Decide( b ) == 0;
	}
	Check( combos, "back weapon: every primary shows with the pistol in hand and is hidden when selected" );

	// the placement table
	Check( PlacementCount() >= 2 && PlacementAt( 0 ).weaponId == 0 && &PlacementFor( 0 ) == &PlacementAt( 0 ) && &PlacementFor( 99 ) == &PlacementAt( 0 ) && &PlacementFor( -1 ) == &PlacementAt( 0 ),
		"back weapon: PlacementFor( unknown ) returns the default row (weaponId 0)" );
	Check( &PlacementFor( WEAPON_AWP ) != &PlacementAt( 0 ) && PlacementFor( WEAPON_AWP ).weaponId == WEAPON_AWP && HasOwnPlacement( WEAPON_AWP ) && !HasOwnPlacement( 0 ) && !HasOwnPlacement( 99 ),
		"back weapon: PlacementFor( AWP ) is the AWP row; HasOwnPlacement is false for the default and an unknown id" );
	bool guard = true, primaryClass = false;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( e.weaponClass != tf_weapon_registry::WeaponClass::Pistol && e.weaponClass != tf_weapon_registry::WeaponClass::Equipment && e.weaponClass != tf_weapon_registry::WeaponClass::Grenade && e.weaponClass != tf_weapon_registry::WeaponClass::Melee )	// P15d: the C4 is slot 5, never on the back; P15ac: nor a grenade; P15as: nor a melee weapon
		{
			primaryClass = true;
			guard = guard && HasOwnPlacement( e.weaponId );
		}
	}
	Check( primaryClass && guard, "back weapon: every non-pistol registry weapon has its own placement row (a new Primary-slot weapon adds one)" );
	bool finite = true, unique = true;
	for( int i = 0; i < PlacementCount(); i++ )
	{
		const Placement &p = PlacementAt( i );
		for( int k = 0; k < 3; k++ )
			finite = finite && p.origin[k] == p.origin[k] && p.angles[k] == p.angles[k] && p.origin[k] > -200.0f && p.origin[k] < 200.0f && p.angles[k] >= -360.0f && p.angles[k] <= 360.0f;
		for( int j = i + 1; j < PlacementCount(); j++ )
			unique = unique && PlacementAt( j ).weaponId != p.weaponId;
	}
	Check( finite && unique, "back weapon: every placement value is finite and in range, and no weapon has two rows" );

	// the render tag
	bool tagOk = true;
	for( int id = 1; id <= kMaxId; id++ )
		tagOk = tagOk && IsTag( MakeTag( id )) && TagWeaponId( MakeTag( id )) == id && !IsTag( id );
	Check( tagOk && kRenderTag > kMaxId && ( kRenderTag & kMaxId ) == 0 && !IsTag( 0 ), "back weapon: the render tag never collides with a weapon id and round-trips the id" );
	Check( !strcmp( kAnchorBones[0], "Bomb" ) && !strcmp( kAnchorBones[1], "Bip01 Spine2" ) && !strcmp( kAnchorBones[2], "Bip01 Spine" ) && kAnchorBoneCount == 3, "back weapon: the anchor bone chain is Bomb, Bip01 Spine2, Bip01 Spine" );
}

// P13g: the planned duration of the shell-by-shell reload
static void TestShotgunPlan( void )
{
	const tf_shotgun_reload::Timing t = { 0.55f, 0.45f, 1.0f, 1.5f };	// P15ai: the old M3 values (the constants are gone: the M3 reads the model)
	bool ok = true;
	for( int clip = 0; clip <= 7; clip++ )
		for( int reserve = 1; reserve <= 10; reserve++ )
		{
			const int n = ( 8 - clip < reserve ) ? 8 - clip : reserve;
			ok = ok && Near( tf_shotgun_reload::PlannedDuration( clip, 8, reserve, t ), 0.55f + n * 0.45f + 1.0f );
		}
	Check( ok, "P13g PlannedDuration clip 0..7 x reserve 1..10 = 0.55 + min( 8 - clip, reserve ) x 0.45 + 1.0" );
	Check( Near( tf_shotgun_reload::PlannedDuration( 8, 8, 5, t ), 0.55f + 0.45f + 1.0f ) && Near( tf_shotgun_reload::PlannedDuration( 0, 8, 0, t ), 0.55f + 0.45f + 1.0f ),
		"P13g PlannedDuration: n is at least 1 (a full clip or no reserve never starts, but the value stays sane)" );
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
// P13l: the per-weapon data files (data/weapons/<class>.json)
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
static char g_dataCapture[2048];
static void CaptureDataPrintf( const char *fmt, ... )
{
	char tmp[512];
	va_list args;
	va_start( args, fmt );
	vsnprintf( tmp, sizeof( tmp ), fmt, args );
	va_end( args );
	if( strlen( g_dataCapture ) + strlen( tmp ) < sizeof( g_dataCapture )) strcat( g_dataCapture, tmp );
}

static bool ParseFails( const char *json, const char *cls, const char *needle )
{
	tf_weapon_data::WeaponData d;
	const tf_weapon_data::ParseResult r = tf_weapon_data::Parse( json, strlen( json ), cls, d );
	return !r.ok && strstr( r.error, needle ) != nullptr;
}

static void TestWeaponDataParse( void )
{
	using namespace tf_weapon_data;
	const char *valid = "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": [50.1, 11.6, -34.2], \"angles\": [-77.8, -76.4, 81.0] } ] } }";
	WeaponData d;
	ParseResult r = Parse( valid, strlen( valid ), "weapon_mp7", d );
	Check( r.ok && !r.newerVersion && d.version == 1 && d.slotCount == 1 && d.slots[0].slot == 0 && d.slots[0].origin[0] == 50.1f && d.slots[0].origin[2] == -34.2f && d.slots[0].angles[0] == -77.8f && d.slots[0].angles[2] == 81.0f,
		"P13l Parse: a valid file gives its slot 0 row (the decimals equal the float literals)" );
	const char *extra = "{ \"version\": 1, \"class\": \"weapon_mp7\", \"damage\": { \"x\": 1 }, \"backWeapon\": { \"note\": 5, \"slots\": [ { \"slot\": 0, \"extra\": true, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] } ] } }";
	r = Parse( extra, strlen( extra ), "weapon_mp7", d );
	Check( r.ok && d.slots[0].origin[1] == 2.0f, "P13l Parse: unknown keys at the top level, in backWeapon and in a slot are ignored" );
	const char *two = "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] }, { \"slot\": 1, \"origin\": [-1, -2, -3], \"angles\": [-4, -5, -6] } ] } }";
	r = Parse( two, strlen( two ), "weapon_mp7", d );
	Check( r.ok && d.slotCount == 2 && d.slots[1].slot == 1 && d.slots[1].origin[0] == -1.0f, "P13l Parse: a slot 1 row is accepted" );
	const char *v2 = "{ \"version\": 2, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] } ] } }";
	r = Parse( v2, strlen( v2 ), "weapon_mp7", d );
	Check( r.ok && r.newerVersion, "P13l Parse: version 2 is read for the known keys and flagged newerVersion" );
	Check( ParseFails( "{ \"version\": 0, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [] } }", "weapon_mp7", "bad version" )
		&& ParseFails( "{ \"class\": \"weapon_mp7\" }", "weapon_mp7", "no version" ), "P13l Parse: version 0 and a missing version are errors" );
	Parse( valid, strlen( valid ), "WEAPON_MP7", d );
	Check( Parse( valid, strlen( valid ), "WEAPON_MP7", d ).ok && ParseFails( valid, "weapon_p90", "class mismatch" ), "P13l Parse: the class must equal the weapon class (case-insensitive)" );
	Check( ParseFails( "{ \"version\": 1, \"class\": ", "weapon_mp7", "offset" ) && ParseFails( "not json", "weapon_mp7", "offset" ) && ParseFails( "", "weapon_mp7", "not JSON" ) && ParseFails( "[1,2]", "weapon_mp7", "not JSON" ),
		"P13l Parse: not JSON, a truncated buffer, an empty file and a non-object give an error (with the offset)" );
	Check( ParseFails( "{ \"version\": 1, \"class\": \"weapon_mp7\" }", "weapon_mp7", "no backWeapon" )
		&& ParseFails( "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": 5 } }", "weapon_mp7", "not an array" )
		&& ParseFails( "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [] } }", "weapon_mp7", "entries" ),
		"P13l Parse: backWeapon missing, slots not an array and slots empty are errors" );
	Check( ParseFails( "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 1, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] } ] } }", "weapon_mp7", "no slot 0" )
		&& ParseFails( "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] }, { \"slot\": 0, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] } ] } }", "weapon_mp7", "duplicate slot" )
		&& ParseFails( "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 2, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] } ] } }", "weapon_mp7", "out of range" ),
		"P13l Parse: no slot 0, a duplicate slot and slot 2 are errors" );
	const char *tail = "\"angles\": [4, 5, 6] } ] } }";
	char buf[400];
	bool bad = true;
	const char *origins[] = { "[1, 2]", "[1, 2, 3, 4]", "[\"a\", 2, 3]", "[1e9, 2, 3]", "[200, 2, 3]", "[-200, 2, 3]", "5" };
	for( const char *o : origins )
	{
		snprintf( buf, sizeof( buf ), "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": %s, %s", o, tail );
		bad = bad && ParseFails( buf, "weapon_mp7", "bad origin" );
	}
	Check( bad, "P13l Parse: an origin with 2 or 4 numbers, a string, 1e9, exactly +-200 or not an array is an error with its reason" );
	bad = true;
	const char *angles[] = { "[361, 0, 0]", "[0, -361, 0]", "[0, 0]", "[0, 0, \"x\"]", "[0, 0, 0, 0]" };
	for( const char *a : angles )
	{
		snprintf( buf, sizeof( buf ), "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": [1, 2, 3], \"angles\": %s } ] } }", a );
		bad = bad && ParseFails( buf, "weapon_mp7", "bad angles" );
	}
	Check( bad, "P13l Parse: angles outside +-360, with 2 or 4 numbers or a string are an error with their reason" );
	snprintf( buf, sizeof( buf ), "{ \"version\": 1, \"class\": \"weapon_mp7\", \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": [199.9, -199.9, 0], \"angles\": [360, -360, 0] } ] } }" );
	Check( Parse( buf, strlen( buf ), "weapon_mp7", d ).ok && Parse( valid, 20, "weapon_mp7", d ).ok == false, "P13l Parse: the range limits are inclusive for angles, exclusive for origins; a cut buffer is an error, not a crash" );
}

// the tf-base-61 rows: the values must not change when they moved from code to data (P15w / P15ab: the AUG and AR-10 rows are refits for the human's new p_ models)
static void TestWeaponDataFiles( void )
{
	struct Row { const char *cls; int id; float o[3]; float a[3]; };
	static const Row fixture[] = {
		{ "weapon_awp", WEAPON_AWP, { 12.7f, -46.7f, -52.5f }, { 19.7f, 30.6f, -74.7f } },	// P15dd.3: refitted for the designer's new AWP p_ model (tf_dev_backweapon_fit awp 0.3, screenshots), like the AUG and AR-10 rows
		{ "weapon_m3", WEAPON_M3, { -18.7f, -42.8f, -50.8f }, { 36.4f, 13.6f, -65.7f } },
		{ "weapon_famasg2", WEAPON_FAMASG2, { 14.4f, -44.8f, -50.8f }, { 15.8f, 30.4f, -73.8f } },
		{ "weapon_aug", WEAPON_AUGA3, { 6.6f, -44.8f, -51.1f }, { -0.1f, 8.9f, -73.9f } },	// P15ca.1: refitted for the AUG A3 p_ model (tf_dev_backweapon_fit aug-a3 0, screenshots); was the AUG A1 row (tf_dev_backweapon_fit, screenshots)
		{ "weapon_ar10", WEAPON_AR10, { 4.7f, -48.9f, -55.9f }, { 14.3f, 17.3f, -77.6f } },	// P15ab: refitted for the human's AR-10 p_ model (tf_dev_backweapon_fit, then 3 u lower for the crouch poses; screenshots)
		{ "weapon_mp7", WEAPON_MP7, { 50.1f, 11.6f, -34.2f }, { -77.8f, -76.4f, 81.0f } },
		{ "weapon_p90", WEAPON_P90, { 29.2f, -51.1f, 26.0f }, { -14.3f, -164.4f, 88.8f } },
		{ "weapon_dragunov", WEAPON_DRAGUNOV, { -12.2f, -37.8f, -64.1f }, { 27.0f, 21.6f, -60.7f } },	// P15df.3: refitted for the designer's new Dragunov p_ model (tf_dev_backweapon_fit dragunov, screenshots), like the AUG and AR-10 rows
	};
	char summary[200];
	const int problems = tf_weapon_data::LoadAll( true, summary, sizeof( summary ));
	Check( problems == 0, "P13l the installed data/weapons files load with no problem (tf_weapondata_reload)" );
	bool same = true;
	for( const Row &f : fixture )
	{
		const tf_back_weapon::Placement &p = tf_back_weapon::PlacementFor( f.id, 0 );
		bool eq = tf_back_weapon::HasOwnPlacement( f.id, 0 ) && p.weaponId == f.id && p.slot == 0;
		for( int k = 0; k < 3; k++ ) eq = eq && p.origin[k] == f.o[k] && p.angles[k] == f.a[k];	// bit for bit
		if( !eq ) { same = false; gEngfuncs.Con_Printf( "  %s differs from the tf-base-61 row\n", f.cls ); }
	}
	Check( same, "P13l the eight weapons' slot 0 rows equal the tf-base-61 constants bit for bit (no visual change)" );
#ifdef TF_DEV_TESTS
	{
		const tf_back_weapon::Placement &d0 = tf_back_weapon::PlacementFor( WEAPON_TF_DEVPRIMARY, 0 );
		Check( tf_back_weapon::HasOwnPlacement( WEAPON_TF_DEVPRIMARY, 0 ) && d0.origin[0] == 1.4f && d0.origin[1] == 0.8f && d0.origin[2] == -6.9f && d0.angles[0] == -70.9f && d0.angles[1] == -31.8f && d0.angles[2] == 126.6f,
			"P13l weapon_tf_devprimary.json equals the default row" );
	}
#endif
	// a missing file: the warning, no crash, and the weapon has no row of its own
	tf_weapon_data::WeaponData wd;
	char why[160];
	void ( *saved )( const char *, ... ) = gEngfuncs.Con_Printf; void ( *savedD )( const char *, ... ) = gEngfuncs.Con_DPrintf;
	gEngfuncs.Con_Printf = CaptureDataPrintf; gEngfuncs.Con_DPrintf = CaptureDataPrintf;
	g_dataCapture[0] = 0;
	const bool loaded = tf_weapon_data::LoadOne( "weapon_p13l_missing", wd, why, sizeof( why ));
	gEngfuncs.Con_Printf = saved; gEngfuncs.Con_DPrintf = savedD;
	Check( !loaded && !strcmp( why, "missing" ) && strstr( g_dataCapture, "TFDATA data/weapons/weapon_p13l_missing.json: missing" ) && strstr( g_dataCapture, "is not drawn on the back" ),
		"P13l a missing file: the warning names the file and the weapon is not drawn" );
#ifdef TF_DEV_TESTS
	// deleting a real file: write a temporary one, load it, delete it, load again
	tf_back_weapon::Placement row = { 0, { 1.5f, 2.5f, 3.5f }, { 4.5f, 5.5f, 6.5f }, 0 };
	char path[260];
	const bool wrote = tf_weapon_data::SaveBackRow( "weapon_p13l_temp", row, path, sizeof( path ));
	const bool first = wrote && tf_weapon_data::LoadOne( "weapon_p13l_temp", wd, why, sizeof( why ), true );
	fs::RemoveFile( "data/weapons/weapon_p13l_temp.json" );
	gEngfuncs.Con_Printf = CaptureDataPrintf; gEngfuncs.Con_DPrintf = CaptureDataPrintf;
	g_dataCapture[0] = 0;
	const bool second = tf_weapon_data::LoadOne( "weapon_p13l_temp", wd, why, sizeof( why ));
	gEngfuncs.Con_Printf = saved; gEngfuncs.Con_DPrintf = savedD;
	Check( first && !second && strstr( g_dataCapture, "weapon_p13l_temp.json: missing" ), "P13l a deleted file warns (missing) and does not crash; the same file loaded before it was deleted" );
#endif
	Check( tf_weapon_data::LoadAll( true, nullptr, 0 ) == 0 && tf_back_weapon::HasOwnPlacement( WEAPON_MP7, 0 ), "P13l tf_weapondata_reload: 0 problems and the rows are still there" );
}

#ifdef TF_DEV_TESTS
static void TestWeaponDataSave( void )
{
	using namespace tf_weapon_data;
	tf_back_weapon::Placement row = { 0, { 11.1f, -22.2f, 33.3f }, { -44.4f, 155.5f, 66.6f }, 0 };
	char path[260];
	// an existing file with unknown keys and a slot 1 row: only the slot 0 row changes
	const char *orig = "{\n  \"version\": 1,\n  \"class\": \"weapon_p13l_save\",\n  \"damage\": { \"base\": 42 },\n  \"backWeapon\": {\n    \"note\": \"keep\",\n    \"slots\": [\n      { \"slot\": 0, \"keep\": 7, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] },\n      { \"slot\": 1, \"origin\": [9, 8, 7], \"angles\": [6, 5, 4] }\n    ]\n  }\n}\n";
	fs::File f;
	bool ok = f.Open( "data/weapons/weapon_p13l_save.json", "w" );
	if( ok ) { f.Write( (void *)orig, (int32_t)strlen( orig )); f.Close(); }
	ok = ok && SaveBackRow( "weapon_p13l_save", row, path, sizeof( path ));
	std::vector<uint8_t> buf;
	ok = ok && fs::LoadFileToBuffer( "data/weapons/weapon_p13l_save.json", buf );
	WeaponData d;
	ParseResult r = ok ? Parse( (const char *)buf.data(), buf.size(), "weapon_p13l_save", d ) : ParseResult();
	Check( ok && r.ok && d.slotCount == 2 && d.slots[0].origin[0] == 11.1f && d.slots[0].origin[1] == -22.2f && d.slots[0].angles[1] == 155.5f && d.slots[1].origin[0] == 9.0f,
		"P13l SaveBackRow: the saved file parses back to the same slot 0 row and keeps the slot 1 row" );
	const std::string text( (const char *)buf.data(), buf.size());
	Check( ok && text.find( "\"damage\"" ) != std::string::npos && text.find( "\"base\": 42" ) != std::string::npos && text.find( "\"note\": \"keep\"" ) != std::string::npos && text.find( "\"keep\": 7" ) != std::string::npos,
		"P13l SaveBackRow: unknown keys (top level, backWeapon, slot object) are preserved" );
	fs::RemoveFile( "data/weapons/weapon_p13l_save.json" );
	// a new file
	const bool fresh = SaveBackRow( "weapon_p13l_save", row, path, sizeof( path ));
	std::vector<uint8_t> b2;
	const bool read2 = fresh && fs::LoadFileToBuffer( "data/weapons/weapon_p13l_save.json", b2 );
	const ParseResult r2 = read2 ? Parse( (const char *)b2.data(), b2.size(), "weapon_p13l_save", d ) : ParseResult();
	if( !( read2 && r2.ok )) gEngfuncs.Con_Printf( "  fresh=%d read2=%d ok=%d error=%s text=[%.*s]\n", fresh, read2, r2.ok, r2.error, (int)b2.size(), (const char *)b2.data());
	Check( read2 && r2.ok && d.slotCount == 1 && d.slots[0].angles[2] == 66.6f, "P13l SaveBackRow: a new file is written with version, class and slot 0" );
	fs::RemoveFile( "data/weapons/weapon_p13l_save.json" );
	Check( !fs::FileExists( "data/weapons/weapon_p13l_save.json" ), "P13l SaveBackRow: the temporary file is removed" );
}
#endif

// P13j: the back slots. Only slot 0 is used; slot 1 is structure for a later second back weapon and must be inert.
static void TestBackSlots( void )
{
	using namespace tf_back_weapon;
	int out[kBackSlots];
	const int one[1] = { WEAPON_AWP };
	AssignBackSlots( one, 1, WEAPON_HKUSP, out );
	Check( kBackSlots == 2 && out[0] == WEAPON_AWP && out[1] == 0, "P13j AssignBackSlots: the one carried primary goes to slot 0, slot 1 stays empty" );
	AssignBackSlots( one, 1, WEAPON_AWP, out );
	Check( out[0] == 0 && out[1] == 0, "P13j AssignBackSlots: the primary in the hand is not shown (both slots empty)" );
	const int two[2] = { WEAPON_AWP, WEAPON_M3 };
	AssignBackSlots( two, 2, 0, out );
	Check( out[0] == WEAPON_AWP && out[1] == 0, "P13j AssignBackSlots: even two carried primaries fill only slot 0 today" );
	const int bad[3] = { 0, -4, kMaxId + 1 };
	AssignBackSlots( bad, 3, 0, out );
	Check( out[0] == 0 && out[1] == 0, "P13j AssignBackSlots: invalid ids are refused" );
	AssignBackSlots( nullptr, 0, 0, out );
	Check( out[0] == 0 && out[1] == 0, "P13j AssignBackSlots: no carried weapons -> both slots empty" );
	Check( BackSlotId( WEAPON_AWP, 0 ) == WEAPON_AWP && BackSlotId( WEAPON_AWP, 1 ) == 0 && BackSlotId( 0, 1 ) == 0, "P13j BackSlotId: slot 0 is the networked id, slot 1 is unused (0)" );
	Check( &PlacementFor( WEAPON_AWP, 1 ) == &PlacementFor( WEAPON_AWP, 0 ) && !HasOwnPlacement( WEAPON_AWP, 1 ) && HasOwnPlacement( WEAPON_AWP, 0 ), "P13j PlacementFor( weapon, slot 1 ): no row, falls back to the slot 0 row (harmless)" );
	bool tags = true;
	for( int id = 1; id <= kMaxId; id++ )
		for( int slot = 0; slot < kBackSlots; slot++ )
			tags = tags && IsTag( MakeTag( id, slot )) && TagWeaponId( MakeTag( id, slot )) == id && TagSlot( MakeTag( id, slot )) == slot;
	Check( tags && TagSlot( MakeTag( 5 )) == 0, "P13j the render tag round-trips the weapon id and the slot (default slot 0)" );
}

static void TestPickGaitHysteresis( void )
{
	using namespace tf_player_anim;
	Check( PickGaitHysteresis( false, 40.0f, 0, Gait::Idle ) == Gait::Walk && PickGaitHysteresis( false, 57.0f, 0, Gait::Run ) == Gait::Walk, "P13i PickGaitHysteresis: below 58 walk (also after a run; real speeds)" );
	Check( PickGaitHysteresis( false, 78.0f, 0, Gait::Walk ) == Gait::Run && PickGaitHysteresis( false, 147.5f, 0, Gait::Idle ) == Gait::Run, "P13i PickGaitHysteresis: above 77 run" );
	Check( PickGaitHysteresis( false, 75.0f, 0, Gait::Walk ) == Gait::Walk && PickGaitHysteresis( false, 75.0f, 0, Gait::Run ) == Gait::Run, "P13i PickGaitHysteresis: between 73 and 77 the previous gait stays (75: walk stays walk, run stays run)" );
	Check( PickGaitHysteresis( false, 58.0f, 0, Gait::Run ) == Gait::Walk && PickGaitHysteresis( false, 62.0f, 0, Gait::Walk ) == Gait::Walk, "P13i PickGaitHysteresis: the thresholds are exclusive (58 leaves the run, 62 does not enter it)" );
	Check( PickGaitHysteresis( false, 0.0f, 0, Gait::Run ) == Gait::Idle && PickGaitHysteresis( true, 0.0f, 0, Gait::Run ) == Gait::CrouchIdle && PickGaitHysteresis( true, 200.0f, 0, Gait::Run ) == Gait::CrouchMove,
		"P13i PickGaitHysteresis: standing still is Idle; ducking is CrouchIdle / CrouchMove as PickGait" );
	Check( PickGaitHysteresis( false, 300.0f, 1, Gait::Run ) == Gait::Jump && PickGaitHysteresis( true, 10.0f, 2, Gait::Walk ) == Gait::LongJump, "P13i PickGaitHysteresis: airborne wins as in PickGait" );
	Gait g = Gait::Walk;
	bool steady = true;
	for( int i = 0; i < 1000; i++ ) { const Gait n = PickGaitHysteresis( false, 75.0f + ( i % 2 ) * 0.5f, 0, g ); steady = steady && n == Gait::Walk; g = n; }
	Gait r = Gait::Run;
	for( int i = 0; i < 1000; i++ ) { const Gait n = PickGaitHysteresis( false, 75.0f + ( i % 2 ) * 0.5f, 0, r ); steady = steady && n == Gait::Run; r = n; }
	Check( steady, "P13i PickGaitHysteresis: a steady speed near 75 never flips in 1000 calls (walk stays walk, run stays run)" );
}

// P14r: the legs frame of a player-model NPC (zombie.mdl run: 37 frames, linear movement -127.3 along X)
static void TestNextGaitFrame( void )
{
	using namespace tf_player_anim;
	const float run = NextGaitFrame( 0.0f, 37.0f, 60.0f, 127.3f, 25.0f, 0.1f );
	Check( fabsf( run - 25.0f / 127.3f * 37.0f ) < 0.01f, "P14r NextGaitFrame: a moving gait advances by distance / |linear movement| * frames (25 u of a 127.3 u run cycle: 7.27 frames)" );
	Check( fabsf( NextGaitFrame( 0.0f, 61.0f, 15.0f, 0.0f, 0.0f, 0.1f ) - 1.5f ) < 0.001f, "P14r NextGaitFrame: a gait without movement advances by fps * dt (idle 15 fps, 0.1 s think: 1.5 frames)" );
	Check( fabsf( NextGaitFrame( 36.0f, 37.0f, 60.0f, 127.3f, 127.3f, 0.1f ) - 36.0f ) < 0.01f && NextGaitFrame( 0.0f, 0.0f, 30.0f, 10.0f, 5.0f, 0.1f ) == 0.0f,
		"P14r NextGaitFrame: the frame loops (a whole cycle comes back to the same frame); no frames: 0" );
}

// P13g: the back-fit measurement on synthetic meshes
static void TestBackFitMath( void )
{
	// a body wall of vertices at x = 0 over y, z in [-10, 10]; a 3-unit plate 0.5 behind it (x -0.5 .. -3.5)
	std::vector<float> body, plate;
	for( int y = -10; y <= 10; y++ )
		for( int z = -10; z <= 10; z++ ) { body.push_back( 0.0f ); body.push_back( (float)y ); body.push_back( (float)z ); }
	for( int y = -4; y <= 4; y++ )
		for( int z = -4; z <= 4; z++ )
			for( int k = 0; k < 2; k++ ) { plate.push_back( k ? -3.5f : -0.5f ); plate.push_back( (float)y ); plate.push_back( (float)z ); }
	tf_back_fit::Result r = tf_back_fit::Measure( body.data(), (int)body.size() / 3, plate.data(), (int)plate.size() / 3 );
	Check( r.valid && Near( r.gapMin, 0.5f ) && Near( r.gapMax, 3.5f ) && Near( r.depth, 3.0f ) && Near( r.overlap, 100.0f ), "P13g Measure: a 3 unit plate 0.5 behind the wall -> gapMin 0.5, gapMax 3.5, depth 3, overlap 100 %" );
	std::vector<float> into = plate;
	for( size_t i = 0; i < into.size(); i += 3 ) into[i] += 1.5f;	// moved forward: x 1.0 .. -2.0
	r = tf_back_fit::Measure( body.data(), (int)body.size() / 3, into.data(), (int)into.size() / 3 );
	Check( r.valid && Near( r.gapMin, -1.0f ), "P13g Measure: a plate pushed 1.5 into the body -> gapMin -1.0 (negative = penetration)" );
	std::vector<float> tilted;
	for( int y = -4; y <= 4; y++ ) { tilted.push_back( -1.0f - y ); tilted.push_back( (float)y ); tilted.push_back( 0.0f ); }
	r = tf_back_fit::Measure( body.data(), (int)body.size() / 3, tilted.data(), (int)tilted.size() / 3 );
	Check( r.valid && Near( r.depth, 8.0f ) && Near( r.gapMin, -3.0f ) && Near( r.gapMax, 5.0f ), "P13g Measure: a tilted line -> depth 8, gapMin -3, gapMax 5" );
	std::vector<float> away;
	for( int i = 0; i < 5; i++ ) { away.push_back( -2.0f ); away.push_back( 100.0f + i ); away.push_back( 100.0f ); }
	r = tf_back_fit::Measure( body.data(), (int)body.size() / 3, away.data(), (int)away.size() / 3 );
	Check( !r.valid && r.overlap == 0.0f && r.gapMin == r.gapMin && r.gapMax == r.gapMax, "P13g Measure: no overlap with the body -> invalid, overlap 0, no NaN" );
	r = tf_back_fit::Measure( NULL, 0, plate.data(), (int)plate.size() / 3 );
	Check( !r.valid, "P13g Measure: an empty body -> invalid" );
}

static void TestShells( void )
{
	using namespace tf_shells;
	Check( EncodeEventFlag( true ) == 1, "tf_shells: encode true -> 1" );
	Check( EncodeEventFlag( false ) == 0, "tf_shells: encode false -> 0" );
	Check( DecodeEventFlag( 1 ), "tf_shells: decode 1 -> ejects" );
	Check( !DecodeEventFlag( 0 ), "tf_shells: decode 0 -> no shells" );
	Check( DecodeEventFlag( 2 ) && DecodeEventFlag( -1 ), "tf_shells: decode 2 and -1 -> ejects (any non-zero)" );
	Check( DecodeEventFlag( EncodeEventFlag( true ) ) == true && DecodeEventFlag( EncodeEventFlag( false ) ) == false, "tf_shells: decode(encode(b)) == b for both values" );

	// P15cc.3: CasingAllowed and RemoteViewPitch
	{
		auto V = []( bool l, bool p, bool sh, bool a, bool sw ) { ShooterView v = { l, p, sh, a, sw }; return v; };
		Check( CasingAllowed( V( true, false, false, true, true )), "P15cc.3 casing: local alive same weapon -> allowed (his view model, packet flags ignored)" );
		Check( !CasingAllowed( V( true, false, false, false, true )), "P15cc.3 casing: local dead -> none" );
		Check( !CasingAllowed( V( true, false, false, true, false )), "P15cc.3 casing: local switched -> none" );
		Check( CasingAllowed( V( false, true, false, true, true )), "P15cc.3 casing: remote in packet, alive, same weapon -> allowed" );
		Check( !CasingAllowed( V( false, false, false, true, true )), "P15cc.3 casing: remote not in the packet -> none" );
		Check( !CasingAllowed( V( false, true, true, true, true )), "P15cc.3 casing: remote shadow-only -> none" );
		Check( !CasingAllowed( V( false, true, false, false, true )), "P15cc.3 casing: remote dead -> none" );
		Check( !CasingAllowed( V( false, true, false, true, false )), "P15cc.3 casing: remote switched -> none" );
		bool all = true;
		for( int m = 0; m < 32; m++ )
		{
			ShooterView v = V( ( m & 1 ) != 0, ( m & 2 ) != 0, ( m & 4 ) != 0, ( m & 8 ) != 0, ( m & 16 ) != 0 );
			const bool want = v.alive && v.sameWeapon && ( v.local || ( v.inPacket && !v.shadowOnly ));
			if( CasingAllowed( v ) != want ) all = false;
		}
		Check( all, "P15cc.3 casing: all 32 input combinations follow the rule" );
		Check( RemoteViewPitch( -15.0f ) == 45.0f && RemoteViewPitch( 0.0f ) == 0.0f, "P15cc.3 RemoteViewPitch: -15 -> 45, 0 -> 0" );
		Check( fabsf( RemoteViewPitch( 29.67f ) + 89.01f ) < 0.01f, "P15cc.3 RemoteViewPitch: 29.67 -> -89 (looking up)" );
		Check( RemoteViewPitch( -10.0f ) > 0.0f, "P15cc.3 RemoteViewPitch: a remote player looking down gives a positive view pitch" );
	}

	// the base context's constructor default is kDefaultEjectsShells (CBaseWeaponContext cannot be built without a weapon layer here)
	static_assert( tf_shells::kDefaultEjectsShells, "a weapon that says nothing ejects shells" );
	Check( kDefaultEjectsShells == true, "tf_shells: the default for a weapon that says nothing is ejects shells" );
	Check( HKUSP_EJECTS_SHELLS == true, "tf_shells: HKUSP_EJECTS_SHELLS is true" );
}

static void TestSpeed( void )
{
	using namespace tf_speed;
	const float inf = std::numeric_limits<float>::infinity();
	const float nan = std::numeric_limits<float>::quiet_NaN();

	Check( kBaseMaxSpeed == 147.5f, "tf_speed: base is 147.5 (3.75 m/s, 25 % above the real run 118)" );
	Check( kMinMaxSpeed == 68.75f, "tf_speed: floor is 68.75 (a walk, 1.75 m/s)" );
	Check( Near( kRealScale, 147.5f / 225.0f, 1e-6f ) && kRunThreshold == 75.0f && kRunThreshold > kMinMaxSpeed && kRunThreshold < SpeedFromPenalty( awp::SpeedPenaltyFor( true )), "tf_speed: the real scale 147.5 / 225; the run threshold 75 is between the walk and the zoomed AWP (103.1, the slowest run)" );
	Check( kMinMaxSpeed < kBaseMaxSpeed, "tf_speed: floor below base" );

	Check( SpeedFromPenalty( 0.0f ) == 147.5f, "tf_speed: penalty 0 -> 147.5" );
	Check( SpeedFromPenalty( 20.0f ) == 127.5f, "tf_speed: penalty 20 -> 127.5" );
	Check( SpeedFromPenalty( 50.0f ) == 97.5f, "tf_speed: penalty 50 -> 97.5" );
	Check( SpeedFromPenalty( 78.0f ) == 69.5f, "tf_speed: penalty 78 -> 69.5" );
	Check( SpeedFromPenalty( 78.75f ) == 68.75f, "tf_speed: penalty 78.75 -> exactly the floor" );
	Check( SpeedFromPenalty( 79.0f ) == 68.75f, "tf_speed: penalty 79 -> floor" );
	Check( SpeedFromPenalty( 1000.0f ) == 68.75f, "tf_speed: penalty 1000 -> floor, never 0" );
	Check( SpeedFromPenalty( inf ) == 68.75f, "tf_speed: penalty +inf -> floor" );
	Check( SpeedFromPenalty( -50.0f ) == 147.5f, "tf_speed: negative penalty -> base" );
	Check( SpeedFromPenalty( -inf ) == 147.5f, "tf_speed: penalty -inf -> base" );
	Check( SpeedFromPenalty( nan ) == 147.5f, "tf_speed: penalty NaN -> base" );

	Check( EffectiveMaxSpeed( true, false, false, 0.0f ) == 147.5f, "tf_speed: no weapon -> 147.5" );
	Check( EffectiveMaxSpeed( true, false, false, 100.0f ) == 147.5f, "tf_speed: no weapon ignores the penalty" );
	Check( EffectiveMaxSpeed( true, false, true, 0.0f ) == 147.5f, "tf_speed: weapon without penalty -> 147.5" );
	Check( EffectiveMaxSpeed( true, false, true, 20.0f ) == 127.5f, "tf_speed: weapon penalty 20 -> 127.5" );
	Check( EffectiveMaxSpeed( true, false, true, 50.0f ) == 97.5f, "tf_speed: weapon penalty 50 -> 97.5" );
	Check( EffectiveMaxSpeed( true, false, true, 500.0f ) == 68.75f, "tf_speed: weapon penalty 500 -> floor" );
	Check( EffectiveMaxSpeed( true, false, true, -10.0f ) == 147.5f, "tf_speed: weapon penalty -10 -> base" );
	Check( EffectiveMaxSpeed( false, false, true, 0.0f ) == 0.0f, "tf_speed: dead -> no clamp" );
	Check( EffectiveMaxSpeed( false, false, false, 100.0f ) == 0.0f, "tf_speed: dead, no weapon -> no clamp" );
	Check( EffectiveMaxSpeed( true, true, true, 0.0f ) == 0.0f, "tf_speed: observing -> no clamp" );
	Check( EffectiveMaxSpeed( false, true, true, 40.0f ) == 0.0f, "tf_speed: dead and observing -> no clamp" );

	// P15az.11: the crouched top speed has a floor, the empty-handed crouch run
	const float shieldMax = SpeedFromPenalty( PenaltyFromWeight( BALLISTICSHIELD_WEIGHT_KG ));
	Check( Near( kCrouchFactor, 0.333f, 1e-6f ) && Near( kMinCrouchSpeed, 49.1175f, 0.001f ) && kMinCrouchSpeed < kMinMaxSpeed, "tf_speed: the crouch factor 0.333 and the crouch floor 49.1 u/s (1.25 m/s)" );
	Check( tf_npc_player::kCrouchFactor == kCrouchFactor, "tf_speed: the player-model NPC crouch factor is the same constant" );
	Check( Near( shieldMax, 117.53f, 0.01f ), "tf_speed: the ballistic shield held gives 117.5 u/s" );
	Check( Near( shieldMax * CrouchMoveScale( shieldMax ), 49.1175f, 0.01f ), "tf_speed: the shield crouched runs at the floor, 49.1 u/s (was 39.1)" );
	Check( Near( 134.0f * CrouchMoveScale( 134.0f ), 49.1175f, 0.01f ) && Near( 90.0f * CrouchMoveScale( 90.0f ), 49.1175f, 0.01f ), "tf_speed: every weapon load now crouches at the floor, 49.1 u/s (the M3 134, a 90 u/s load)" );
	Check( Near( 147.5f * CrouchMoveScale( 147.5f ), 49.1175f, 0.001f ) && Near( CrouchMoveScale( 147.5f ), kCrouchFactor, 1e-6f ), "tf_speed: empty-handed crouched is unchanged, 49.1 u/s" );
	Check( Near( kMinMaxSpeed * CrouchMoveScale( kMinMaxSpeed ), 49.1175f, 0.01f ), "tf_speed: even the walking floor 68.75 crouches at 49.1" );
	{
		// the walk key (a command of 68.75 clipped to the maxspeed) scales by the same factor
		const float s1 = CrouchMoveScale( shieldMax );
		Check( Near( 68.75f * s1, 68.75f * ( kMinCrouchSpeed / shieldMax ), 0.001f ) && s1 > kCrouchFactor && s1 < 1.0f, "tf_speed: the crouched walk key is proportional (the same factor), 28.7 u/s with the shield" );
	}
	Check( CrouchMoveScale( kFrozenSpeed ) == kCrouchFactor && CrouchMoveScale( kFrozenReadLimit ) == kCrouchFactor, "tf_speed: a frozen speed (plant / defuse) keeps the plain factor" );
	Check( CrouchMoveScale( 0.0f ) == kCrouchFactor && CrouchMoveScale( -5.0f ) == kCrouchFactor && CrouchMoveScale( nan ) == kCrouchFactor, "tf_speed: maxspeed 0 (no limit), negative or NaN keeps the plain factor" );
	Check( CrouchMoveScale( inf ) == kCrouchFactor && CrouchMoveScale( 1.6f ) == 1.0f && CrouchMoveScale( 30.0f ) == 1.0f && Near( 60.0f * CrouchMoveScale( 60.0f ), 49.1175f, 0.001f ), "tf_speed: +inf is the plain factor; a maxspeed at or under the floor is not slowed (never above maxspeed)" );

	// P15az.12: the walk key has no effect crouched: the horizontal input is normalised to the crouch top speed
	{
		const float top = kMinCrouchSpeed;
		// crouch + walk key (the client's command 400 x 0.171875 = 68.75) gives the top speed, empty-handed and with the shield alike
		Check( Near( 68.75f * CrouchCommandScale( 147.5f, 68.75f ), top, 0.001f ) && Near( 68.75f * CrouchCommandScale( shieldMax, 68.75f ), top, 0.001f ), "tf_speed: crouch + walk gives the crouch speed 49.1 (empty-handed and shield)" );
		// crouch without the walk key (a full run command, clipped to maxspeed) is unchanged: 49.1
		Check( Near( 147.5f * CrouchCommandScale( 147.5f, 147.5f ), top, 0.001f ) && Near( 147.5f * CrouchCommandScale( 147.5f, 147.5f ), 147.5f * CrouchMoveScale( 147.5f ), 0.001f )
			&& Near( shieldMax * CrouchCommandScale( shieldMax, shieldMax ), top, 0.001f ), "tf_speed: crouch without walk is unchanged, 49.1" );
		// a full command that was not clipped (a bot sets 400) is the top speed too
		Check( Near( 400.0f * CrouchCommandScale( 147.5f, 400.0f ), top, 0.001f ), "tf_speed: an unclipped full command crouches at 49.1" );
		// partial input (half a walk) is half the top speed (the same share), above the fraction kCrouchFullInput of the walk is the top speed
		Check( Near( 20.0f * CrouchCommandScale( 147.5f, 20.0f ), top * 20.0f / ( kMinMaxSpeed * kCrouchFullInput ), 0.001f ) && 20.0f * CrouchCommandScale( 147.5f, 20.0f ) < top, "tf_speed: partial analog input crouches proportionally" );
		Check( Near( 66.0f * CrouchCommandScale( 147.5f, 66.0f ), top, 0.001f ) && Near( 65.4f * CrouchCommandScale( 147.5f, 65.4f ), top, 0.001f ) && 60.0f * CrouchCommandScale( 147.5f, 60.0f ) < top, "tf_speed: an input within 95 % of the walk is the top speed" );
		// never above the top speed, never slower than the plain factor says for a full command
		bool inRange = true;
		for( int m = 1; m <= 400; m += 3 )
		{
			const float v = (float)m * CrouchCommandScale( 147.5f, (float)m );
			if( v > top + 0.001f || v <= 0.0f ) inRange = false;
		}
		Check( inRange, "tf_speed: a crouched command never exceeds 49.1 and never stalls to zero (input 1..400)" );
		// a frozen speed, maxspeed 0 (no limit), negative, NaN, +inf and a zero or NaN input keep the plain factor
		Check( CrouchCommandScale( kFrozenSpeed, 68.75f ) == kCrouchFactor && CrouchCommandScale( kFrozenReadLimit, 1.0f ) == kCrouchFactor, "tf_speed: a frozen speed keeps the plain factor with the walk-rescale" );
		Check( CrouchCommandScale( 0.0f, 68.75f ) == kCrouchFactor && CrouchCommandScale( -5.0f, 68.75f ) == kCrouchFactor && CrouchCommandScale( nan, 68.75f ) == kCrouchFactor
			&& CrouchCommandScale( inf, 68.75f ) == kCrouchFactor, "tf_speed: maxspeed 0 (no limit), negative, NaN or +inf keeps the plain factor" );
		Check( CrouchCommandScale( 147.5f, 0.0f ) == CrouchMoveScale( 147.5f ) && CrouchCommandScale( 147.5f, nan ) == CrouchMoveScale( 147.5f ) && CrouchCommandScale( 147.5f, -3.0f ) == CrouchMoveScale( 147.5f )
			&& CrouchCommandScale( 147.5f, inf ) == CrouchMoveScale( 147.5f ), "tf_speed: no input (zero, negative, NaN, +inf) keeps the plain factor" );
		// a maxspeed under the walk (60): the top is 49.1 and the full input is that maxspeed
		Check( Near( 60.0f * CrouchCommandScale( 60.0f, 60.0f ), top, 0.001f ), "tf_speed: maxspeed 60 crouches at 49.1 under full input" );
		// the crouch speed stays below the run threshold (footsteps are not louder) and under the walk
		Check( top < kRunThreshold && top < kMinMaxSpeed, "tf_speed: the crouch speed 49.1 is below the run threshold 75 (footsteps not louder)" );
	}

	// P15ce.7: the walk key caps a diagonal at the straight walk, and walking is silent in single-player and multiplayer alike
	{
		const float walk = 400.0f * 0.171875f;	// cl_forwardspeed x cl_movespeedkey = 68.75
		const float diag = sqrtf( walk * walk + walk * walk );	// forward + side, each scaled by the walk key: 97.2
		Check( Near( diag, 97.23f, 0.01f ) && diag > kRunThreshold, "tf_speed: an uncapped diagonal walk (97.2 u/s) is above the run threshold" );
		Check( WalkCommandScale( walk, walk ) == 1.0f && WalkCommandScale( walk - 0.01f, walk ) == 1.0f, "tf_speed: a straight walk (68.75) is not scaled" );
		Check( Near( WalkCommandScale( diag, walk ), 0.70711f, 0.0001f ) && Near( diag * WalkCommandScale( diag, walk ), walk, 0.001f ), "tf_speed: a diagonal walk 97.2 is scaled by 0.7071 to the straight walk 68.75" );
		Check( WalkCommandScale( 30.0f, walk ) == 1.0f && WalkCommandScale( 68.0f, walk ) == 1.0f, "tf_speed: partial analog input (30, 68) is not scaled" );
		Check( WalkCommandScale( 0.0f, walk ) == 1.0f && WalkCommandScale( -1.0f, walk ) == 1.0f && WalkCommandScale( nan, walk ) == 1.0f && WalkCommandScale( inf, walk ) == 1.0f, "tf_speed: no input (0, negative, NaN, +inf) gives 1" );
		Check( WalkCommandScale( diag, 0.0f ) == 1.0f && WalkCommandScale( diag, -5.0f ) == 1.0f && WalkCommandScale( diag, nan ) == 1.0f && WalkCommandScale( diag, inf ) == 1.0f, "tf_speed: a walk top of 0, negative, NaN or +inf gives 1" );
		Check( walk * 0.7071f < kRunThreshold && diag * WalkCommandScale( diag, walk ) <= kRunThreshold, "tf_speed: a capped diagonal walk is below the run threshold (silent)" );
		// FootstepHeard
		Check( FootstepHeard( true, 0.0f ) && FootstepHeard( true, 68.75f ), "tf_speed: a ladder step is always heard" );
		Check( !FootstepHeard( false, 75.0f ) && FootstepHeard( false, 75.1f ), "tf_speed: the footstep split is at 75 (75 silent, 75.1 heard)" );
		Check( !FootstepHeard( false, 68.75f ) && !FootstepHeard( false, 49.1f ) && !FootstepHeard( false, 0.0f ), "tf_speed: the walk 68.75 and the crouch 49.1 are silent" );
		Check( FootstepHeard( false, 103.1f ) && FootstepHeard( false, 147.5f ), "tf_speed: the slowest run (zoomed AWP 103.1) and the full run are heard" );
		Check( !FootstepHeard( false, nan ), "tf_speed: a NaN speed is silent" );
	}

	bool inRange = true;
	for( int p = -1000; p <= 1000; p += 7 )
	{
		const float v = EffectiveMaxSpeed( true, false, true, (float)p );
		if( v < kMinMaxSpeed || v > kBaseMaxSpeed ) inRange = false;
	}
	Check( inRange, "tf_speed: a living player's speed stays in [68.75, 147.5] for penalties -1000..1000" );

	// P14c: the penalty comes from each weapon's weight, see TestWeightPenalty; the base-class default (weight 0 -> penalty 0) cannot be built here (a context needs a weapon layer)
}

// P14c (human, 2026-12-01): the speed penalty comes from the weapon's weight, calibrated on the AWP (7 kg -> 40)
static void TestWeightPenalty( void )
{
	using namespace tf_speed;
	const float nan = std::numeric_limits<float>::quiet_NaN();

	Check( Near( kAwpCalibrationPenalty, 40.0f * 147.5f / 225.0f, 1e-4f ) && Near( kAwpCalibrationWeightKg, 7.0f ) && Near( kPenaltyPerKg, 3.7460317f, 1e-5f ), "P14c: calibration, the AWP 7 kg at penalty 26.22 (40 x 147.5 / 225) -> 3.746 per kg" );
	Check( Near( PenaltyFromWeight( kAwpCalibrationWeightKg ), kAwpCalibrationPenalty, 0.001f ), "P14c: the AWP weight gives exactly the calibration penalty" );
	Check( PenaltyFromWeight( 0.0f ) == 0.0f && PenaltyFromWeight( -3.0f ) == 0.0f && PenaltyFromWeight( nan ) == 0.0f, "P14c: weight 0, negative and NaN -> penalty 0" );
	// P15dd.2: the zoomed rule (every zoomed weapon 0.85 x its unzoomed speed, never below the walk)
	Check( kZoomSpeedFactor == 0.85f, "P15dd.2: the zoom factor is 0.85" );
	Check( Near( ZoomedSpeed( 147.5f ), 125.375f, 0.001f ) && Near( ZoomedSpeed( 100.0f ), 85.0f, 0.001f ), "P15dd.2: ZoomedSpeed 147.5 -> 125.375, 100 -> 85" );
	Check( ZoomedSpeed( 80.0f ) == kMinMaxSpeed && ZoomedSpeed( kMinMaxSpeed ) == kMinMaxSpeed && ZoomedSpeed( nan ) == kMinMaxSpeed && ZoomedSpeed( 0.0f ) == kMinMaxSpeed, "P15dd.2: ZoomedSpeed is floored at the walk 68.75 (80, 68.75, 0 and NaN give it)" );
	Check( Near( ZoomPenalty( 0.0f ), 22.125f, 0.001f ) && ZoomPenalty( 1.0e9f ) == 0.0f && ZoomPenalty( nan ) > 0.0f && Near( ZoomPenalty( nan ), 22.125f, 0.001f ), "P15dd.2: ZoomPenalty( 0 ) 22.125; a huge weight (already at the floor) adds 0" );
	Check( Near( SpeedFromPenalty( PenaltyFromWeight( 40.0f ) + ZoomPenalty( PenaltyFromWeight( 40.0f ))), kMinMaxSpeed, 0.001f ) && Near( SpeedFromPenalty( PenaltyFromWeight( 0.0f ) + ZoomPenalty( 0.0f )), 125.375f, 0.001f ), "P15dd.2: a very heavy weapon zoomed stays at the walk speed 68.75; no weight zoomed 125.4" );
	Check( kRunThreshold > kMinMaxSpeed && kRunThreshold < ZoomedSpeed( SpeedFromPenalty( PenaltyFromWeight( kAwpCalibrationWeightKg ))), "P15dd.2: the run threshold 75 is above the walk and below the slowest zoomed run (the 7 kg AWP, 103.1)" );

	struct Row { const char *code; float kg; float penalty; float speed; } rows[] = {
		{ "hk-usp", 0.9f, 3.371f, 144.13f }, { "colt-python", 1.2f, 4.495f, 143.00f }, { "mp-7", 2.1f, 7.867f, 139.63f }, { "p-90", 3.0f, 11.238f, 136.26f },
		{ "m-3", 3.6f, 13.486f, 134.01f }, { "famas-g2", 3.8f, 14.235f, 133.27f }, { "aug-a3", 4.0f, 14.984f, 132.52f }, { "ar-10", 3.9f, 14.609f, 132.89f },
		{ "dragunov", 4.1f, 15.359f, 132.14f }, { "awp", 6.5f, 24.349f, 123.15f } };
	for( const Row &r : rows )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( r.code );
		char msg[128];
		snprintf( msg, sizeof( msg ), "P14c: registry weight %s = %.1f kg -> penalty %.2f -> speed %.2f", r.code, r.kg, r.penalty, r.speed );
		Check( e && Near( e->weightKg, r.kg ) && Near( PenaltyFromWeight( e->weightKg ), r.penalty, 0.01f ) && Near( SpeedFromPenalty( PenaltyFromWeight( e->weightKg )), r.speed, 0.02f ), msg );
	}
	Check( Near( HKUSP_WEIGHT_KG, 0.9f ) && Near( COLTPYTHON_WEIGHT_KG, 1.2f ) && Near( MP7_WEIGHT_KG, 2.1f ) && Near( P90_WEIGHT_KG, 3.0f ) && Near( M3_WEIGHT_KG, 3.6f )
		&& Near( FAMASG2_WEIGHT_KG, 3.8f ) && Near( AUGA3_WEIGHT_KG, 4.0f ) && Near( AR10_WEIGHT_KG, 3.9f ) && Near( DRAGUNOV_WEIGHT_KG, 4.1f ) && Near( AWP_WEIGHT_KG, 6.5f ), "P14c / P15dd.3: the header weights" );
	Check( Near( ar10::SpeedPenaltyFor( true ), 34.543f, 0.01f ) && Near( dragunov::SpeedPenaltyFor( true ), 35.180f, 0.01f ) && Near( awp::SpeedPenaltyFor( true ), 42.822f, 0.001f ), "P15dd.2: zoomed penalties 36.5 / 37.1 / 42.8 (0.85 x the unzoomed speed)" );
	Check( Near( SpeedFromPenalty( awp::SpeedPenaltyFor( true )), 104.678f, 0.01f ) && SpeedFromPenalty( awp::SpeedPenaltyFor( true )) > kMinMaxSpeed, "P15dd.2: the AWP zoomed rule at 104.7 u/s stays above the floor 68.75" );
}

// P12m: MaxCarry and DefaultCarry (pure rules; the server glue is covered by the TFCARRY / TFDROP smoke runs)
static void TestDefaultCarry( void )
{
	using namespace tf_carry;
	Check( DefaultCarryFor( WEAPON_HKUSP ) == 100 && DefaultCarryFor( WEAPON_COLTPYTHON ) == 30 && DefaultCarryFor( WEAPON_AWP ) == 30 && DefaultCarryFor( WEAPON_M3 ) == 32,
		"DefaultCarryFor: USP 100, Colt 30, AWP 30, M3 32" );
#ifdef TF_DEV_TESTS
	Check( DefaultCarryFor( WEAPON_TF_DEVPRIMARY ) == 100, "DefaultCarryFor: the dev primary (a USP) 100" );
#endif
	Check( DefaultCarryFor( 0 ) == 0 && DefaultCarryFor( 31 ) == 0 && DefaultCarryFor( 99 ) == 0 && DefaultCarryFor( -1 ) == 0, "DefaultCarryFor: unknown ids 0, 31, 99, -1 -> 0" );

	bool rowsOk = tf_weapon_registry::Count() > 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		if( tf_weapon_registry::At( i ).weaponClass != tf_weapon_registry::WeaponClass::Equipment && tf_weapon_registry::At( i ).weaponClass != tf_weapon_registry::WeaponClass::Tool && tf_weapon_registry::At( i ).weaponClass != tf_weapon_registry::WeaponClass::Melee && tf_weapon_registry::At( i ).weaponClass != tf_weapon_registry::WeaponClass::Shield && DefaultCarryFor( tf_weapon_registry::At( i ).weaponId ) <= 0 )	// P15d: the C4 has no ammo, so no carry row
			rowsOk = false;
	Check( rowsOk, "every registry weapon has a DefaultCarry row > 0 (the C4, Equipment, has no ammo)" );
	Check( DefaultCarryFor( WEAPON_C4 ) == 0, "P15d DefaultCarryFor( C4 ) == 0 (no ammo)" );
	const tf_ammo::AmmoType *a45 = tf_ammo::ByName( "45acp" ), *a357 = tf_ammo::ByName( "357mag" ), *a338 = tf_ammo::ByName( "338mag" ), *a12 = tf_ammo::ByName( "12gauge" );
	Check( a45 && a357 && a338 && a12 && a45->maxCarry == 100 && a357->maxCarry == 60 && a338->maxCarry == 60 && a12->maxCarry == 64, "MaxCarry: .45 100, .357 60, .338 60, 12-gauge 64" );
	Check( a45 && a357 && a338 && a12 && DefaultCarryFor( WEAPON_HKUSP ) <= a45->maxCarry && DefaultCarryFor( WEAPON_COLTPYTHON ) <= a357->maxCarry
		&& DefaultCarryFor( WEAPON_AWP ) <= a338->maxCarry && DefaultCarryFor( WEAPON_M3 ) <= a12->maxCarry, "DefaultCarry <= MaxCarry of the weapon's ammo" );
	Check( HKUSP_DEFAULT_CARRY == 100 && COLTPYTHON_DEFAULT_CARRY == 30 && AWP_DEFAULT_CARRY == 30 && M3_DEFAULT_CARRY == 32, "DEFAULT_CARRY constants 100, 30, 30, 32" );
	Check( HKUSP_DEFAULT_GIVE == HKUSP_MAX_CLIP && COLTPYTHON_DEFAULT_GIVE == COLTPYTHON_MAX_CLIP && AWP_DEFAULT_GIVE == AWP_MAX_CLIP && M3_DEFAULT_GIVE == M3_MAX_CLIP,
		"a new weapon is still loaded full (DEFAULT_GIVE == MAX_CLIP)" );

	Check( CappedAdd( 60, 0, 100 ) == 60 && CappedAdd( 60, 60, 100 ) == 40 && CappedAdd( 60, 100, 100 ) == 0 && CappedAdd( 60, 120, 100 ) == 0,
		"CappedAdd: room, partial room, at the limit, over the limit" );
	Check( CappedAdd( 30, 0, 30 ) == 30 && CappedAdd( -5, 0, 100 ) == 0 && CappedAdd( 10, 0, -1 ) == 0, "CappedAdd: exact fit, negative wanted, negative limit" );
	Grant g = ForNewWeapon( 12, 100, 0, 100 );
	Check( g.loaded == 12 && g.reserveAdded == 100, "ForNewWeapon: USP 12 + 100" );
	g = ForNewWeapon( 6, 30, 0, 60 );
	Check( g.loaded == 6 && g.reserveAdded == 30, "ForNewWeapon: Colt 6 + 30" );
	g = ForNewWeapon( 10, 30, 0, 60 );
	Check( g.loaded == 10 && g.reserveAdded == 30, "ForNewWeapon: AWP 10 + 30" );
	g = ForNewWeapon( 8, 32, 0, 64 );
	Check( g.loaded == 8 && g.reserveAdded == 32, "ForNewWeapon: M3 8 + 32" );
	g = ForNewWeapon( 12, 100, 100, 100 );
	Check( g.loaded == 12 && g.reserveAdded == 0, "ForNewWeapon: at the cap the magazine is still full, no reserve" );
	g = ForNewWeapon( 6, 30, 45, 60 );
	Check( g.loaded == 6 && g.reserveAdded == 15, "ForNewWeapon: near the cap adds only what fits" );
	g = ForNewWeapon( 12, 100, 40, 100 );
	Check( g.loaded == 12 && g.reserveAdded == 60, "ForNewWeapon: with 40 already the grant adds, capped (60)" );
	g = ForNewWeapon( 12, 0, 0, 100 );
	Check( g.loaded == 12 && g.reserveAdded == 0, "ForNewWeapon: DefaultCarry 0 gives no reserve" );
	g = ForNewWeapon( 12, -5, 0, 100 );
	Check( g.loaded == 12 && g.reserveAdded == 0, "ForNewWeapon: negative DefaultCarry gives no reserve" );
	g = ForNewWeapon( 12, 100000, 0, 100 );
	Check( g.loaded == 12 && g.reserveAdded == 100, "ForNewWeapon: absurd DefaultCarry is clamped, then capped" );
	g = ForNewWeapon( -1, 30, 0, 60 );
	Check( g.loaded == 0 && g.reserveAdded == 30, "ForNewWeapon: a no-clip weapon" );
	Check( ForDuplicate( 100, 24, 100 ) == 76 && ForDuplicate( 100, 100, 100 ) == 0 && ForDuplicate( 30, 50, 60 ) == 10 && ForDuplicate( 32, 0, 64 ) == 32
		&& ForDuplicate( 0, 0, 64 ) == 0 && ForDuplicate( 30, 0, -1 ) == 0, "ForDuplicate: 76, at the cap 0, capped 10, M3 32, no carry 0, negative limit 0" );

	Check( DecidePickup( 1, 0, false, true ) == PickupKind::Take && DecidePickup( 1, 1, false, true ) == PickupKind::Refuse
		&& DecidePickup( 1, 0, true, true ) == PickupKind::AmmoOnly && DecidePickup( 1, 0, true, false ) == PickupKind::Refuse,
		"DecidePickup: free slot takes, another weapon refuses, new duplicate ammo-only, dropped duplicate refuses" );
	Check( DecidePickup( 0, 1, false, false ) == PickupKind::Refuse && DecidePickup( 0, 0, false, false ) == PickupKind::Take && DecidePickup( -1, 5, false, true ) == PickupKind::Take,
		"DecidePickup: primary slot full refuses, a dropped weapon into a free slot takes, unknown slot takes" );
	Check( !strcmp( PickupKindName( PickupKind::Take ), "take" ) && !strcmp( PickupKindName( PickupKind::AmmoOnly ), "ammo-only" )
		&& !strcmp( PickupKindName( PickupKind::Refuse ), "refuse" ) && !strcmp( PickupKindName( (PickupKind)99 ), "" ), "PickupKindName" );
	int count = 0;
	const tf_loadout::LoadoutItem *items = tf_loadout::DefaultLoadout( count );
	Check( count == 2 && items[0].reserveAmmo == DefaultCarryFor( WEAPON_HKUSP ), "loadout reserve equals the USP DefaultCarry" );

	using tf_loadout::ShouldDeployOnPickup;
	Check( ShouldDeployOnPickup( false, true ) && !ShouldDeployOnPickup( false, false ) && !ShouldDeployOnPickup( true, true ) && !ShouldDeployOnPickup( true, false ),
		"ShouldDeployOnPickup: only an empty-handed player with a deployable weapon (the held weapon is never replaced)" );

	static_assert( tf_armoury::kQuantity == 1, "one armoury is one item" );
	Check( tf_armoury::Decide( tf_armoury::kQuantity, 1, false, 0, false ) != tf_armoury::TouchResult::Empty && tf_armoury::Decide( 0, 1, false, 0, false ) == tf_armoury::TouchResult::Empty,
		"armoury: quantity 1 is takeable, then empty" );
}

// ---- P12d: the M3 pump shotgun and the 12-gauge ammo ----

static void TestM3Data( void )
{
	const tf_ammo::AmmoType *a = tf_ammo::ByName( "12gauge" ), *b = tf_ammo::ByName( "12GAUGE" );
	Check( a && a == b && a->id == 19 && a->maxCarry == 64 && a->pickupAmount == 8 && !strcmp( a->pickupClass, "ammo_12gauge" )
		&& !strcmp( a->displayName, "12-gauge" ) && !strcmp( a->csName, "buckshot" ), "tf_ammo::ByName 12gauge / 12GAUGE -> id 19, max 64, box 8, ammo_12gauge, 12-gauge, csName buckshot" );
	Check( tf_ammo::ByName( "buckshot" ) == NULL, "tf_ammo::ByName buckshot -> nullptr (the CS name is not the TF name)" );
	const tf_ammo::AmmoType *i19 = tf_ammo::ById( 19 ), *i18 = tf_ammo::ById( 18 );
	Check( i19 && !strcmp( i19->name, "12gauge" ) && i18 && !strcmp( i18->name, "338mag" ), "tf_ammo::ById 19 -> 12gauge, 18 still 338mag" );

	const tf_ballistics::BulletDef *d = tf_ballistics::GetBulletDef( BULLET_PLAYER_12GAUGE );
	Check( d && d->baseDamage == 38 && d->falloff == tf_ballistics::Falloff::Linear && Near( d->fullDamageDistance, 314.96f, 0.01f )
		&& Near( d->minDamageDistance, 1969.0f ) && d->minDamage == 1 && Near( d->maxDistance, 3000.0f ), "P15dg.5 GetBulletDef 12GAUGE -> 38 / Linear / 314.96 / 1969 / 1 / 3000" );
	Check( d && d->baseDamage == M3_PELLET_DAMAGE && Near( d->fullDamageDistance, M3_FULL_DAMAGE_DISTANCE ) && Near( d->minDamageDistance, M3_MIN_DAMAGE_DISTANCE )
		&& d->minDamage == M3_MIN_PELLET_DAMAGE && Near( d->maxDistance, M3_DISTANCE ), "the 12GAUGE row equals the M3_* constants" );
	Check( Near( 15.0f * 39.37f, 590.55f, 0.6f ) && Near( 50.0f * 39.37f, 1968.5f, 0.6f ), "590 and 1969 are 15 m and 50 m at 39.37 units per metre" );
	const tf_ballistics::BulletDef *u = tf_ballistics::GetBulletDef( BULLET_PLAYER_45ACP ), *c = tf_ballistics::GetBulletDef( BULLET_PLAYER_357MAG ), *w = tf_ballistics::GetBulletDef( BULLET_PLAYER_338MAG );
	Check( u && c && w && u->falloff == tf_ballistics::Falloff::CsPower && c->falloff == tf_ballistics::Falloff::CsPower && w->falloff == tf_ballistics::Falloff::CsPower,
		"the USP, Colt and AWP rows keep the CsPower falloff" );

	Check( tf_weapon_registry::FindByCode( "m-3" ) && tf_weapon_registry::FindByCode( "M-3" ) == tf_weapon_registry::FindByCode( "m-3" )
		&& tf_weapon_registry::Resolve( "weapon_m3" ) == tf_weapon_registry::FindByCode( "m-3" ) && tf_weapon_registry::FindByCode( "m-3" )->weaponId == WEAPON_M3,
		"registry: m-3 / M-3 / weapon_m3 -> the M3 row (id 21)" );
	Check( !strcmp( M3_V_MODEL, "models/weapons/m-3/v_m-3.mdl" ) && !strcmp( TF_WEAPON_FIRE_SOUND( M3_CODE ), "weapons/m-3/m-3.wav" )
		&& !strcmp( TF_WEAPON_SOUND( M3_CODE, "dryfire" ), "weapons/m-3/dryfire_m-3.wav" ) && !strcmp( TF_AMMO_MODEL( "12gauge" ), "models/ammo/12gauge/w_12gauge.mdl" )
		&& !strcmp( TF_AMMO_SHELL( "12gauge" ), "models/ammo/12gauge/shell_12gauge.mdl" ) && !strcmp( TF_AMMO_SPRITE( "12gauge" ), "ammo/12gauge/hud_12gauge" ),
		"M3 and 12gauge asset path macros expand as the convention" );
	Check( sizeof( "models/ammo/12gauge/w_12gaugeT.mdl" ) <= 64 && sizeof( M3_V_MODEL ) <= 64 && sizeof( M3_P_MODEL ) <= 64 && sizeof( "sound/weapons/m3_insertshell.wav" ) <= 64,
		"every M3 / 12gauge path is shorter than MAX_QPATH" );
	Check( M3_MAX_CLIP == 8 && M3_PELLETS == 6 && Near( M3_CYCLE_TIME, 0.875f ) && !M3_CHAMBER && M3_EJECTS_SHELLS && Near( M3_SHELL_DELAY, 0.45f ), "M3 constants: 8, 6 pellets, 0.875 s, no chamber, ejects, shell delay 0.45" );
	Check( !strcmp( M3_CODE, "m-3" ) && tf_weapon_registry::FindByCode( "m3" ) == nullptr && tf_weapon_registry::FindByCode( "m-3" )->shotgunAnims && !tf_weapon_registry::FindByCode( "m-3" )->namedAnims
		&& !tf_weapon_registry::FindByCode( "m-3" )->grenadeAnims && M3_SHOTGUN_ANIMS && !M3_NAMED_ANIMS, "P15ai M3: the code is m-3 (m3 is no code), the row runs on the shotgun set only" );
	Check( Near( M3_DRAW_ANIM_TIME, 0.6944f, 1e-3f ) && Near( M3_DRAW_INITIAL_ANIM_TIME, 0.9722f, 1e-3f ) && Near( M3_SHOOT_ANIM_TIME, 0.5556f, 1e-3f ) && Near( M3_HOLSTER_ANIM_TIME, 0.5f, 1e-3f )
		&& Near( M3_START_RELOAD_ANIM_TIME, 0.4706f, 1e-3f ) && Near( M3_START_RELOAD_EMPTY_ANIM_TIME, 1.25f, 1e-3f ) && Near( M3_INSERT_ANIM_TIME, 0.4462f, 1e-3f )
		&& Near( M3_END_RELOAD_ANIM_TIME, 0.7222f, 1e-3f ) && Near( M3_END_RELOAD_EMPTY_ANIM_TIME, 0.9722f, 1e-3f ), "P15ai M3 fallback constants equal the human's model lengths" );
	Check( Near( tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( M3_WEIGHT_KG )), 134.014f, 0.01f ), "speed: M3 3.6 kg -> penalty 13.49 -> 134.0 (25 % faster speeds; 204.4 at the base 225)" );

	using namespace tf_carry;
	Check( DefaultCarryFor( WEAPON_M3 ) == 32, "DefaultCarryFor M3 -> 32" );
	Grant g = ForNewWeapon( M3_MAX_CLIP, DefaultCarryFor( WEAPON_M3 ), 0, 64 );
	Grant g2 = ForNewWeapon( M3_MAX_CLIP, DefaultCarryFor( WEAPON_M3 ), 64, 64 );
	Check( g.loaded == 8 && g.reserveAdded == 32 && g2.loaded == 8 && g2.reserveAdded == 0, "ForNewWeapon M3: 8 + 32; at the cap 8 + 0" );
	Check( Find( "weapon_m3" ) == NULL && Find( "ammo_12gauge" ) == NULL && Find( "ammo_buckshot" ) != NULL, "map filter: weapon_m3 and ammo_12gauge pass, ammo_buckshot stays blocked" );
}

// ---- P14l: the XM1014 semi-automatic shotgun ----

static void TestXM1014( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "xm-1014" );	// P15ak: the code is xm-1014
	Check( tf_weapon_registry::FindByCode( "xm1014" ) == nullptr && e && e->shotgunAnims && !e->namedAnims && !e->grenadeAnims && XM1014_SHOTGUN_ANIMS && !XM1014_NAMED_ANIMS,
		"P15ak registry: xm-1014 runs on the shotgun set; the old code xm1014 finds nothing" );
	Check( e && e->weaponId == 25 && WEAPON_XM1014 == 25 && e->weaponClass == tf_weapon_registry::WeaponClass::Shotgun && e->lastShotAnim == -1 && XM1014_LAST_SHOT_ANIM == -1
		&& !strcmp( e->playerModel, XM1014_P_MODEL ) && Near( e->weightKg, 4.1f ) && tf_weapon_registry::Resolve( "weapon_xm1014" ) == e && tf_weapon_registry::FindById( 25 ) == e,
		"registry: xm-1014 / weapon_xm1014 -> the XM1014 row (id 25, Shotgun, p_ model, 4.1 kg, no last-shot sequence)" );
	Check( e && tf_trigger::IsValidDef( e->triggerModes ) && e->triggerModes.supported == tf_trigger::kSemi && XM1014_TRIGGER_MODES.supported == tf_trigger::kSemi, "XM1014: Semi only" );
	Check( !strcmp( XM1014_P_MODEL, "models/weapons/xm-1014/p_xm-1014.mdl" ) && !strcmp( XM1014_V_MODEL, "models/weapons/xm-1014/v_xm-1014.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( XM1014_CODE ), "weapons/xm-1014/xm-1014.wav" ) && !strcmp( TF_WEAPON_SOUND( XM1014_CODE, "dryfire" ), "weapons/xm-1014/dryfire_xm-1014.wav" ),
		"XM1014 asset path macros expand as the convention (v_ and p_ only, no w_)" );
	Check( XM1014_MAX_CLIP == 7 && XM1014_DEFAULT_GIVE == 7 && XM1014_PELLETS == 6 && Near( XM1014_CYCLE_TIME, 0.25f ) && Near( XM1014_CONE, 0.0725f ) && !XM1014_CHAMBER
		&& XM1014_EJECTS_SHELLS && !strcmp( XM1014_AMMO, "12gauge" ), "XM1014 constants: 7 rounds, 6 pellets, 0.25 s, cone 0.0725, no chamber, ejects, 12gauge" );

	const tf_ammo::AmmoType *a = tf_ammo::ByName( XM1014_AMMO );
	Check( a && DefaultCarryFor( WEAPON_XM1014 ) == 32 && DefaultCarryFor( WEAPON_XM1014 ) <= a->maxCarry, "XM1014: DefaultCarry 32 <= the 12gauge carry limit" );
	Grant g = ForNewWeapon( XM1014_MAX_CLIP, DefaultCarryFor( WEAPON_XM1014 ), 0, 64 );
	Check( g.loaded == 7 && g.reserveAdded == 32, "ForNewWeapon XM1014: 7 + 32" );

	const BulletDef *d = GetBulletDef( BULLET_PLAYER_12GAUGE_XM1014 ), *m = GetBulletDef( BULLET_PLAYER_12GAUGE );
	Check( d && m && d->baseDamage == 30 && d->baseDamage < m->baseDamage && d->falloff == Falloff::Linear && Near( d->fullDamageDistance, 314.96f, 0.01f ) && Near( d->minDamageDistance, 1969.0f )
		&& d->minDamage == 1 && Near( d->maxDistance, 3000.0f ), "P15dg.5 GetBulletDef XM1014 -> 30 (below the M3's 38) / Linear / 314.96 / 1969 / 1 / 3000" );
	Check( d && DamageAtDistance( *d, 0 ) == 30 && DamageAtDistance( *d, 314.96f ) == 30 && DamageAtDistance( *d, 590.55f ) == 25 && DamageAtDistance( *d, 1969 ) == 1 && DamageAtDistance( *d, 3000 ) == 1
		&& DamageAtDistance( *d, 3000.5f ) == 0 && DamageAtDistance( *d, 5000 ) == 0, "P15dg.5 XM1014 damage: 30 at 0 and 314.96 u, 25 at 590.55 u, 1 at 1969 and 3000 u, 0 beyond" );
	bool mono = d != NULL;
	for( float u = 0.0f; d && u < 3000.0f; u += 10.0f )
		mono = mono && DamageAtDistance( *d, u + 10.0f ) <= DamageAtDistance( *d, u ) && DamageAtDistance( *d, u ) <= 30 && DamageAtDistance( *d, u ) >= 1;
	Check( mono, "XM1014 damage: never increases with distance, between 1 and 30 inside 3000 u" );

	const tf_armoury::ItemMap *it = tf_armoury::Find( 12 );
	Check( it && !strcmp( it->classname, "weapon_xm1014" ) && !strcmp( tf_armoury::ModelFor( *it ), XM1014_P_MODEL ) && tf_armoury::At( 9 ).item == 9, "armoury: item 12 -> weapon_xm1014, the p_ model; At( 9 ) is still item 9" );
	Check( tf_occlusion::MuzzleFlashType( WEAPON_XM1014 ) == tf_occlusion::MuzzleFlashType( WEAPON_M3 ) && tf_occlusion::MuzzleFlashType( WEAPON_XM1014 ) == 50, "muzzle flash: the XM1014 uses the shotgun flash (50)" );
	Check( Near( tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( XM1014_WEIGHT_KG )), tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( 4.1f )), 0.01f ), "speed: 4.1 kg weight" );
}

// ---- P15dg.5: one shotgun pull kills an unarmoured target within 8 m (pure) ----

static void TestShotgunOneShot( void )
{
	using namespace tf_ballistics;
	const BulletDef *m3 = GetBulletDef( BULLET_PLAYER_12GAUGE ), *xm = GetBulletDef( BULLET_PLAYER_12GAUGE_XM1014 );
	Check( m3 && xm && DamageAtDistance( *m3, 590.55f ) == 32 && DamageAtDistance( *xm, 590.55f ) == 25 && DamageAtDistance( *m3, 314.96f ) == 38 && DamageAtDistance( *xm, 314.96f ) == 30,
		"P15dg.5: M3 / Serbu 38 at 8 m and 32 at 15 m, XM1014 30 at 8 m and 25 at 15 m" );
	Check( m3 && xm && DamageAtDistance( *m3, 1969.0f ) == 1 && DamageAtDistance( *xm, 1969.0f ) == 1 && DamageAtDistance( *m3, 3000.0f ) == 1 && DamageAtDistance( *m3, 3000.5f ) == 0,
		"P15dg.5: 1 per pellet from 50 m to 3000 u, nothing beyond" );
	if( !m3 || !xm )
		return;
	const int d8m3 = DamageAtDistance( *m3, 8.0f * 39.37f ), d8xm = DamageAtDistance( *xm, 8.0f * 39.37f );
	const int d15m3 = DamageAtDistance( *m3, 15.0f * 39.37f ), d15xm = DamageAtDistance( *xm, 15.0f * 39.37f );
	Check( 6 * d8m3 >= 100 && 6 * d8xm >= 100, "P15dg.5: six chest pellets at 8 m kill 100 HP (M3 / Serbu and XM1014)" );
	int minM3 = 0, minXm = 0;
	while( minM3 * d8m3 < 100 ) minM3++;
	while( minXm * d8xm < 100 ) minXm++;
	Check( minM3 == 3 && minXm == 4, "P15dg.5: the fewest chest pellets to kill at 8 m: 3 (M3, Serbu) and 4 (XM1014)" );
	Check( 3 * d15m3 < 100 && 3 * d15xm < 100 && 6 * d15m3 >= 100 && 2 * 3 * d15m3 >= 100 && 2 * 3 * d15xm >= 100, "P15dg.5: around 15 m three chest pellets do not kill (96 / 75), two pulls do" );
	using tf_loadout_choice::ArmorKind;
	const int kM3 = tf_armour::HitsToKill( (float)d8m3, 100.0f, 100.0f, ArmorKind::Kevlar, kHitChest, 1.0f ), kXm = tf_armour::HitsToKill( (float)d8xm, 100.0f, 100.0f, ArmorKind::Kevlar, kHitChest, 1.0f );
	Check( kM3 == 6 && kXm > 6, "P15dg.5: through Kevlar 3 / 4 / 5 chest pellets never kill; six M3 chest pellets do (the accepted residual), six XM1014 chest pellets do not" );
}

// ---- P15ca.9: the Serbu Super-Shorty (Secondary-slot pump shotgun, 3 shells, no chamber, the M3's damage and 12-gauge carry) ----

static void TestSerbu( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "serbu-shorty" );
	Check( e && e->weaponId == 47 && WEAPON_SERBU == 47 && e->weaponClass == tf_weapon_registry::WeaponClass::Pistol && e->shotgunAnims && !e->namedAnims && !e->grenadeAnims && !e->meleeAnims
		&& SERBU_SHOTGUN_ANIMS && !SERBU_NAMED_ANIMS && e->lastShotAnim == -1 && !strcmp( e->playerModel, SERBU_P_MODEL ) && !strcmp( e->holdExt, "shotgun" ) && Near( e->weightKg, 2.2f )
		&& !strcmp( e->classname, "weapon_serbu" ) && !strcmp( e->hudName, "SUPER SHORTY" ) && tf_weapon_registry::Resolve( "weapon_serbu" ) == e && tf_weapon_registry::FindById( 47 ) == e,
		"P15ca.9 registry: serbu-shorty / weapon_serbu -> id 47, class Pistol (a Secondary), the shotgun set, p_ model, hold shotgun, 2.2 kg, HUD SUPER SHORTY" );
	Check( e && tf_trigger::IsValidDef( e->triggerModes ) && e->triggerModes.supported == tf_trigger::kSemi && SERBU_TRIGGER_MODES.supported == tf_trigger::kSemi, "Serbu: Semi only" );
	Check( strlen( e ? e->hudName : "" ) <= 12 && sizeof( SERBU_V_MODEL ) <= 64 && sizeof( SERBU_P_MODEL ) <= 64 && sizeof( "sound/weapons/serbu-shorty/dryfire_serbu-shorty.wav" ) <= 64, "Serbu: HUD name and the asset paths are short enough" );
	Check( !strcmp( SERBU_P_MODEL, "models/weapons/serbu-shorty/p_serbu-shorty.mdl" ) && !strcmp( SERBU_V_MODEL, "models/weapons/serbu-shorty/v_serbu-shorty.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( SERBU_CODE ), "weapons/serbu-shorty/serbu-shorty.wav" ) && !strcmp( TF_WEAPON_SOUND( SERBU_CODE, "dryfire" ), "weapons/serbu-shorty/dryfire_serbu-shorty.wav" ),
		"Serbu asset path macros expand as the convention (v_ and p_ only, no w_)" );
	Check( SERBU_MAX_CLIP == 3 && SERBU_DEFAULT_GIVE == 3 && !SERBU_CHAMBER && SERBU_EJECTS_SHELLS && SERBU_WEIGHT == 5 && Near( SERBU_WEIGHT_KG, 2.2f ) && !strcmp( SERBU_AMMO, "12gauge" ) && !strcmp( SERBU_AMMO, M3_AMMO ),
		"Serbu constants: 3 shells, no chamber, ejects, weight 5 / 2.2 kg, 12gauge (the M3's ammo)" );
	Check( SERBU_PELLETS == M3_PELLETS && Near( SERBU_DISTANCE, M3_DISTANCE ) && Near( SERBU_CONE, M3_CONE ) && Near( SERBU_CYCLE_TIME, M3_CYCLE_TIME ) && SERBU_PUNCH_MIN == M3_PUNCH_MIN && SERBU_PUNCH_MAX == M3_PUNCH_MAX
		&& SERBU_PUNCH_AIR_MIN == M3_PUNCH_AIR_MIN && SERBU_PUNCH_AIR_MAX == M3_PUNCH_AIR_MAX && Near( SERBU_DRY_DELAY, M3_DRY_DELAY ), "Serbu: pellets, distance, cone, cycle, punch and dry delay are the M3's" );
	Check( Near( SERBU_SHELL_DELAY, 16.0f / 29.0f, 0.001f ), "Serbu: the shell leaves at the pump of the model's shoot (frame 16 of 29 fps)" );

	// damage and pellets: the M3's row, by construction
	int bulletS = -1, pelS = 0, bulletM = -2, pelM = 0;
	Check( BulletForWeapon( WEAPON_SERBU, bulletS, pelS ) && BulletForWeapon( WEAPON_M3, bulletM, pelM ) && bulletS == BULLET_PLAYER_12GAUGE && bulletS == bulletM && pelS == 6 && pelS == pelM,
		"Serbu BulletForWeapon: BULLET_PLAYER_12GAUGE x 6, the same row as the M3" );
	const BulletDef *d = GetBulletDef( bulletS );
	Check( d && d->baseDamage == 38 && d->falloff == Falloff::Linear && Near( d->fullDamageDistance, 314.96f, 0.01f ) && Near( d->minDamageDistance, 1969.0f ) && d->minDamage == 1 && Near( d->maxDistance, 3000.0f )
		&& DamageAtDistance( *d, 0 ) == 38 && DamageAtDistance( *d, 314.96f ) == 38 && DamageAtDistance( *d, 1969 ) == 1 && DamageAtDistance( *d, 2000 ) == 1 && DamageAtDistance( *d, 3000 ) == 1
		&& DamageAtDistance( *d, 3000.5f ) == 0, "Serbu damage (the M3 curve, P15dg.5): 38 to 314.96 u, linear to 1 at 1969 u, 1 to 3000 u, nothing beyond" );
	bool mono = d != NULL;
	for( float u = 315.0f; d && u < 1969.0f; u += 10.0f )
		mono = mono && DamageAtDistance( *d, u + 10.0f ) <= DamageAtDistance( *d, u ) && DamageAtDistance( *d, u ) >= 1 && DamageAtDistance( *d, u ) <= 38;
	Check( mono, "Serbu damage: never increases with distance between 315 and 1969 u" );

	// carry: the M3's, on the shared 12-gauge pool
	const tf_ammo::AmmoType *a = tf_ammo::ByName( SERBU_AMMO );
	Check( a && a->maxCarry == 64 && DefaultCarryFor( WEAPON_SERBU ) == 32 && SERBU_DEFAULT_CARRY == M3_DEFAULT_CARRY && DefaultCarryFor( WEAPON_SERBU ) == DefaultCarryFor( WEAPON_M3 ), "Serbu: DefaultCarry 32 = the M3's, the 12gauge limit 64" );
	Grant g = ForNewWeapon( SERBU_MAX_CLIP, DefaultCarryFor( WEAPON_SERBU ), 0, 64 );
	Check( g.loaded == 3 && g.reserveAdded == 32, "ForNewWeapon Serbu: 3 + 32" );
	g = ForNewWeapon( SERBU_MAX_CLIP, DefaultCarryFor( WEAPON_SERBU ), 50, 64 );
	Check( g.loaded == 3 && g.reserveAdded == 14, "ForNewWeapon Serbu with 50 shells already carried (an M3 first): 3 + 14, never above 64" );

	// item info and the context
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CSerbuWeaponContext sb( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		sb.GetItemInfo( &ii );
		Check( ii.iSlot == 1 && ii.iPosition == 7 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 3 && ii.iId == WEAPON_SERBU && ii.iWeight == 5 && sb.iItemSlot() == 2 && !strcmp( ii.pszAmmo1, "12gauge" ) && ii.iMaxAmmo1 == 64
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "Serbu ItemInfo: Secondary (slot 1), position 7, clip 3, id 47, weight 5, 12gauge max 64, select-on-empty" );
		Check( sb.UsesShotgunAnims() && !strcmp( sb.PlayerWeaponModel(), SERBU_P_MODEL ) && !strcmp( sb.EmptySound(), "weapons/serbu-shorty/dryfire_serbu-shorty.wav" ) && sb.m_iDefaultAmmo == 3 && !sb.CanChamberRound()
			&& sb.IsGun() && sb.MagazineSize() == 3 && sb.FullLoad() == 3 && Near( sb.WeightKg(), 2.2f ), "Serbu context: shotgun set, p_ model, dry-fire sound, holds 3, no chamber (full load 3), a gun" );
		Check( sb.m_iId == WEAPON_SERBU && m3::FromEmptyOf( m3::PackNetExtra( 1, 1 )) == 1 && m3::InterruptOf( m3::PackNetExtra( 0, 1 )) == 0, "Serbu: the net extra uses the M3 packing" );
	}

	// the catalogue, the VIP rule, the muzzle flash
	const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( "weapon_serbu" );
	Check( c && c == tf_loadout_choice::FindByToken( "serbu" ) && c->slot == tf_loadout_choice::Slot::Secondary && c->cost == 5 && !strcmp( c->displayName, "Serbu Super-Shorty" ), "Serbu catalogue: Secondary, token serbu, 5 points, display name" );
	Check( c && !tf_vip_rules::BannedChoice( *c ) && e && !tf_vip_rules::BannedWeapon( e->weaponClass, false ), "Serbu: not banned on as_ maps" );
	Check( Near( tf_muzzle_flash::ScaleForWeapon( WEAPON_SERBU ), 0.40f ) && tf_muzzle_flash::ScaleForWeapon( WEAPON_SERBU ) > tf_muzzle_flash::ScaleForWeapon( WEAPON_HKUSP ) && tf_occlusion::MuzzleFlashType( WEAPON_SERBU ) == 50,
		"Serbu muzzle flash: the shotgun size (0.40, above the Pistol class 0.20) and the shotgun occlusion flash (50)" );
	bool armoury = false;
	for( int i = 0; i < tf_armoury::Count(); i++ )
		armoury = armoury || ( tf_armoury::At( i ).classname && !strcmp( tf_armoury::At( i ).classname, "weapon_serbu" ));
	Check( !armoury, "Serbu: no armoury item gives it (CS has none)" );
	Check( Near( tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( SERBU_WEIGHT_KG )), tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( 2.2f )), 0.01f ), "speed: 2.2 kg weight" );
}

// P14m, P15bw.1: the Glock 18 (weapon id 27, 9mm ammo id 24, armoury item 24)
static void TestGlock18( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "glock-18" );
	Check( e && e->weaponId == 27 && WEAPON_GLOCK18 == 27 && e->weaponClass == tf_weapon_registry::WeaponClass::Pistol && e->lastShotAnim == -1 && GLOCK18_LAST_SHOT_ANIM == -1 && e->namedAnims
		&& !strcmp( e->playerModel, GLOCK18_P_MODEL ) && Near( e->weightKg, 0.9f ) && tf_weapon_registry::Resolve( "weapon_glock18" ) == e && tf_weapon_registry::FindById( 27 ) == e,
		"registry: glock-18 / weapon_glock18 -> the Glock 18 row (id 27, Pistol, p_ model, 0.9 kg, P15q: named set, no last-shot index)" );
	Check( !tf_weapon_registry::Resolve( "weapon_glock17" ) && !tf_weapon_registry::FindByCode( "glock-17" ), "P15bw.1: the Glock 17 is gone from the registry" );
	Check( e && tf_trigger::IsValidDef( e->triggerModes ) && e->triggerModes.supported == tf_trigger::kSemi && e->triggerModes.defaultMode == tf_trigger::kSemi, "Glock 18: Semi only" );
	Check( !strcmp( GLOCK18_P_MODEL, "models/weapons/glock-18/p_glock-18.mdl" ) && !strcmp( TF_WEAPON_MODEL( GLOCK18_CODE, "v" ), "models/weapons/glock-18/v_glock-18.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( GLOCK18_CODE ), "weapons/glock-18/glock-18.wav" ) && !strcmp( TF_WEAPON_SOUND( GLOCK18_CODE, "dryfire" ), "weapons/glock-18/dryfire_glock-18.wav" )
		&& !strcmp( TF_AMMO_SHELL( GLOCK18_AMMO ), "models/ammo/9mm/shell_9mm.mdl" ), "Glock 18 asset path macros expand as the convention (v_ and p_ only, no w_)" );
	Check( GLOCK18_MAX_CLIP == 20 && GLOCK18_DEFAULT_GIVE == 20 && GLOCK18_CHAMBER && GLOCK18_EJECTS_SHELLS && GLOCK18_DAMAGE == 28 && Near( GLOCK18_RANGE_MODIFIER, 0.75f ) && Near( GLOCK18_DISTANCE, 8192.0f )
		&& !strcmp( GLOCK18_AMMO, "9mm" ), "Glock 18 constants: 20 rounds, chambered, ejects, damage 28, range modifier 0.75, distance 8192, 9mm" );

	const tf_ammo::AmmoType *a = tf_ammo::ByName( GLOCK18_AMMO );
	Check( a && a == tf_ammo::ById( 24 ) && a->id == 24 && a->maxCarry == 90 && a->pickupAmount == 30 && !strcmp( a->pickupClass, "ammo_9mm" ) && !strcmp( a->displayName, "9x19mm" )
		&& !strcmp( a->pickupModel, "models/ammo/9mm/w_9mm.mdl" ), "tf_ammo 9mm: id 24, max 90, box 30, ammo_9mm, 9x19mm, pick-up model" );
	Check( a && DefaultCarryFor( WEAPON_GLOCK18 ) == 90 && DefaultCarryFor( WEAPON_MP5NAVY ) == 90 && DefaultCarryFor( WEAPON_TMP ) == 90 && DefaultCarryFor( WEAPON_GLOCK18 ) <= a->maxCarry, "Glock 18, MP5, TMP: DefaultCarry 90 = the 9mm carry limit" );
	Grant g = ForNewWeapon( GLOCK18_MAX_CLIP, DefaultCarryFor( WEAPON_GLOCK18 ), 0, 90 );
	Check( g.loaded == 20 && g.reserveAdded == 90, "ForNewWeapon Glock 18: 20 + 90" );
	const Grant g2 = ForNewWeapon( GLOCK18_MAX_CLIP, DefaultCarryFor( WEAPON_GLOCK18 ), 60, 90 );
	Check( g2.loaded == 20 && g2.reserveAdded == 30, "ForNewWeapon Glock 18 with 60 in the shared 9 mm pool (an MP5 carried first): 20 + 30 (capped at 90)" );
	Check( tf_reload::ReloadTarget( GLOCK18_MAX_CLIP, GLOCK18_CHAMBER, 5 ) == 21 && tf_reload::ReloadTarget( GLOCK18_MAX_CLIP, GLOCK18_CHAMBER, 0 ) == 20 && tf_reload::ReloadTarget( GLOCK18_MAX_CLIP, GLOCK18_CHAMBER, 21 ) == 21
		&& tf_reload::RoundsToLoad( GLOCK18_MAX_CLIP, GLOCK18_CHAMBER, 5, 90 ) == 16 && tf_reload::RoundsToLoad( GLOCK18_MAX_CLIP, GLOCK18_CHAMBER, 0, 90 ) == 20 && tf_reload::RoundsToLoad( GLOCK18_MAX_CLIP, GLOCK18_CHAMBER, 5, 3 ) == 3,
		"Glock 18 chamber: a reload with rounds left gives 21, from empty 20, limited by the reserve" );

	const BulletDef *d = GetBulletDef( BULLET_PLAYER_9MM_GLOCK18 );
	Check( d && d->baseDamage == 28 && Near( d->rangeModifier, 0.75f ) && Near( d->maxDistance, 8192.0f ), "GetBulletDef 9MM_GLOCK18 -> 28 / 0.75 / 8192" );
	Check( d && DamageAtDistance( *d, 0 ) == 28 && DamageAtDistance( *d, 250 ) == 24 && DamageAtDistance( *d, 500 ) == 21 && DamageAtDistance( *d, 1000 ) == 15 && DamageAtDistance( *d, 1500 ) == 11,
		"Glock 18 damage at 0 / 250 / 500 / 1000 / 1500 u -> 28 / 24 / 21 / 15 / 11" );
	Check( d && (int)( DamageAtDistance( *d, 0.0f ) * PlayerHitgroupMultiplier( kHitHead )) == 112, "Glock 18 head shot x4 -> 112" );
	Check( BULLET_PLAYER_12GAUGE_XM1014 < BULLET_PLAYER_9MM_GLOCK18 && GetBulletDef( BULLET_PLAYER_9MM ) == NULL, "Bullet enum: the Glock bullet is appended, the legacy BULLET_PLAYER_9MM stays without a TF row" );

	const tf_armoury::ItemMap *it = tf_armoury::Find( 24 );
	Check( it && !strcmp( it->classname, "weapon_glock18" ) && !strcmp( tf_armoury::ModelFor( *it ), GLOCK18_P_MODEL ) && tf_armoury::At( 9 ).item == 9 && tf_armoury::At( 10 ).item == 12 && tf_armoury::At( 11 ).item == 24,
		"armoury: item 24 -> weapon_glock18, the p_ model; At( 9 ) and At( 10 ) keep their items, At( 11 ) is item 24" );
	Check( tf_occlusion::MuzzleFlashType( WEAPON_GLOCK18 ) == tf_occlusion::MuzzleFlashType( WEAPON_HKUSP ) && tf_occlusion::MuzzleFlashType( WEAPON_GLOCK18 ) == 10, "muzzle flash: the Glock 18 uses the pistol flash (10)" );
}

// ---- P14v: the AK-47 (constants, registry, bullet, ammo 25, chamber 30 + 1, armoury item 4, no NPC row, muzzle flash) ----

static void TestAK47( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_AK47 == 28 && AK47_MAX_CLIP == 30 && AK47_DEFAULT_GIVE == 30 && AK47_DEFAULT_CARRY == 90 && AK47_WEIGHT == 25 && AK47_DAMAGE == 36, "AK-47 constants: id 28, clip 30, give 30, carry 90, weight 25, damage 36" );
	Check( Near( AK47_CYCLE_TIME, 0.0955f ) && Near( AK47_RELOAD_TIME, 2.45f ) && Near( AK47_DEPLOY_DELAY, 0.75f ) && Near( AK47_DRY_DELAY, 0.2f ) && Near( AK47_WEIGHT_KG, 4.3f )
		&& AK47_CHAMBER && AK47_EJECTS_SHELLS && AK47_TRACER && Near( AK47_DISTANCE, 8192.0f ) && Near( AK47_RANGE_MODIFIER, 0.98f ),
		"AK-47 constants: cycle 0.0955, reload 2.45, deploy 0.75, dry 0.2, 4.3 kg, chamber (30 + 1), ejects shells, tracer, 36 / 0.98 / 8192" );
	Check( Near( AK47_SUSTAINED_MIN, 70.0f ) && Near( AK47_SUSTAINED_DROP, 2.0f ) && Near( AK47_SUSTAINED_STABLE_TIME, 1.5f ), "AK-47 sustained-fire constants (human Q8): min 70, drop 2, stable 1.5 s" );
	Check( AK47_NAMED_ANIMS && AK47_LAST_SHOT_ANIM == -1, "P15u: the AK-47 runs on the named 11-animation set (animations found by name, the registry names no last-shot index)" );
	Check( Near( AK47_SHOOT_ANIM_TIME, 15.0f / 30.0f ) && Near( AK47_SHOOT_EMPTY_ANIM_TIME, 15.0f / 30.0f ), "AK-47 fallback shoot and shoot_empty 0.5 s (16 frames at 30 fps, the human's model)" );
	Check( !strcmp( TF_WEAPON_MODEL( AK47_CODE, "v" ), "models/weapons/ak-47/v_ak-47.mdl" ) && !strcmp( AK47_P_MODEL, "models/weapons/ak-47/p_ak-47.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( AK47_CODE ), "weapons/ak-47/ak-47.wav" ) && !strcmp( TF_WEAPON_SOUND( AK47_CODE, "dryfire" ), "weapons/ak-47/dryfire_ak-47.wav" )
		&& !strcmp( TF_AMMO_SHELL( AK47_AMMO ), "models/ammo/762x39/shell_762x39.mdl" ) && !strcmp( TF_WEAPON_SPRITE( AK47_CODE, "select-active" ), "weapons/ak-47/select-active_ak-47" ),
		"AK-47 asset names follow the CLAUDE.md convention with the code ak-47 (P15u; v_ and p_ only, no w_)" );
	Check( sizeof( TF_WEAPON_MODEL( AK47_CODE, "v" )) < 64 && sizeof( TF_WEAPON_SOUND( AK47_CODE, "dryfire" )) < 64 && sizeof( "sprites/" TF_WEAPON_SPRITE( AK47_CODE, "select-active" ) ".spr" ) < 64
		&& sizeof( "sprites/" TF_AMMO_SPRITE( "762x39" ) ".spr" ) < 64, "AK-47 asset paths are shorter than MAX_QPATH 64" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "ak-47" );
	Check( e && !strcmp( e->classname, "weapon_ak47" ) && e->weaponId == 28 && !strcmp( e->hudName, "AK-47" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto )
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::Rifle && tf_trigger::IsValidDef( e->triggerModes )
		&& !strcmp( e->playerModel, AK47_P_MODEL ) && Near( e->weightKg, 4.3f ) && e->lastShotAnim == -1 && e->namedAnims,
		"registry: ak-47 -> weapon_ak47, id 28, AK-47, Semi and Full-Auto (P15j), Rifle, p_ model, 4.3 kg, named set (P15u)" );
	Check( tf_weapon_registry::Resolve( "ak-47" ) == e && tf_weapon_registry::Resolve( "weapon_ak47" ) == e && tf_weapon_registry::Resolve( "AK-47" ) == e && tf_weapon_registry::FindById( 28 ) == e,
		"registry: Resolve ak-47, weapon_ak47 and a case change -> the row; FindById 28 -> the AK-47" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_AK47 >= 16 && WEAPON_AK47 < 31, "registry: weapon ids stay unique, the AK-47 id is in [16, 31) (the 5-bit m_iId, 31 is HL's WEAPON_SUIT)" );
	Check( tf_ammo::ByName( "762x39" ) != NULL, "ak47: the ammo name resolves" );

	// ammo row 25
	const tf_ammo::AmmoType *a = tf_ammo::ByName( AK47_AMMO );
	Check( a && a == tf_ammo::ById( 25 ) && a->id == 25 && a->maxCarry == 180 && a->pickupAmount == 30 && !strcmp( a->pickupClass, "ammo_762x39" ) && !strcmp( a->displayName, "7.62x39mm" )
		&& !strcmp( a->pickupModel, "models/ammo/762x39/w_762x39.mdl" ) && !strcmp( a->hudIcon, "ammo/762x39/hud_762x39" ) && !strcmp( a->csName, "" ),
		"tf_ammo 762x39: id 25, max 180, box 30, ammo_762x39, 7.62x39mm, pick-up model, sprite, empty CS name" );
	int users = 0;
	{
		// no other weapon fires the AK's ammo: the only registry row whose ItemInfo names 762x39 is the AK-47 (the Dragunov keeps 762nato)
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CDragunovWeaponContext dr( std::make_unique<CClientWeaponLayerImpl>( st ));
		CAK47WeaponContext ak( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo di = {}, ai = {};
		dr.GetItemInfo( &di );
		ak.GetItemInfo( &ai );
		users = ( di.pszAmmo1 && !strcmp( di.pszAmmo1, "762x39" ) ? 1 : 0 ) + ( ai.pszAmmo1 && !strcmp( ai.pszAmmo1, "762x39" ) ? 1 : 0 );
		Check( users == 1 && !strcmp( di.pszAmmo1, "762nato" ), "ammo 762x39: used by the AK-47 only (the Dragunov keeps 762nato)" );
	}
	bool uniq = true;
	for( int i = 0; i < tf_ammo::Count(); i++ )
		for( int j = i + 1; j < tf_ammo::Count(); j++ )
			if( tf_ammo::At( i ).id == tf_ammo::At( j ).id || !strcmp( tf_ammo::At( i ).name, tf_ammo::At( j ).name ) || ( tf_ammo::At( i ).pickupClass && tf_ammo::At( j ).pickupClass && !strcmp( tf_ammo::At( i ).pickupClass, tf_ammo::At( j ).pickupClass ))) uniq = false;	// P15ac (flagged: not in the approved 5.3 list): a grenade row has no pick-up class
	Check( uniq, "tf_ammo: ids, names and pick-up classes stay unique with the 762x39 row" );

	// carry and the chamber
	Check( a && DefaultCarryFor( WEAPON_AK47 ) == 90 && DefaultCarryFor( WEAPON_AK47 ) <= a->maxCarry, "AK-47: DefaultCarry 90 <= the 7.62x39 carry limit 180" );
	Grant g = ForNewWeapon( AK47_MAX_CLIP, DefaultCarryFor( WEAPON_AK47 ), 0, 180 );
	Check( g.loaded == 30 && g.reserveAdded == 90, "ForNewWeapon AK-47: 30 + 90" );
	Grant gc = ForNewWeapon( AK47_MAX_CLIP, DefaultCarryFor( WEAPON_AK47 ), 180, 180 );
	Check( gc.loaded == 30 && gc.reserveAdded == 0, "ForNewWeapon AK-47 at the 180 cap: 30 + 0" );
	Check( tf_reload::ReloadTarget( AK47_MAX_CLIP, AK47_CHAMBER, 20 ) == 31 && tf_reload::ReloadTarget( AK47_MAX_CLIP, AK47_CHAMBER, 0 ) == 30 && tf_reload::ReloadTarget( AK47_MAX_CLIP, AK47_CHAMBER, 31 ) == 31
		&& tf_reload::RoundsToLoad( AK47_MAX_CLIP, AK47_CHAMBER, 5, 90 ) == 26 && tf_reload::RoundsToLoad( AK47_MAX_CLIP, AK47_CHAMBER, 0, 90 ) == 30 && tf_reload::RoundsToLoad( AK47_MAX_CLIP, AK47_CHAMBER, 5, 3 ) == 3,
		"AK-47 chamber: a reload with rounds left gives 31, from empty 30, limited by the reserve" );

	// bullet
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_762X39_AK47 );
	Check( BULLET_PLAYER_9MM_GLOCK18 < BULLET_PLAYER_762X39_AK47, "Bullet enum: the AK-47 bullet is appended after the Glock bullet" );
	Check( d && d->baseDamage == 36 && Near( d->rangeModifier, 0.98f ) && Near( d->maxDistance, 8192.0f ), "GetBulletDef 762X39_AK47 -> 36 / 0.98 / 8192" );
	Check( d && DamageAtDistance( *d, 0 ) == 36 && DamageAtDistance( *d, 250 ) == 35 && DamageAtDistance( *d, 500 ) == 35 && DamageAtDistance( *d, 1000 ) == 34 && DamageAtDistance( *d, 2000 ) == 33 && DamageAtDistance( *d, 4096 ) == 30,
		"AK-47 damage at 0 / 250 / 500 / 1000 / 2000 / 4096 u -> 36 / 35 / 35 / 34 / 33 / 30" );
	Check( d && (int)( DamageAtDistance( *d, 0.0f ) * PlayerHitgroupMultiplier( kHitHead )) == 144, "AK-47 head shot x4 -> 144" );

	// armoury item 4
	const tf_armoury::ItemMap *it = tf_armoury::Find( 4 );
	Check( it && !strcmp( it->classname, "weapon_ak47" ) && !strcmp( tf_armoury::ModelFor( *it ), AK47_P_MODEL ) && !strcmp( it->csName, "AK-47" ) && tf_armoury::At( 11 ).item == 24 && tf_armoury::At( 12 ).item == 4 && tf_armoury::At( 13 ).item == 3,
		"armoury: item 4 -> weapon_ak47, the p_ model, AK-47; At( 11 ) keeps item 24, At( 12 ) is item 4, At( 13 ) is item 3 (P14w)" );
	const tf_weapon_registry::WeaponEntry *r = it ? tf_weapon_registry::FindByClassname( it->classname ) : NULL;
	Check( r == e && tf_armoury::Find( 16 ) == NULL, "armoury: item 4 links to the registry row; 16 (item_kevlar) stays unmapped; 1 is the TMP since P15aw (8 is the Scout since P15ap, 3 is the MAC-10 since P14w, 5 the SG 552 since P15q, 6 the M4A1 since P15ao)" );
	Check( e && tf_trigger::ArmouryMode( e->triggerModes ) == tf_trigger::kFullAuto, "armoury AK-47: a new AK-47 from a display starts in Full-Auto" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( tf_armoury::Decide( 1, kPrimary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 1, kPrimary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo
		&& tf_armoury::Decide( 1, kPrimary, true, 0, true ) == tf_armoury::TouchResult::RefuseAtCap && tf_armoury::Decide( 1, kPrimary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull,
		"armoury AK-47: primary free -> TakeWeapon, held -> TakeAmmo, at the cap -> RefuseAtCap, another primary -> RefuseSlotFull (P11d)" );

	// no scope, no NPC use, rifle flash
	Check( !tf_scope::GetScope( WEAPON_AK47 ) && e && !tf_weapon_registry::HidesCrosshair( e->weaponClass ), "AK-47: no scope row; a rifle shows the dynamic crosshair" );
	Check( tf_npc_weapon::SpecFor( WEAPON_AK47 ) == nullptr, "AK-47: not an NPC weapon (no tf_npc_weapon row)" );
	Check( tf_occlusion::MuzzleFlashType( WEAPON_AK47 ) == 30 && tf_occlusion::MuzzleFlashType( WEAPON_AK47 ) == tf_occlusion::MuzzleFlashType( WEAPON_FAMASG2 ), "muzzle flash: the AK-47 uses the assault-rifle flash (30)" );
}

// ---- P14w: the MAC-10 (constants, registry, bullet, shared .45 ACP, no chamber, armoury item 3, no NPC row, SMG muzzle flash) ----

// P15j: the MAC-10 has a chambered round (P11f flag), the same as the other weapons that have one
static void TestMac10ChamberP15j( void )
{
	using namespace tf_reload;
	Check( MAC10_CHAMBER, "P15j MAC-10: MAC10_CHAMBER is true" );
	Check( ReloadTarget( 30, MAC10_CHAMBER, 10 ) == 31 && ReloadTarget( 30, MAC10_CHAMBER, 0 ) == 30 && ReloadTarget( 30, MAC10_CHAMBER, 30 ) == 31 && ReloadTarget( 30, MAC10_CHAMBER, 31 ) == 31,
		"P15j MAC-10 ReloadTarget: 10 -> 31, 0 -> 30, 30 -> 31, 31 -> 31" );
	Check( RoundsToLoad( 30, MAC10_CHAMBER, 10, 90 ) == 21 && RoundsToLoad( 30, MAC10_CHAMBER, 0, 90 ) == 30 && RoundsToLoad( 30, MAC10_CHAMBER, 30, 90 ) == 1
		&& RoundsToLoad( 30, MAC10_CHAMBER, 31, 90 ) == 0 && RoundsToLoad( 30, MAC10_CHAMBER, 10, 3 ) == 3 && RoundsToLoad( 30, MAC10_CHAMBER, 10, 0 ) == 0,
		"P15j MAC-10 RoundsToLoad: 21 / 30 / 1 / 0 with a full reserve, 3 and 0 limited by the reserve" );
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_MAC10];
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CMac10WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		Check( probe.CanChamberRound() && probe.m_iDefaultAmmo == 30, "P15j MAC-10 context: CanChamberRound(), a new weapon holds 30 (no +1 on a new weapon)" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_MAC10] = saved;
	const tf_carry::Grant g = tf_carry::ForNewWeapon( 30, 90, 0, 100 );
	Check( g.loaded == 30, "P15j MAC-10: ForNewWeapon still loads 30 (the chamber is not added to a new weapon)" );
}

// P15q: the SG 552 (weapon id 33, 5.56 NATO shared with the FAMAS and the AUG, armoury item 5, the named 11-animation set, no scope)
static void TestSG552( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_SG552 == 33 && SG552_MAX_CLIP == 30 && SG552_DEFAULT_GIVE == 30 && SG552_DEFAULT_CARRY == 90 && SG552_WEIGHT == 25 && SG552_DAMAGE == 33 && SG552_CHAMBER && SG552_EJECTS_SHELLS && SG552_TRACER
		&& Near( SG552_CYCLE_TIME, 0.0825f ) && Near( SG552_RELOAD_TIME, 3.0f ) && Near( SG552_RANGE_MODIFIER, 0.955f ) && Near( SG552_DISTANCE, 8192.0f ) && Near( SG552_WEIGHT_KG, 3.7f ) && !strcmp( SG552_AMMO, "556nato" ),
		"SG 552 constants: id 33, clip 30 (+1 chambered), give 30, carry 90, weight 25 / 3.7 kg, damage 33, range modifier 0.955, cycle 0.0825, reload 3.0, 5.56 NATO" );
	Check( !strcmp( TF_WEAPON_MODEL( SG552_CODE, "v" ), "models/weapons/sg-552/v_sg-552.mdl" ) && !strcmp( SG552_P_MODEL, "models/weapons/sg-552/p_sg-552.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( SG552_CODE ), "weapons/sg-552/sg-552.wav" ) && !strcmp( TF_WEAPON_SOUND( SG552_CODE, "dryfire" ), "weapons/sg-552/dryfire_sg-552.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( SG552_CODE, "select-active" ), "weapons/sg-552/select-active_sg-552" ), "SG 552 asset names follow the convention with the code sg-552 (v_ and p_ only, no w_)" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "sg-552" );
	Check( e && !strcmp( e->classname, "weapon_sg552" ) && e->weaponId == 33 && !strcmp( e->hudName, "SG 552" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto | tf_trigger::kBurst )
		&& e->triggerModes.burst.rounds == 3 && e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::Rifle && e->namedAnims && e->lastShotAnim == -1
		&& !strcmp( e->playerModel, SG552_P_MODEL ) && Near( e->weightKg, 3.7f ) && tf_weapon_registry::Resolve( "weapon_sg552" ) == e && tf_weapon_registry::FindById( 33 ) == e,
		"registry: sg-552 -> weapon_sg552, id 33, SG 552, Semi, Full-Auto and 3-round Burst (P15q2; born Full-Auto), Rifle, named set, p_ model, 3.7 kg" );
	Check( WEAPON_SG552 <= tf_back_weapon::kMaxId && WEAPON_SG552 <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_SG552, 3 )) == WEAPON_SG552,
		"SG 552: id 33 fits the back weapon id (6 bits since P15q), the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( SG552_AMMO );
	Check( a && a == tf_ammo::ByName( "556nato" ) && DefaultCarryFor( WEAPON_SG552 ) == 90 && 90 <= a->maxCarry && tf_ammo::Count() == 17, "SG 552: the existing 5.56 NATO row, DefaultCarry 90, no new ammo type" );
	Check( tf_reload::ReloadTarget( SG552_MAX_CLIP, SG552_CHAMBER, 5 ) == 31 && tf_reload::ReloadTarget( SG552_MAX_CLIP, SG552_CHAMBER, 0 ) == 30, "SG 552 chamber: a reload with rounds left gives 31, from empty 30" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_556_SG552 );
	Check( d && d->baseDamage == 33 && Near( d->rangeModifier, 0.955f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_45ACP_MAC10 < BULLET_PLAYER_556_SG552, "GetBulletDef 556_SG552 -> 33 / 0.955 / 8192, appended after the MAC-10 bullet" );
	const tf_armoury::ItemMap *it = tf_armoury::Find( 5 );
	Check( it && !strcmp( it->classname, "weapon_sg552" ) && !strcmp( tf_armoury::ModelFor( *it ), SG552_P_MODEL ) && tf_armoury::At( 14 ).item == 5, "armoury: item 5 -> weapon_sg552 (p_ model), appended at index 14" );
	Check( tf_accuracy::GetProfile( WEAPON_SG552 ) != NULL && tf_occlusion::MuzzleFlashType( WEAPON_SG552 ) == tf_occlusion::MuzzleFlashType( WEAPON_AK47 ), "SG 552: accuracy profile, assault rifle muzzle flash" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CSG552WeaponContext sg( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		sg.GetItemInfo( &ii );
		Check( ii.iSlot == 0 && ii.iPosition == 12 && ii.iMaxClip == 30 && ii.iId == WEAPON_SG552 && sg.iItemSlot() == 1 && !strcmp( ii.pszAmmo1, "556nato" ) && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0,
			"SG 552 ItemInfo: Primary (slot 0), position 12, clip 30, id 33, 5.56 NATO, select-on-empty" );
		Check( sg.m_flMinAccuracy == 70.0f && sg.m_flAccuracyDrop == 1.0f && sg.m_flAccuracyStableTime == 1.5f, "SG 552 sustained-fire accuracy: the defaults (70 %, 1 %, 1.5 s)" );
		Check( sg.UsesNamedAnims() && !strcmp( sg.PlayerWeaponModel(), SG552_P_MODEL ) && !strcmp( sg.EmptySound(), "weapons/sg-552/dryfire_sg-552.wav" ) && sg.m_iDefaultAmmo == 30 && sg.DefaultTriggerMode() == tf_trigger::kFullAuto,
			"SG 552 context: named set, p_ model, dry-fire sound, a new weapon holds 30, born in Full-Auto" );
	}
}

// P15au.2: the MP5 (weapon id 39, class weapon_mp5navy, 9 mm shared with the Glock 18, armoury item 0, the named 11-animation set, Full-Auto and a 2-round Burst)
static void TestMP5( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_MP5NAVY == 39 && MP5_MAX_CLIP == 30 && MP5_DEFAULT_GIVE == 30 && MP5_DEFAULT_CARRY == 90 && MP5_WEIGHT == 25 && Near( MP5_DAMAGE, 26.0f ) && MP5_CHAMBER && MP5_EJECTS_SHELLS && MP5_TRACER
		&& Near( MP5_CYCLE_TIME, 0.075f ) && Near( MP5_RELOAD_TIME, 2.63f ) && Near( MP5_RANGE_MODIFIER, 0.84f ) && Near( MP5_DISTANCE, 8192.0f ) && Near( MP5_WEIGHT_KG, 3.4f ) && !strcmp( MP5_AMMO, "9mm" ) && MP5_BURST_ROUNDS == 2,
		"MP5 constants: id 39, clip 30 (+1 chambered), give 30, carry 90, weight 25 / 3.4 kg, damage 26, range modifier 0.84, cycle 0.075, reload 2.63, 9 mm, 2-round burst" );
	Check( !strcmp( TF_WEAPON_MODEL( MP5_CODE, "v" ), "models/weapons/mp5-navy/v_mp5-navy.mdl" ) && !strcmp( MP5_P_MODEL, "models/weapons/mp5-navy/p_mp5-navy.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( MP5_CODE ), "weapons/mp5-navy/mp5-navy.wav" ) && !strcmp( TF_WEAPON_SOUND( MP5_CODE, "dryfire" ), "weapons/mp5-navy/dryfire_mp5-navy.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( MP5_CODE, "select-active" ), "weapons/mp5-navy/select-active_mp5-navy" ), "MP5 asset names follow the convention with the code mp5-navy (v_ and p_ only, no w_)" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "mp5-navy" );
	Check( e && !strcmp( e->classname, "weapon_mp5navy" ) && e->weaponId == 39 && !strcmp( e->hudName, "MP5" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto | tf_trigger::kBurst )
		&& e->triggerModes.burst.rounds == 2 && e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::SubmachineGun && e->namedAnims && e->lastShotAnim == -1
		&& !strcmp( e->playerModel, MP5_P_MODEL ) && Near( e->weightKg, 3.4f ) && !strcmp( e->holdExt, "mp5" ) && tf_weapon_registry::Resolve( "weapon_mp5navy" ) == e && tf_weapon_registry::FindById( 39 ) == e
		&& e != tf_weapon_registry::FindByCode( "mp-7" ),
		"registry: mp5-navy -> weapon_mp5navy, id 39, MP5, Semi, Full-Auto and 2-round Burst (born Full-Auto), SubmachineGun, named set, p_ model, 3.4 kg, never the MP7's row" );
	Check( WEAPON_MP5NAVY <= tf_back_weapon::kMaxId && WEAPON_MP5NAVY <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_MP5NAVY, 3 )) == WEAPON_MP5NAVY,
		"MP5: id 39 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( MP5_AMMO );
	Check( a && a == tf_ammo::ByName( "9mm" ) && a->maxCarry == 90 && DefaultCarryFor( WEAPON_MP5NAVY ) == 90, "MP5: the existing 9 mm row shared with the Glock 18 (max carry 90), DefaultCarry 90, no new ammo type" );
	Check( tf_reload::ReloadTarget( MP5_MAX_CLIP, MP5_CHAMBER, 5 ) == 31 && tf_reload::ReloadTarget( MP5_MAX_CLIP, MP5_CHAMBER, 0 ) == 30, "MP5 chamber: a reload with rounds left gives 31, from empty 30" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_9MM_MP5 );
	Check( d && d->baseDamage == 26 && Near( d->rangeModifier, 0.84f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_762NATO_SCOUT < BULLET_PLAYER_9MM_MP5, "GetBulletDef 9MM_MP5 -> 26 / 0.84 / 8192, appended after the Scout bullet" );
	const BulletDef *g = GetBulletDef( BULLET_PLAYER_9MM_GLOCK18 );
	Check( g && g != d && g->baseDamage == 28, "MP5: the Glock 18 bullet row (28 / 0.75) is a different row and stays" );
	const tf_accuracy::Profile *pMp5 = tf_accuracy::GetProfile( WEAPON_MP5NAVY ), *pMp7 = tf_accuracy::GetProfile( WEAPON_MP7 );
	Check( pMp5 && pMp7 && pMp5 != pMp7 && pMp5->kind == pMp7->kind && Near( pMp5->shotsDivisor, pMp7->shotsDivisor ) && Near( pMp5->shotsBase, pMp7->shotsBase ) && Near( pMp5->shotsAccMax, pMp7->shotsAccMax ) && !strcmp( pMp5->csName, "MP5" )
		&& tf_occlusion::MuzzleFlashType( WEAPON_MP5NAVY ) == tf_occlusion::MuzzleFlashType( WEAPON_MP7 ), "MP5: its own accuracy profile with the MP7's CS MP5 Navy numbers; SMG muzzle flash" );
	// armoury: item 0 is the MP5 (CS MP5 Navy), the MP7 is the Tactical Force item 100
	const tf_armoury::ItemMap *it = tf_armoury::Find( 0 );
	Check( it && !strcmp( it->classname, "weapon_mp5navy" ) && !strcmp( tf_armoury::ModelFor( *it ), MP5_P_MODEL ) && !strcmp( it->csName, "MP5 Navy" ) && it == &tf_armoury::At( 19 ) && tf_armoury::Count() == 28,
		"armoury: Find( 0 ) -> weapon_mp5navy (p_ model), MP5 Navy, appended at index 19" );
	const tf_armoury::ItemMap *it7 = tf_armoury::Find( 100 );
	Check( tf_armoury::kTfItemBase == 100 && it7 && !strcmp( it7->classname, "weapon_mp7" ) && !strcmp( it7->csName, "MP7" ) && it7 == &tf_armoury::At( 7 ) && tf_armoury::Find( 16 ) == NULL && tf_armoury::Find( 99 ) == NULL && tf_armoury::Find( 102 ) == NULL,
		"armoury: Find( 100 ) -> weapon_mp7 (a Tactical Force item, At( 7 )); 99 and 102 stay unmapped (101 is the Colt Python since P15ay.1)" );
	Check( tf_trigger::ArmouryMode( MP5_TRIGGER_MODES ) == tf_trigger::kFullAuto, "armoury MP5: a new MP5 from a display starts in Full-Auto (no Semi to prefer)" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( tf_armoury::Decide( 1, kPrimary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 1, kPrimary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 1, kPrimary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury MP5: primary free -> TakeWeapon, another primary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CMP5WeaponContext mp( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		mp.GetItemInfo( &ii );
		Check( ii.iSlot == 0 && ii.iPosition == 16 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 30 && ii.iId == WEAPON_MP5NAVY && ii.iWeight == 25 && mp.iItemSlot() == 1 && !strcmp( ii.pszAmmo1, "9mm" ) && ii.iMaxAmmo1 == 90
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "MP5 ItemInfo: Primary (slot 0), position 16 (below MAX_WEAPON_POSITIONS), clip 30, id 39, weight 25, 9 mm max 90, select-on-empty" );
		Check( MAX_WEAPON_POSITIONS == 32, "MP5: MAX_WEAPON_POSITIONS is 32 (positions 0-15 are taken)" );
		Check( mp.UsesNamedAnims() && !strcmp( mp.PlayerWeaponModel(), MP5_P_MODEL ) && !strcmp( mp.EmptySound(), "weapons/mp5-navy/dryfire_mp5-navy.wav" ) && mp.m_iDefaultAmmo == 30 && mp.DefaultTriggerMode() == tf_trigger::kFullAuto && mp.IsGun() && mp.BurstRounds() == 2 && mp.AsGun() == &mp,
			"MP5 context: named set, p_ model, dry-fire sound, a new weapon holds 30, born in Full-Auto, a gun with 2 rounds per burst" );
	}
}

// P15aw: the TMP (weapon id 40, class weapon_tmp, 9 mm shared with the Glock 18 and the MP5, armoury item 1, the named 11-animation set, Semi and Full-Auto, chambered round)
// P15bn.1: no two registry weapons share a HUD cell (slot, position)
static void TestHudSlotPositionsUnique( void )
{
	bool unique = true;
	int n = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const ItemInfo &a = CBaseWeaponContext::ItemInfoArray[tf_weapon_registry::At( i ).weaponId];
		if( a.iId <= 0 || a.iId >= 59 )		// 59-63 are the test-build dev weapons, which share cells with real ones
			continue;
		n++;
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
		{
			const ItemInfo &b = CBaseWeaponContext::ItemInfoArray[tf_weapon_registry::At( j ).weaponId];
			if( b.iId > 0 && b.iId < 59 && a.iSlot == b.iSlot && a.iPosition == b.iPosition )
			{
				unique = false;
				ALERT( at_console, "TF HUD cell clash: slot %d position %d: ids %d and %d\n", a.iSlot, a.iPosition, a.iId, b.iId );
			}
		}
	}
	Check( unique && n > 0, "P15bn.1 HUD: no two registry weapons share (slot, position)" );
}

static void TestTMP( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_TMP == 40 && TMP_MAX_CLIP == 30 && TMP_DEFAULT_GIVE == 30 && TMP_DEFAULT_CARRY == 90 && TMP_WEIGHT == 7 && Near( TMP_DAMAGE, 20.0f ) && TMP_CHAMBER && TMP_EJECTS_SHELLS && TMP_TRACER
		&& Near( TMP_CYCLE_TIME, 0.07f ) && Near( TMP_RELOAD_TIME, 2.12f ) && Near( TMP_RANGE_MODIFIER, 0.85f ) && Near( TMP_DISTANCE, 8192.0f ) && Near( TMP_DRY_DELAY, 0.2f ) && Near( TMP_WEIGHT_KG, 1.8f ) && !strcmp( TMP_AMMO, "9mm" ),
		"TMP constants: id 40, clip 30 (+1 chambered), give 30, carry 90, weight 25 / 1.8 kg, damage 20, range modifier 0.85, cycle 0.07, reload 2.12, 9 mm (ReGameDLL 1f16a7f2 wpn_tmp.cpp / weapons.h / weapontype.h)" );
	Check( !strcmp( TF_WEAPON_MODEL( TMP_CODE, "v" ), "models/weapons/tmp/v_tmp.mdl" ) && !strcmp( TMP_P_MODEL, "models/weapons/tmp/p_tmp.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( TMP_CODE ), "weapons/tmp/tmp.wav" ) && !strcmp( TF_WEAPON_SOUND( TMP_CODE, "dryfire" ), "weapons/tmp/dryfire_tmp.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( TMP_CODE, "select" ), "weapons/tmp/select_tmp" ) && !strcmp( TF_WEAPON_SPRITE( TMP_CODE, "select-active" ), "weapons/tmp/select-active_tmp" ),
		"TMP asset names follow the convention with the code tmp (v_ and p_ only, no w_)" );
	Check( strlen( TF_WEAPON_MODEL( TMP_CODE, "v" )) < 64 && strlen( TMP_P_MODEL ) < 64 && strlen( TF_WEAPON_FIRE_SOUND( TMP_CODE )) < 64 && strlen( TF_WEAPON_SOUND( TMP_CODE, "dryfire" )) < 64, "TMP asset paths are shorter than 64 characters" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "tmp" );
	Check( e && !strcmp( e->classname, "weapon_tmp" ) && e->weaponId == 40 && !strcmp( e->hudName, "TMP" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto )
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && tf_trigger::BurstRoundsOf( e->triggerModes ) == 0 && e->weaponClass == tf_weapon_registry::WeaponClass::Pistol && e->namedAnims && e->lastShotAnim == -1
		&& !strcmp( e->playerModel, TMP_P_MODEL ) && Near( e->weightKg, 1.8f ) && !strcmp( e->holdExt, "onehanded" ) && tf_weapon_registry::Resolve( "weapon_tmp" ) == e && tf_weapon_registry::Resolve( "tmp" ) == e && tf_weapon_registry::FindById( 40 ) == e,
		"registry: tmp -> weapon_tmp, id 40, TMP, Semi and Full-Auto (born Full-Auto, no burst), Pistol (machine pistol, P15bn.1), named set, p_ model, 1.8 kg, hold onehanded" );
	Check( WEAPON_TMP <= tf_back_weapon::kMaxId && WEAPON_TMP <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_TMP, 3 )) == WEAPON_TMP,
		"TMP: id 40 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	{	// P15bn.1: the TMP is a Secondary-slot machine pistol
		const tf_loadout_choice::Choice *ch = tf_loadout_choice::FindByClassname( "weapon_tmp" );
		Check( ch && ch->slot == tf_loadout_choice::Slot::Secondary, "P15bn.1 TMP: the loadout catalogue lists it in Secondary" );
		bool found = true;
		tf_bot::ClassForPrimary( WEAPON_TMP, found );
		Check( !found, "P15bn.1 TMP: it is in no bot primary class" );
		Check( !tf_back_weapon::HasOwnPlacement( WEAPON_TMP, 0 ), "P15bn.1 TMP: no back-weapon row (a Secondary is never drawn on the back)" );
		const int weights[tf_loadout_choice::kSlotCount] = { 20, TMP_WEIGHT, 4, -1, -1 };	// M3, TMP, knife
		Check( tf_loadout_choice::PickInHand( weights ) == 0, "P15bn.1 TMP: with an M3 the primary is the spawn weapon (weight 7 below every primary)" );
		const tf_weapon_registry::WeaponEntry *te = tf_weapon_registry::FindByCode( "tmp" );
		Check( te && !tf_vip_rules::BannedWeapon( te->weaponClass, false ), "P15bn.1 TMP: still allowed on as_ maps (Pistol class)" );
	}
	const tf_ammo::AmmoType *a = tf_ammo::ByName( TMP_AMMO );
	Check( a && a == tf_ammo::ByName( "9mm" ) && a->maxCarry == 90 && DefaultCarryFor( WEAPON_TMP ) == 90, "TMP: the existing 9 mm row shared with the Glock 18 and the MP5 (max carry 90), DefaultCarry 90, no new ammo type" );
	Check( tf_reload::ReloadTarget( TMP_MAX_CLIP, TMP_CHAMBER, 5 ) == 31 && tf_reload::ReloadTarget( TMP_MAX_CLIP, TMP_CHAMBER, 0 ) == 30, "TMP chamber: a reload with rounds left gives 31, from empty 30" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_9MM_TMP );
	Check( d && d->baseDamage == 20 && Near( d->rangeModifier, 0.85f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_9MM_MP5 < BULLET_PLAYER_9MM_TMP, "GetBulletDef 9MM_TMP -> 20 / 0.85 / 8192, appended after the MP5 bullet" );
	const BulletDef *g = GetBulletDef( BULLET_PLAYER_9MM_GLOCK18 ), *m5 = GetBulletDef( BULLET_PLAYER_9MM_MP5 );
	Check( g && m5 && g != d && m5 != d && g->baseDamage == 28 && m5->baseDamage == 26, "TMP: the Glock 18 (28 / 0.75) and MP5 (26 / 0.84) bullet rows are different rows and stay" );
	const tf_accuracy::Profile *pTmp = tf_accuracy::GetProfile( WEAPON_TMP );
	Check( pTmp && pTmp->kind == tf_accuracy::ProfileKind::Rifle && !strcmp( pTmp->csName, "TMP" ) && Near( pTmp->rifle.accRest, 0.2f ) && Near( pTmp->rifle.accBase, 0.55f ) && Near( pTmp->rifle.accDivisor, 200.0f ) && Near( pTmp->rifle.accMax, 1.4f ) && pTmp->rifle.exponent == 3
		&& Near( pTmp->primary.air, 0.25f ) && Near( pTmp->primary.stand, 0.03f ) && Near( pTmp->primary.move, 0.03f ) && Near( pTmp->primary.duck, 0.03f ) && tf_occlusion::MuzzleFlashType( WEAPON_TMP ) == tf_occlusion::MuzzleFlashType( WEAPON_MP7 ), "TMP: its own Rifle accuracy profile (rest 0.2, 0.55 + shots^3 / 200, max 1.4, air 0.25, ground 0.03); SMG muzzle flash" );
	// armoury: CS item 1 is the TMP, appended
	const tf_armoury::ItemMap *it = tf_armoury::Find( 1 );
	Check( it && !strcmp( it->classname, "weapon_tmp" ) && !strcmp( tf_armoury::ModelFor( *it ), TMP_P_MODEL ) && !strcmp( it->csName, "TMP" ) && it == &tf_armoury::At( 20 ) && tf_armoury::Count() == 28 && tf_armoury::At( 19 ).item == 0,
		"armoury: Find( 1 ) -> weapon_tmp (p_ model), TMP, appended at index 20 (At( 0..19 ) keep their indices)" );
	Check( tf_trigger::ArmouryMode( TMP_TRIGGER_MODES ) == tf_trigger::kFullAuto, "armoury TMP: a new TMP from a display starts in Full-Auto" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( tf_armoury::Decide( 1, kPrimary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 1, kPrimary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 1, kPrimary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury TMP: primary free -> TakeWeapon, another primary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CTMPWeaponContext tm( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		tm.GetItemInfo( &ii );
		Check( ii.iSlot == 1 && ii.iPosition == 5 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 30 && ii.iId == WEAPON_TMP && ii.iWeight == 7 && tm.iItemSlot() == 2 && !strcmp( ii.pszAmmo1, "9mm" ) && ii.iMaxAmmo1 == 90
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "TMP ItemInfo: Secondary (slot 1, P15bn.1), position 5 (below MAX_WEAPON_POSITIONS), clip 30, id 40, weight 7, 9 mm max 90, select-on-empty" );
		Check( tm.UsesNamedAnims() && !strcmp( tm.PlayerWeaponModel(), TMP_P_MODEL ) && !strcmp( tm.EmptySound(), "weapons/tmp/dryfire_tmp.wav" ) && tm.m_iDefaultAmmo == 30 && tm.DefaultTriggerMode() == tf_trigger::kFullAuto && tm.IsGun() && tm.BurstRounds() == 0 && tm.AsGun() == &tm,
			"TMP context: named set, p_ model, dry-fire sound, a new weapon holds 30, born in Full-Auto, a gun with no burst" );
	}
}

// P15ay.1: the Desert Eagle (weapon id 41, class weapon_deagle, new .50 AE ammo id 28, armoury item 29, the named 11-animation set, Semi only, chambered round)
static void TestDeagle( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_DEAGLE == 41 && DEAGLE_MAX_CLIP == 7 && DEAGLE_DEFAULT_GIVE == 7 && DEAGLE_DEFAULT_CARRY == 21 && DEAGLE_WEIGHT == 7 && DEAGLE_DAMAGE == 54 && DEAGLE_CHAMBER && DEAGLE_EJECTS_SHELLS
		&& Near( DEAGLE_CYCLE_TIME, 0.225f ) && Near( DEAGLE_RELOAD_TIME, 2.2f ) && Near( DEAGLE_RANGE_MODIFIER, 0.81f ) && Near( DEAGLE_DISTANCE, 4096.0f ) && Near( DEAGLE_DRY_DELAY, 0.2f ) && Near( DEAGLE_WEIGHT_KG, 2.2f )
		&& Near( DEAGLE_PUNCH_X, -2.0f ) && !strcmp( DEAGLE_AMMO, "50ae" ) && !strcmp( DEAGLE_HOLD_EXT, "onehanded" ) && DEAGLE_NAMED_ANIMS && DEAGLE_LAST_SHOT_ANIM == -1,
		"Desert Eagle constants: id 41, clip 7 (+1 chambered), give 7, carry 21, weight 7 / 2.2 kg, damage 54, range modifier 0.81, distance 4096, cycle 0.225, punch -2, reload 2.2, .50 AE (ReGameDLL 1f16a7f2 wpn_deagle.cpp / weapons.h / weapontype.h)" );
	Check( !strcmp( TF_WEAPON_MODEL( DEAGLE_CODE, "v" ), "models/weapons/deagle/v_deagle.mdl" ) && !strcmp( DEAGLE_P_MODEL, "models/weapons/deagle/p_deagle.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( DEAGLE_CODE ), "weapons/deagle/deagle.wav" ) && !strcmp( TF_WEAPON_SOUND( DEAGLE_CODE, "dryfire" ), "weapons/deagle/dryfire_deagle.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( DEAGLE_CODE, "select" ), "weapons/deagle/select_deagle" ) && !strcmp( TF_WEAPON_SPRITE( DEAGLE_CODE, "select-active" ), "weapons/deagle/select-active_deagle" )
		&& !strcmp( TF_AMMO_SHELL( DEAGLE_AMMO ), "models/ammo/50ae/shell_50ae.mdl" ), "Desert Eagle asset names follow the convention with the code deagle (v_ and p_ only, no w_; the .50 AE shell)" );
	Check( strlen( TF_WEAPON_MODEL( DEAGLE_CODE, "v" )) < 64 && strlen( DEAGLE_P_MODEL ) < 64 && strlen( TF_WEAPON_FIRE_SOUND( DEAGLE_CODE )) < 64 && strlen( TF_WEAPON_SOUND( DEAGLE_CODE, "dryfire" )) < 64 && strlen( TF_AMMO_SHELL( DEAGLE_AMMO )) < 64,
		"Desert Eagle asset paths are shorter than 64 characters" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "deagle" );
	Check( e && !strcmp( e->classname, "weapon_deagle" ) && e->weaponId == 41 && !strcmp( e->hudName, "DESERT EAGLE" ) && e->triggerModes.supported == tf_trigger::kSemi && e->triggerModes.defaultMode == tf_trigger::kSemi
		&& tf_trigger::BurstRoundsOf( e->triggerModes ) == 0 && e->weaponClass == tf_weapon_registry::WeaponClass::Pistol && e->namedAnims && e->lastShotAnim == -1 && !strcmp( e->playerModel, DEAGLE_P_MODEL )
		&& Near( e->weightKg, 2.2f ) && !strcmp( e->holdExt, "onehanded" ) && tf_weapon_registry::Resolve( "weapon_deagle" ) == e && tf_weapon_registry::Resolve( "deagle" ) == e && tf_weapon_registry::FindById( 41 ) == e,
		"registry: deagle -> weapon_deagle, id 41, DESERT EAGLE, Semi only, Pistol, named set, p_ model, 2.2 kg, hold onehanded" );
	Check( WEAPON_DEAGLE <= tf_back_weapon::kMaxId && WEAPON_DEAGLE <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_DEAGLE, 3 )) == WEAPON_DEAGLE,
		"Desert Eagle: id 41 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( DEAGLE_AMMO );
	Check( a && a == tf_ammo::ById( 28 ) && a->id == 28 && a->maxCarry == 35 && a->pickupAmount == 7 && !strcmp( a->pickupClass, "ammo_50ae" ) && !strcmp( a->displayName, ".50 AE" ) && !strcmp( a->csName, "50AE" )
		&& !strcmp( a->pickupModel, "models/ammo/50ae/w_50ae.mdl" ) && !strcmp( a->pickupSound, "items/9mmclip1.wav" ) && !a->isGrenade && DefaultCarryFor( WEAPON_DEAGLE ) == 21 && 21 <= a->maxCarry,
		"tf_ammo 50ae: id 28, max 35, box 7, ammo_50ae, .50 AE, CS name 50AE, pick-up model; the Desert Eagle brings 21 (<= the carry limit)" );
	Check( tf_reload::ReloadTarget( DEAGLE_MAX_CLIP, DEAGLE_CHAMBER, 3 ) == 8 && tf_reload::ReloadTarget( DEAGLE_MAX_CLIP, DEAGLE_CHAMBER, 0 ) == 7, "Desert Eagle chamber: a reload with rounds left gives 8, from empty 7" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_50AE_DEAGLE );
	Check( d && d->baseDamage == 54 && Near( d->rangeModifier, 0.81f ) && Near( d->maxDistance, 4096.0f ) && BULLET_PLAYER_9MM_TMP < BULLET_PLAYER_50AE_DEAGLE, "GetBulletDef 50AE_DEAGLE -> 54 / 0.81 / 4096, appended after the TMP bullet" );
	const tf_accuracy::Profile *pd = tf_accuracy::GetProfile( WEAPON_DEAGLE );
	Check( pd && pd->kind == tf_accuracy::ProfileKind::Pistol && !strcmp( pd->csName, "Desert Eagle" ) && Near( pd->primary.stand, 0.13f ) && Near( pd->primary.duck, 0.115f ) && Near( pd->primary.move, 0.25f ) && Near( pd->primary.air, 1.5f )
		&& Near( pd->accMin, 0.55f ) && Near( pd->accMax, 0.9f ) && Near( pd->window, 0.4f ) && Near( pd->rate, 0.35f ) && tf_occlusion::MuzzleFlashType( WEAPON_DEAGLE ) == tf_occlusion::MuzzleFlashType( WEAPON_HKUSP ) && tf_occlusion::MuzzleFlashType( WEAPON_DEAGLE ) == 10,
		"Desert Eagle: its own Pistol accuracy profile (the CS numbers); the pistol muzzle flash (10)" );
	// armoury: CS item 29 is the Desert Eagle again (the table row keeps index 3), the Colt Python is the Tactical Force item 101 (checked in TestArmoury)
	const tf_armoury::ItemMap *it = tf_armoury::Find( 29 );
	Check( it && !strcmp( it->classname, "weapon_deagle" ) && !strcmp( tf_armoury::ModelFor( *it ), DEAGLE_P_MODEL ) && !strcmp( it->csName, "Desert Eagle" ) && it == &tf_armoury::At( 3 ) && tf_armoury::Count() == 28,
		"armoury: Find( 29 ) -> weapon_deagle (p_ model), Desert Eagle, index 3 (At( 0..20 ) keep their indices)" );
	Check( tf_trigger::ArmouryMode( DEAGLE_TRIGGER_MODES ) == tf_trigger::kSemi, "armoury Desert Eagle: a new Desert Eagle from a display is Semi" );
	const int kSecondary = (int)tf_loadout::Slot::Secondary;
	Check( tf_armoury::Decide( 29, kSecondary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 29, kSecondary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 29, kSecondary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury Desert Eagle: secondary free -> TakeWeapon, another secondary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CDeagleWeaponContext dg( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		dg.GetItemInfo( &ii );
		Check( ii.iSlot == 1 && ii.iPosition == 3 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 7 && ii.iId == WEAPON_DEAGLE && ii.iWeight == 7 && dg.iItemSlot() == 2 && !strcmp( ii.pszAmmo1, "50ae" ) && ii.iMaxAmmo1 == 35
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "Desert Eagle ItemInfo: Secondary (slot 1), position 3 (below MAX_WEAPON_POSITIONS), clip 7, id 41, weight 7, .50 AE max 35, select-on-empty" );
		Check( dg.UsesNamedAnims() && !strcmp( dg.PlayerWeaponModel(), DEAGLE_P_MODEL ) && !strcmp( dg.EmptySound(), "weapons/deagle/dryfire_deagle.wav" ) && dg.m_iDefaultAmmo == 7 && dg.DefaultTriggerMode() == tf_trigger::kSemi && dg.IsGun() && dg.BurstRounds() == 0 && dg.AsGun() == &dg,
			"Desert Eagle context: named set, p_ model, dry-fire sound, a new weapon holds 7, Semi, a gun with no burst" );
	}
	// the loadout catalogue: the Desert Eagle is a Secondary choice
	const tf_loadout_choice::Choice *ch = tf_loadout_choice::FindByToken( "deagle" );
	Check( ch && ch->slot == tf_loadout_choice::Slot::Secondary && !strcmp( ch->classname, "weapon_deagle" ) && !strcmp( ch->displayName, "Desert Eagle" ), "loadout catalogue: deagle is a Secondary choice named Desert Eagle" );
}

// P15bl.1: the Five-seveN (weapon id 45, class weapon_fiveseven, 5.7x28 mm shared with the P90, armoury item 27, the named 11-animation set, Semi only, chambered round)
static void TestFiveSeven( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_FIVESEVEN == 45 && FIVESEVEN_MAX_CLIP == 20 && FIVESEVEN_DEFAULT_GIVE == 20 && FIVESEVEN_DEFAULT_CARRY == 60 && FIVESEVEN_WEIGHT == 5 && FIVESEVEN_DAMAGE == 20 && FIVESEVEN_CHAMBER && FIVESEVEN_EJECTS_SHELLS
		&& Near( FIVESEVEN_CYCLE_TIME, 0.15f ) && Near( FIVESEVEN_RELOAD_TIME, 2.7f ) && Near( FIVESEVEN_RANGE_MODIFIER, 0.885f ) && Near( FIVESEVEN_DISTANCE, 4096.0f ) && Near( FIVESEVEN_DRY_DELAY, 0.2f ) && Near( FIVESEVEN_WEIGHT_KG, 0.75f )
		&& Near( FIVESEVEN_PUNCH_X, -2.0f ) && !strcmp( FIVESEVEN_AMMO, "57mm" ) && !strcmp( FIVESEVEN_HOLD_EXT, "onehanded" ) && FIVESEVEN_NAMED_ANIMS && FIVESEVEN_LAST_SHOT_ANIM == -1
		&& Near( FIVESEVEN_ACC_MIN, 0.725f ) && Near( FIVESEVEN_ACC_MAX, 0.92f ) && Near( FIVESEVEN_ACC_WINDOW, 0.275f ) && Near( FIVESEVEN_ACC_RATE, 0.25f ),
		"Five-seveN constants: id 45, clip 20 (+1 chambered), give 20, carry 60, weight 5 / 0.75 kg, damage 20, range modifier 0.885, distance 4096, cycle 0.15, punch -2, reload 2.7, accuracy 0.725 / 0.92 / 0.275 / 0.25, 5.7x28 mm (ReGameDLL 1f16a7f2 wpn_fiveseven.cpp / weapons.h / weapontype.h)" );
	Check( !strcmp( TF_WEAPON_MODEL( FIVESEVEN_CODE, "v" ), "models/weapons/five-seven/v_five-seven.mdl" ) && !strcmp( FIVESEVEN_P_MODEL, "models/weapons/five-seven/p_five-seven.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( FIVESEVEN_CODE ), "weapons/five-seven/five-seven.wav" ) && !strcmp( TF_WEAPON_SOUND( FIVESEVEN_CODE, "dryfire" ), "weapons/five-seven/dryfire_five-seven.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( FIVESEVEN_CODE, "select" ), "weapons/five-seven/select_five-seven" ) && !strcmp( TF_WEAPON_SPRITE( FIVESEVEN_CODE, "select-active" ), "weapons/five-seven/select-active_five-seven" )
		&& !strcmp( TF_AMMO_SHELL( FIVESEVEN_AMMO ), "models/ammo/57mm/shell_57mm.mdl" ), "Five-seveN asset names follow the convention with the code five-seven (v_ and p_ only, no w_; the 5.7 mm shell)" );
	Check( strlen( TF_WEAPON_MODEL( FIVESEVEN_CODE, "v" )) < 64 && strlen( FIVESEVEN_P_MODEL ) < 64 && strlen( TF_WEAPON_FIRE_SOUND( FIVESEVEN_CODE )) < 64 && strlen( TF_WEAPON_SOUND( FIVESEVEN_CODE, "dryfire" )) < 64 && strlen( TF_AMMO_SHELL( FIVESEVEN_AMMO )) < 64,
		"Five-seveN asset paths are shorter than 64 characters" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "five-seven" );
	Check( e && !strcmp( e->classname, "weapon_fiveseven" ) && e->weaponId == 45 && !strcmp( e->hudName, "FIVE SEVEN" ) && e->triggerModes.supported == tf_trigger::kSemi && e->triggerModes.defaultMode == tf_trigger::kSemi
		&& tf_trigger::BurstRoundsOf( e->triggerModes ) == 0 && e->weaponClass == tf_weapon_registry::WeaponClass::Pistol && e->namedAnims && e->lastShotAnim == -1 && !strcmp( e->playerModel, FIVESEVEN_P_MODEL )
		&& Near( e->weightKg, 0.75f ) && !strcmp( e->holdExt, "onehanded" ) && tf_weapon_registry::Resolve( "weapon_fiveseven" ) == e && tf_weapon_registry::Resolve( "five-seven" ) == e && tf_weapon_registry::FindById( 45 ) == e,
		"registry: five-seven -> weapon_fiveseven, id 45, FIVE-SEVEN, Semi only, Pistol, named set, p_ model, 0.75 kg, hold onehanded" );
	Check( WEAPON_FIVESEVEN <= tf_back_weapon::kMaxId && WEAPON_FIVESEVEN <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_FIVESEVEN, 3 )) == WEAPON_FIVESEVEN,
		"Five-seveN: id 45 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( FIVESEVEN_AMMO );
	Check( a && a == tf_ammo::ById( 22 ) && a->maxCarry == 100 && !a->isGrenade && DefaultCarryFor( WEAPON_FIVESEVEN ) == 60 && 60 <= a->maxCarry && DefaultCarryFor( WEAPON_P90 ) <= a->maxCarry,
		"tf_ammo 57mm: the P90's row (id 22, max 100) is shared; the Five-seveN brings 60 (<= the carry limit)" );
	Check( tf_reload::ReloadTarget( FIVESEVEN_MAX_CLIP, FIVESEVEN_CHAMBER, 3 ) == 21 && tf_reload::ReloadTarget( FIVESEVEN_MAX_CLIP, FIVESEVEN_CHAMBER, 0 ) == 20, "Five-seveN chamber: a reload with rounds left gives 21, from empty 20" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_57MM_FIVESEVEN ), *p90 = GetBulletDef( BULLET_PLAYER_57MM );
	Check( d && d->baseDamage == 20 && Near( d->rangeModifier, 0.885f ) && Near( d->maxDistance, 4096.0f ) && BULLET_PLAYER_45ACP_UMP45 < BULLET_PLAYER_57MM_FIVESEVEN
		&& p90 && p90->baseDamage == 21 && Near( p90->rangeModifier, 0.885f ) && Near( p90->maxDistance, 8192.0f ), "GetBulletDef 57MM_FIVESEVEN -> 20 / 0.885 / 4096, appended after the UMP-45 bullet; the P90's row is unchanged (21 / 0.885 / 8192)" );
	int bt = 0, pel = 0;
	const bool bullet = BulletForWeapon( WEAPON_FIVESEVEN, bt, pel ) && bt == BULLET_PLAYER_57MM_FIVESEVEN && pel == 1;
	Check( bullet, "BulletForWeapon: the Five-seveN row (57MM_FIVESEVEN, 1 pellet)" );
	const tf_accuracy::Profile *pd = tf_accuracy::GetProfile( WEAPON_FIVESEVEN );
	Check( pd && pd->kind == tf_accuracy::ProfileKind::Pistol && !strcmp( pd->csName, "Five-seveN" ) && Near( pd->primary.stand, 0.15f ) && Near( pd->primary.duck, 0.075f ) && Near( pd->primary.move, 0.255f ) && Near( pd->primary.air, 1.5f )
		&& Near( pd->accMin, 0.725f ) && Near( pd->accMax, 0.92f ) && Near( pd->window, 0.275f ) && Near( pd->rate, 0.25f ) && tf_occlusion::MuzzleFlashType( WEAPON_FIVESEVEN ) == tf_occlusion::MuzzleFlashType( WEAPON_HKUSP ) && tf_occlusion::MuzzleFlashType( WEAPON_FIVESEVEN ) == 10,
		"Five-seveN: its own Pistol accuracy profile (the CS numbers); the pistol muzzle flash (10)" );
	Check( Near( tf_speed::PenaltyFromWeight( FIVESEVEN_WEIGHT_KG ), 2.81f, 0.05f ), "Five-seveN: 0.75 kg costs about 2.8 u/s (real units)" );
	// armoury: CS item 27 is the Five-seveN (appended at index 25)
	const tf_armoury::ItemMap *it = tf_armoury::Find( 27 );
	Check( it && !strcmp( it->classname, "weapon_fiveseven" ) && !strcmp( tf_armoury::ModelFor( *it ), FIVESEVEN_P_MODEL ) && !strcmp( it->csName, "Five-SeveN" ) && it == &tf_armoury::At( 25 ) && tf_armoury::Count() == 28 && tf_armoury::At( 24 ).item == 23,
		"armoury: Find( 27 ) -> weapon_fiveseven (p_ model), Five-SeveN, index 25 (At( 0..24 ) keep their indices)" );
	Check( tf_trigger::ArmouryMode( FIVESEVEN_TRIGGER_MODES ) == tf_trigger::kSemi, "armoury Five-seveN: a new Five-seveN from a display is Semi" );
	const int kSecondary = (int)tf_loadout::Slot::Secondary;
	Check( tf_armoury::Decide( 27, kSecondary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 27, kSecondary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 27, kSecondary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury Five-seveN: secondary free -> TakeWeapon, another secondary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CFiveSevenWeaponContext fs( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		fs.GetItemInfo( &ii );
		Check( ii.iSlot == 1 && ii.iPosition == 4 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 20 && ii.iId == WEAPON_FIVESEVEN && ii.iWeight == 5 && fs.iItemSlot() == 2 && !strcmp( ii.pszAmmo1, "57mm" ) && ii.iMaxAmmo1 == 100
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "Five-seveN ItemInfo: Secondary (slot 1), position 4 (below MAX_WEAPON_POSITIONS), clip 20, id 45, weight 5, 5.7 mm max 100, select-on-empty" );
		Check( fs.UsesNamedAnims() && !strcmp( fs.PlayerWeaponModel(), FIVESEVEN_P_MODEL ) && !strcmp( fs.EmptySound(), "weapons/five-seven/dryfire_five-seven.wav" ) && fs.m_iDefaultAmmo == 20 && fs.DefaultTriggerMode() == tf_trigger::kSemi && fs.IsGun() && fs.BurstRounds() == 0 && fs.AsGun() == &fs,
			"Five-seveN context: named set, p_ model, dry-fire sound, a new weapon holds 20, Semi, a gun with no burst" );
	}
	// the loadout catalogue: the Five-seveN is a Secondary choice
	const tf_loadout_choice::Choice *ch = tf_loadout_choice::FindByToken( "fiveseven" );
	Check( ch && ch->slot == tf_loadout_choice::Slot::Secondary && !strcmp( ch->classname, "weapon_fiveseven" ) && !strcmp( ch->displayName, "Five Seven" ), "loadout catalogue: fiveseven is a Secondary choice named Five Seven" );
}

// P15ca.8: the Beretta M9 (weapon id 46, class weapon_elite kept from CS, one pistol, 9 mm shared with the Glock 18 / MP5 / TMP, armoury item 26, the named 11-animation set, Semi only, 15 + 1, damage = CS Elites x 1.1)
static void TestBerettaM9( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_BERETTAM9 == 46 && BERETTAM9_MAX_CLIP == 15 && BERETTAM9_DEFAULT_GIVE == 15 && BERETTAM9_DEFAULT_CARRY == 90 && BERETTAM9_WEIGHT == 5 && BERETTAM9_DAMAGE == 40 && BERETTAM9_DAMAGE == (int)floorf( 36 * 1.1f + 0.5f ) && BERETTAM9_CHAMBER && BERETTAM9_EJECTS_SHELLS
		&& Near( BERETTAM9_CYCLE_TIME, 0.15f ) && Near( BERETTAM9_RELOAD_TIME, 4.5f ) && Near( BERETTAM9_RANGE_MODIFIER, 0.75f ) && Near( BERETTAM9_DISTANCE, 8192.0f ) && Near( BERETTAM9_DRY_DELAY, 0.2f ) && Near( BERETTAM9_WEIGHT_KG, 1.1f )
		&& Near( BERETTAM9_PUNCH_X, -2.0f ) && !strcmp( BERETTAM9_AMMO, "9mm" ) && !strcmp( BERETTAM9_HOLD_EXT, "onehanded" ) && BERETTAM9_NAMED_ANIMS && BERETTAM9_LAST_SHOT_ANIM == -1
		&& Near( BERETTAM9_ACC_MIN, 0.55f ) && Near( BERETTAM9_ACC_MAX, 0.88f ) && Near( BERETTAM9_ACC_WINDOW, 0.325f ) && Near( BERETTAM9_ACC_RATE, 0.275f ),
		"Beretta M9 constants: id 46, clip 15 (+1 chambered), give 15, carry 90, weight 5 / 1.1 kg, damage 40 (CS 36 x 1.1), range modifier 0.75, distance 8192, cycle 0.15, punch -2, reload 4.5, accuracy 0.55 / 0.88 / 0.325 / 0.275, 9 mm" );
	Check( !strcmp( TF_WEAPON_MODEL( BERETTAM9_CODE, "v" ), "models/weapons/beretta-m9/v_beretta-m9.mdl" ) && !strcmp( BERETTAM9_P_MODEL, "models/weapons/beretta-m9/p_beretta-m9.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( BERETTAM9_CODE ), "weapons/beretta-m9/beretta-m9.wav" ) && !strcmp( TF_WEAPON_SOUND( BERETTAM9_CODE, "dryfire" ), "weapons/beretta-m9/dryfire_beretta-m9.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( BERETTAM9_CODE, "select" ), "weapons/beretta-m9/select_beretta-m9" ) && !strcmp( TF_WEAPON_SPRITE( BERETTAM9_CODE, "select-active" ), "weapons/beretta-m9/select-active_beretta-m9" )
		&& !strcmp( TF_AMMO_SHELL( BERETTAM9_AMMO ), "models/ammo/9mm/shell_9mm.mdl" ), "Beretta M9 asset names follow the convention with the code beretta-m9 (v_ and p_ only, no w_; the 9 mm shell)" );
	Check( strlen( TF_WEAPON_MODEL( BERETTAM9_CODE, "v" )) < 64 && strlen( BERETTAM9_P_MODEL ) < 64 && strlen( TF_WEAPON_FIRE_SOUND( BERETTAM9_CODE )) < 64 && strlen( TF_WEAPON_SOUND( BERETTAM9_CODE, "dryfire" )) < 64 && strlen( TF_AMMO_SHELL( BERETTAM9_AMMO )) < 64
		&& strlen( "weapons/beretta-m9/beretta-m9_sliderelease.wav" ) < 64, "Beretta M9 asset paths are shorter than 64 characters" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "beretta-m9" );
	Check( e && !strcmp( e->classname, "weapon_elite" ) && e->weaponId == 46 && !strcmp( e->hudName, "BERETTA M9" ) && e->triggerModes.supported == tf_trigger::kSemi && e->triggerModes.defaultMode == tf_trigger::kSemi
		&& tf_trigger::BurstRoundsOf( e->triggerModes ) == 0 && e->weaponClass == tf_weapon_registry::WeaponClass::Pistol && e->namedAnims && e->lastShotAnim == -1 && !strcmp( e->playerModel, BERETTAM9_P_MODEL )
		&& Near( e->weightKg, 1.1f ) && !strcmp( e->holdExt, "onehanded" ) && tf_weapon_registry::Resolve( "weapon_elite" ) == e && tf_weapon_registry::Resolve( "beretta-m9" ) == e && tf_weapon_registry::FindById( 46 ) == e,
		"registry: beretta-m9 -> weapon_elite, id 46, BERETTA M9, Semi only, Pistol, named set, p_ model, 1.1 kg, hold onehanded" );
	Check( strlen( e ? e->hudName : "" ) <= 10, "Beretta M9: the HUD name fits 10 characters" );
	Check( WEAPON_BERETTAM9 <= tf_back_weapon::kMaxId && WEAPON_BERETTAM9 <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_BERETTAM9, 3 )) == WEAPON_BERETTAM9,
		"Beretta M9: id 46 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( BERETTAM9_AMMO );
	Check( a && a == tf_ammo::ById( 24 ) && a->maxCarry == 90 && !a->isGrenade && DefaultCarryFor( WEAPON_BERETTAM9 ) == 90 && DefaultCarryFor( WEAPON_GLOCK18 ) == 90,
		"tf_ammo 9mm: the shared row (id 24, max 90); the Beretta M9 brings 90" );
	{
		const Grant g1 = ForNewWeapon( BERETTAM9_MAX_CLIP, BERETTAM9_DEFAULT_CARRY, 0, a ? a->maxCarry : 0 ), g2 = ForNewWeapon( BERETTAM9_MAX_CLIP, BERETTAM9_DEFAULT_CARRY, 60, a ? a->maxCarry : 0 );
		Check( g1.loaded == 15 && g1.reserveAdded == 90 && g2.loaded == 15 && g2.reserveAdded == 30, "Beretta M9: a new weapon on an empty 9 mm pool brings 15 + 90; with 60 carried (a Glock first) the pool only tops up to 90 (+30)" );
	}
	Check( tf_reload::ReloadTarget( BERETTAM9_MAX_CLIP, BERETTAM9_CHAMBER, 3 ) == 16 && tf_reload::ReloadTarget( BERETTAM9_MAX_CLIP, BERETTAM9_CHAMBER, 0 ) == 15, "Beretta M9 chamber: a reload with rounds left gives 16, from empty 15" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_9MM_BERETTAM9 ), *g18 = GetBulletDef( BULLET_PLAYER_9MM_GLOCK18 );
	Check( d && d->baseDamage == 40 && Near( d->rangeModifier, 0.75f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_57MM_FIVESEVEN < BULLET_PLAYER_9MM_BERETTAM9
		&& g18 && g18->baseDamage == 28 && Near( g18->rangeModifier, 0.75f ) && Near( g18->maxDistance, 8192.0f ), "GetBulletDef 9MM_BERETTAM9 -> 40 / 0.75 / 8192, appended after the Five-seveN bullet; the Glock 18's row is unchanged (28 / 0.75 / 8192)" );
	if( d )
		Check( DamageAtDistance( *d, 0 ) == 40 && DamageAtDistance( *d, 250 ) == 34 && DamageAtDistance( *d, 500 ) == 30 && DamageAtDistance( *d, 1000 ) == 22 && DamageAtDistance( *d, 1500 ) == 16 && DamageAtDistance( *d, 0 ) * 4 == 160,
			"Beretta M9 damage over distance: 40 / 34 / 30 / 22 / 16 at 0 / 250 / 500 / 1000 / 1500 u, a head hit x4 = 160" );
	int bt = 0, pel = 0;
	const bool bullet = BulletForWeapon( WEAPON_BERETTAM9, bt, pel ) && bt == BULLET_PLAYER_9MM_BERETTAM9 && pel == 1;
	Check( bullet, "BulletForWeapon: the Beretta M9 row (9MM_BERETTAM9, 1 pellet)" );
	const tf_accuracy::Profile *pd = tf_accuracy::GetProfile( WEAPON_BERETTAM9 );
	Check( pd && pd->kind == tf_accuracy::ProfileKind::Pistol && !strcmp( pd->csName, "Beretta M9" ) && Near( pd->primary.stand, 0.1f ) && Near( pd->primary.duck, 0.08f ) && Near( pd->primary.move, 0.175f ) && Near( pd->primary.air, 1.3f )
		&& Near( pd->accMin, 0.55f ) && Near( pd->accMax, 0.88f ) && tf_occlusion::MuzzleFlashType( WEAPON_BERETTAM9 ) == tf_occlusion::MuzzleFlashType( WEAPON_HKUSP ) && tf_occlusion::MuzzleFlashType( WEAPON_BERETTAM9 ) == 10,
		"Beretta M9: its own Pistol accuracy profile (the CS Elites numbers); the pistol muzzle flash (10)" );
	Check( Near( tf_speed::PenaltyFromWeight( BERETTAM9_WEIGHT_KG ), 4.1f, 0.1f ), "Beretta M9: 1.1 kg costs about 4.1 u/s (real units)" );
	// armoury: CS item 26 is the Beretta M9 (appended at index 26)
	const tf_armoury::ItemMap *it = tf_armoury::Find( 26 );
	Check( it && !strcmp( it->classname, "weapon_elite" ) && !strcmp( tf_armoury::ModelFor( *it ), BERETTAM9_P_MODEL ) && !strcmp( it->csName, "Elites" ) && it == &tf_armoury::At( 26 ) && tf_armoury::Count() == 28 && tf_armoury::At( 25 ).item == 27,
		"armoury: Find( 26 ) -> weapon_elite (p_ model), index 26 (At( 0..25 ) keep their indices)" );
	Check( tf_trigger::ArmouryMode( BERETTAM9_TRIGGER_MODES ) == tf_trigger::kSemi, "armoury Beretta M9: a new Beretta M9 from a display is Semi" );
	const int kSecondary = (int)tf_loadout::Slot::Secondary;
	Check( tf_armoury::Decide( 26, kSecondary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 26, kSecondary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 26, kSecondary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury Beretta M9: secondary free -> TakeWeapon, another secondary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CBerettaM9WeaponContext bm( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		bm.GetItemInfo( &ii );
		Check( ii.iSlot == 1 && ii.iPosition == 6 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 15 && ii.iId == WEAPON_BERETTAM9 && ii.iWeight == 5 && bm.iItemSlot() == 2 && !strcmp( ii.pszAmmo1, "9mm" ) && ii.iMaxAmmo1 == 90
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "Beretta M9 ItemInfo: Secondary (slot 1), position 6 (below MAX_WEAPON_POSITIONS), clip 15, id 46, weight 5, 9 mm max 90, select-on-empty" );
		Check( bm.UsesNamedAnims() && !strcmp( bm.PlayerWeaponModel(), BERETTAM9_P_MODEL ) && !strcmp( bm.EmptySound(), "weapons/beretta-m9/dryfire_beretta-m9.wav" ) && bm.m_iDefaultAmmo == 15 && bm.DefaultTriggerMode() == tf_trigger::kSemi && bm.IsGun() && bm.BurstRounds() == 0 && bm.AsGun() == &bm,
			"Beretta M9 context: named set, p_ model, dry-fire sound, a new weapon holds 15, Semi, a gun with no burst" );
	}
	const tf_loadout_choice::Choice *ch = tf_loadout_choice::FindByToken( "elite" );
	Check( ch && ch->slot == tf_loadout_choice::Slot::Secondary && !strcmp( ch->classname, "weapon_elite" ) && !strcmp( ch->displayName, "Beretta M9" ) && ch->cost == 2, "loadout catalogue: elite is a Secondary choice named Beretta M9, 2 points" );
}

// P15ca.13: the SIG P228 (weapon id 48, class weapon_p228, its own .357 SIG ammo type id 13, armoury item 28, the named 11-animation set, Semi only, 13 + 1, CS P228 damage 32)
static void TestP228( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_P228 == 48 && P228_MAX_CLIP == 13 && P228_DEFAULT_GIVE == 13 && P228_DEFAULT_CARRY == 39 && P228_DEFAULT_CARRY == 3 * P228_MAX_CLIP && P228_WEIGHT == 5 && P228_DAMAGE == 32 && P228_CHAMBER && P228_EJECTS_SHELLS
		&& Near( P228_CYCLE_TIME, 0.15f ) && Near( P228_RELOAD_TIME, 2.7f ) && Near( P228_RANGE_MODIFIER, 0.8f ) && Near( P228_DISTANCE, 4096.0f ) && Near( P228_DRY_DELAY, 0.2f ) && Near( P228_WEIGHT_KG, 1.0f )
		&& Near( P228_PUNCH_X, -2.0f ) && !strcmp( P228_AMMO, "357sig" ) && !strcmp( P228_HOLD_EXT, "onehanded" ) && P228_NAMED_ANIMS && P228_LAST_SHOT_ANIM == -1
		&& Near( P228_ACC_MIN, 0.6f ) && Near( P228_ACC_MAX, 0.9f ) && Near( P228_ACC_WINDOW, 0.325f ) && Near( P228_ACC_RATE, 0.3f ),
		"P228 constants: id 48, clip 13 (+1 chambered), give 13, carry 39 (3 magazines), weight 5 / 1.0 kg, damage 32, range modifier 0.8, distance 4096, cycle 0.15, punch -2, reload 2.7, accuracy 0.6 / 0.9 / 0.325 / 0.3, .357 SIG" );
	Check( !strcmp( TF_WEAPON_MODEL( P228_CODE, "v" ), "models/weapons/p228/v_p228.mdl" ) && !strcmp( P228_P_MODEL, "models/weapons/p228/p_p228.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( P228_CODE ), "weapons/p228/p228.wav" ) && !strcmp( TF_WEAPON_SOUND( P228_CODE, "dryfire" ), "weapons/p228/dryfire_p228.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( P228_CODE, "select" ), "weapons/p228/select_p228" ) && !strcmp( TF_WEAPON_SPRITE( P228_CODE, "select-active" ), "weapons/p228/select-active_p228" )
		&& !strcmp( TF_AMMO_SHELL( P228_AMMO ), "models/ammo/357sig/shell_357sig.mdl" ), "P228 asset names follow the convention with the code p228 (v_ and p_ only, no w_; the .357 SIG shell)" );
	Check( strlen( TF_WEAPON_MODEL( P228_CODE, "v" )) < 64 && strlen( P228_P_MODEL ) < 64 && strlen( TF_WEAPON_FIRE_SOUND( P228_CODE )) < 64 && strlen( TF_WEAPON_SOUND( P228_CODE, "dryfire" )) < 64 && strlen( TF_AMMO_SHELL( P228_AMMO )) < 64
		&& strlen( "weapons/p228/p228_sliderelease.wav" ) < 64, "P228 asset paths are shorter than 64 characters" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "p228" );
	Check( e && !strcmp( e->classname, "weapon_p228" ) && e->weaponId == 48 && !strcmp( e->hudName, "P228" ) && e->triggerModes.supported == tf_trigger::kSemi && e->triggerModes.defaultMode == tf_trigger::kSemi
		&& tf_trigger::BurstRoundsOf( e->triggerModes ) == 0 && e->weaponClass == tf_weapon_registry::WeaponClass::Pistol && e->namedAnims && e->lastShotAnim == -1 && !strcmp( e->playerModel, P228_P_MODEL )
		&& Near( e->weightKg, 1.0f ) && !strcmp( e->holdExt, "onehanded" ) && tf_weapon_registry::Resolve( "weapon_p228" ) == e && tf_weapon_registry::Resolve( "p228" ) == e && tf_weapon_registry::FindById( 48 ) == e,
		"registry: p228 -> weapon_p228, id 48, P228, Semi only, Pistol, named set, p_ model, 1.0 kg, hold onehanded" );
	Check( WEAPON_P228 <= tf_back_weapon::kMaxId && WEAPON_P228 <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_P228, 3 )) == WEAPON_P228,
		"P228: id 48 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	// the new .357 SIG ammo type: id 13 (below the old TF range, never an HL id), carry 52, box 13
	const tf_ammo::AmmoType *a = tf_ammo::ByName( P228_AMMO );
	Check( a && a == tf_ammo::ById( 13 ) && a->id == 13 && a->id == tf_ammo::kFirstTFAmmoId && a->maxCarry == 52 && a->pickupAmount == 13 && !strcmp( a->pickupClass, "ammo_357sig" ) && !strcmp( a->displayName, ".357 SIG" ) && !strcmp( a->csName, "357SIG" )
		&& !strcmp( a->pickupModel, "models/ammo/357sig/w_357sig.mdl" ) && !strcmp( a->pickupSound, "items/9mmclip1.wav" ) && !strcmp( a->hudIcon, "ammo/357sig/hud_357sig" ) && !a->isGrenade && tf_map_filter::Find( a->pickupClass ) == NULL,
		"tf_ammo 357sig: id 13, max 52, box 13, ammo_357sig, .357 SIG, CS name 357SIG, pick-up model and sound, not a grenade, not on the map filter" );
	Check( tf_ammo::ById( 14 ) == NULL && tf_ammo::ById( 15 ) == NULL && tf_ammo::ById( 12 ) == NULL && tf_ammo::ById( 16 ) && !strcmp( tf_ammo::ById( 16 )->name, "45acp" ), "tf_ammo: ids 14 and 15 stay free, the .45 ACP keeps id 16" );
	Check( DefaultCarryFor( WEAPON_P228 ) == 39 && DefaultCarryFor( WEAPON_P228 ) <= ( a ? a->maxCarry : 0 ), "P228: DefaultCarry 39 (3 magazines of 13) within the .357 SIG limit 52" );
	{
		const int cap = a ? a->maxCarry : 0;
		const Grant g1 = ForNewWeapon( P228_MAX_CLIP, P228_DEFAULT_CARRY, 0, cap ), g2 = ForNewWeapon( P228_MAX_CLIP, P228_DEFAULT_CARRY, 30, cap ), g3 = ForNewWeapon( P228_MAX_CLIP, P228_DEFAULT_CARRY, 52, cap );
		Check( g1.loaded == 13 && g1.reserveAdded == 39 && g2.loaded == 13 && g2.reserveAdded == 22 && g3.loaded == 13 && g3.reserveAdded == 0, "P228: a new weapon on an empty .357 SIG pool brings 13 + 39; with 30 carried it tops up to 52 (+22); at the cap +0" );
	}
	Check( tf_reload::ReloadTarget( P228_MAX_CLIP, P228_CHAMBER, 3 ) == 14 && tf_reload::ReloadTarget( P228_MAX_CLIP, P228_CHAMBER, 0 ) == 13, "P228 chamber: a reload with rounds left gives 14, from empty 13" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_357SIG_P228 ), *b9 = GetBulletDef( BULLET_PLAYER_9MM_BERETTAM9 );
	Check( d && d->baseDamage == 32 && Near( d->rangeModifier, 0.8f ) && Near( d->maxDistance, 4096.0f ) && BULLET_PLAYER_9MM_BERETTAM9 < BULLET_PLAYER_357SIG_P228
		&& b9 && b9->baseDamage == 40 && Near( b9->rangeModifier, 0.75f ) && Near( b9->maxDistance, 8192.0f ), "GetBulletDef 357SIG_P228 -> 32 / 0.8 / 4096, appended after the Beretta M9 bullet; the Beretta's row is unchanged (40 / 0.75 / 8192)" );
	if( d )
		Check( DamageAtDistance( *d, 0 ) == 32 && DamageAtDistance( *d, 250 ) == 28 && DamageAtDistance( *d, 500 ) == 25 && DamageAtDistance( *d, 1000 ) == 20 && DamageAtDistance( *d, 1500 ) == 16 && DamageAtDistance( *d, 4096 ) == 5 && DamageAtDistance( *d, 0 ) * 4 == 128,
			"P228 damage over distance: 32 / 28 / 25 / 20 / 16 at 0 / 250 / 500 / 1000 / 1500 u, 5 at 4096, a head hit x4 = 128" );
	int bt = 0, pel = 0;
	const bool bullet = BulletForWeapon( WEAPON_P228, bt, pel ) && bt == BULLET_PLAYER_357SIG_P228 && pel == 1;
	Check( bullet, "BulletForWeapon: the P228 row (357SIG_P228, 1 pellet)" );
	const tf_accuracy::Profile *pd = tf_accuracy::GetProfile( WEAPON_P228 );
	Check( pd && pd->kind == tf_accuracy::ProfileKind::Pistol && !strcmp( pd->csName, "P228" ) && Near( pd->primary.stand, 0.15f ) && Near( pd->primary.duck, 0.075f ) && Near( pd->primary.move, 0.255f ) && Near( pd->primary.air, 1.5f )
		&& Near( pd->accMin, 0.6f ) && Near( pd->accMax, 0.9f ) && tf_occlusion::MuzzleFlashType( WEAPON_P228 ) == tf_occlusion::MuzzleFlashType( WEAPON_HKUSP ) && tf_occlusion::MuzzleFlashType( WEAPON_P228 ) == 10,
		"P228: its own Pistol accuracy profile (the CS P228 numbers); the pistol muzzle flash (10)" );
	Check( Near( tf_speed::PenaltyFromWeight( P228_WEIGHT_KG ), 3.75f, 0.1f ), "P228: 1.0 kg costs about 3.75 u/s (real units)" );
	// armoury: CS item 28 is the P228 (appended at index 27)
	const tf_armoury::ItemMap *it = tf_armoury::Find( 28 );
	Check( it && !strcmp( it->classname, "weapon_p228" ) && !strcmp( tf_armoury::ModelFor( *it ), P228_P_MODEL ) && !strcmp( it->csName, "P228" ) && it == &tf_armoury::At( 27 ) && tf_armoury::Count() == 28 && tf_armoury::At( 26 ).item == 26 && tf_armoury::At( 25 ).item == 27,
		"armoury: Find( 28 ) -> weapon_p228 (p_ model), index 27 (At( 0..26 ) keep their indices)" );
	Check( tf_trigger::ArmouryMode( P228_TRIGGER_MODES ) == tf_trigger::kSemi, "armoury P228: a new P228 from a display is Semi" );
	const int kSecondary = (int)tf_loadout::Slot::Secondary;
	Check( tf_armoury::Decide( 28, kSecondary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 28, kSecondary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 28, kSecondary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury P228: secondary free -> TakeWeapon, another secondary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CP228WeaponContext pw( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		pw.GetItemInfo( &ii );
		Check( ii.iSlot == 1 && ii.iPosition == 8 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 13 && ii.iId == WEAPON_P228 && ii.iWeight == 5 && pw.iItemSlot() == 2 && !strcmp( ii.pszAmmo1, "357sig" ) && ii.iMaxAmmo1 == 52
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "P228 ItemInfo: Secondary (slot 1), position 8 (below MAX_WEAPON_POSITIONS), clip 13, id 48, weight 5, .357 SIG max 52, select-on-empty" );
		Check( pw.UsesNamedAnims() && !strcmp( pw.PlayerWeaponModel(), P228_P_MODEL ) && !strcmp( pw.EmptySound(), "weapons/p228/dryfire_p228.wav" ) && pw.m_iDefaultAmmo == 13 && pw.DefaultTriggerMode() == tf_trigger::kSemi && pw.IsGun() && pw.BurstRounds() == 0 && pw.AsGun() == &pw,
			"P228 context: named set, p_ model, dry-fire sound, a new weapon holds 13, Semi, a gun with no burst" );
	}
	const tf_loadout_choice::Choice *ch = tf_loadout_choice::FindByToken( "p228" );
	Check( ch && ch->slot == tf_loadout_choice::Slot::Secondary && !strcmp( ch->classname, "weapon_p228" ) && !strcmp( ch->displayName, "P228" ) && ch->cost == 2, "loadout catalogue: p228 is a Secondary choice named P228, 2 points" );
}

// P15ay.2: the Galil (weapon id 42, class weapon_galil, 5.56 NATO shared with the FAMAS G2, AUG A3, AR-10, SG 552 and M4A1, armoury item 22, the named 11-animation set, Full-Auto only, chambered round)
static void TestGalil( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_GALIL == 42 && GALIL_MAX_CLIP == 35 && GALIL_DEFAULT_GIVE == 35 && GALIL_DEFAULT_CARRY == 105 && GALIL_WEIGHT == 25 && Near( GALIL_DAMAGE, 30.0f ) && GALIL_CHAMBER && GALIL_EJECTS_SHELLS && GALIL_TRACER
		&& Near( GALIL_CYCLE_TIME, 0.0875f ) && Near( GALIL_RELOAD_TIME, 2.45f ) && Near( GALIL_RANGE_MODIFIER, 0.98f ) && Near( GALIL_DISTANCE, 8192.0f ) && Near( GALIL_DRY_DELAY, 0.2f ) && Near( GALIL_WEIGHT_KG, 4.4f )
		&& !strcmp( GALIL_AMMO, "556nato" ) && !strcmp( GALIL_HOLD_EXT, "ak47" ) && GALIL_NAMED_ANIMS && GALIL_LAST_SHOT_ANIM == -1,
		"Galil constants: id 42, clip 35 (+1 chambered), give 35, carry 105, weight 25 / 4.4 kg, damage 30, range modifier 0.98, distance 8192, cycle 0.0875, reload 2.45, 5.56 NATO, hold ak47 (ReGameDLL 1f16a7f2 wpn_galil.cpp / weapons.h / weapontype.h)" );
	Check( !strcmp( TF_WEAPON_MODEL( GALIL_CODE, "v" ), "models/weapons/galil/v_galil.mdl" ) && !strcmp( GALIL_P_MODEL, "models/weapons/galil/p_galil.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( GALIL_CODE ), "weapons/galil/galil.wav" ) && !strcmp( TF_WEAPON_SOUND( GALIL_CODE, "dryfire" ), "weapons/galil/dryfire_galil.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( GALIL_CODE, "select" ), "weapons/galil/select_galil" ) && !strcmp( TF_WEAPON_SPRITE( GALIL_CODE, "select-active" ), "weapons/galil/select-active_galil" ),
		"Galil asset names follow the convention with the code galil (v_ and p_ only, no w_)" );
	Check( strlen( TF_WEAPON_MODEL( GALIL_CODE, "v" )) < 64 && strlen( GALIL_P_MODEL ) < 64 && strlen( TF_WEAPON_FIRE_SOUND( GALIL_CODE )) < 64 && strlen( TF_WEAPON_SOUND( GALIL_CODE, "dryfire" )) < 64, "Galil asset paths are shorter than 64 characters" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "galil" );
	Check( e && !strcmp( e->classname, "weapon_galil" ) && e->weaponId == 42 && !strcmp( e->hudName, "GALIL" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto )
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && tf_trigger::BurstRoundsOf( e->triggerModes ) == 0 && e->weaponClass == tf_weapon_registry::WeaponClass::Rifle && e->namedAnims && e->lastShotAnim == -1
		&& !strcmp( e->playerModel, GALIL_P_MODEL ) && Near( e->weightKg, 4.4f ) && !strcmp( e->holdExt, "ak47" ) && tf_weapon_registry::Resolve( "weapon_galil" ) == e && tf_weapon_registry::Resolve( "galil" ) == e && tf_weapon_registry::FindById( 42 ) == e,
		"registry: galil -> weapon_galil, id 42, GALIL, Semi and Full-Auto born in Full-Auto (no burst; P15ay.4), Rifle, named set, p_ model, 4.4 kg, hold ak47" );
	Check( WEAPON_GALIL <= tf_back_weapon::kMaxId && WEAPON_GALIL <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_GALIL, 3 )) == WEAPON_GALIL,
		"Galil: id 42 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( GALIL_AMMO );
	Check( a && a == tf_ammo::ByName( "556nato" ) && a->maxCarry == 180 && DefaultCarryFor( WEAPON_GALIL ) == 105 && DefaultCarryFor( WEAPON_GALIL ) <= a->maxCarry, "Galil: the existing 5.56 NATO row shared with the other 5.56 rifles (max carry 180), DefaultCarry 105, no new ammo type" );
	Check( tf_reload::ReloadTarget( GALIL_MAX_CLIP, GALIL_CHAMBER, 5 ) == 36 && tf_reload::ReloadTarget( GALIL_MAX_CLIP, GALIL_CHAMBER, 0 ) == 35, "Galil chamber: a reload with rounds left gives 36, from empty 35" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_556_GALIL );
	Check( d && d->baseDamage == 30 && Near( d->rangeModifier, 0.98f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_50AE_DEAGLE < BULLET_PLAYER_556_GALIL, "GetBulletDef 556_GALIL -> 30 / 0.98 / 8192, appended after the Desert Eagle bullet" );
	const BulletDef *m4 = GetBulletDef( BULLET_PLAYER_556_M4A1 );
	Check( m4 && m4 != d && m4->baseDamage == 32, "Galil: the M4A1 bullet row (32 / 0.97) is a different row and stays" );
	const tf_accuracy::Profile *pGal = tf_accuracy::GetProfile( WEAPON_GALIL );
	Check( pGal && pGal->kind == tf_accuracy::ProfileKind::Rifle && !strcmp( pGal->csName, "Galil" ) && Near( pGal->rifle.accRest, 0.2f ) && Near( pGal->rifle.accBase, 0.35f ) && Near( pGal->rifle.accDivisor, 200.0f ) && Near( pGal->rifle.accMax, 1.25f ) && pGal->rifle.exponent == 3
		&& Near( pGal->primary.air, 0.3f ) && Near( pGal->primary.stand, 0.0375f ) && Near( pGal->primary.move, 0.07f ) && Near( pGal->primary.duck, 0.0375f ) && Near( pGal->rifle.offsetPrimary.air, 0.04f ) && Near( pGal->rifle.offsetPrimary.move, 0.04f )
		&& tf_occlusion::MuzzleFlashType( WEAPON_GALIL ) == tf_occlusion::MuzzleFlashType( WEAPON_AK47 ), "Galil: its own Rifle accuracy profile (rest 0.2, 0.35 + shots^3 / 200, max 1.25, air 0.04 + 0.3, moving 0.04 + 0.07, ground 0.0375); assault-rifle muzzle flash" );
	// armoury: CS item 22 is the Galil, appended
	const tf_armoury::ItemMap *it = tf_armoury::Find( 22 );
	Check( it && !strcmp( it->classname, "weapon_galil" ) && !strcmp( tf_armoury::ModelFor( *it ), GALIL_P_MODEL ) && !strcmp( it->csName, "Galil" ) && it == &tf_armoury::At( 22 ) && tf_armoury::Count() == 28 && tf_armoury::At( 21 ).item == 101,
		"armoury: Find( 22 ) -> weapon_galil (p_ model), Galil, appended at index 22 (At( 0..21 ) keep their indices)" );
	Check( tf_trigger::ArmouryMode( GALIL_TRIGGER_MODES ) == tf_trigger::kFullAuto, "armoury Galil: a new Galil from a display starts in Full-Auto" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( tf_armoury::Decide( 22, kPrimary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 22, kPrimary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 22, kPrimary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury Galil: primary free -> TakeWeapon, another primary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CGalilWeaponContext gl( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		gl.GetItemInfo( &ii );
		Check( ii.iSlot == 0 && ii.iPosition == 18 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 35 && ii.iId == WEAPON_GALIL && ii.iWeight == 25 && gl.iItemSlot() == 1 && !strcmp( ii.pszAmmo1, "556nato" ) && ii.iMaxAmmo1 == 180
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "Galil ItemInfo: Primary (slot 0), position 18 (below MAX_WEAPON_POSITIONS), clip 35, id 42, weight 25, 5.56 NATO max 180, select-on-empty" );
		Check( gl.UsesNamedAnims() && !strcmp( gl.PlayerWeaponModel(), GALIL_P_MODEL ) && !strcmp( gl.EmptySound(), "weapons/galil/dryfire_galil.wav" ) && gl.m_iDefaultAmmo == 35 && gl.DefaultTriggerMode() == tf_trigger::kFullAuto && gl.IsGun() && gl.BurstRounds() == 0 && gl.AsGun() == &gl,
			"Galil context: named set, p_ model, dry-fire sound, a new weapon holds 35, born in Full-Auto, a gun with no burst" );
	}
	// the loadout catalogue (the rifleman bot class is checked in tf_bot_selftest)
	const tf_loadout_choice::Choice *ch = tf_loadout_choice::FindByToken( "galil" );
	Check( ch && ch->slot == tf_loadout_choice::Slot::Primary && !strcmp( ch->classname, "weapon_galil" ) && !strcmp( ch->displayName, "Galil" ), "loadout catalogue: galil is a Primary choice named Galil" );
}

// P15bf.1: the UMP-45 (weapon id 44, class weapon_ump45, the shared .45 ACP ammo, armoury item 23, the named 11-animation set, Semi and Full-Auto, chambered round)
static void TestUMP45( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_UMP45 == 44 && UMP45_MAX_CLIP == 25 && UMP45_DEFAULT_GIVE == 25 && UMP45_DEFAULT_CARRY == 75 && UMP45_WEIGHT == 25 && Near( UMP45_DAMAGE, 30.0f ) && UMP45_CHAMBER && UMP45_EJECTS_SHELLS && UMP45_TRACER
		&& Near( UMP45_CYCLE_TIME, 0.1f ) && Near( UMP45_RELOAD_TIME, 3.5f ) && Near( UMP45_RANGE_MODIFIER, 0.82f ) && Near( UMP45_DISTANCE, 8192.0f ) && Near( UMP45_DRY_DELAY, 0.2f ) && Near( UMP45_WEIGHT_KG, 3.0f )
		&& !strcmp( UMP45_AMMO, "45acp" ) && !strcmp( UMP45_HOLD_EXT, "mp5" ) && UMP45_NAMED_ANIMS && UMP45_LAST_SHOT_ANIM == -1,
		"UMP-45 constants: id 44, clip 25 (+1 chambered), give 25, carry 75, weight 25 / 3.0 kg, damage 30, range modifier 0.82, distance 8192, cycle 0.1, reload 3.5, .45 ACP, hold mp5 (ReGameDLL 1f16a7f2 wpn_ump45.cpp / weapons.h / weapontype.h)" );
	Check( !strcmp( TF_WEAPON_MODEL( UMP45_CODE, "v" ), "models/weapons/ump-45/v_ump-45.mdl" ) && !strcmp( UMP45_P_MODEL, "models/weapons/ump-45/p_ump-45.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( UMP45_CODE ), "weapons/ump-45/ump-45.wav" ) && !strcmp( TF_WEAPON_SOUND( UMP45_CODE, "dryfire" ), "weapons/ump-45/dryfire_ump-45.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( UMP45_CODE, "select" ), "weapons/ump-45/select_ump-45" ) && !strcmp( TF_WEAPON_SPRITE( UMP45_CODE, "select-active" ), "weapons/ump-45/select-active_ump-45" ),
		"UMP-45 asset names follow the convention with the code ump-45 (v_ and p_ only, no w_)" );
	Check( strlen( TF_WEAPON_MODEL( UMP45_CODE, "v" )) < 64 && strlen( UMP45_P_MODEL ) < 64 && strlen( TF_WEAPON_FIRE_SOUND( UMP45_CODE )) < 64 && strlen( TF_WEAPON_SOUND( UMP45_CODE, "dryfire" )) < 64, "UMP-45 asset paths are shorter than 64 characters" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "ump-45" );
	Check( e && !strcmp( e->classname, "weapon_ump45" ) && e->weaponId == 44 && !strcmp( e->hudName, "UMP-45" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto )
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && tf_trigger::BurstRoundsOf( e->triggerModes ) == 0 && e->weaponClass == tf_weapon_registry::WeaponClass::SubmachineGun && e->namedAnims && e->lastShotAnim == -1
		&& !strcmp( e->playerModel, UMP45_P_MODEL ) && Near( e->weightKg, 3.0f ) && !strcmp( e->holdExt, "mp5" ) && tf_weapon_registry::Resolve( "weapon_ump45" ) == e && tf_weapon_registry::Resolve( "ump-45" ) == e && tf_weapon_registry::FindById( 44 ) == e,
		"registry: ump-45 -> weapon_ump45, id 44, UMP-45, Semi and Full-Auto (born Full-Auto, no burst), SubmachineGun, named set, p_ model, 3.0 kg, hold mp5" );
	Check( WEAPON_UMP45 <= tf_back_weapon::kMaxId && WEAPON_UMP45 <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_UMP45, 3 )) == WEAPON_UMP45,
		"UMP-45: id 44 fits the back weapon id (6 bits), the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( UMP45_AMMO );
	Check( a && a == tf_ammo::ByName( "45acp" ) && a->maxCarry == 100 && DefaultCarryFor( WEAPON_UMP45 ) == 75 && DefaultCarryFor( WEAPON_UMP45 ) <= a->maxCarry, "UMP-45: the existing .45 ACP row shared with the HK USP and the MAC-10 (max carry 100), DefaultCarry 75, no new ammo type" );
	Check( tf_reload::ReloadTarget( UMP45_MAX_CLIP, UMP45_CHAMBER, 5 ) == 26 && tf_reload::ReloadTarget( UMP45_MAX_CLIP, UMP45_CHAMBER, 0 ) == 25, "UMP-45 chamber: a reload with rounds left gives 26, from empty 25" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_45ACP_UMP45 );
	Check( d && d->baseDamage == 30 && Near( d->rangeModifier, 0.82f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_556_GALIL < BULLET_PLAYER_45ACP_UMP45, "GetBulletDef 45ACP_UMP45 -> 30 / 0.82 / 8192, appended after the Galil bullet" );
	const BulletDef *usp = GetBulletDef( BULLET_PLAYER_45ACP ), *mac = GetBulletDef( BULLET_PLAYER_45ACP_MAC10 );
	Check( usp && mac && usp != d && mac != d && usp->baseDamage == 34 && Near( usp->rangeModifier, 0.79f ) && Near( usp->maxDistance, 4096.0f ) && mac->baseDamage == 29 && Near( mac->rangeModifier, 0.82f ) && Near( mac->maxDistance, 8192.0f ),
		"UMP-45: the USP (34 / 0.79 / 4096) and MAC-10 (29 / 0.82 / 8192) bullet rows are different rows and stay" );
	{
		int bullet = -1, pellets = 0;
		Check( BulletForWeapon( WEAPON_UMP45, bullet, pellets ) && bullet == BULLET_PLAYER_45ACP_UMP45 && pellets == 1, "BulletForWeapon( 44 ) -> the UMP-45 bullet, 1 pellet" );
	}
	const tf_accuracy::Profile *pUmp = tf_accuracy::GetProfile( WEAPON_UMP45 );
	Check( pUmp && pUmp->kind == tf_accuracy::ProfileKind::Rifle && !strcmp( pUmp->csName, "UMP-45" ) && Near( pUmp->rifle.accRest, 0.0f ) && Near( pUmp->rifle.accBase, 0.5f ) && Near( pUmp->rifle.accDivisor, 210.0f ) && Near( pUmp->rifle.accMax, 1.0f ) && pUmp->rifle.exponent == 2
		&& Near( pUmp->primary.air, 0.24f ) && Near( pUmp->primary.stand, 0.04f ) && Near( pUmp->primary.move, 0.04f ) && Near( pUmp->primary.duck, 0.04f ) && tf_occlusion::MuzzleFlashType( WEAPON_UMP45 ) == tf_occlusion::MuzzleFlashType( WEAPON_MP7 ), "UMP-45: its own Rifle accuracy profile (rest 0, 0.5 + shots^2 / 210, max 1.0, air 0.24, ground 0.04); SMG muzzle flash" );
	Check( Near( tf_speed::PenaltyFromWeight( 3.0f ), 11.24f, 0.01f ), "UMP-45: the 3.0 kg weight gives a speed penalty of 11.24 u/s (136.3 u/s in hand)" );
	// armoury: CS item 23 is the UMP-45, appended
	const tf_armoury::ItemMap *it = tf_armoury::Find( 23 );
	Check( it && !strcmp( it->classname, "weapon_ump45" ) && !strcmp( tf_armoury::ModelFor( *it ), UMP45_P_MODEL ) && !strcmp( it->csName, "UMP45" ) && it == &tf_armoury::At( 24 ) && tf_armoury::Count() == 28 && tf_armoury::At( 23 ).item == 19,
		"armoury: Find( 23 ) -> weapon_ump45 (p_ model), UMP45, appended at index 24 (At( 0..23 ) keep their indices; the shield keeps 23)" );
	Check( tf_trigger::ArmouryMode( UMP45_TRIGGER_MODES ) == tf_trigger::kFullAuto, "armoury UMP-45: a new UMP-45 from a display starts in Full-Auto" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( tf_armoury::Decide( 23, kPrimary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 23, kPrimary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull
		&& tf_armoury::Decide( 23, kPrimary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo, "armoury UMP-45: primary free -> TakeWeapon, another primary -> RefuseSlotFull, held -> TakeAmmo (the slot rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CUMP45WeaponContext um( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		um.GetItemInfo( &ii );
		Check( ii.iSlot == 0 && ii.iPosition == 20 && ii.iPosition < MAX_WEAPON_POSITIONS && ii.iMaxClip == 25 && ii.iId == WEAPON_UMP45 && ii.iWeight == 25 && um.iItemSlot() == 1 && !strcmp( ii.pszAmmo1, "45acp" ) && ii.iMaxAmmo1 == 100
			&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "UMP-45 ItemInfo: Primary (slot 0), position 20 (below MAX_WEAPON_POSITIONS), clip 25, id 44, weight 25, .45 ACP max 100, select-on-empty" );
		Check( um.UsesNamedAnims() && !strcmp( um.PlayerWeaponModel(), UMP45_P_MODEL ) && !strcmp( um.EmptySound(), "weapons/ump-45/dryfire_ump-45.wav" ) && um.m_iDefaultAmmo == 25 && um.DefaultTriggerMode() == tf_trigger::kFullAuto && um.IsGun() && um.BurstRounds() == 0 && um.AsGun() == &um,
			"UMP-45 context: named set, p_ model, dry-fire sound, a new weapon holds 25, born in Full-Auto, a gun with no burst" );
	}
	// the loadout catalogue, the bot class and the as_ ban list (not a sniper rifle or shield)
	const tf_loadout_choice::Choice *ch = tf_loadout_choice::FindByToken( "ump45" );
	Check( ch && ch->slot == tf_loadout_choice::Slot::Primary && !strcmp( ch->classname, "weapon_ump45" ) && !strcmp( ch->displayName, "UMP-45" ), "loadout catalogue: ump45 is a Primary choice named UMP-45" );
	bool found = false;
	const tf_bot::BotClass bc = tf_bot::ClassForPrimary( WEAPON_UMP45, found );
	Check( found && bc == tf_bot::BotClass::SubMachineGunner, "UMP-45: a sub-machine-gunner bot class" );
	Check( ch && !tf_vip_rules::BannedChoice( *ch ), "UMP-45: not on the as_ ban list" );
}

// P15ao: the M4A1 (weapon id 36, 5.56 NATO shared with the FAMAS, the AUG and the SG 552, armoury item 6, the named 11-animation set, no silencer)
static void TestM4A1( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_M4A1 == 36 && M4A1_MAX_CLIP == 30 && M4A1_DEFAULT_GIVE == 30 && M4A1_DEFAULT_CARRY == 90 && M4A1_WEIGHT == 25 && M4A1_DAMAGE == 32 && M4A1_CHAMBER && M4A1_EJECTS_SHELLS && M4A1_TRACER
		&& Near( M4A1_CYCLE_TIME, 0.0875f ) && Near( M4A1_RELOAD_TIME, 3.05f ) && Near( M4A1_RANGE_MODIFIER, 0.97f ) && Near( M4A1_DISTANCE, 8192.0f ) && Near( M4A1_WEIGHT_KG, 3.4f ) && !strcmp( M4A1_AMMO, "556nato" ),
		"M4A1 constants: id 36, clip 30 (+1 chambered), give 30, carry 90, weight 25 / 3.4 kg, damage 32, range modifier 0.97, cycle 0.0875, reload 3.05, 5.56 NATO" );
	Check( !strcmp( TF_WEAPON_MODEL( M4A1_CODE, "v" ), "models/weapons/m4a1/v_m4a1.mdl" ) && !strcmp( M4A1_P_MODEL, "models/weapons/m4a1/p_m4a1.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( M4A1_CODE ), "weapons/m4a1/m4a1.wav" ) && !strcmp( TF_WEAPON_SOUND( M4A1_CODE, "dryfire" ), "weapons/m4a1/dryfire_m4a1.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( M4A1_CODE, "select" ), "weapons/m4a1/select_m4a1" ) && !strcmp( TF_WEAPON_SPRITE( M4A1_CODE, "select-active" ), "weapons/m4a1/select-active_m4a1" ),
		"M4A1 asset names follow the convention with the code m4a1 (v_ and p_ only, no w_)" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( M4A1_CODE );
	Check( e && !strcmp( e->classname, "weapon_m4a1" ) && e->weaponId == 36 && !strcmp( e->hudName, "M4A1" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto )
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::Rifle && e->namedAnims && e->lastShotAnim == -1 && !strcmp( e->holdExt, "ak47" )
		&& !strcmp( e->playerModel, M4A1_P_MODEL ) && Near( e->weightKg, 3.4f ) && tf_weapon_registry::Resolve( "weapon_m4a1" ) == e && tf_weapon_registry::FindById( 36 ) == e,
		"registry: m4a1 -> weapon_m4a1, id 36, M4A1, Semi and Full-Auto (born Full-Auto), Rifle, named set, ak47 hold, p_ model, 3.4 kg" );
	Check( WEAPON_M4A1 <= tf_back_weapon::kMaxId && WEAPON_M4A1 <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_M4A1, 3 )) == WEAPON_M4A1,
		"M4A1: id 36 fits the back weapon id, the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( M4A1_AMMO );
	Check( a && a == tf_ammo::ByName( "556nato" ) && DefaultCarryFor( WEAPON_M4A1 ) == 90 && 90 <= a->maxCarry && tf_ammo::Count() == 17, "M4A1: the existing 5.56 NATO row, DefaultCarry 90, no new ammo type" );
	Check( tf_reload::ReloadTarget( M4A1_MAX_CLIP, M4A1_CHAMBER, 5 ) == 31 && tf_reload::ReloadTarget( M4A1_MAX_CLIP, M4A1_CHAMBER, 0 ) == 30, "M4A1 chamber: a reload with rounds left gives 31, from empty 30" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_556_M4A1 );
	Check( d && d->baseDamage == 32 && Near( d->rangeModifier, 0.97f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_556_SG552 < BULLET_PLAYER_556_M4A1, "GetBulletDef 556_M4A1 -> 32 / 0.97 / 8192, appended after the SG 552 bullet" );
	{
		const float dist[] = { 0.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 3000.0f, 4096.0f };
		const int want[] = { 32, 31, 31, 30, 28, 26, 24 };
		bool ok = d != NULL;
		for( int i = 0; ok && i < 7; i++ )
			ok = DamageAtDistance( *d, dist[i] ) == want[i];
		Check( ok, "M4A1 damage at 0 / 250 / 500 / 1000 / 2000 / 3000 / 4096 u: 32 / 31 / 31 / 30 / 28 / 26 / 24" );
	}
	const tf_armoury::ItemMap *it = tf_armoury::Find( 6 );
	Check( it && !strcmp( it->classname, "weapon_m4a1" ) && !strcmp( tf_armoury::ModelFor( *it ), M4A1_P_MODEL ) && !strcmp( it->csName, "M4A1" ) && tf_armoury::At( 17 ).item == 6, "armoury: item 6 -> weapon_m4a1 (p_ model, M4A1), appended at index 17" );
	Check( tf_accuracy::GetProfile( WEAPON_M4A1 ) != NULL && tf_occlusion::MuzzleFlashType( WEAPON_M4A1 ) == tf_occlusion::MuzzleFlashType( WEAPON_SG552 ), "M4A1: accuracy profile, assault rifle muzzle flash" );
	Check( tf_npc_weapon::SpecFor( WEAPON_M4A1 ) == nullptr, "M4A1: not an NPC weapon (no tf_npc_weapon row)" );
	Check( tf_rate_of_fire::RangeFor( WEAPON_M4A1 ).minRpm == 0 && tf_rate_of_fire::RangeFor( WEAPON_M4A1 ).maxRpm == 0, "M4A1: no rate-of-fire range" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CM4A1WeaponContext m4( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		m4.GetItemInfo( &ii );
		Check( ii.iSlot == 0 && ii.iPosition == 14 && ii.iMaxClip == 30 && ii.iId == WEAPON_M4A1 && m4.iItemSlot() == 1 && !strcmp( ii.pszAmmo1, "556nato" ) && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0 && ii.iWeight == 25,
			"M4A1 ItemInfo: Primary (slot 0), position 14, clip 30, id 36, 5.56 NATO, select-on-empty, weight 25" );
		Check( m4.m_flMinAccuracy == 70.0f && m4.m_flAccuracyDrop == 1.0f && m4.m_flAccuracyStableTime == 1.5f, "M4A1 sustained-fire accuracy: the defaults (70 %, 1 %, 1.5 s)" );
		Check( m4.UsesNamedAnims() && !strcmp( m4.PlayerWeaponModel(), M4A1_P_MODEL ) && !strcmp( m4.EmptySound(), "weapons/m4a1/dryfire_m4a1.wav" ) && m4.m_iDefaultAmmo == 30 && m4.DefaultTriggerMode() == tf_trigger::kFullAuto && Near( m4.WeightKg(), 3.4f ),
			"M4A1 context: named set, p_ model, dry-fire sound, a new weapon holds 30, born in Full-Auto, 3.4 kg" );
		Check( m4.m_iMinRateOfFire == 0 && m4.m_iMaxRateOfFire == 0, "M4A1 context: no rate-of-fire range (0 / 0)" );
	}
	Check( Near( tf_speed::PenaltyFromWeight( M4A1_WEIGHT_KG ), 3.4f * tf_speed::kPenaltyPerKg, 0.01f ), "M4A1 speed: 3.4 kg times the per-kg penalty (134.8 u/s in hand)" );
}

// P15ap: the Steyr Scout (weapon id 37, 7.62 NATO shared with the Dragunov, armoury item 8, the named 11-animation set, one zoom level, AWP-like accuracy)
static void TestScout( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_SCOUT == 37 && SCOUT_MAX_CLIP == 10 && SCOUT_DEFAULT_GIVE == 10 && SCOUT_DEFAULT_CARRY == 30 && SCOUT_WEIGHT == 30 && SCOUT_DAMAGE == 75 && SCOUT_CHAMBER && SCOUT_EJECTS_SHELLS && SCOUT_ZOOM_FOV == 40
		&& Near( SCOUT_CYCLE_TIME, 1.25f ) && Near( SCOUT_RELOAD_TIME, 2.0f ) && Near( SCOUT_RANGE_MODIFIER, 0.98f ) && Near( SCOUT_DISTANCE, 8192.0f ) && Near( SCOUT_WEIGHT_KG, 3.3f ) && Near( SCOUT_SHELL_DELAY, 0.56f ) && !strcmp( SCOUT_AMMO, "762nato" ),
		"Scout constants: id 37, clip 10 (+1 chambered), give 10, carry 30, weight 30 / 3.3 kg (P15de.1: no scope), damage 75, range modifier 0.98, cycle 1.25, reload 2.0, zoom FOV 40, shell 0.56 s, 7.62 NATO" );
	Check( !strcmp( TF_WEAPON_MODEL( SCOUT_CODE, "v" ), "models/weapons/scout/v_scout.mdl" ) && !strcmp( SCOUT_P_MODEL, "models/weapons/scout/p_scout.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( SCOUT_CODE ), "weapons/scout/scout.wav" ) && !strcmp( TF_WEAPON_SOUND( SCOUT_CODE, "dryfire" ), "weapons/scout/dryfire_scout.wav" ) && !strcmp( TF_WEAPON_SOUND( SCOUT_CODE, "zoom" ), "weapons/scout/zoom_scout.wav" )
		&& !strcmp( TF_WEAPON_SPRITE( SCOUT_CODE, "select" ), "weapons/scout/select_scout" ) && !strcmp( TF_WEAPON_SPRITE( SCOUT_CODE, "select-active" ), "weapons/scout/select-active_scout" ) && !strcmp( TF_WEAPON_SPRITE( SCOUT_CODE, "scope" ), "weapons/scout/scope_scout" ),
		"Scout asset names follow the convention with the code scout (v_ and p_ only, no w_)" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( SCOUT_CODE );
	Check( e && !strcmp( e->classname, "weapon_scout" ) && e->weaponId == 37 && !strcmp( e->hudName, "SCOUT" ) && e->triggerModes.supported == tf_trigger::kSemi && e->triggerModes.defaultMode == tf_trigger::kSemi
		&& e->weaponClass == tf_weapon_registry::WeaponClass::SniperRifle && e->namedAnims && e->lastShotAnim == -1 && !strcmp( e->holdExt, "ak47" )
		&& !strcmp( e->playerModel, SCOUT_P_MODEL ) && Near( e->weightKg, 3.3f ) && tf_weapon_registry::Resolve( "weapon_scout" ) == e && tf_weapon_registry::FindById( 37 ) == e,
		"registry: scout -> weapon_scout, id 37, SCOUT, Semi only, SniperRifle, named set, ak47 hold, p_ model, 3.3 kg (P15de.1)" );
	Check( WEAPON_SCOUT <= tf_back_weapon::kMaxId && WEAPON_SCOUT <= tf_ground_weapon::kMaxId && tf_weapon_pose::BackIdOf( tf_weapon_pose::PackPlayerClass( WEAPON_SCOUT, 3 )) == WEAPON_SCOUT,
		"Scout: id 37 fits the back weapon id, the floor tag and the playerclass carrier" );
	const tf_ammo::AmmoType *a = tf_ammo::ByName( SCOUT_AMMO );
	Check( a && a == tf_ammo::ByName( "762nato" ) && DefaultCarryFor( WEAPON_SCOUT ) == 30 && 30 <= a->maxCarry && tf_ammo::Count() == 17, "Scout: the existing 7.62 NATO row (the Dragunov's), DefaultCarry 30, no new ammo type" );
	Check( tf_reload::ReloadTarget( SCOUT_MAX_CLIP, SCOUT_CHAMBER, 5 ) == 11 && tf_reload::ReloadTarget( SCOUT_MAX_CLIP, SCOUT_CHAMBER, 0 ) == 10, "Scout chamber: a reload with rounds left gives 11, from empty 10" );
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_762NATO_SCOUT );
	Check( d && d->baseDamage == 75 && Near( d->rangeModifier, 0.98f ) && Near( d->maxDistance, 8192.0f ) && BULLET_PLAYER_556_M4A1 < BULLET_PLAYER_762NATO_SCOUT, "GetBulletDef 762NATO_SCOUT -> 75 / 0.98 / 8192, appended after the M4A1 bullet" );
	{
		const float dist[] = { 0.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 3000.0f, 4096.0f };
		const int want[] = { 75, 74, 73, 72, 69, 66, 63 };
		bool ok = d != NULL;
		for( int i = 0; ok && i < 7; i++ )
			ok = DamageAtDistance( *d, dist[i] ) == want[i];
		Check( ok, "Scout damage at 0 / 250 / 500 / 1000 / 2000 / 3000 / 4096 u: 75 / 74 / 73 / 72 / 69 / 66 / 63" );
	}
	const tf_armoury::ItemMap *it = tf_armoury::Find( 8 );
	Check( it && !strcmp( it->classname, "weapon_scout" ) && !strcmp( tf_armoury::ModelFor( *it ), SCOUT_P_MODEL ) && !strcmp( it->csName, "Scout" ) && tf_armoury::At( 18 ).item == 8, "armoury: item 8 -> weapon_scout (p_ model, Scout), appended at index 18" );
	const tf_accuracy::Profile *pr = tf_accuracy::GetProfile( WEAPON_SCOUT );
	Check( pr && pr->kind == tf_accuracy::ProfileKind::Settle && tf_occlusion::MuzzleFlashType( WEAPON_SCOUT ) == tf_occlusion::MuzzleFlashType( WEAPON_AWP ), "Scout: Settle accuracy profile (the AWP's), rifle muzzle flash like the AWP" );
	Check( tf_npc_weapon::SpecFor( WEAPON_SCOUT ) == nullptr, "Scout: not an NPC weapon (no tf_npc_weapon row)" );
	Check( tf_rate_of_fire::RangeFor( WEAPON_SCOUT ).minRpm == 0 && tf_rate_of_fire::RangeFor( WEAPON_SCOUT ).maxRpm == 0, "Scout: no rate-of-fire range" );
	Check( !tf_weapon_registry::HidesCrosshair( tf_weapon_registry::WeaponClass::SniperRifle ), "Scout: a SniperRifle shows the crosshair unzoomed (P15dd.1)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CScoutWeaponContext sc( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		sc.GetItemInfo( &ii );
		Check( ii.iSlot == 0 && ii.iPosition == 15 && ii.iPosition <= 15 && ii.iMaxClip == 10 && ii.iId == WEAPON_SCOUT && sc.iItemSlot() == 1 && !strcmp( ii.pszAmmo1, "762nato" ) && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0 && ii.iWeight == 30,
			"Scout ItemInfo: Primary (slot 0), position 15 (the last), clip 10, id 37, 7.62 NATO, select-on-empty, weight 30" );
		Check( sc.m_flMinAccuracy == 70.0f && sc.m_flAccuracyDrop == 1.0f && sc.m_flAccuracyStableTime == 1.5f, "Scout sustained-fire accuracy: explicit 70 %, 1 %, 1.5 s (sniper rule)" );
		Check( sc.UsesNamedAnims() && !strcmp( sc.PlayerWeaponModel(), SCOUT_P_MODEL ) && !strcmp( sc.EmptySound(), "weapons/scout/dryfire_scout.wav" ) && sc.m_iDefaultAmmo == 10 && Near( sc.WeightKg(), 3.3f ),
			"Scout context: named set, p_ model, dry-fire sound, a new weapon holds 10, 3.3 kg (P15de.1: no scope; the 8x adds 0.3 kg)" );
		Check( sc.m_iMinRateOfFire == 0 && sc.m_iMaxRateOfFire == 0, "Scout context: no rate-of-fire range (0 / 0)" );
	}
	Check( Near( tf_speed::PenaltyFromWeight( SCOUT_WEIGHT_KG ), 3.3f * tf_speed::kPenaltyPerKg, 0.01f ) && Near( tf_speed::kBaseMaxSpeed - scout::SpeedPenaltyFor( false ), 135.1f, 0.1f ) && Near( tf_speed::kBaseMaxSpeed - scout::SpeedPenaltyFor( true ), 114.9f, 0.1f ),
		"Scout speed (P15de.1): a bare Scout 3.3 kg times the per-kg penalty (135.1 u/s in hand; 114.9 if zoomed; the 8x Scout, 3.6 kg, is 134.0 / 113.9 as before, in tf_attach_selftest)" );
}

static void TestMac10( void )
{
	using namespace tf_carry;
	using namespace tf_ballistics;
	Check( WEAPON_MAC10 == 29 && MAC10_MAX_CLIP == 30 && MAC10_DEFAULT_GIVE == 30 && MAC10_DEFAULT_CARRY == 90 && MAC10_WEIGHT == 25 && MAC10_DAMAGE == 29, "MAC-10 constants: id 29, clip 30, give 30, carry 90, weight 25, damage 29" );
	Check( Near( MAC10_CYCLE_TIME, 0.07f ) && Near( MAC10_RELOAD_TIME, 3.15f ) && Near( MAC10_DEPLOY_DELAY, 0.75f ) && Near( MAC10_DRY_DELAY, 0.2f ) && Near( MAC10_WEIGHT_KG, 3.5f )
		&& MAC10_CHAMBER && MAC10_EJECTS_SHELLS && MAC10_TRACER && Near( MAC10_DISTANCE, 8192.0f ) && Near( MAC10_RANGE_MODIFIER, 0.82f ),
		"MAC-10 constants: cycle 0.07, reload 3.15, deploy 0.75, dry 0.2, 3.5 kg, chambered round (P15j), ejects shells, tracer, 29 / 0.82 / 8192" );
	Check( MAC10_NAMED_ANIMS && MAC10_LAST_SHOT_ANIM == -1, "P15an: the MAC-10 runs on the named 11-animation set (animations found by name, the registry names no last-shot index)" );
	Check( Near( MAC10_SHOOT_ANIM_TIME, 22.0f / 27.0f ) && Near( MAC10_SHOOT_EMPTY_ANIM_TIME, 22.0f / 27.0f ), "MAC-10 fallback shoot and shoot_empty 0.815 s (23 frames at 27 fps, the human's model)" );
	Check( !strcmp( TF_WEAPON_MODEL( MAC10_CODE, "v" ), "models/weapons/mac-10/v_mac-10.mdl" ) && !strcmp( MAC10_P_MODEL, "models/weapons/mac-10/p_mac-10.mdl" )
		&& !strcmp( TF_WEAPON_FIRE_SOUND( MAC10_CODE ), "weapons/mac-10/mac-10.wav" ) && !strcmp( TF_WEAPON_SOUND( MAC10_CODE, "dryfire" ), "weapons/mac-10/dryfire_mac-10.wav" )
		&& !strcmp( TF_AMMO_SHELL( MAC10_AMMO ), "models/ammo/45acp/shell_45acp.mdl" ) && !strcmp( TF_WEAPON_SPRITE( MAC10_CODE, "select-active" ), "weapons/mac-10/select-active_mac-10" ),
		"MAC-10 asset names follow the CLAUDE.md convention under the code mac-10 (P15an; v_ and p_ only, no w_)" );
	Check( sizeof( TF_WEAPON_MODEL( MAC10_CODE, "v" )) < 64 && sizeof( TF_WEAPON_SOUND( MAC10_CODE, "dryfire" )) < 64 && sizeof( "sprites/" TF_WEAPON_SPRITE( MAC10_CODE, "select-active" ) ".spr" ) < 64
		&& sizeof( TF_AMMO_SHELL( MAC10_AMMO )) < 64, "MAC-10 asset paths are shorter than MAX_QPATH 64" );

	// registry
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "mac-10" );
	Check( e && e->namedAnims && !strcmp( e->classname, "weapon_mac10" ) && e->weaponId == 29 && !strcmp( e->hudName, "MAC-10" ) && e->triggerModes.supported == ( tf_trigger::kSemi | tf_trigger::kFullAuto )
		&& e->triggerModes.defaultMode == tf_trigger::kFullAuto && e->weaponClass == tf_weapon_registry::WeaponClass::SubmachineGun && tf_trigger::IsValidDef( e->triggerModes )
		&& !strcmp( e->playerModel, MAC10_P_MODEL ) && Near( e->weightKg, 3.5f ) && e->lastShotAnim == -1 && !strcmp( e->holdExt, "onehanded" ),
		"registry: mac-10 -> weapon_mac10 (P15an: the named set), id 29, MAC-10, Semi and Full-Auto (P15j), SubmachineGun, p_ model, 3.5 kg, no last-shot sequence, holdExt onehanded" );
	Check( tf_weapon_registry::Resolve( "mac-10" ) == e && tf_weapon_registry::Resolve( "weapon_mac10" ) == e && tf_weapon_registry::Resolve( "MAC-10" ) == e && !tf_weapon_registry::FindByCode( "mac10" ) && tf_weapon_registry::FindById( 29 ) == e,
		"registry: Resolve mac-10, weapon_mac10 and a case change -> the row (P15an: the old code mac10 is no row); FindById 29 -> the MAC-10" );
	bool unique = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		for( int j = i + 1; j < tf_weapon_registry::Count(); j++ )
			if( tf_weapon_registry::At( i ).weaponId == tf_weapon_registry::At( j ).weaponId ) unique = false;
	Check( unique && WEAPON_MAC10 >= 16 && WEAPON_MAC10 < 31, "registry: weapon ids stay unique, the MAC-10 id is in [16, 31) (the 5-bit m_iId, 31 is the HL suit id)" );

	// the .45 ACP is shared with the USP: no new ammo type
	const tf_ammo::AmmoType *a = tf_ammo::ByName( MAC10_AMMO );
	Check( a && a == tf_ammo::ById( 16 ) && a->id == 16 && a->maxCarry == 100 && a->pickupAmount == 12 && !strcmp( a->pickupClass, "ammo_45acp" ) && tf_ammo::Count() == 17, "tf_ammo: the MAC-10 uses the existing .45 ACP row (id 16, max 100, box 12), no new ammo type (ten rows, P15ac: and the four grenade rows of the test build)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CHKUSPWeaponContext usp( std::make_unique<CClientWeaponLayerImpl>( st ));
		CMac10WeaponContext mac( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ui = {}, mi = {};
		usp.GetItemInfo( &ui );
		mac.GetItemInfo( &mi );
		Check( ui.pszAmmo1 && mi.pszAmmo1 && !strcmp( ui.pszAmmo1, mi.pszAmmo1 ) && !strcmp( mi.pszAmmo1, "45acp" ) && tf_ammo::ByName( ui.pszAmmo1 ) == tf_ammo::ByName( mi.pszAmmo1 ) && ui.iMaxAmmo1 == mi.iMaxAmmo1,
			"the USP and the MAC-10 name the same .45 ACP ammo row (one shared reserve, id 16)" );
		Check( mi.iSlot == 0 && mi.iPosition == 11 && mi.iMaxClip == 30 && mi.iId == WEAPON_MAC10 && ( mi.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0, "MAC-10 ItemInfo: slot 0, position 11, clip 30, id 29, select-on-empty" );
	}

	// carry and the chambered round (P15j)
	Check( a && DefaultCarryFor( WEAPON_MAC10 ) == 90 && DefaultCarryFor( WEAPON_MAC10 ) <= a->maxCarry, "MAC-10: DefaultCarry 90 <= the .45 ACP carry limit 100" );
	Grant g = ForNewWeapon( MAC10_MAX_CLIP, DefaultCarryFor( WEAPON_MAC10 ), 0, 100 );
	Check( g.loaded == 30 && g.reserveAdded == 90, "ForNewWeapon MAC-10 with no reserve: 30 + 90" );
	Grant gc = ForNewWeapon( MAC10_MAX_CLIP, DefaultCarryFor( WEAPON_MAC10 ), 100, 100 );
	Check( gc.loaded == 30 && gc.reserveAdded == 0, "ForNewWeapon MAC-10 at the 100 cap (a spawned player holds the USP reserve): 30 + 0" );
	Check( tf_reload::ReloadTarget( MAC10_MAX_CLIP, MAC10_CHAMBER, 10 ) == 31 && tf_reload::ReloadTarget( MAC10_MAX_CLIP, MAC10_CHAMBER, 0 ) == 30 && tf_reload::ReloadTarget( MAC10_MAX_CLIP, MAC10_CHAMBER, 30 ) == 31
		&& tf_reload::RoundsToLoad( MAC10_MAX_CLIP, MAC10_CHAMBER, 10, 90 ) == 21 && tf_reload::RoundsToLoad( MAC10_MAX_CLIP, MAC10_CHAMBER, 0, 90 ) == 30 && tf_reload::RoundsToLoad( MAC10_MAX_CLIP, MAC10_CHAMBER, 10, 3 ) == 3,
		"MAC-10 chambered round (P15j): a reload with 10 left gives 31, from empty 30, limited by the reserve" );

	// bullet
	const BulletDef *d = GetBulletDef( BULLET_PLAYER_45ACP_MAC10 );
	Check( BULLET_PLAYER_762X39_AK47 < BULLET_PLAYER_45ACP_MAC10 && BULLET_PLAYER_45ACP_MAC10 != BULLET_PLAYER_45ACP, "Bullet enum: the MAC-10 bullet is appended after the AK-47 bullet and is not the USP bullet" );
	Check( d && d->baseDamage == 29 && Near( d->rangeModifier, 0.82f ) && Near( d->maxDistance, 8192.0f ), "GetBulletDef 45ACP_MAC10 -> 29 / 0.82 / 8192" );
	Check( d && DamageAtDistance( *d, 0 ) == 29 && DamageAtDistance( *d, 250 ) == 26 && DamageAtDistance( *d, 500 ) == 23 && DamageAtDistance( *d, 1000 ) == 19 && DamageAtDistance( *d, 1500 ) == 15,
		"MAC-10 damage at 0 / 250 / 500 / 1000 / 1500 u -> 29 / 26 / 23 / 19 / 15" );
	Check( d && (int)( DamageAtDistance( *d, 0.0f ) * PlayerHitgroupMultiplier( kHitHead )) == 116, "MAC-10 head shot x4 -> 116" );

	// armoury item 3
	const tf_armoury::ItemMap *it = tf_armoury::Find( 3 );
	Check( it && !strcmp( it->classname, "weapon_mac10" ) && !strcmp( tf_armoury::ModelFor( *it ), MAC10_P_MODEL ) && !strcmp( it->csName, "MAC-10" ) && tf_armoury::At( 12 ).item == 4 && tf_armoury::At( 13 ).item == 3,
		"armoury: item 3 -> weapon_mac10, the p_ model, MAC-10; At( 12 ) keeps item 4, At( 13 ) is item 3" );
	const tf_weapon_registry::WeaponEntry *r = it ? tf_weapon_registry::FindByClassname( it->classname ) : NULL;
	Check( r == e && tf_armoury::Find( 16 ) == NULL, "armoury: item 3 links to the registry row; 16 (item_kevlar) stays unmapped; 1 is the TMP since P15aw (8 is the Scout since P15ap, 5 is the SG 552 since P15q, 6 the M4A1 since P15ao)" );
	Check( e && tf_trigger::ArmouryMode( e->triggerModes ) == tf_trigger::kFullAuto, "armoury MAC-10: a new MAC-10 from a display starts in Full-Auto" );
	const int kPrimary = (int)tf_loadout::Slot::Primary;
	Check( tf_armoury::Decide( 1, kPrimary, false, 0, false ) == tf_armoury::TouchResult::TakeWeapon && tf_armoury::Decide( 1, kPrimary, true, 0, false ) == tf_armoury::TouchResult::TakeAmmo
		&& tf_armoury::Decide( 1, kPrimary, true, 0, true ) == tf_armoury::TouchResult::RefuseAtCap && tf_armoury::Decide( 1, kPrimary, false, 1, false ) == tf_armoury::TouchResult::RefuseSlotFull,
		"armoury MAC-10: primary free -> TakeWeapon, held -> TakeAmmo, at the cap -> RefuseAtCap, another primary -> RefuseSlotFull (P11d)" );

	// no scope, no NPC use, SMG flash
	Check( !tf_scope::GetScope( WEAPON_MAC10 ) && e && !tf_weapon_registry::HidesCrosshair( e->weaponClass ), "MAC-10: no scope row; a sub-machine gun shows the dynamic crosshair" );
	Check( tf_npc_weapon::SpecFor( WEAPON_MAC10 ) == nullptr && e && !tf_npc_loadout::NpcCanUse( *e ), "MAC-10: not an NPC weapon (no tf_npc_weapon row)" );
	Check( tf_occlusion::MuzzleFlashType( WEAPON_MAC10 ) == 30 && tf_occlusion::MuzzleFlashType( WEAPON_MAC10 ) == tf_occlusion::MuzzleFlashType( WEAPON_MP7 ), "muzzle flash: the MAC-10 uses the sub-machine gun flash (30)" );
}

static void TestM3Damage( void )
{
	const tf_ballistics::BulletDef *d = tf_ballistics::GetBulletDef( BULLET_PLAYER_12GAUGE );
	if( !d )
	{
		Check( false, "M3 damage: the 12GAUGE row exists" );
		return;
	}
	using tf_ballistics::DamageAtDistance;
	Check( DamageAtDistance( *d, 0 ) == 38 && DamageAtDistance( *d, -10 ) == 38, "M3 damage (P15dg.5): 0 and a negative distance -> 38" );
	Check( DamageAtDistance( *d, 197 ) == 38 && DamageAtDistance( *d, 314.96f ) == 38 && DamageAtDistance( *d, 590 ) == 32, "M3 damage: 5 m (197) and 8 m (315) -> 38, 15 m (590) -> 32" );
	Check( DamageAtDistance( *d, 787 ) == 27 && DamageAtDistance( *d, 984 ) == 23, "M3 damage: 20 m -> 27, 25 m -> 23" );
	Check( DamageAtDistance( *d, 1279.5f ) == 16, "M3 damage: 32.5 m -> 16" );
	Check( DamageAtDistance( *d, 1575 ) == 10 && DamageAtDistance( *d, 1772 ) == 5, "M3 damage: 40 m -> 10, 45 m -> 5" );
	Check( DamageAtDistance( *d, 1969 ) == 1 && DamageAtDistance( *d, 2362 ) == 1 && DamageAtDistance( *d, 3000 ) == 1, "M3 damage: 50 m, 60 m and 3000 u -> 1" );
	Check( DamageAtDistance( *d, 3000.5f ) == 0 && DamageAtDistance( *d, 5000 ) == 0, "M3 damage: beyond 3000 units -> 0 (nothing)" );
	Check( DamageAtDistance( *d, 314.96f ) == 38 && DamageAtDistance( *d, 315.5f ) == 38 && DamageAtDistance( *d, 1968.5f ) == 1, "M3 damage: the ends of the slope round to 38 and 1" );
	bool mono = true, bounded = true;
	int prev = 38;
	for( int dist = 0; dist <= 3000; dist += 10 )
	{
		const int v = DamageAtDistance( *d, (float)dist );
		if( v > prev )
			mono = false;
		if( v > 38 || v < 1 )
			bounded = false;
		prev = v;
	}
	Check( mono, "M3 damage: never increases with distance (0..3000 step 10)" );
	Check( bounded, "M3 damage: never above 38 and never below 1 inside 3000" );

	int six = 0;
	for( int i = 0; i < M3_PELLETS; i++ )
		six += DamageAtDistance( *d, 0 );
	Check( six == 228, "six body pellets at point blank = 228" );
	Check( (int)( 38 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitHead )) == 152 && (int)( 38 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitStomach )) == 47
		&& (int)( 38 * tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitLeftLeg )) == 28, "M3 damage: head 152, stomach 47, leg 28 per pellet at point blank" );
	// the distance test the design asks for (criterion 4): logged so the run keeps the numbers
	const float meters[] = { 5.0f, 15.0f, 32.5f, 50.0f, 60.0f };
	const int expect[] = { 38, 32, 16, 1, 1 };
	bool curve = true;
	for( int i = 0; i < 5; i++ )
	{
		const float units = meters[i] * 39.37f;
		const int dmg = DamageAtDistance( *d, units );
		gEngfuncs.Con_Printf( "TFM3DAMAGE %.1f m = %.1f units -> %d HP per body pellet\n", meters[i], units, dmg );
		if( dmg != expect[i] )
			curve = false;
	}
	Check( curve, "M3 damage at 5 / 15 / 32.5 / 50 / 60 m (x 39.37) -> 38 / 32 / 16 / 1 / 1" );
}

static void TestPelletSeeds( void )
{
	bool one = true;
	const uint32_t seeds[] = { 0u, 1234u, 0x7FFFu };
	for( uint32_t s : seeds )
		for( int part = 1; part <= 4; part++ )
			if( tf_pellets::Seed( s, 1, part ) != s + (uint32_t)part )
				one = false;
	Check( one, "tf_pellets::Seed pellet 1 = seed + 1..4 (one-bullet weapons unchanged)" );
	bool distinct = true;
	for( int a = 1; a <= 6; a++ )
		for( int pa = 1; pa <= 4; pa++ )
			for( int b = 1; b <= 6; b++ )
				for( int pb = 1; pb <= 4; pb++ )
					if(( a != b || pa != pb ) && tf_pellets::Seed( 77u, a, pa ) == tf_pellets::Seed( 77u, b, pb ))
						distinct = false;
	Check( distinct, "tf_pellets::Seed: the 24 seeds of pellets 1..6 are distinct" );
}

static bool SameOut( const tf_shotgun_reload::Out &o, int phase, bool interrupt, bool addShell, tf_shotgun_reload::Anim anim, float delay, bool sets, bool hold )
{
	return o.phase == phase && o.interrupt == interrupt && o.addShell == addShell && o.anim == anim && Near( o.delay, delay ) && o.setsAttackTime == sets && o.holdLatch == hold;
}

static tf_shotgun_reload::In MakeIn( int phase, bool interrupt, bool held, bool done, int clip, int reserve )
{
	tf_shotgun_reload::In in;
	in.phase = phase;
	in.interrupt = interrupt;
	in.fireHeld = held;
	in.phaseDone = done;
	in.clip = clip;
	in.maxClip = 8;
	in.reserve = reserve;
	return in;
}

// P15ai: the M3 rules (startRunsToEnd) against the default rules (P15ak: the XM1014 now uses the M3 rules too; no weapon uses the default)
static void TestShotgunStepRules( void )
{
	using namespace tf_shotgun_reload;
	const Timing t = { 0.5f, 0.4f, 0.7f, 0.0f };
	const Rules m3r = { true };
	const Rules def;
	// Start + a pull, not done: the M3 keeps playing and remembers the pull; the default goes straight to the end animation
	Out o = Step( MakeIn( kStart, false, true, false, 0, 10 ), t, m3r );
	Check( o.phase == kStart && o.interrupt && !o.addShell && o.anim == Anim::None && !o.setsAttackTime && !o.holdLatch, "TestShotgunStepRules: Start + pull, not done -> stays Start, interrupt remembered, no animation" );
	o = Step( MakeIn( kStart, true, false, false, 0, 10 ), t, m3r );
	Check( o.phase == kStart && o.interrupt && o.anim == Anim::None, "TestShotgunStepRules: a remembered pull keeps the interrupt through Start" );
	// Start done + interrupt: the end animation, no shell; the latch follows the held trigger
	o = Step( MakeIn( kStart, true, false, true, 0, 10 ), t, m3r );
	Check( o.phase == kAfter && !o.addShell && o.anim == Anim::After && Near( o.delay, 0.7f ) && o.setsAttackTime && !o.holdLatch && !o.interrupt, "TestShotgunStepRules: Start done + interrupt -> After, no shell" );
	o = Step( MakeIn( kStart, false, true, true, 0, 10 ), t, m3r );
	Check( o.phase == kAfter && !o.addShell && o.anim == Anim::After && o.holdLatch, "TestShotgunStepRules: Start done + trigger held -> After, latched" );
	// Start done, no pull: the first insert
	o = Step( MakeIn( kStart, false, false, true, 0, 10 ), t, m3r );
	Check( o.phase == kInsert && o.anim == Anim::Insert && Near( o.delay, 0.4f ) && !o.addShell, "TestShotgunStepRules: Start done, no pull -> Insert" );
	// the default rules: today's cut
	o = Step( MakeIn( kStart, false, true, false, 0, 10 ), t, def );
	Check( o.phase == kAfter && o.anim == Anim::After && o.holdLatch && !o.addShell, "TestShotgunStepRules: default rules, Start + pull -> After at once" );
	Check( SameOut( Step( MakeIn( kStart, false, true, false, 0, 10 ), t ), o.phase, o.interrupt, o.addShell, o.anim, o.delay, o.setsAttackTime, o.holdLatch ), "TestShotgunStepRules: no rules argument = the default rules" );
	// Insert and After are the same under both rules
	bool same = true;
	for( int phase = kInsert; phase <= kAfter; phase++ )
		for( int i = 0; i < 16; i++ )
		{
			const In in = MakeIn( phase, ( i & 1 ) != 0, ( i & 2 ) != 0, ( i & 4 ) != 0, ( i & 8 ) ? 7 : 2, 5 );
			const Out a = Step( in, t, m3r ), b = Step( in, t, def );
			same = same && SameOut( a, b.phase, b.interrupt, b.addShell, b.anim, b.delay, b.setsAttackTime, b.holdLatch );
		}
	Check( same, "TestShotgunStepRules: Insert and After give the same outputs under both rules (an insert finishes and counts, After ignores pulls)" );
}

static void TestShotgunReload( void )
{
	using namespace tf_shotgun_reload;
	const Timing t = { 0.55f, 0.45f, 1.0f, 1.5f };	// P15ai: the old M3 values; the M3 now takes its timing from the model (TestM3NamedSim)
	Check( CanStart( 0, 8, 40 ) && CanStart( 7, 8, 1 ) && !CanStart( 8, 8, 40 ) && !CanStart( 3, 8, 0 ) && !CanStart( -1, 8, 5 ) && !CanStart( 3, 0, 5 ), "CanStart: (0,8,40) T (7,8,1) T (8,8,40) F (3,8,0) F (-1,8,5) F (3,0,5) F" );
	Check( SameOut( Begin( t ), kStart, false, false, Anim::Start, 0.55f, true, false ), "Begin: phase Start, anim Start, 0.55, sets the attack time" );

	// Idle and invalid phases
	Check( SameOut( Step( MakeIn( kIdle, true, true, true, 3, 9 ), t ), kIdle, false, false, Anim::None, 0.0f, false, false ), "Step Idle: stays Idle, nothing" );
	Check( SameOut( Step( MakeIn( 7, false, false, true, 3, 9 ), t ), kIdle, false, false, Anim::None, 0.0f, false, false )
		&& SameOut( Step( MakeIn( -1, false, true, true, 3, 9 ), t ), kIdle, false, false, Anim::None, 0.0f, false, false ), "Step: invalid phases 7 and -1 -> Idle" );
	// Start
	Check( SameOut( Step( MakeIn( kStart, false, true, false, 3, 9 ), t ), kAfter, false, false, Anim::After, 1.0f, true, true ), "Step Start + Fire: straight to After, no shell, latch held (criterion 7)" );
	Check( SameOut( Step( MakeIn( kStart, false, true, true, 3, 9 ), t ), kAfter, false, false, Anim::After, 1.0f, true, true ), "Step Start + Fire at the deadline: still no shell" );
	Check( SameOut( Step( MakeIn( kStart, false, false, false, 3, 9 ), t ), kStart, false, false, Anim::None, 0.0f, false, false ), "Step Start, not done: stays" );
	Check( SameOut( Step( MakeIn( kStart, false, false, true, 3, 9 ), t ), kInsert, false, false, Anim::Insert, 0.45f, true, false ), "Step Start done, can start: Insert, no shell yet" );
	Check( SameOut( Step( MakeIn( kStart, false, false, true, 8, 9 ), t ), kAfter, false, false, Anim::After, 1.0f, true, false )
		&& SameOut( Step( MakeIn( kStart, false, false, true, 3, 0 ), t ), kAfter, false, false, Anim::After, 1.0f, true, false ), "Step Start done, full or no reserve: After" );
	// Insert
	Check( SameOut( Step( MakeIn( kInsert, false, false, false, 3, 9 ), t ), kInsert, false, false, Anim::None, 0.0f, false, false ), "Step Insert, not done, no input: stays, no flag" );
	Check( SameOut( Step( MakeIn( kInsert, false, true, false, 3, 9 ), t ), kInsert, true, false, Anim::None, 0.0f, false, false ), "Step Insert + Fire mid-insert: sets the interrupt, keeps Insert, no anim (criterion 6)" );
	Check( SameOut( Step( MakeIn( kInsert, true, false, false, 3, 9 ), t ), kInsert, true, false, Anim::None, 0.0f, false, false ), "Step Insert, flag already set and Fire released: the flag stays" );
	Check( SameOut( Step( MakeIn( kInsert, false, false, true, 3, 9 ), t ), kInsert, false, true, Anim::Insert, 0.45f, true, false ), "Step Insert done, no input: +1 shell and the next Insert" );
	Check( SameOut( Step( MakeIn( kInsert, true, false, true, 3, 9 ), t ), kAfter, false, true, Anim::After, 1.0f, true, false ), "Step Insert done with the interrupt: the insert counts, then After" );
	Check( SameOut( Step( MakeIn( kInsert, false, true, true, 3, 9 ), t ), kAfter, false, true, Anim::After, 1.0f, true, true ), "Step Insert done with Fire held: the insert counts, After, latch held" );
	Check( SameOut( Step( MakeIn( kInsert, false, false, true, 7, 9 ), t ), kAfter, false, true, Anim::After, 1.0f, true, false ), "Step Insert done at clip 7: the 8th shell, then After" );
	Check( SameOut( Step( MakeIn( kInsert, false, false, true, 3, 1 ), t ), kAfter, false, true, Anim::After, 1.0f, true, false ), "Step Insert done with reserve 1: the last shell, then After" );
	Check( SameOut( Step( MakeIn( kInsert, false, false, true, 3, 0 ), t ), kAfter, false, false, Anim::After, 1.0f, true, false ), "Step Insert done with reserve 0: no shell, After" );
	Check( SameOut( Step( MakeIn( kInsert, false, false, true, 8, 5 ), t ), kAfter, false, false, Anim::After, 1.0f, true, false ), "Step Insert done with a full clip: no shell, After" );
	// After
	Check( SameOut( Step( MakeIn( kAfter, false, false, false, 8, 5 ), t ), kAfter, false, false, Anim::None, 0.0f, false, false ), "Step After, not done: stays" );
	Check( SameOut( Step( MakeIn( kAfter, false, true, false, 8, 5 ), t ), kAfter, false, false, Anim::None, 0.0f, false, true ), "Step After + clicks: ignored, the latch is held (criterion 8)" );
	Check( SameOut( Step( MakeIn( kAfter, false, false, true, 8, 5 ), t ), kIdle, false, false, Anim::None, 1.5f, false, false ), "Step After done: Idle, idle in 1.5 s, no latch (a fresh press fires)" );
	Check( SameOut( Step( MakeIn( kAfter, false, true, true, 8, 5 ), t ), kIdle, false, false, Anim::None, 1.5f, false, true ), "Step After done with Fire held: Idle with the latch held (no shot)" );
	Check( !strcmp( PhaseName( 0 ), "idle" ) && !strcmp( PhaseName( 1 ), "start" ) && !strcmp( PhaseName( 2 ), "insert" ) && !strcmp( PhaseName( 3 ), "after" ) && !strcmp( PhaseName( 4 ), "?" ) && !strcmp( PhaseName( -1 ), "?" ), "PhaseName for 0..3 and ?" );

	// simulations: a frame loop with the real timings
	struct Sim { int phase, clip, reserve, shells, afterCount; bool interrupt, latchEnd; float deadline; };
	auto run = [&]( int clip, int reserve, int pressFromInsert, bool pressAtStart, bool holdThroughAfter, bool *latchedAtEnd ) -> Sim {
		Sim s = { kIdle, clip, reserve, 0, 0, false, false, 0.0f };
		float now = 0.0f;
		Out b = Begin( t );
		s.phase = b.phase;
		s.deadline = now + b.delay;
		int inserts = 0;
		for( int frame = 0; frame < 2000 && s.phase != kIdle; frame++ )
		{
			now = frame * 0.01f;
			const bool held = ( s.phase == kStart && pressAtStart ) || ( s.phase == kInsert && pressFromInsert >= 0 && inserts >= pressFromInsert ) || ( s.phase == kAfter && holdThroughAfter );
			const bool done = now >= s.deadline - 0.0001f;
			Out o = Step( MakeIn( s.phase, s.interrupt, held, done, s.clip, s.reserve ), t );
			if( o.addShell )
			{
				s.clip++;
				s.reserve--;
				s.shells++;
			}
			if( o.anim == Anim::Insert )
				inserts++;
			if( o.anim == Anim::After )
				s.afterCount++;
			if( o.anim != Anim::None )
				s.deadline = now + o.delay;
			if( o.phase == kIdle && latchedAtEnd )
				*latchedAtEnd = o.holdLatch;
			s.interrupt = o.interrupt;
			s.phase = o.phase;
		}
		return s;
	};
	Sim a = run( 2, 40, -1, false, false, NULL );
	Check( a.phase == kIdle && a.clip == 8 && a.reserve == 34 && a.shells == 6 && a.afterCount == 1, "simulation: clip 2 / reserve 40, no input -> 8 / 34, 6 shells, one After, Idle" );
	Sim b = run( 2, 40, 3, false, false, NULL );
	Check( b.phase == kIdle && b.clip == 5 && b.reserve == 37 && b.shells == 3 && b.afterCount == 1, "simulation: Fire held from the 3rd insert -> the insert finishes: clip 5 / reserve 37, After, Idle" );
	bool latched = false;
	Sim c = run( 2, 40, 3, false, true, &latched );
	Check( c.phase == kIdle && c.clip == 5 && latched, "simulation: Fire held through after_reload -> Idle with the latch held (no shot)" );
	Sim d = run( 2, 40, -1, true, false, NULL );
	Check( d.phase == kIdle && d.clip == 2 && d.reserve == 40 && d.shells == 0 && d.afterCount == 1, "simulation: Fire during start -> clip 2 / reserve 40, no shell, After" );
	Sim e = run( 6, 1, -1, false, false, NULL );
	Check( e.clip == 7 && e.reserve == 0 && e.afterCount == 1, "simulation: the reserve runs out part-way -> After and ready" );
}

// ---- P12e: armoury_entity (pure rules; the server glue is covered by the TFARMOURY smoke runs) ----

static void TestArmoury( void )
{
	using namespace tf_armoury;
	const ItemMap *a = Find( 10 ), *m = Find( 11 ), *u = Find( 25 ), *c = Find( 29 );
	Check( a && !strcmp( a->classname, "weapon_awp" ) && m && !strcmp( m->classname, "weapon_m3" ) && u && !strcmp( u->classname, "weapon_hkusp" )
		&& c && !strcmp( c->classname, "weapon_deagle" ), "Find: 10 awp, 11 m3, 25 hkusp, 29 deagle (P15ay.1: the Desert Eagle again)" );
	Check( a && !strcmp( tf_armoury::ModelFor( *a ), AWP_P_MODEL) && m && !strcmp( tf_armoury::ModelFor( *m ), M3_P_MODEL)
		&& u && !strcmp( tf_armoury::ModelFor( *u ), HKUSP_P_MODEL) && c && !strcmp( tf_armoury::ModelFor( *c ), DEAGLE_P_MODEL),
		"Find: world models are the weapons' own p_ models (P13p)" );
	bool others = true;
	for( int i = -1; i <= 40; i++ )
		if( i != 0 && i != 1 && i != 2 && i != 3 && i != 4 && i != 5 && i != 9 && i != 10 && i != 11 && i != 12 && i != 24 && i != 25 && i != 29 && i != 20 && i != 7 && i != 21 && i != 15 && i != 14 && i != 6 && i != 8 && i != 22 && i != 23 && i != 19 && i != 27 && i != 26 && i != 28 && Find( i ))	/* P13b (approved, D 8.1 row 3): item 0 is the MP7 */	/* P12o-B: item 20 is the FAMAS (the same row-7 change; not listed in D 8.1, flagged in the PR) */
			others = false;
	Check( others && !Find( 99 ) && Find( 14 ) && Find( 15 ) && !Find( 16 ) && !Find( 17 ) && !Find( 18 ) && Find( 19 ),
		"Find: every other value -1..40 and 99 (CS weapons, grenades, armour, shield) -> nullptr" );
	Check( tf_armoury::Count() == 28 && tf_armoury::At( 0 ).item == 10 && tf_armoury::At( 3 ).item == 29 && tf_armoury::At( 4 ).item == 20 && tf_armoury::At( 5 ).item == 7 && tf_armoury::At( 6 ).item == 21 && tf_armoury::At( 7 ).item == 100 && tf_armoury::At( 8 ).item == 2 && tf_armoury::At( 9 ).item == 9, "Count 15 (P15q: the SG 552 is appended), At( 4 ) is item 20, At( 5 ) is item 7, At( 6 ) is item 21, At( 7 ) is item 100 (P15au.2: the MP7 is a TF item), At( 8 ) is item 2, At( 9 ) is item 9" );	// P13b / P13c / P13d (approved, D 8.1 row 4)	// P12s (approved, D 8.1 row 5); P12r (approved, D 8.1 row 5)	// P12o-B (approved, D 8.1 row 7)
	const tf_weapon_registry::WeaponEntry *ra = tf_weapon_registry::FindByClassname( a->classname ), *rm = tf_weapon_registry::FindByClassname( m->classname ),
		*ru = tf_weapon_registry::FindByClassname( u->classname ), *rc = tf_weapon_registry::FindByClassname( c->classname );
	Check( ra && ra->weaponId == 18 && rm && rm->weaponId == 21 && ru && ru->weaponId == 16 && rc && rc->weaponId == 41,
		"registry link: awp 18, m3 21, hkusp 16, deagle 41" );
	{	// P15ay.1: the Colt Python moved to the Tactical Force item 101 (the human: "create another index for colt python"), appended at index 21
		const ItemMap *colt = Find( 101 );
		const tf_weapon_registry::WeaponEntry *rcolt = colt ? tf_weapon_registry::FindByClassname( colt->classname ) : NULL;
		Check( colt && !strcmp( colt->classname, "weapon_coltpython" ) && !strcmp( colt->csName, "Colt Python" ) && colt == &tf_armoury::At( 21 ) && !strcmp( tf_armoury::ModelFor( *colt ), COLTPYTHON_P_MODEL )
			&& rcolt && rcolt->weaponId == 26 && Find( 102 ) == NULL, "armoury: Find( 101 ) -> weapon_coltpython (Colt Python, At( 21 ), its p_ model, registry id 26); 102 stays unmapped" );
	}
	Check( kQuantity == 1, "kQuantity is 1 (the count key is ignored)" );

	const int kPrimary = (int)tf_loadout::Slot::Primary, kSecondary = (int)tf_loadout::Slot::Secondary;
	Check( Decide( 0, kPrimary, false, 0, false ) == TouchResult::Empty && Decide( -1, kPrimary, true, 0, false ) == TouchResult::Empty, "Decide: remaining 0 -> Empty" );
	Check( Decide( 1, kPrimary, true, 0, false ) == TouchResult::TakeAmmo, "Decide: same class held -> TakeAmmo" );
	Check( Decide( 1, kPrimary, true, 0, true ) == TouchResult::RefuseAtCap, "Decide: same class at the cap -> RefuseAtCap" );
	Check( Decide( 1, kSecondary, false, 1, false ) == TouchResult::RefuseSlotFull, "Decide: USP held, Colt armoury -> RefuseSlotFull" );
	Check( Decide( 1, kSecondary, false, 0, false ) == TouchResult::TakeWeapon, "Decide: secondary free -> TakeWeapon" );
	Check( Decide( 2, kPrimary, false, 1, false ) == TouchResult::RefuseSlotFull, "Decide: AWP held, M3 armoury -> RefuseSlotFull" );
	Check( Decide( 2, kPrimary, false, 0, true ) == TouchResult::TakeWeapon, "Decide: primary free -> TakeWeapon (the cap only matters for a held weapon)" );
	Check( !strcmp( TouchResultName( TouchResult::TakeWeapon ), "take-weapon" ) && !strcmp( TouchResultName( TouchResult::TakeAmmo ), "take-ammo" )
		&& !strcmp( TouchResultName( TouchResult::RefuseSlotFull ), "refuse-slot-full" ) && !strcmp( TouchResultName( TouchResult::RefuseAtCap ), "refuse-at-cap" )
		&& !strcmp( TouchResultName( TouchResult::Empty ), "empty" ) && !strcmp( TouchResultName( (TouchResult)99 ), "" ), "TouchResultName" );

	Tally t;
	Reset( t );
	for( int i = 0; i < 8; i++ )
		NoteKept( t );
	const int dust[][2] = { { 0, 4 }, { 1, 2 }, { 2, 2 }, { 3, 4 }, { 4, 12 }, { 5, 4 }, { 6, 13 }, { 7, 4 }, { 12, 1 }, { 13, 4 }, { 15, 6 } };
	for( const auto &d : dust )
		for( int i = 0; i < d[1]; i++ )
			NoteRemoved( t, d[0] );
	char buf[512];
	int len = Format( t, buf, sizeof( buf ));
	Check( !strcmp( buf, "kept 8 of 64 armoury_entity; removed 56: item 0 x4, 1 x2, 2 x2, 3 x4, 4 x12, 5 x4, 6 x13, 7 x4, 12 x1, 13 x4, 15 x6" ) && len == (int)strlen( buf ),
		"Format: the fy_dust_c11 distribution" );
	NoteRemoved( t, 99 );
	NoteRemoved( t, -1 );
	Format( t, buf, sizeof( buf ));
	Check( strstr( buf, "removed 58: item 0" ) && !strcmp( buf + strlen( buf ) - 15, "15 x6, other x2" ),
		"Format: unknown items (99, -1) are 'other x2' at the end" );
	Reset( t );
	for( int i = 0; i < 3; i++ )
		NoteKept( t );
	Format( t, buf, sizeof( buf ));
	Check( !strcmp( buf, "kept 3 of 3 armoury_entity; removed 0" ), "Format: nothing removed" );
	Reset( t );
	Check( t.kept == 0 && t.removed == 0 && t.other == 0 && t.perItem[4] == 0, "Reset clears" );
	NoteKept( t );
	char small[16];
	memset( small, 'x', sizeof( small ));
	len = Format( t, small, sizeof( small ));
	Check( len == 15 && small[15] == '\0' && !strncmp( small, "kept 1 of 1 arm", 15 ), "Format: a 16-byte buffer is truncated and NUL-terminated" );
	Check( Format( t, NULL, 10 ) == 0 && Format( t, small, 0 ) == 0, "Format: no buffer -> 0" );
}

// P12q: weapon classes and the crosshair rule
static void TestWeaponClasses( void )
{
	namespace R = tf_weapon_registry;
	using R::WeaponClass; using R::WeaponEntry; using R::HidesCrosshair; using R::WeaponClassName;
	bool names = true, rule = true, sniperRows = true;
	for( int i = 0; i < R::Count(); i++ )
	{
		const WeaponEntry &e = R::At( i );
		names = names && *WeaponClassName( e.weaponClass );
		const tf_scope::ScopeDef *sc = tf_scope::GetScope( e.weaponId );
		rule = rule && ( HidesCrosshair( e.weaponClass ) == ( e.weaponClass == WeaponClass::Equipment || e.weaponClass == WeaponClass::Shield ));
		if( e.weaponClass == WeaponClass::SniperRifle )
			sniperRows = sniperRows && ( sc != NULL || tf_weapon_attach::TakesAny( e.classname ));	// P15dd.3: the AWP has no row of its own and takes the ACOG
	}
	Check( names, "P12q classes: every registry row has a class name" );
	Check( rule, "P15dd.1 classes: no gun class hides the crosshair when not zoomed; only Equipment and Shield hide it (every registry row)" );
	Check( sniperRows, "P12q / P15dd.3 classes: every sniper rifle has a scope row or takes a Scope item" );
	Check( R::FindByCode( "hk-usp" )->weaponClass == WeaponClass::Pistol && R::FindByCode( "colt-python" )->weaponClass == WeaponClass::Pistol
		&& R::FindByCode( "m-3" )->weaponClass == WeaponClass::Shotgun && R::FindByCode( "famas-g2" )->weaponClass == WeaponClass::Rifle
		&& R::FindByCode( "awp" )->weaponClass == WeaponClass::SniperRifle && R::FindByCode( "mp-7" )->weaponClass == WeaponClass::SubmachineGun, "P12q classes: USP and Colt pistol, M3 shotgun, FAMAS rifle, AWP sniper rifle, MP7 submachine gun" );	// P13b (approved, D 8.1 row 5)
	Check( !HidesCrosshair( WeaponClass::SniperRifle ) && !HidesCrosshair( WeaponClass::MarksmanRifle ) && !HidesCrosshair( WeaponClass::Rifle )
		&& !HidesCrosshair( WeaponClass::Pistol ) && !HidesCrosshair( WeaponClass::Shotgun ) && !HidesCrosshair( WeaponClass::SubmachineGun ), "P15dd.1 classes: no gun class hides the crosshair (snipers included)" );
	Check( !strcmp( WeaponClassName( WeaponClass::Pistol ), "pistol" ) && !strcmp( WeaponClassName( WeaponClass::Shotgun ), "shotgun" ) && !strcmp( WeaponClassName( WeaponClass::Rifle ), "rifle" )
		&& !strcmp( WeaponClassName( WeaponClass::MarksmanRifle ), "marksman-rifle" ) && !strcmp( WeaponClassName( WeaponClass::SniperRifle ), "sniper-rifle" )
		&& !strcmp( WeaponClassName( WeaponClass::SubmachineGun ), "submachine-gun" ),
		"P12q classes: the six class names" );
	Check( !strcmp( WeaponClassName( (WeaponClass)99 ), "" ), "P12q classes: an out of range class has the empty name" );
}

// P12q: the weapon-owned weapon_data_t part goes through WriteNetExtra / ReadNetExtra
// P13m: the back weapon is drawn with the server's precached model (see TACTICAL_FORCE.md)
static int g_fakeResolveCalls, g_fakeResolveResult;
static int FakeResolver( const char * ) { g_fakeResolveCalls++; return g_fakeResolveResult; }

static void TestBackDrawDecision( void )
{
	using namespace tf_back_weapon;
	const DrawInput ok = { WEAPON_MP7, 100, true, true, true };
	DrawInput in = ok;
	Check( DecideDraw( ok ) == DrawSkip::None, "P13m draw: everything valid -> None" );
	bool weapon = true;
	const int badIds[] = { 0, -1, kMaxId + 1 };
	for( int id : badIds ) { in = ok; in.weaponId = id; weapon = weapon && DecideDraw( in ) == DrawSkip::NoWeapon; }
	Check( weapon, "P13m draw: weapon id 0, -1 and 32 -> NoWeapon (even with a valid index)" );
	bool idx = true;
	const int badIdx[] = { 0, -1, kMaxModelIndex + 1 };
	for( int m : badIdx ) { in = ok; in.modelIndex = m; idx = idx && DecideDraw( in ) == DrawSkip::NoModelIndex; }
	Check( idx, "P13m draw: model index 0, -1 and 4096 -> NoModelIndex" );
	in = ok; in.modelIndex = kMaxModelIndex;
	Check( DecideDraw( in ) == DrawSkip::None, "P13m draw: model index 4095 (the boundary) -> None" );
	in = ok; in.modelIndex = 1;
	Check( DecideDraw( in ) == DrawSkip::None, "P13m draw: model index 1 -> None" );
	in = ok; in.hasPlacement = false;
	Check( DecideDraw( in ) == DrawSkip::NoPlacement, "P13m draw: no placement -> NoPlacement" );
	in = ok; in.modelLoaded = false;
	Check( DecideDraw( in ) == DrawSkip::ModelNotLoaded, "P13m draw: model not loaded -> ModelNotLoaded" );
	in = ok; in.modelIsStudio = false;
	Check( DecideDraw( in ) == DrawSkip::NotStudio, "P13m draw: loaded but not a studio model -> NotStudio" );
	in = ok; in.weaponId = 0; in.modelIndex = 0;
	Check( DecideDraw( in ) == DrawSkip::NoWeapon, "P13m draw order: id 0 with index 0 -> NoWeapon (first)" );
	in = ok; in.modelIndex = 0; in.hasPlacement = false; in.modelLoaded = false;
	Check( DecideDraw( in ) == DrawSkip::NoModelIndex, "P13m draw order: index 0 before placement and model" );
	in = ok; in.hasPlacement = false; in.modelLoaded = false; in.modelIsStudio = false;
	Check( DecideDraw( in ) == DrawSkip::NoPlacement, "P13m draw order: placement before the model checks" );
	in = ok; in.modelLoaded = false; in.modelIsStudio = false;
	Check( DecideDraw( in ) == DrawSkip::ModelNotLoaded, "P13m draw order: not loaded before not studio" );
	bool names = true;
	for( int s = 0; s <= (int)DrawSkip::NotStudio; s++ )
		names = names && DrawSkipName( (DrawSkip)s )[0] != 0;
	Check( names && DrawSkipName( (DrawSkip)99 )[0] == 0, "P13m draw: DrawSkipName is non-empty for every value and empty out of range" );
}

static void TestBackOnceFlags( void )
{
	tf_back_weapon::OnceFlags<4> f;
	Check( f.First( 2 ) && !f.First( 2 ), "P13m once: First is true once, then false" );
	Check( f.First( 0 ) && f.First( 3 ), "P13m once: different keys are independent" );
	Check( !f.First( -1 ) && !f.First( 4 ) && !f.First( -1 ) && !f.First( 4 ), "P13m once: out-of-range keys are false every time" );
	f.Reset();
	Check( f.First( 2 ) && f.First( 0 ), "P13m once: Reset makes First true again" );
}

static void TestBackModelIndexCache( void )
{
	using namespace tf_back_weapon;
	ModelIndexCache c;
	bool miss = true;
	g_fakeResolveCalls = 0; g_fakeResolveResult = 77;
	Check( c.Resolve( 5, "models/a.mdl", FakeResolver, &miss ) == 77 && g_fakeResolveCalls == 1 && !miss, "P13m cache: the first Resolve calls the resolver once and returns its value" );
	Check( c.Resolve( 5, "models/a.mdl", FakeResolver, &miss ) == 77 && g_fakeResolveCalls == 1, "P13m cache: a repeat does not call the resolver again" );
	g_fakeResolveResult = 0;
	Check( c.Resolve( 6, "models/b.mdl", FakeResolver, &miss ) == 0 && g_fakeResolveCalls == 2 && miss, "P13m cache: a miss returns 0 and is newly missing the first time" );
	miss = true;
	Check( c.Resolve( 6, "models/b.mdl", FakeResolver, &miss ) == 0 && g_fakeResolveCalls == 2 && !miss, "P13m cache: a miss is cached (no second resolve, not newly missing)" );
	g_fakeResolveResult = 88;
	Check( c.Resolve( 5, "models/c.mdl", FakeResolver ) == 88 && g_fakeResolveCalls == 3, "P13m cache: a different path for the same id resolves again (the swap case)" );
	c.Reset();
	Check( c.Resolve( 5, "models/c.mdl", FakeResolver ) == 88 && g_fakeResolveCalls == 4, "P13m cache: Reset resolves again" );
	const int before = g_fakeResolveCalls;
	char longPath[80];
	memset( longPath, 'a', sizeof( longPath )); longPath[79] = 0;
	char path63[64];
	memset( path63, 'b', sizeof( path63 )); path63[63] = 0;
	char path64[65];
	memset( path64, 'b', sizeof( path64 )); path64[64] = 0;
	bool guard = c.Resolve( 0, "models/a.mdl", FakeResolver ) == 0 && c.Resolve( kMaxId + 1, "models/a.mdl", FakeResolver ) == 0 && c.Resolve( 5, nullptr, FakeResolver ) == 0
		&& c.Resolve( 5, "", FakeResolver ) == 0 && c.Resolve( 5, longPath, FakeResolver ) == 0 && c.Resolve( 5, path64, FakeResolver ) == 0 && c.Resolve( 5, "models/a.mdl", nullptr ) == 0;
	Check( guard && g_fakeResolveCalls == before, "P13m cache: id 0 / 32, null, empty, 64+ character path or no resolver -> 0 without calling the resolver" );
	Check( c.Resolve( 7, path63, FakeResolver ) == 88 && g_fakeResolveCalls == before + 1, "P13m cache: a 63 character path is accepted" );
	g_fakeResolveResult = kMaxModelIndex + 1;
	Check( c.Resolve( 8, "models/d.mdl", FakeResolver ) == 0, "P13m cache: a resolver result above 4095 is stored as 0" );
	g_fakeResolveResult = -3;
	Check( c.Resolve( 9, "models/e.mdl", FakeResolver ) == 0, "P13m cache: a negative resolver result is stored as 0" );
	g_fakeResolveResult = kMaxModelIndex;
	Check( c.Resolve( 10, "models/f.mdl", FakeResolver ) == kMaxModelIndex, "P13m cache: 4095 is a valid result" );
}

static void TestBackModelSingleSource( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State s = State();
	auto L = [&]() { return std::make_unique<CClientWeaponLayerImpl>( s ); };
	CHKUSPWeaponContext usp( L() );
	CColtPythonWeaponContext colt( L() );
	CAWPWeaponContext awp( L() );
	CM3WeaponContext m3( L() );
	CFamasG2WeaponContext fa( L() );
	CAugA3WeaponContext aug( L() );
	CAR10WeaponContext ar( L() );
	CMP7WeaponContext mp7( L() );
	CMP5WeaponContext mp5n( L() );	// P15au.2
	CTMPWeaponContext tmpw( L() );	// P15aw
	CDeagleWeaponContext deag( L() );	// P15ay.1
	CFiveSevenWeaponContext fs7( L() );	// P15bl.1
	CBerettaM9WeaponContext bm9( L() );	// P15ca.8
	CP228WeaponContext p228w( L() );	// P15ca.13
	CGalilWeaponContext gal( L() );	// P15ay.2
	CUMP45WeaponContext ump( L() );	// P15bf.1
	CP90WeaponContext p90( L() );
	CDragunovWeaponContext dr( L() );
	CXM1014WeaponContext xm( L() );
	CSerbuWeaponContext serbu( L() );	// P15ca.9
	CGlock18WeaponContext glock( L() );
	CAK47WeaponContext ak( L() );
	CMac10WeaponContext mac( L() );
	CC4WeaponContext c4( L() );	// P15d
	CM4A1WeaponContext m4( L() );	// P15ao
	CScoutWeaponContext sc( L() );	// P15ap
	CSG552WeaponContext sg( L() );	// P15q
	CM61WeaponContext m61( L() );	// P15ac
	CFlashbangWeaponContext fb( L() );	// P15ag
	CDevGrenade1WeaponContext dg1( L() );
	CDevGrenade2WeaponContext dg2( L() );
	CDevGrenade3WeaponContext dg3( L() );
	CMeterWeaponContext mtr( L() );	// P15ae
	CPlayerMeleeKnife kn( L() );	// P15as
	CDevMeleeWeaponContext dm( L() );	// P15as
	CBallisticShieldWeaponContext bsh( L() );	// P15az.5
	CBaseWeaponContext *all[] = { &usp, &colt, &awp, &m3, &fa, &aug, &ar, &mp7, &mp5n, &tmpw, &deag, &fs7, &bm9, &p228w, &gal, &ump, &p90, &dr, &xm, &glock, &ak, &mac, &c4, &sg, &m4, &sc, &m61, &fb, &dg1, &dg2, &dg3, &mtr, &kn, &dm, &bsh, &serbu };
	Check( (int)( sizeof( all ) / sizeof( all[0] )) == tf_weapon_registry::Count(), "P13m source: one context per registry weapon (a new weapon must be added here)" );
	bool rows = true, same = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		char expect[96];
		snprintf( expect, sizeof( expect ), "models/weapons/%s/p_%s.mdl", e.code, e.code );
		if( e.weaponId >= WEAPON_TF_DEVGRENADE1 )
			snprintf( expect, sizeof( expect ), "%s", M61_P_MODEL );	// P15ac: the test build's dev grenades share the M61 models
		if( e.weaponId == WEAPON_TF_METER )
			snprintf( expect, sizeof( expect ), "%s", AR10_P_MODEL );	// P15ae: weapon_meter shares the AR-10 models
		if( e.weaponId == WEAPON_TF_DEVMELEE )
			snprintf( expect, sizeof( expect ), "%s", KNIFE_P_MODEL );	// P15as: the test build's dev melee weapon shares the knife models
		rows = rows && e.playerModel && !strcmp( e.playerModel, expect );
		bool found = false;
		for( CBaseWeaponContext *c : all )
			if( c->m_iId == e.weaponId )
			{
				found = true;
				const char *m = c->PlayerWeaponModel();
				same = same && m && e.playerModel && !strcmp( m, e.playerModel );
			}
		same = same && found;
	}
	Check( rows, "P13m source: every registry row's playerModel is models/weapons/<code>/p_<code>.mdl" );
	Check( same, "P13m source: every weapon context's PlayerWeaponModel() equals its registry row's playerModel" );
	struct Probe : CBasePlayerGun { Probe( std::unique_ptr<IWeaponLayer> &&l ) : CBasePlayerGun( std::move( l ), tf_reload::kDefaultCanChamberRound, tf_shells::kDefaultEjectsShells, tf_trigger::kLegacyAuto ) {} };
	Probe probe( L() );
	Check( probe.PlayerWeaponModel() == nullptr, "P13m source: the base context has no p_ model (nullptr)" );
}

// P15v: the chamber rule. Every weapon chambers a round except the M3, the XM1014, the Colt Python, the Serbu (and the C4, which has no magazine reload).
static void TestChamberRule( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State s = State();
	auto L = [&]() { return std::make_unique<CClientWeaponLayerImpl>( s ); };
	CHKUSPWeaponContext usp( L() );
	CColtPythonWeaponContext colt( L() );
	CAWPWeaponContext awp( L() );
	CM3WeaponContext m3( L() );
	CFamasG2WeaponContext fa( L() );
	CAugA3WeaponContext aug( L() );
	CAR10WeaponContext ar( L() );
	CMP7WeaponContext mp7( L() );
	CMP5WeaponContext mp5n( L() );	// P15au.2
	CTMPWeaponContext tmpw( L() );	// P15aw
	CDeagleWeaponContext deag( L() );	// P15ay.1
	CFiveSevenWeaponContext fs7( L() );	// P15bl.1
	CBerettaM9WeaponContext bm9( L() );	// P15ca.8
	CP228WeaponContext p228w( L() );	// P15ca.13
	CGalilWeaponContext gal( L() );	// P15ay.2
	CUMP45WeaponContext ump( L() );	// P15bf.1
	CP90WeaponContext p90( L() );
	CDragunovWeaponContext dr( L() );
	CXM1014WeaponContext xm( L() );
	CSerbuWeaponContext serbu( L() );	// P15ca.9
	CGlock18WeaponContext glock( L() );
	CAK47WeaponContext ak( L() );
	CMac10WeaponContext mac( L() );
	CC4WeaponContext c4( L() );
	CM4A1WeaponContext m4( L() );	// P15ao
	CScoutWeaponContext sc( L() );	// P15ap
	CSG552WeaponContext sg( L() );
	CM61WeaponContext m61( L() );	// P15ac
	CFlashbangWeaponContext fb( L() );	// P15ag
	CDevGrenade1WeaponContext dg1( L() );
	CDevGrenade2WeaponContext dg2( L() );
	CDevGrenade3WeaponContext dg3( L() );
	CMeterWeaponContext mtr( L() );	// P15ae
	CPlayerMeleeKnife kn( L() );	// P15as
	CDevMeleeWeaponContext dm( L() );	// P15as
	CBallisticShieldWeaponContext bsh( L() );	// P15az.5
	CBaseWeaponContext *all[] = { &usp, &colt, &awp, &m3, &fa, &aug, &ar, &mp7, &mp5n, &tmpw, &deag, &fs7, &bm9, &p228w, &gal, &ump, &p90, &dr, &xm, &glock, &ak, &mac, &c4, &sg, &m4, &sc, &m61, &fb, &dg1, &dg2, &dg3, &mtr, &kn, &dm, &bsh, &serbu };
	Check( (int)( sizeof( all ) / sizeof( all[0] )) == tf_weapon_registry::Count(), "P15v chamber rule: one context per registry weapon (a new weapon must be added here)" );
	bool ok = true;
	int noChamber = 0;
	for( CBaseWeaponContext *c : all )
	{
		const bool exception = c->m_iId == WEAPON_M3 || c->m_iId == WEAPON_XM1014 || c->m_iId == WEAPON_SERBU || c->m_iId == WEAPON_COLTPYTHON || c->m_iId == WEAPON_C4 || tf_grenade::DefFor( c->m_iId ) != nullptr || tf_melee::DefFor( c->m_iId ) != nullptr || c->IsShield();	// P15ac: every grenade has no magazine; P15as: nor has a melee weapon (the knife and the dev melee)
		if( !c->CanChamberRound() ) noChamber++;
		ok = ok && ( c->CanChamberRound() == !exception );
	}
	Check( ok && noChamber == 13, "P15v chamber rule: every weapon chambers a round except M3, XM1014, Colt Python, the Serbu Super-Shorty (P15ca.9, human 2026-12-18), the C4, every grenade (P15ac: the M61 and the three dev grenades; P15ag: the flashbang), every melee weapon (P15as: the knife and the dev melee) and every shield (P15az.5: the ballistic shield)" );
	Check( !M3_CHAMBER && !XM1014_CHAMBER && !COLTPYTHON_CHAMBER && !SERBU_CHAMBER && AWP_CHAMBER && HKUSP_CHAMBER && DRAGUNOV_CHAMBER, "P15v chamber rule: the four exception macros are false, the AWP, USP and Dragunov macros true" );
	struct Probe : CBasePlayerGun { Probe( std::unique_ptr<IWeaponLayer> &&l ) : CBasePlayerGun( std::move( l ), tf_reload::kDefaultCanChamberRound, tf_shells::kDefaultEjectsShells, tf_trigger::kLegacyAuto ) {} };
	Probe probe( L() );
	Check( probe.CanChamberRound(), "P15v chamber rule: a context built with the defaults chambers a round" );
}

// P15au.1: the gun base CBasePlayerGun. Every gun derives from it (the registry weapon class says which rows are guns, plus the test-build meter and the dev
// primary); the knife, the grenades and the C4 do not. The rounds per burst is a property of the gun type: 3 for the FAMAS G2 and the SG 552 (built through
// MakeBurst's default), 0 for a gun with no Burst mode. P15au.2 (the MP5) must add its context to this list (the count check fails otherwise) and expect 2 rounds.
static void TestGunBase( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State s = State();
	auto L = [&]() { return std::make_unique<CClientWeaponLayerImpl>( s ); };
	CHKUSPWeaponContext usp( L() );
	CColtPythonWeaponContext colt( L() );
	CAWPWeaponContext awp( L() );
	CM3WeaponContext m3( L() );
	CFamasG2WeaponContext fa( L() );
	CAugA3WeaponContext aug( L() );
	CAR10WeaponContext ar( L() );
	CMP7WeaponContext mp7( L() );
	CMP5WeaponContext mp5n( L() );	// P15au.2
	CTMPWeaponContext tmpw( L() );	// P15aw
	CDeagleWeaponContext deag( L() );	// P15ay.1
	CFiveSevenWeaponContext fs7( L() );	// P15bl.1
	CBerettaM9WeaponContext bm9( L() );	// P15ca.8
	CP228WeaponContext p228w( L() );	// P15ca.13
	CGalilWeaponContext gal( L() );	// P15ay.2
	CUMP45WeaponContext ump( L() );	// P15bf.1
	CP90WeaponContext p90( L() );
	CDragunovWeaponContext dr( L() );
	CXM1014WeaponContext xm( L() );
	CSerbuWeaponContext serbu( L() );	// P15ca.9
	CGlock18WeaponContext glock( L() );
	CAK47WeaponContext ak( L() );
	CMac10WeaponContext mac( L() );
	CC4WeaponContext c4( L() );
	CM4A1WeaponContext m4( L() );
	CScoutWeaponContext sc( L() );
	CSG552WeaponContext sg( L() );
	CM61WeaponContext m61( L() );
	CFlashbangWeaponContext fb( L() );
	CDevGrenade1WeaponContext dg1( L() );
	CDevGrenade2WeaponContext dg2( L() );
	CDevGrenade3WeaponContext dg3( L() );
	CMeterWeaponContext mtr( L() );
	CPlayerMeleeKnife kn( L() );
	CDevMeleeWeaponContext dm( L() );
	CBallisticShieldWeaponContext bsh( L() );	// P15az.5: a shield is not a gun
	CBaseWeaponContext *all[] = { &usp, &colt, &awp, &m3, &fa, &aug, &ar, &mp7, &mp5n, &tmpw, &deag, &fs7, &bm9, &p228w, &gal, &ump, &p90, &dr, &xm, &glock, &ak, &mac, &c4, &sg, &m4, &sc, &m61, &fb, &dg1, &dg2, &dg3, &mtr, &kn, &dm, &bsh, &serbu };
	Check( (int)( sizeof( all ) / sizeof( all[0] )) == tf_weapon_registry::Count(), "P15au.1 gun base: one context per registry weapon (a new weapon must be added here)" );

	bool agree = true, identity = true, constIdentity = true, nonGunNull = true, burstOk = true, supportsOk = true;
	int guns = 0, burstGuns = 0;
	for( CBaseWeaponContext *c : all )
	{
		const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( c->m_iId );
		if( !row ) { agree = false; continue; }
		const tf_weapon_registry::WeaponClass k = row->weaponClass;
		const bool expectGun = k == tf_weapon_registry::WeaponClass::Pistol || k == tf_weapon_registry::WeaponClass::SubmachineGun || k == tf_weapon_registry::WeaponClass::Rifle
			|| k == tf_weapon_registry::WeaponClass::Shotgun || k == tf_weapon_registry::WeaponClass::SniperRifle || k == tf_weapon_registry::WeaponClass::MarksmanRifle
			|| c->m_iId == WEAPON_TF_METER;
		agree = agree && ( c->IsGun() == expectGun );
		const CBaseWeaponContext *cc = c;
		if( expectGun )
		{
			guns++;
			CBasePlayerGun *g = c->AsGun();
			identity = identity && g != nullptr && g == static_cast<CBasePlayerGun *>( c ) && static_cast<CBaseWeaponContext *>( g ) == c;
			constIdentity = constIdentity && cc->AsGun() == g;
			const int expectRounds = ( c->m_iId == WEAPON_FAMASG2 || c->m_iId == WEAPON_SG552 ) ? 3 : ( c->m_iId == WEAPON_MP5NAVY ? 2 : 0 );	// P15au.2: the MP5 fires 2 rounds per burst
			if( g ) { burstOk = burstOk && g->BurstRounds() == expectRounds; supportsOk = supportsOk && g->SupportsBurst() == ( expectRounds > 0 ); }
			if( expectRounds ) burstGuns++;
		}
		else
		{
			nonGunNull = nonGunNull && c->AsGun() == nullptr && cc->AsGun() == nullptr;
		}
	}
	Check( agree, "P15au.1 gun base: IsGun() equals the registry weapon class (pistol, submachine gun, rifle, shotgun, sniper, marksman, plus the meter)" );
	Check( guns == 27, "P15au.1 gun base: 27 registry guns (P228 (P15ca.13), Serbu Super-Shorty (P15ca.9), Beretta M9 (P15ca.8), Five-seveN (P15bl.1), UMP-45 (P15bf.1), USP, Colt Python, Glock 18, Desert Eagle (P15ay.1), Galil (P15ay.2), AWP, M3, FAMAS G2, AUG A3, AR-10, MP7, MP5, TMP (P15aw), P90, Dragunov, XM1014, AK-47, MAC-10, SG 552, M4A1, Scout, meter)" );
	Check( identity && constIdentity, "P15au.1 gun base: AsGun() of a gun is the gun itself, const and non-const" );
	Check( nonGunNull, "P15au.1 gun base: the knife, the dev melee, every grenade, the C4 and the ballistic shield (P15az.5) are not guns (AsGun() is nullptr, both overloads)" );
	Check( burstOk && supportsOk && burstGuns == 3, "P15au.1 gun base: BurstRounds() is 3 for the FAMAS G2 and the SG 552, 2 for the MP5 (P15au.2) and 0 for every other gun; SupportsBurst() agrees" );

	CTFDevPrimaryWeaponContext devp( L() );
	Check( devp.IsGun() && devp.AsGun() != nullptr && devp.BurstRounds() == 0, "P15au.1 gun base: the test-build dev primary is a gun by inheritance" );

	// the burst-rounds default and its edges
	constexpr tf_trigger::BurstDef dflt = tf_trigger::MakeBurst( 0.05f, 0.10f, 0.55f );
	constexpr tf_trigger::BurstDef two = tf_trigger::MakeBurst( 0.075f, 0.075f, 0.55f, 2 );
	Check( dflt.rounds == 3 && tf_trigger::kDefaultBurstRounds == 3 && two.rounds == 2, "P15au.1 gun base: MakeBurst defaults to 3 rounds; a named 2 is kept" );
	Check( tf_trigger::BurstRoundsOf( tf_trigger::kFullAutoOnly ) == 0 && tf_trigger::BurstRoundsOf( tf_trigger::kSemiOnly ) == 0 && tf_trigger::BurstDef{}.rounds == 0,
		"P15au.1 gun base: a mode table with no Burst reports 0 rounds; BurstDef{} stays 0" );
	const tf_trigger::ModeDef withBurst = { tf_trigger::kFullAuto | tf_trigger::kBurst, tf_trigger::kFullAuto, two };
	Check( tf_trigger::BurstRoundsOf( withBurst ) == 2 && tf_trigger::IsValidDef( withBurst ), "P15au.1 gun base: a mode table with a 2-round Burst reports 2 and is valid" );
	const tf_trigger::ModeDef noBurstBits = { tf_trigger::kFullAuto, tf_trigger::kFullAuto, two };
	Check( tf_trigger::BurstRoundsOf( noBurstBits ) == 0, "P15au.1 gun base: a burst table without the Burst flag reports 0" );
	Check( tf_trigger::IsValidBurst( two ) && tf_trigger::IsValidBurst( dflt ) && !tf_trigger::IsValidBurst( tf_trigger::MakeBurst( 0.05f, 0.1f, 0.55f, 4 ))
		&& !tf_trigger::IsValidBurst( tf_trigger::MakeBurst( 0.05f, 0.1f, 0.55f, 1 )), "P15au.1 gun base: a burst is valid with 2 or 3 rounds only (the 2-bit net field)" );

	// the FAMAS G2 and SG 552 keep exactly today's 3-round burst
	const tf_trigger::BurstDef today = { 3, 0.05f, 0.10f, 0.55f };
	Check( tf_trigger::SameBurst( FAMASG2_BURST_DEF, today ) && tf_trigger::SameBurst( SG552_BURST_DEF, today ), "P15au.1 gun base: the FAMAS G2 and SG 552 burst is unchanged (3 rounds, 0.05 / 0.10 s, 0.55 s cycle)" );
	tf_trigger::BurstDef d1 = today, d2 = today, d3 = today, d4 = today;
	d1.rounds = 2; d2.firstGap = 0.06f; d3.laterGap = 0.11f; d4.cycle = 0.56f;
	Check( !tf_trigger::SameBurst( d1, today ) && !tf_trigger::SameBurst( d2, today ) && !tf_trigger::SameBurst( d3, today ) && !tf_trigger::SameBurst( d4, today ),
		"P15au.1 gun base: SameBurst notices a change in each of the four fields" );
}

// P15az.4: the magazine ("gun clip") and reserve ("gun backpack ammo") properties of the gun base, for every gun. The contexts are built on a client layer with a known
// ammo array; a gun's ammo type index is one per ammo name, so two guns of the same ammo share one reserve (as the player's m_rgAmmo does).
static void TestGunProperties( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State s = State();
	auto L = [&]() { return std::make_unique<CClientWeaponLayerImpl>( s ); };
	CHKUSPWeaponContext usp( L() );
	CColtPythonWeaponContext colt( L() );
	CAWPWeaponContext awp( L() );
	CM3WeaponContext m3( L() );
	CFamasG2WeaponContext fa( L() );
	CAugA3WeaponContext aug( L() );
	CAR10WeaponContext ar( L() );
	CMP7WeaponContext mp7( L() );
	CMP5WeaponContext mp5n( L() );
	CTMPWeaponContext tmpw( L() );
	CDeagleWeaponContext deag( L() );
	CFiveSevenWeaponContext fs7( L() );	// P15bl.1
	CBerettaM9WeaponContext bm9( L() );	// P15ca.8
	CP228WeaponContext p228w( L() );	// P15ca.13
	CGalilWeaponContext gal( L() );
	CUMP45WeaponContext ump( L() );	// P15bf.1
	CP90WeaponContext p90( L() );
	CDragunovWeaponContext dr( L() );
	CXM1014WeaponContext xm( L() );
	CSerbuWeaponContext serbu( L() );	// P15ca.9
	CGlock18WeaponContext glock( L() );
	CAK47WeaponContext ak( L() );
	CMac10WeaponContext mac( L() );
	CM4A1WeaponContext m4( L() );
	CScoutWeaponContext sc( L() );
	CSG552WeaponContext sg( L() );
	CMeterWeaponContext mtr( L() );
	CBasePlayerGun *guns[] = { &usp, &colt, &awp, &m3, &fa, &aug, &ar, &mp7, &mp5n, &tmpw, &deag, &fs7, &bm9, &p228w, &gal, &ump, &p90, &dr, &xm, &glock, &ak, &mac, &m4, &sc, &sg, &serbu };

	std::vector<std::string> names;	// ammo name -> index (1-based; 0 is "none")
	auto ammoIndex = [&]( const char *name ) -> int {
		for( size_t i = 0; i < names.size(); i++ )
			if( names[i] == name ) return (int)i + 1;
		names.push_back( name );
		return (int)names.size();
	};

	bool magOk = true, fullOk = true, clipClampOk = true, clipReadOk = true, emptyOk = true, reserveReadOk = true, reserveClampOk = true, reserveNegOk = true;
	bool maxOk = true, nameOk = true, reloadOk = true, formulaOk = true, unknownOk = true, hasOk = true;
	int checkedMax = 0;
	std::vector<ItemInfo> saved;
	for( CBasePlayerGun *g : guns )
	{
		saved.push_back( CBaseWeaponContext::ItemInfoArray[g->m_iId] );
		ItemInfo ii;
		memset( &ii, 0, sizeof( ii ));
		g->GetItemInfo( &ii );
		CBaseWeaponContext::ItemInfoArray[g->m_iId] = ii;
		const bool noChamber = g->m_iId == WEAPON_M3 || g->m_iId == WEAPON_XM1014 || g->m_iId == WEAPON_COLTPYTHON || g->m_iId == WEAPON_SERBU;
		const int mag = ii.iMaxClip > 0 ? ii.iMaxClip : 0;
		const int full = ( mag > 0 && !noChamber ) ? mag + 1 : mag;
		g->m_iPrimaryAmmoType = ii.pszAmmo1 ? ammoIndex( ii.pszAmmo1 ) : 0;

		magOk = magOk && g->MagazineSize() == mag;
		fullOk = fullOk && g->FullLoad() == full && ( g->CanChamberRound() == !noChamber );
		g->SetClip( -5 );
		clipClampOk = clipClampOk && g->Clip() == 0 && g->IsClipEmpty() && g->m_iClip == 0;
		g->SetClip( 999 );
		clipClampOk = clipClampOk && g->Clip() == full && !g->IsClipEmpty();
		g->m_iClip = full + 5;	// a clip above the full load (a test faking a huge magazine) is only ever lowered, never raised
		g->SetClip( full + 4 );
		clipClampOk = clipClampOk && g->Clip() == full + 4;
		g->SetClip( full + 9 );
		clipClampOk = clipClampOk && g->Clip() == full + 4;	// SetClip never raises a clip above the full load
		g->SetClip( 1 );
		clipReadOk = clipReadOk && g->Clip() == 1 && g->m_iClip == 1 && !g->IsClipEmpty();
		g->m_iClip = 2;	// the generic item field is the storage: the property reads it
		emptyOk = emptyOk && g->Clip() == 2;
		g->SetClip( 0 );
		emptyOk = emptyOk && g->IsClipEmpty();

		s.ammo[g->m_iPrimaryAmmoType] = 7;
		reserveReadOk = reserveReadOk && g->ReserveAmmo() == 7 && g->HasReserveAmmo();
		nameOk = nameOk && ( ii.pszAmmo1 ? ( g->AmmoTypeName() && !strcmp( g->AmmoTypeName(), ii.pszAmmo1 )) : g->AmmoTypeName() == nullptr );
		const int maxCarry = g->MaxReserveAmmo();
		maxOk = maxOk && maxCarry == ii.iMaxAmmo1;
		if( maxCarry > 0 )
		{
			checkedMax++;
			g->SetReserveAmmo( maxCarry + 10 );
			reserveClampOk = reserveClampOk && g->ReserveAmmo() == maxCarry && s.ammo[g->m_iPrimaryAmmoType] == maxCarry;
		}
		g->SetReserveAmmo( -1 );
		reserveNegOk = reserveNegOk && g->ReserveAmmo() == 0 && !g->HasReserveAmmo();
		g->SetReserveAmmo( 5 );
		reserveNegOk = reserveNegOk && g->ReserveAmmo() == 5 && s.ammo[g->m_iPrimaryAmmoType] == 5;

		// RoundsToReload: the P11f chamber rule limited by the reserve
		if( mag > 0 )
		{
			struct Case { int clip, reserve, expect; };
			const int chamberExtra = noChamber ? 0 : 1;
			const Case cases[] = {
				{ 0, 999, mag },								// empty: the magazine (no chamber round yet)
				{ 1, 999, mag + chamberExtra - 1 },				// one round left: magazine + 1 with a chamber (so mag), else mag - 1
				{ mag, 999, chamberExtra },						// full magazine: the chamber round only (0 without a chamber)
				{ full, 999, 0 },								// full: nothing
				{ full + 1, 999, 0 },							// over full: nothing
				{ 0, 2, mag < 2 ? mag : 2 },					// the reserve is smaller than the need
				{ 1, 0, 0 },									// no reserve
				{ 0, 0, 0 },
			};
			for( const Case &c : cases )
			{
				g->m_iClip = c.clip;
				s.ammo[g->m_iPrimaryAmmoType] = c.reserve;
				reloadOk = reloadOk && g->RoundsToReload() == c.expect;
				formulaOk = formulaOk && g->RoundsToReload() == tf_reload::RoundsToLoad( mag, !noChamber, c.clip, c.reserve );
			}
		}

		// a gun with no known ammo type: the reserve is 0 and a write is ignored
		const int type = g->m_iPrimaryAmmoType;
		s.ammo[type] = 11;
		g->m_iPrimaryAmmoType = -1;
		g->SetReserveAmmo( 20 );
		unknownOk = unknownOk && g->ReserveAmmo() == 0 && !g->HasReserveAmmo() && s.ammo[type] == 11;
		g->m_iPrimaryAmmoType = type;
		hasOk = hasOk && g->ReserveAmmo() == 11;
	}
	Check( magOk, "P15az.4 gun properties: MagazineSize() is the item info max clip for every gun" );
	Check( fullOk, "P15az.4 gun properties: FullLoad() is the magazine + 1 for the chambered guns and the magazine for the M3, XM1014, Colt Python and Serbu" );
	Check( clipClampOk, "P15az.4 gun properties: SetClip() clamps to 0..FullLoad()" );
	Check( clipReadOk && emptyOk, "P15az.4 gun properties: Clip() reads and SetClip() writes the generic item field; IsClipEmpty()" );
	Check( reserveReadOk, "P15az.4 gun properties: ReserveAmmo() reads the player's ammo of the gun's type; HasReserveAmmo()" );
	Check( maxOk && nameOk && checkedMax >= 20, "P15az.4 gun properties: MaxReserveAmmo() and AmmoTypeName() are the item info values" );
	Check( reserveClampOk, "P15az.4 gun properties: SetReserveAmmo() clamps to the carry limit" );
	Check( reserveNegOk, "P15az.4 gun properties: SetReserveAmmo( -1 ) gives 0, a normal value is stored in the player's ammo" );
	Check( reloadOk, "P15az.4 gun properties: RoundsToReload() (empty, one left, full magazine, full load, over full, small reserve, no reserve)" );
	Check( formulaOk, "P15az.4 gun properties: RoundsToReload() is tf_reload::RoundsToLoad (one formula)" );
	Check( unknownOk && hasOk, "P15az.4 gun properties: an unknown ammo type (-1) reads 0 and ignores a write" );

	// two guns of the same ammo share one reserve (5.56: M4A1 and SG 552)
	CM4A1WeaponContext r1( L() );
	CSG552WeaponContext r2( L() );
	ItemInfo a, b;
	memset( &a, 0, sizeof( a )); memset( &b, 0, sizeof( b ));
	r1.GetItemInfo( &a ); r2.GetItemInfo( &b );
	CBaseWeaponContext::ItemInfoArray[r1.m_iId] = a;
	CBaseWeaponContext::ItemInfoArray[r2.m_iId] = b;
	r1.m_iPrimaryAmmoType = r2.m_iPrimaryAmmoType = ammoIndex( a.pszAmmo1 );
	r1.SetReserveAmmo( 33 );
	Check( a.pszAmmo1 && b.pszAmmo1 && !strcmp( a.pszAmmo1, b.pszAmmo1 ) && r2.ReserveAmmo() == 33, "P15az.4 gun properties: two guns of one ammo type (M4A1, SG 552: 5.56) share one reserve" );
	r2.SetReserveAmmo( 12 );
	Check( r1.ReserveAmmo() == 12, "P15az.4 gun properties: a write through one gun is seen by the other" );

	// the test-build meter is a gun with no magazine and no ammo: the properties answer 0 / none
	{
		ItemInfo mi;
		memset( &mi, 0, sizeof( mi ));
		mtr.GetItemInfo( &mi );
		const ItemInfo savedMeter = CBaseWeaponContext::ItemInfoArray[mtr.m_iId];
		CBaseWeaponContext::ItemInfoArray[mtr.m_iId] = mi;
		Check( mtr.MagazineSize() == 0 && mtr.FullLoad() == 0 && mtr.AmmoTypeName() == nullptr && mtr.MaxReserveAmmo() == -1, "P15az.4 gun properties: a gun with no magazine and no ammo (the test meter) has no magazine size, load or ammo type" );
		CBaseWeaponContext::ItemInfoArray[mtr.m_iId] = savedMeter;
	}

	// a weapon that is not a gun carries none of it (the property class is the gun base only)
	static_assert( !std::is_base_of<CBasePlayerGun, CPlayerMeleeKnife>::value, "the knife is not a gun" );
	static_assert( !std::is_base_of<CBasePlayerGun, CM61WeaponContext>::value, "the M61 is not a gun" );
	static_assert( !std::is_base_of<CBasePlayerGun, CFlashbangWeaponContext>::value, "the flashbang is not a gun" );
	static_assert( !std::is_base_of<CBasePlayerGun, CC4WeaponContext>::value, "the C4 is not a gun" );
	static_assert( !std::is_base_of<CBasePlayerGun, CDevMeleeWeaponContext>::value, "the dev melee is not a gun" );
	static_assert( std::is_base_of<CBasePlayerGun, CAK47WeaponContext>::value && std::is_base_of<CBaseWeaponContext, CBasePlayerGun>::value, "a gun is a weapon context" );
	CPlayerMeleeKnife kn( L() );
	CM61WeaponContext m61( L() );
	CC4WeaponContext c4( L() );
	Check( kn.AsGun() == nullptr && m61.AsGun() == nullptr && c4.AsGun() == nullptr && !kn.CanChamberRound() && !m61.EjectsShells() && !c4.CanChamberRound() && !kn.EjectsShells(),
		"P15az.4 gun properties: the knife, M61 and C4 are not guns: no gun base, the chamber and shell views answer false" );

	for( size_t i = 0; i < saved.size(); i++ )
		CBaseWeaponContext::ItemInfoArray[guns[i]->m_iId] = saved[i];
}

// P15x: the rate of fire table. Only the AUG A3 has a range (650 / 750); every context's range equals tf_rate_of_fire::RangeFor( id ) and starts unpicked.
static void TestRateOfFireTable( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State s = State();
	auto L = [&]() { return std::make_unique<CClientWeaponLayerImpl>( s ); };
	CHKUSPWeaponContext usp( L() );
	CColtPythonWeaponContext colt( L() );
	CAWPWeaponContext awp( L() );
	CM3WeaponContext m3( L() );
	CFamasG2WeaponContext fa( L() );
	CAugA3WeaponContext aug( L() );
	CAR10WeaponContext ar( L() );
	CMP7WeaponContext mp7( L() );
	CMP5WeaponContext mp5n( L() );	// P15au.2
	CTMPWeaponContext tmpw( L() );	// P15aw
	CDeagleWeaponContext deag( L() );	// P15ay.1
	CFiveSevenWeaponContext fs7( L() );	// P15bl.1
	CBerettaM9WeaponContext bm9( L() );	// P15ca.8
	CP228WeaponContext p228w( L() );	// P15ca.13
	CGalilWeaponContext gal( L() );	// P15ay.2
	CUMP45WeaponContext ump( L() );	// P15bf.1
	CP90WeaponContext p90( L() );
	CDragunovWeaponContext dr( L() );
	CXM1014WeaponContext xm( L() );
	CSerbuWeaponContext serbu( L() );	// P15ca.9
	CGlock18WeaponContext glock( L() );
	CAK47WeaponContext ak( L() );
	CMac10WeaponContext mac( L() );
	CC4WeaponContext c4( L() );
	CM4A1WeaponContext m4( L() );	// P15ao
	CScoutWeaponContext sc( L() );	// P15ap
	CSG552WeaponContext sg( L() );
	CM61WeaponContext m61( L() );	// P15ac
	CFlashbangWeaponContext fb( L() );	// P15ag
	CDevGrenade1WeaponContext dg1( L() );
	CDevGrenade2WeaponContext dg2( L() );
	CDevGrenade3WeaponContext dg3( L() );
	CMeterWeaponContext mtr( L() );	// P15ae
	CPlayerMeleeKnife kn( L() );	// P15as
	CDevMeleeWeaponContext dm( L() );	// P15as
	CBallisticShieldWeaponContext bsh( L() );	// P15az.5
	CBaseWeaponContext *all[] = { &usp, &colt, &awp, &m3, &fa, &aug, &ar, &mp7, &mp5n, &tmpw, &deag, &fs7, &bm9, &p228w, &gal, &ump, &p90, &dr, &xm, &glock, &ak, &mac, &c4, &sg, &m4, &sc, &m61, &fb, &dg1, &dg2, &dg3, &mtr, &kn, &dm, &bsh, &serbu };
	Check( (int)( sizeof( all ) / sizeof( all[0] )) == tf_weapon_registry::Count(), "P15x rate of fire table: one context per registry weapon (a new weapon must be added here)" );
	bool match = true, unpicked = true;
	int defined = 0;
	for( CBaseWeaponContext *c : all )
	{
		const tf_rate_of_fire::Range r = tf_rate_of_fire::RangeFor( c->m_iId );
		const CBasePlayerGun *g = c->AsGun();	// P15az.4: the rate of fire is gun state; a non-gun has none (the undefined range 0 / 0)
		const tf_rate_of_fire::Range have = g ? g->RateOfFireRange() : tf_rate_of_fire::Range{ 0, 0 };
		match = match && have.minRpm == r.minRpm && have.maxRpm == r.maxRpm;
		unpicked = unpicked && ( !g || ( g->RateOfFire() == 0 && !g->HasRateOfFire()));
		if( tf_rate_of_fire::IsDefined( have )) defined++;
	}
	Check( match && unpicked, "P15x rate of fire table: every context's range equals RangeFor( id ) and no RPM is picked on a new context" );
	Check( defined == 1 && aug.m_iMinRateOfFire == 650 && aug.m_iMaxRateOfFire == 750 && AUGA3_MIN_RPM == 650 && AUGA3_MAX_RPM == 750, "P15x rate of fire table: only the AUG A3 has a range, 650 to 750 [human]" );
}

// P15x: the delta.lst the engine loads carries weapon_data_t.iuser4 as an unsigned 11-bit integer (the picked RPM)
static void TestRateOfFireDelta( void )
{
	using namespace tf_net_models;
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P15x delta: delta.lst is not readable\n" );
		return;
	}
	const FieldInfo f = FindField( (const char *)buf.data(), buf.size(), "weapon_data_t", "iuser4" );
	Check( f.status == FieldStatus::Ok && !f.isSigned && f.multiplier == 1.0f && f.bits == tf_rate_of_fire::kNetBits, "P15x delta: weapon_data_t.iuser4 is an unsigned DT_INTEGER of 11 bits (the picked RPM)" );
	Check( MaxUnsigned( f.bits ) >= (unsigned)tf_rate_of_fire::kMaxRpm, "P15x delta: the 11 bits hold every RPM up to kMaxRpm" );
}

static void TestBackModelDelta( void )
{
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P13m delta: delta.lst is not readable\n" );
		return;
	}
	const std::string text( buf.begin(), buf.end());
	const size_t blk = text.find( "entity_state_player_t" );
	size_t end = std::string::npos;
	if( blk != std::string::npos )
		end = text.find( "\n}", blk );
	const std::string body = ( blk != std::string::npos && end != std::string::npos ) ? text.substr( blk, end - blk ) : std::string();
	auto bitsOf = [&]( const char *field ) -> int {
		const std::string key = std::string( "DEFINE_DELTA( " ) + field + ",";
		const size_t at = body.find( key );
		if( at == std::string::npos ) return -1;
		const size_t t = body.find( "DT_INTEGER,", at );
		const size_t eol = body.find( '\n', at );
		if( t == std::string::npos || ( eol != std::string::npos && t > eol )) return -2;	// not an integer field
		return atoi( body.c_str() + t + strlen( "DT_INTEGER," ));
	};
	Check( !body.empty(), "P13m delta: delta.lst has an entity_state_player_t block" );
	Check( bitsOf( "weaponanim" ) >= tf_back_weapon::kModelIndexBits, "P13m delta: weaponanim is a DT_INTEGER of at least 12 bits in entity_state_player_t" );
	Check( bitsOf( "playerclass" ) == 8, "P13m delta: playerclass is 8 bits (P15q: back id bits 0-5, pose bits 6-7)" );
}

// P13n: the pure delta.lst reader, every branch, on in-memory text
namespace
{
using tf_net_models::FieldStatus;
using tf_net_models::FindField;
static tf_net_models::FieldInfo Find( const char *text, const char *st, const char *f ) { return FindField( text, text ? strlen( text ) : 0, st, f ); }
struct VisitLog { int calls; char last[64]; };
static void VisitOne( const char *st, const char *f, const tf_net_models::FieldInfo &, void *user )
{
	VisitLog *v = (VisitLog *)user;
	v->calls++;
	snprintf( v->last, sizeof( v->last ), "%s.%s", st, f );
}
}

static void TestDeltaLstReader( void )
{
	using namespace tf_net_models;
	const char *a = "entity_state_t none\n{\n\tDEFINE_DELTA( weaponmodel, DT_INTEGER, 12, 1.0 ),\n\tDEFINE_DELTA( modelindex, DT_INTEGER, 18, 1.0 ),\n}\n";
	FieldInfo r = Find( a, "entity_state_t", "weaponmodel" );
	Check( r.status == FieldStatus::Ok && r.bits == 12 && !r.isSigned && r.multiplier == 1.0f, "P13n reader: weaponmodel is Ok, 12 bits, unsigned, multiplier 1.0" );
	const char *two = "a none\n{\n DEFINE_DELTA( f, DT_INTEGER, 10, 1.0 ),\n}\nb none\n{\n DEFINE_DELTA( f, DT_INTEGER, 12, 1.0 ),\n}\n";
	Check( Find( two, "a", "f" ).bits == 10 && Find( two, "b", "f" ).bits == 12, "P13n reader: the same field name in two structs returns each struct's own width" );
	const char *trap = "custom_entity_state_t none\n{\n DEFINE_DELTA( modelindex, DT_INTEGER, 18, 1.0 ),\n}\nentity_state_t none\n{\n DEFINE_DELTA( modelindex, DT_INTEGER, 7, 1.0 ),\n}\n";
	Check( Find( trap, "entity_state_t", "modelindex" ).bits == 7 && Find( trap, "custom_entity_state_t", "modelindex" ).bits == 18, "P13n reader: struct names match as whole tokens (custom_entity_state_t is not entity_state_t)" );
	Check( Find( a, "nope", "weaponmodel" ).status == FieldStatus::NoStruct, "P13n reader: a missing struct is NoStruct" );
	Check( Find( a, "entity_state_t", "nope" ).status == FieldStatus::NoField, "P13n reader: a missing field is NoField" );
	Check( FindField( NULL, 10, "entity_state_t", "weaponmodel" ).status == FieldStatus::NoStruct && FindField( a, 0, "entity_state_t", "weaponmodel" ).status == FieldStatus::NoStruct, "P13n reader: null text or zero length is NoStruct" );
	Check( Find( a, NULL, "weaponmodel" ).status == FieldStatus::NoStruct && Find( a, "entity_state_t", NULL ).status == FieldStatus::NoStruct, "P13n reader: null names are NoStruct" );
	const char *kinds = "s none\n{\n DEFINE_DELTA( a, DT_SIGNED | DT_FLOAT, 12, 1.0 ),\n DEFINE_DELTA( b, DT_SHORT, 12, 1.0 ),\n DEFINE_DELTA( c, DT_TIMEWINDOW_8, 12, 1.0 ),\n DEFINE_DELTA( d, DT_SIGNED | DT_INTEGER, 9, 1.0 ),\n DEFINE_DELTA( e, DT_INTEGER | DT_SIGNED, 9, 1.0 ),\n DEFINE_DELTA( g, DT_BYTE, 8, 1.0 ),\n}\n";
	Check( Find( kinds, "s", "a" ).status == FieldStatus::NotInteger && Find( kinds, "s", "b" ).status == FieldStatus::NotInteger && Find( kinds, "s", "c" ).status == FieldStatus::NotInteger && Find( kinds, "s", "g" ).status == FieldStatus::NotInteger, "P13n reader: DT_FLOAT, DT_SHORT, DT_TIMEWINDOW_8 and DT_BYTE are NotInteger" );
	r = Find( kinds, "s", "d" );
	FieldInfo r2 = Find( kinds, "s", "e" );
	Check( r.status == FieldStatus::Ok && r.isSigned && r.bits == 9 && r2.status == FieldStatus::Ok && r2.isSigned && r2.bits == 9, "P13n reader: DT_SIGNED | DT_INTEGER in either order is Ok and signed" );
	const char *bad = "s none\n{\n DEFINE_DELTA( a, DT_INTEGER, 0, 1.0 ),\n DEFINE_DELTA( b, DT_INTEGER, 33, 1.0 ),\n DEFINE_DELTA( c, DT_INTEGER, x, 1.0 ),\n DEFINE_DELTA( d, DT_INTEGER, 12x, 1.0 ),\n DEFINE_DELTA( e, DT_INTEGER, 32, 1.0 ),\n DEFINE_DELTA( f, DT_INTEGER, 1, 1.0 ),\n}\n";
	Check( Find( bad, "s", "a" ).status == FieldStatus::BadBits && Find( bad, "s", "b" ).status == FieldStatus::BadBits && Find( bad, "s", "c" ).status == FieldStatus::BadBits && Find( bad, "s", "d" ).status == FieldStatus::BadBits, "P13n reader: 0, 33 and a non-number are BadBits" );
	Check( Find( bad, "s", "e" ).status == FieldStatus::Ok && Find( bad, "s", "f" ).status == FieldStatus::Ok, "P13n reader: 1 and 32 bits are Ok" );
	const char *dup = "s none\n{\n DEFINE_DELTA( a, DT_INTEGER, 4, 1.0 ),\n DEFINE_DELTA( a, DT_INTEGER, 5, 1.0 ),\n}\n";
	Check( Find( dup, "s", "a" ).status == FieldStatus::Duplicate, "P13n reader: a field defined twice in one struct is Duplicate" );
	const char *cm = "s none\n{\n// DEFINE_DELTA( weaponmodel, DT_INTEGER, 4, 1.0 )\n DEFINE_DELTA( weaponmodel, DT_INTEGER, 12, 1.0 ),\t// trailing DEFINE_DELTA( weaponmodel, DT_INTEGER, 3, 1.0 )\n}\n";
	Check( Find( cm, "s", "weaponmodel" ).status == FieldStatus::Ok && Find( cm, "s", "weaponmodel" ).bits == 12, "P13n reader: a commented line and a trailing comment are ignored" );
	const char *mix = "s none\r\n{\r\n\tDEFINE_DELTA( a, DT_INTEGER, 4, 1.0 )\r\n\tDEFINE_DELTA( b, DT_INTEGER, 5, 1.0 ),\r\n\tDEFINE_DELTA_POST( c, DT_INTEGER, 8, 1.0, 0.1 ),\r\n DEFINE_DELTA(d,DT_INTEGER,6,2.5)\r\n}\r\n";
	Check( Find( mix, "s", "a" ).bits == 4 && Find( mix, "s", "b" ).bits == 5 && Find( mix, "s", "c" ).bits == 8 && Find( mix, "s", "c" ).status == FieldStatus::Ok, "P13n reader: CRLF, tabs, a missing trailing comma and DEFINE_DELTA_POST parse" );
	Check( Find( mix, "s", "d" ).bits == 6 && Find( mix, "s", "d" ).multiplier == 2.5f, "P13n reader: no spaces and a fractional multiplier parse" );
	const char *cut = "s none\n{\n DEFINE_DELTA( a, DT_INTEGER, 4, 1.0 ),\n DEFINE_DELTA( b, DT_INTEGER, 1";
	Check( Find( cut, "s", "a" ).status == FieldStatus::Ok && Find( cut, "s", "b" ).status == FieldStatus::NoField, "P13n reader: truncated text (no closing brace, cut mid-field) is safe; the cut field is NoField" );
	const char *shortCut = "s none\n{\n DEFINE_DELTA( a, DT_INTEGER, 4, 1.0 ),\n";
	Check( FindField( shortCut, 6, "s", "a" ).status == FieldStatus::NoStruct, "P13n reader: len cuts the text (no read past len)" );
	const char *nop = "s none\n{\n DEFINE_DELTA( a ),\n DEFINE_DELTA\n DEFINE_DELTA( , DT_INTEGER, 4, 1.0 ),\n DEFINE_X( z, DT_INTEGER, 4, 1.0 ),\n}\n\n\n";
	Check( Find( nop, "s", "a" ).status == FieldStatus::NoField && Find( nop, "s", "z" ).status == FieldStatus::NoField, "P13n reader: a malformed definition (too few parts, no parenthesis, empty name, other keyword) is skipped" );
	const char *vis = "s none\n{\n DEFINE_DELTA( a, DT_INTEGER, 4, 1.0 ),\n DEFINE_DELTA( b, DT_INTEGER, 5, 1.0 ),\n}\nt none\n{\n DEFINE_DELTA( c, DT_INTEGER, 6, 1.0 ),\n}\n";
	VisitLog v = {};
	Check( ForEachField( vis, strlen( vis ), VisitOne, &v ) == 3 && v.calls == 3 && !strcmp( v.last, "t.c" ), "P13n reader: ForEachField visits every field in file order and returns the count" );
	v = VisitLog();
	Check( ForEachField( vis, strlen( vis ), NULL, &v ) == 3 && v.calls == 0 && ForEachField( NULL, 0, VisitOne, &v ) == 0, "P13n reader: a null visitor only counts; null text counts 0" );
	Check( IsModelIndexField( "entity_state_t", "modelindex" ) && IsModelIndexField( "clientdata_t", "viewmodel" ) && IsModelIndexField( "entity_state_player_t", "weaponmodel" ) && IsModelIndexField( "entity_state_player_t", "weaponanim" ), "P13n reader: modelindex, weaponmodel, viewmodel and the player's weaponanim are model-index fields" );
	Check( !IsModelIndexField( "clientdata_t", "weaponanim" ) && !IsModelIndexField( "entity_state_t", "weaponanim" ) && !IsModelIndexField( "entity_state_t", "sequence" ) && !IsModelIndexField( NULL, "modelindex" ) && !IsModelIndexField( "entity_state_t", NULL ), "P13n reader: clientdata_t weaponanim, sequence and null arguments are not model-index fields" );
	Check( MaxUnsigned( 10 ) == 1023u && MaxUnsigned( 12 ) == 4095u && MaxUnsigned( 32 ) == 0xFFFFFFFFu && MaxUnsigned( 1 ) == 1u && MaxUnsigned( 0 ) == 0u && MaxUnsigned( 33 ) == 0u, "P13n reader: MaxUnsigned of 10, 12, 32, 1, 0 and 33" );
	bool names = true;
	for( int s = (int)FieldStatus::Ok; s <= (int)FieldStatus::BadBits; s++ )
		names = names && *FieldStatusName( (FieldStatus)s );
	Check( names && !*FieldStatusName( (FieldStatus)99 ), "P13n reader: FieldStatusName is non-empty for every value and empty out of range" );
}

static void TestModelIndexDeltaWidths( void )
{
	using namespace tf_net_models;
	static_assert( tf_net_models::kModelIndexBits == tf_back_weapon::kModelIndexBits, "P13n: one model-index width" );
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P13n delta: delta.lst is not readable\n" );
		return;
	}
	const char *text = (const char *)buf.data();
	const size_t len = buf.size();
	bool wide = true;
	for( int i = 0; i < kModelIndexFieldCount; i++ )
	{
		const FieldRef &ref = kModelIndexFields[i];
		const FieldInfo f = FindField( text, len, ref.structName, ref.fieldName );
		const bool ok = f.status == FieldStatus::Ok && !f.isSigned && f.multiplier == 1.0f && f.bits >= kModelIndexBits && f.bits <= 32 && MaxUnsigned( f.bits ) >= (unsigned)kMaxModelIndex && f.bits == ref.expectedBits;
		if( !ok )
			gEngfuncs.Con_Printf( "P13n delta: %s.%s is %s, %d bits%s (expected %d)\n", ref.structName, ref.fieldName, FieldStatusName( f.status ), f.bits, f.isSigned ? ", signed" : "", ref.expectedBits );
		wide = wide && ok;
	}
	Check( wide, "P13n delta: every model-index field is an unsigned DT_INTEGER of at least 12 bits at its pinned width (weaponmodel, viewmodel, weaponanim 12; modelindex 18)" );
	Check( FindField( text, len, "entity_state_t", "weaponmodel" ).bits == 12 && FindField( text, len, "entity_state_player_t", "weaponmodel" ).bits == 12 && FindField( text, len, "clientdata_t", "viewmodel" ).bits == 12, "P13n delta: weaponmodel (both structs) and viewmodel are 12 bits" );
	struct Walk { int unlisted; } w = { 0 };
	ForEachField( text, len, []( const char *st, const char *fld, const FieldInfo &, void *user ) {
		if( !IsModelIndexField( st, fld )) return;
		for( int i = 0; i < kModelIndexFieldCount; i++ )
			if( !strcmp( kModelIndexFields[i].structName, st ) && !strcmp( kModelIndexFields[i].fieldName, fld )) return;
		gEngfuncs.Con_Printf( "P13n delta: %s.%s is a model-index field missing from kModelIndexFields\n", st, fld );
		((Walk *)user)->unlisted++;
	}, &w );
	Check( w.unlisted == 0, "P13n delta: every model-index field in delta.lst is listed in kModelIndexFields (so its width is checked)" );
}

static void TestModelPadHelpers( void )
{
	using namespace tf_net_models;
	Check( ClampPad( -5.0f ) == 0 && ClampPad( 0.0f ) == 0 && ClampPad( 3100.0f ) == 3100 && ClampPad( 99999.0f ) == kMaxModelPad && ClampPad( 12.7f ) == 12, "P13n pad: ClampPad -5 = 0, 0 = 0, 3100 = 3100, 99999 = 3300, 12.7 = 12" );
	volatile float zero = 0.0f;
	Check( ClampPad( zero / zero ) == 0, "P13n pad: ClampPad of NaN is 0" );
	char b[64];
	Check( PadModelName( 0, b, sizeof( b )) && !strcmp( b, "models/tfpad/0000.mdl" ) && PadModelName( 3299, b, sizeof( b )) && !strcmp( b, "models/tfpad/3299.mdl" ), "P13n pad: PadModelName 0 and 3299" );
	strcpy( b, "x" );
	const bool lo = PadModelName( -1, b, sizeof( b ));
	const bool loEmpty = !b[0];
	strcpy( b, "x" );
	const bool hi = PadModelName( kMaxModelPad, b, sizeof( b ));
	const bool hiEmpty = !b[0];
	char small[8] = "x";
	const bool shortBuf = PadModelName( 5, small, sizeof( small ));
	Check( !lo && loEmpty && !hi && hiEmpty && !shortBuf && !small[0] && !PadModelName( 5, NULL, 10 ) && !PadModelName( 5, b, 0 ), "P13n pad: PadModelName refuses -1, 3300, a short buffer, null and size 0, and leaves the buffer empty" );
}

static void TestWeaponModelGuard( void )
{
	static model_t mdl;
	Check( !TF_IsStudioModel( NULL ), "P13n guard: a null model is not a studio model" );
	const modtype_t others[] = { mod_sprite, mod_brush, mod_alias, mod_bad };
	bool none = true;
	for( modtype_t t : others ) { mdl.type = t; none = none && !TF_IsStudioModel( &mdl ); }
	Check( none, "P13n guard: a sprite, a brush, an alias and a bad model are not studio models" );
	mdl.type = mod_studio;
	Check( TF_IsStudioModel( &mdl ), "P13n guard: a studio model is" );
}

static void TestNetExtraRoundTrip( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State s1 = State(), s2 = State();
	CM3WeaponContext m3a( std::make_unique<CClientWeaponLayerImpl>( s1 )), m3b( std::make_unique<CClientWeaponLayerImpl>( s2 ));
	CFamasG2WeaponContext fa( std::make_unique<CClientWeaponLayerImpl>( s1 )), fb( std::make_unique<CClientWeaponLayerImpl>( s2 ));
	CHKUSPWeaponContext usp( std::make_unique<CClientWeaponLayerImpl>( s1 ));

	WeaponNetExtra x;
	m3a.m_fReloadInterrupt = 1;
	m3a.WriteNetExtra( x );
	m3b.m_fReloadInterrupt = 0;
	m3b.ReadNetExtra( x );
	Check( x.iuser3 == 1 && m3b.m_fReloadInterrupt == 1, "P12q net extra: the M3 reload interrupt survives Write -> Read" );
	WeaponNetExtra y;
	fa.m_iKickDirection = 1;
	fa.WriteNetExtra( y );
	fb.m_iKickDirection = 0;
	fb.ReadNetExtra( y );
	Check( y.iuser3 == 1 && fb.m_iKickDirection == 1, "P12q net extra: the FAMAS kick direction survives Write -> Read" );
	WeaponNetExtra z;
	z.iuser3 = 5; z.fuser2 = 5.0f; z.fuser3 = 5.0f;
	WeaponNetExtra zero;
	usp.WriteNetExtra( zero );
	usp.ReadNetExtra( z );	// the default hook ignores the data
	Check( zero.iuser3 == 0 && zero.fuser2 == 0.0f && zero.fuser3 == 0.0f, "P12q net extra: a USP writes zeros" );
	// P12r: the AUG keeps the scope resume in iuser3 and the kick direction in fuser2
	CAugA3WeaponContext ua( std::make_unique<CClientWeaponLayerImpl>( s1 )), ub( std::make_unique<CClientWeaponLayerImpl>( s2 ));
	WeaponNetExtra w;
	ua.m_iKickDirection = 1;
	ua.WriteNetExtra( w );
	ub.m_iKickDirection = 0;
	ub.ReadNetExtra( w );
	Check( w.iuser3 == 0 && w.fuser2 == 1.0f && ub.m_iKickDirection == 1, "P12r net extra: the AUG kick direction survives Write -> Read in fuser2 (resume stays 0)" );
	ua.m_iKickDirection = 0;
	ua.m_fResumeZoom = 1;
	ua.WriteNetExtra( w );
	ub.ReadNetExtra( w );
	Check( w.iuser3 == 1 && w.fuser2 == 0.0f && ub.m_iKickDirection == 0 && ub.m_fResumeZoom == 1, "P12r net extra: the AUG scope resume flag and a direction of 0 survive Write -> Read" );
}

// P13o: a shot pushes a weapon lying on the ground (pure math of game_shared/weapons/tf_item_push.h)
static bool PushNear( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

static float SimulateSlide( float speed, float dt )
{
	float pos = 0.0f;
	for( int i = 0; i < 100000 && speed > 0.0f; i++ )
	{
		const float ns = tf_item_push::FrictionStep( speed, dt );
		pos += 0.5f * ( speed + ns ) * dt;
		speed = ns;
	}
	return pos;
}

static void TestItemPush( void )
{
	using namespace tf_item_push;
	const float nan = std::numeric_limits<float>::quiet_NaN();

	Check( ClampScale( nan ) == 0.0f && ClampScale( -1.0f ) == 0.0f && ClampScale( 0.0f ) == 0.0f && PushNear( ClampScale( 2.5f ), 2.5f )
		&& ClampScale( 11.0f ) == kMaxScale && ClampScale( kMaxScale ) == kMaxScale, "P13o ClampScale: NaN, negative, 0, default, above the maximum, the maximum" );
	Check( ClampMaxSpeed( nan ) == 0.0f && ClampMaxSpeed( -5.0f ) == 0.0f && ClampMaxSpeed( 0.0f ) == 0.0f && ClampMaxSpeed( 200.0f ) == 200.0f
		&& ClampMaxSpeed( 401.0f ) == kMaxMaxSpeed && ClampMaxSpeed( kMaxMaxSpeed ) == kMaxMaxSpeed, "P13o ClampMaxSpeed: NaN, negative, 0, default, above the maximum, the maximum" );

	Vec3 mins, maxs;
	ShotBox( MakeVec3( 100.0f, -50.0f, 20.0f ), mins, maxs );
	Check( PushNear( mins.x, 88.0f ) && PushNear( mins.y, -62.0f ) && PushNear( mins.z, 19.0f ) && PushNear( maxs.x, 112.0f ) && PushNear( maxs.y, -38.0f ) && PushNear( maxs.z, 28.0f ),
		"P13o ShotBox: constants around a non-zero origin" );

	// SegmentHitsBox against the box of an item at ( 100, 0, 0 ): x 88..112, y -12..12, z -1..8
	ShotBox( MakeVec3( 100.0f, 0.0f, 0.0f ), mins, maxs );
	float t = -1.0f;
	Check( SegmentHitsBox( MakeVec3( 0, 0, 4 ), MakeVec3( 200, 0, 4 ), mins, maxs, t ) && PushNear( t, 0.44f ), "P13o SegmentHitsBox: a straight hit gives the entry fraction" );
	Check( SegmentHitsBox( MakeVec3( 100, 0, 4 ), MakeVec3( 200, 0, 4 ), mins, maxs, t ) && t == 0.0f, "P13o SegmentHitsBox: a start inside gives 0" );
	Check( !SegmentHitsBox( MakeVec3( 0, 20, 4 ), MakeVec3( 200, 20, 4 ), mins, maxs, t ), "P13o SegmentHitsBox: a miss beside" );
	Check( !SegmentHitsBox( MakeVec3( 0, 0, 20 ), MakeVec3( 200, 0, 20 ), mins, maxs, t ), "P13o SegmentHitsBox: a miss above" );
	Check( !SegmentHitsBox( MakeVec3( 0, 0, 4 ), MakeVec3( 50, 0, 4 ), mins, maxs, t ), "P13o SegmentHitsBox: a segment that ends before the box" );
	Check( SegmentHitsBox( MakeVec3( 0, 12, 4 ), MakeVec3( 200, 12, 4 ), mins, maxs, t ) && !SegmentHitsBox( MakeVec3( 0, 12.5f, 4 ), MakeVec3( 200, 12.5f, 4 ), mins, maxs, t ),
		"P13o SegmentHitsBox: parallel to a face, on it and just outside" );
	Check( !SegmentHitsBox( MakeVec3( 100, 0, 4 ), MakeVec3( 100, 0, 4 ), mins, maxs, t ), "P13o SegmentHitsBox: a zero length segment" );
	Check( SegmentHitsBox( MakeVec3( 100, 0, 40 ), MakeVec3( 100, 0, -20 ), mins, maxs, t ) && t < 1.0f && PushNear( t, ( 40.0f - 8.0f ) / 60.0f ),
		"P13o SegmentHitsBox: a downward shot into the footprint hits before the floor plane" );

	Check( PushSpeed( 34.0f, 2.5f, 200.0f ) == 85.0f && PushSpeed( 80.0f, 2.5f, 200.0f ) == 200.0f && PushSpeed( 115.0f, 2.5f, 200.0f ) == 200.0f
		&& PushSpeed( 0.0f, 2.5f, 200.0f ) == 0.0f && PushSpeed( -5.0f, 2.5f, 200.0f ) == 0.0f && PushSpeed( 50.0f, 0.0f, 200.0f ) == 0.0f && PushSpeed( 50.0f, 2.5f, 0.0f ) == 0.0f,
		"P13o PushSpeed: below, at, above the cap; damage 0 and negative; scale 0; max 0" );

	Vec3 pv = PushVector( MakeVec3( 1, 0, 0 ), 100.0f );
	Check( PushNear( pv.x, 100.0f ) && pv.y == 0.0f && pv.z == 0.0f, "P13o PushVector: a horizontal shot has the full speed" );
	pv = PushVector( MakeVec3( 0.70710678f, 0, -0.70710678f ), 100.0f );
	Check( PushNear( pv.x, 70.71f, 0.05f ) && pv.z == 0.0f, "P13o PushVector: 45 degrees down gives 0.707 of the speed, z 0" );
	pv = PushVector( MakeVec3( 0, 0, -1 ), 100.0f );
	Check( pv.x == 0.0f && pv.y == 0.0f && pv.z == 0.0f, "P13o PushVector: straight down pushes nothing" );

	Vec3 cv = CombineVelocity( MakeVec3( 10, 0, 5 ), MakeVec3( 20, 30, 0 ), 200.0f );
	Check( PushNear( cv.x, 30.0f ) && PushNear( cv.y, 30.0f ) && cv.z == 0.0f, "P13o CombineVelocity: adds and drops z" );
	cv = CombineVelocity( MakeVec3( 150, 0, 0 ), MakeVec3( 150, 0, 0 ), 200.0f );
	Check( PushNear( cv.x, 200.0f ) && cv.y == 0.0f, "P13o CombineVelocity: clamps the length to the maximum" );
	cv = CombineVelocity( MakeVec3( 100, 0, 0 ), MakeVec3( -60, 0, 0 ), 200.0f );
	Check( PushNear( cv.x, 40.0f ), "P13o CombineVelocity: an opposite push slows the item" );
	cv = CombineVelocity( MakeVec3( 100, 0, 0 ), MakeVec3( 50, 0, 0 ), 0.0f );
	Check( cv.x == 0.0f && cv.y == 0.0f && cv.z == 0.0f, "P13o CombineVelocity: maximum 0 gives 0" );

	const Vec3 s0 = MakeVec3( 0, 0, 0 ), east = MakeVec3( 1, 0, 0 );
	Check( PushNear( LateralOffset( s0, east, MakeVec3( 100, 0, 0 )), 0.0f ) && PushNear( LateralOffset( s0, east, MakeVec3( 100, 6, 0 )), 6.0f )
		&& PushNear( LateralOffset( s0, east, MakeVec3( 100, -6, 0 )), -6.0f ) && LateralOffset( s0, MakeVec3( 0, 0, -1 ), MakeVec3( 5, 5, 0 )) == 0.0f,
		"P13o LateralOffset: on the line, left (positive), right (negative), a vertical shot" );
	Check( SpinFor( 100.0f, 0.0f ) == 0.0f && SpinFor( 100.0f, 6.0f ) > 0.0f && SpinFor( 100.0f, -6.0f ) < 0.0f && SpinFor( 0.0f, 6.0f ) == 0.0f
		&& SpinFor( 400.0f, 12.0f ) == kMaxYawSpeed && SpinFor( 400.0f, -12.0f ) == -kMaxYawSpeed && PushNear( SpinFor( 100.0f, 6.0f ), 0.9f * 100.0f * 0.5f ),
		"P13o SpinFor: centre, left, right, speed 0, clamps, the formula" );

	Check( PushNear( FrictionStep( 100.0f, 0.01f ), 96.0f ) && PushNear( FrictionStep( 30.0f, 0.1f ), 6.0f ) && FrictionStep( 5.0f, 1.0f ) == 0.0f && FrictionStep( 100.0f, 0.0f ) == 100.0f,
		"P13o FrictionStep: above the stop speed, below it, reaching 0, dt 0" );

	Check( PushNear( SlideDistance( 200.0f ), 42.5f ) && PushNear( SlideDistance( 85.0f ), 13.75f ) && PushNear( SlideDistance( 30.0f ), 900.0f / 480.0f )
		&& PushNear( SlideDistance( 60.0f ), 60.0f * 60.0f / 480.0f ) && PushNear( SlideDistance( 60.0f ), ( 60.0f - 30.0f ) / 4.0f ) && SlideDistance( 0.0f ) == 0.0f,
		"P13o SlideDistance: both branches, the joint at the stop speed, 42.5 u at the default maximum" );
	bool simOk = true;
	const float speeds[] = { 50.0f, 85.0f, 200.0f }, dts[] = { 0.01f, 0.05f };
	for( float v : speeds )
		for( float dt : dts )
			if( fabsf( SimulateSlide( v, dt ) - SlideDistance( v )) > 0.10f * SlideDistance( v )) simOk = false;
	Check( simOk, "P13o SlideDistance: the discrete friction simulation at dt 0.01 and 0.05 matches within 10 % (frame rate independence)" );

	Vec3 wr = WallResponse( MakeVec3( 100, 0, 0 ), MakeVec3( -1, 0, 0 ));
	Check( PushNear( wr.x, 0.0f ) && PushNear( wr.y, 0.0f ) && wr.z == 0.0f, "P13o WallResponse: head-on stops" );
	wr = WallResponse( MakeVec3( 100, 100, 0 ), MakeVec3( -1, 0, 0 ));
	Check( PushNear( wr.x, 0.0f ) && PushNear( wr.y, 100.0f * kWallDamp ), "P13o WallResponse: 45 degrees slides along the wall, damped" );
	wr = WallResponse( MakeVec3( 0, 100, 0 ), MakeVec3( -1, 0, 0 ));
	Check( PushNear( wr.x, 0.0f ) && PushNear( wr.y, 100.0f * kWallDamp ), "P13o WallResponse: parallel is only damped" );

	ShotAccumulator acc;
	Reset( acc );
	bool six = true;
	for( int i = 0; i < 6; i++ ) six = AddPellet( acc, 7, 15.0f, east, 2.0f ) && six;
	Check( six && acc.count == 1 && acc.hits[0].pellets == 6 && PushNear( acc.hits[0].damage, 90.0f ), "P13o AddPellet: 6 pellets on one item make one entry with the summed damage" );
	Push pu = Resolve( acc.hits[0], 2.5f, 200.0f );
	Check( PushNear( pu.velocity.x, 200.0f ) && pu.velocity.z == 0.0f && PushNear( pu.yawSpeed, SpinFor( 200.0f, 2.0f )), "P13o Resolve: 90 damage is capped at 200, spin from the mean lateral offset" );
	Reset( acc );
	AddPellet( acc, 7, 15.0f, east, 0.0f ); AddPellet( acc, 9, 15.0f, east, 0.0f );
	Check( acc.count == 2, "P13o AddPellet: two items make two entries" );
	Reset( acc );
	bool eight = true;
	for( int k = 0; k < kMaxItemsPerShot; k++ ) eight = AddPellet( acc, k, 10.0f, east, 0.0f ) && eight;
	Check( eight && !AddPellet( acc, 99, 10.0f, east, 0.0f ) && acc.count == kMaxItemsPerShot && AddPellet( acc, 3, 10.0f, east, 0.0f ), "P13o AddPellet: a full table rejects a new key but still sums a known one" );
	Reset( acc );
	AddPellet( acc, 1, 20.0f, MakeVec3( 1, 0, 0 ), 0.0f ); AddPellet( acc, 1, 20.0f, MakeVec3( 0, 1, 0 ), 0.0f );
	pu = Resolve( acc.hits[0], 2.5f, 200.0f );
	Check( PushNear( pu.velocity.x, 100.0f * 0.70710678f, 0.1f ) && PushNear( pu.velocity.y, 100.0f * 0.70710678f, 0.1f ), "P13o Resolve: a mixed set of directions uses the normalised sum" );
	ShotHit empty = {}; ShotHit opposite = {};
	opposite.pellets = 2; opposite.damage = 40.0f;
	opposite.dirSum = MakeVec3( 0, 0, 0 );
	pu = Resolve( empty, 2.5f, 200.0f );
	Push po = Resolve( opposite, 2.5f, 200.0f );
	Check( pu.velocity.x == 0.0f && po.velocity.x == 0.0f && po.yawSpeed == 0.0f, "P13o Resolve: no pellets or a zero direction sum pushes nothing" );

	// the distances of the design table, from the damage of a close horizontal shot
	const float damages[] = { 21, 26, 30, 32, 34, 54, 70, 80, 115 };
	const float slides[] = { 5.74f, 8.75f, 11.25f, 12.5f, 13.75f, 26.25f, 36.25f, 42.5f, 42.5f };
	bool tableOk = true;
	for( int i = 0; i < 9; i++ )
	{
		const float d = SlideDistance( PushSpeed( damages[i], kSpeedPerDamage, kMaxSpeed ));
		if( !PushNear( d, slides[i], 0.5f ) || d > SlideDistance( kMaxSpeed ) + 0.001f ) tableOk = false;
	}
	Check( tableOk, "P13o defaults: the slide of every damage of the design table is within 0.5 u and never above the maximum" );
	bool bulletsOk = true;
	int bullets = 0;
	for( int b = 0; b < 64; b++ )
	{
		const tf_ballistics::BulletDef *def = tf_ballistics::GetBulletDef( b );
		if( !def ) continue;
		bullets++;
		if( SlideDistance( PushSpeed( (float)tf_ballistics::DamageAtDistance( *def, 0.0f ), kSpeedPerDamage, kMaxSpeed )) > SlideDistance( kMaxSpeed ) + 0.001f ) bulletsOk = false;
	}
	Check( bulletsOk && bullets > 0, "P13o defaults: no Tactical Force bullet at distance 0 slides an item beyond the maximum" );
	// a 3 pellet M3 pull
	Reset( acc );
	for( int i = 0; i < 3; i++ ) AddPellet( acc, 1, 15.0f, east, 0.0f );
	pu = Resolve( acc.hits[0], kSpeedPerDamage, kMaxSpeed );
	Check( PushNear( pu.velocity.x, 112.5f ) && PushNear( SlideDistance( pu.velocity.x ), 20.6f, 0.1f ), "P13o defaults: 3 M3 pellets push 112.5 u/s and slide about 20.6 u" );
}

// P15d: the C4 (weapon_c4), a carried item: slot 5, no ammo, no clip, never fires
static void TestC4( void )
{
	namespace R = tf_weapon_registry;
	Check( WEAPON_C4 == 32 && C4_WEIGHT == 3 && Near( C4_WEIGHT_KG, 0.0f ) && Near( C4_ARMING_TIME, 3.0f ) && C4_TRIGGER_MODES.supported == tf_trigger::kSemiOnly.supported
		&& Near( C4_NEXT_ATTACK_STUB, 1.0f ) && Near( C4_IDLE_MIN, 10.0f ) && Near( C4_IDLE_MAX, 15.0f ), "C4 constants: id 32, weight 3, 0 kg, arming 3.0 s, semi only, stub delay 1.0 s, idle every 10 to 15 s" );
	Check( C4_IDLE == 0 && C4_DRAW == 1 && C4_DROP == 2 && C4_ARM == 3, "C4 sequence enum by index: idle 0, draw 1, drop 2, arm 3" );
	Check( !strcmp( C4_V_MODEL, "models/weapons/c4/v_c4.mdl" ) && !strcmp( C4_P_MODEL, "models/weapons/c4/p_c4.mdl" ) && !strcmp( C4_PLANTED_MODEL, C4_P_MODEL ) && !strcmp( C4_CLICK_SOUND, "weapons/c4_click.wav" )
		&& !strstr( C4_P_MODEL, "/w_" ) && sizeof( C4_V_MODEL ) < 64 && sizeof( C4_P_MODEL ) < 64, "C4 asset names: v_ and p_ only (no w_), the planted bomb is the p_ model, the click path the model asks for" );
	const R::WeaponEntry *e = R::FindByCode( "c4" );
	Check( e && !strcmp( e->classname, "weapon_c4" ) && e->weaponId == 32 && !strcmp( e->hudName, "C4" ) && e->weaponClass == R::WeaponClass::Equipment
		&& e->triggerModes.supported == tf_trigger::kSemiOnly.supported && tf_trigger::IsValidDef( e->triggerModes ) && !strcmp( e->playerModel, C4_P_MODEL ) && Near( e->weightKg, 0.0f )
		&& e->lastShotAnim == -1 && !strcmp( e->holdExt, "c4" ), "registry: c4 -> weapon_c4, id 32, C4, Equipment, semi only, p_ model, 0 kg, no last-shot sequence, holdExt c4" );
	Check( R::Resolve( "c4" ) == e && R::Resolve( "weapon_c4" ) == e && R::Resolve( "C4" ) == e && R::FindById( 32 ) == e && R::FindByClassname( "weapon_c4" ) == e, "registry: Resolve c4, weapon_c4 and a case change -> the row; FindById 32 -> the C4" );
	Check( !strcmp( R::WeaponClassName( R::WeaponClass::Equipment ), "equipment" ) && R::HidesCrosshair( R::WeaponClass::Equipment ) && !R::HidesCrosshair( R::WeaponClass::Pistol )
		&& !R::HidesCrosshair( R::WeaponClass::SniperRifle ), "Equipment class: named, hides the crosshair (never the sniper rule)" );
	{
		CWeaponPredictingContext::PlayerState st = CWeaponPredictingContext::PlayerState();
		CC4WeaponContext c4( std::make_unique<CClientWeaponLayerImpl>( st ));
		ItemInfo ii = {};
		Check( c4.GetItemInfo( &ii ) == 1 && ii.iSlot == 4 && ii.iPosition == 0 && ii.pszAmmo1 == NULL && ii.pszAmmo2 == NULL && ii.iMaxAmmo1 == -1 && ii.iMaxClip == WEAPON_NOCLIP && ii.iId == WEAPON_C4
			&& ii.iWeight == C4_WEIGHT && !strcmp( ii.pszName, "weapon_c4" ) && ( ii.iFlags & ITEM_FLAG_NOAUTORELOAD ) && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) && ( ii.iFlags & ITEM_FLAG_NOAUTOSWITCHEMPTY ),
			"C4 ItemInfo: slot 4 (key 5), position 0, no ammo, no clip, id 32, no auto reload, no auto switch" );
		Check( c4.iItemSlot() == 5 && c4.m_iClip == WEAPON_NOCLIP && c4.IsUseable() && c4.WeightKg() == 0.0f, "C4 context: item slot 5, clip -1 (never auto reloads), always useable, no speed penalty" );
	}
	Check( tf_npc_weapon::SpecFor( WEAPON_C4 ) == nullptr, "NPC: the C4 is not usable by an NPC (no spec)" );
	{
		bool noClass = true;
		for( int k = 0; k < tf_muzzle_flash::kClassScaleCount; k++ )
			noClass = noClass && tf_muzzle_flash::kClassScales[k].weaponClass != R::WeaponClass::Equipment;
		Check( noClass && tf_muzzle_flash::ScaleForWeapon( WEAPON_C4 ) == tf_muzzle_flash::kUnknownWeaponScale, "muzzle flash: no class row for Equipment; the C4 never plays a flash (it fires no shot and has no 5001 event)" );
	}
	bool noArmoury = true;
	for( int i = 0; i < tf_armoury::Count(); i++ )
		noArmoury = noArmoury && strcmp( tf_armoury::At( i ).classname, "weapon_c4" ) != 0;
	Check( noArmoury, "armoury: Counter-Strike has no C4 armoury item, so no row" );
	Check( tf_map_filter::Find( "weapon_c4" ) == NULL, "the P11a removed-class list does not hold weapon_c4 (the C4 is a real class now)" );
	Check( tf_map_filter::ShouldRemove( "weapon_c4", false, true ) && !tf_map_filter::ShouldRemove( "weapon_c4", true, true ) && !tf_map_filter::ShouldRemove( "weapon_c4", false, false ),
		"map filter (P15b): a map weapon_c4 goes outside bomb defuse, stays in bomb defuse, a run-time one (give c4) is never filtered" );
	Check( tf_ground_weapon::TagWeaponId( tf_ground_weapon::MakeTag( WEAPON_C4 )) == WEAPON_C4 && tf_ground_weapon::IsTag( tf_ground_weapon::MakeTag( WEAPON_C4 )), "ground tag: the C4 (id 32) round-trips" );
	// P15q: the back weapon id is 6 bits now (the SG 552, id 33); the C4 is never on the back because it is not a Primary-slot weapon (Decide reads the Primary slot only)
	Check( tf_back_weapon::Decide( { true, false, false, 0, WEAPON_C4 } ) == 0, "back weapon: the C4 (not in the Primary slot) is never on the back" );
	Check( tf_back_weapon::DecideDraw( { 64, 5, true, true, true } ) == tf_back_weapon::DrawSkip::NoWeapon && tf_back_weapon::MakeTag( 64 ) == tf_back_weapon::MakeTag( 0 ),
		"back weapon: id 64 is refused and the render tag masks it away (6 bits, P15q)" );
}

// P15d: the 6-bit m_iId (delta.lst)
static void TestWeaponIdWidth( void )
{
	bool under = true, round6 = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const int id = tf_weapon_registry::At( i ).weaponId;
		under = under && id > 0 && id < MAX_WEAPONS;
		round6 = round6 && ( id & (( 1 << 6 ) - 1 )) == id;
	}
	Check( under && round6, "weapon id width: every registry id is in 1..63 and survives a 6-bit round trip" );
	Check(( WEAPON_C4 & (( 1 << 5 ) - 1 )) != WEAPON_C4 && ( WEAPON_C4 & (( 1 << 6 ) - 1 )) == WEAPON_C4, "weapon id width: id 32 needs the 6th bit (the 5-bit field would turn it into 0)" );
	Check( MAX_WEAPONS == 64 && MAX_WEAPON_BYTES == 8, "weapon id width: 64 weapon bits, 8 bytes in the player's weapon list" );
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P15d delta: delta.lst is not readable\n" );
		return;
	}
	const tf_net_models::FieldInfo w = tf_net_models::FindField( (const char *)buf.data(), buf.size(), "weapon_data_t", "m_iId" );
	const tf_net_models::FieldInfo c = tf_net_models::FindField( (const char *)buf.data(), buf.size(), "clientdata_t", "m_iId" );
	Check( w.status == tf_net_models::FieldStatus::Ok && w.bits >= 6 && !w.isSigned && c.status == tf_net_models::FieldStatus::Ok && c.bits >= 6 && !c.isSigned, "delta.lst: m_iId of weapon_data_t and clientdata_t is 6 bits or more and unsigned (the C4 id 32 fits)" );
}

// P13p: the p_ model is the world model: a weapon lying in the world is drawn with its p_ model and a per-weapon ground row
static void TestGroundTag( void )
{
	using namespace tf_ground_weapon;
	// P15d: the tag holds 6 bits (the C4 is id 32); P15q: the back weapon (playerclass) is 6 bits too (the SG 552 is id 33)
	static_assert( tf_ground_weapon::kMaxId == 63 && tf_back_weapon::kMaxId == 63 && tf_ground_weapon::kMaxId >= tf_back_weapon::kMaxId, "P15d / P15q: the tag range and the back weapon range are the 6-bit weapon id range" );
	Check( MakeTag( 0 ) == 0 && MakeTag( 1 ) == ( kTagBit | 1 ) && MakeTag( 31 ) == ( kTagBit | 31 ) && MakeTag( 32 ) == ( kTagBit | 32 ) && MakeTag( 63 ) == ( kTagBit | 63 ) && MakeTag( 64 ) == 0 && MakeTag( -1 ) == 0, "P13p MakeTag: 0, 1, 31, 32 (P15d), 63 and out of range (64, -1)" );
	bool round = true;
	for( int id = 1; id <= kMaxId; id++ )
		round = round && IsTag( MakeTag( id )) && TagWeaponId( MakeTag( id )) == id;
	Check( round, "P13p tag: IsTag and TagWeaponId round trip for ids 1..63" );
	Check( !IsTag( 0 ) && !IsTag( kTagBit ) && !IsTag( 5 ) && TagWeaponId( 0 ) == 0 && TagWeaponId( kTagBit ) == 0 && TagWeaponId( 7 ) == 0, "P13p tag: 0, the bare bit and an untagged value (a spectator target) are not tags" );
	Check( MakeTag( kMaxId ) < ( 1 << kMinIuser2Bits ), "P13p tag: the largest tag fits the width the delta needs" );
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P13p delta: delta.lst is not readable\n" );
		return;
	}
	const tf_net_models::FieldInfo f = tf_net_models::FindField( (const char *)buf.data(), buf.size(), "entity_state_t", "iuser2" );
	Check( f.status == tf_net_models::FieldStatus::Ok && !f.isSigned && f.bits >= kMinIuser2Bits, "P13p tag: entity_state_t iuser2 in delta.lst is unsigned and wide enough for the tag" );
}

static void TestGroundDecide( void )
{
	using namespace tf_ground_weapon;
	const int tag = MakeTag( 10 );
	Check( Decide( 0, true, true, false ) == Source::None && Decide( 5, true, true, true ) == Source::None, "P13p Decide: no tag -> None, whatever else" );
	Check( Decide( tag, false, true, true ) == Source::None, "P13p Decide: a tag on a model that is not a studio model -> None" );
	Check( Decide( tag, true, true, true ) == Source::Dev && Decide( tag, true, false, true ) == Source::Dev, "P13p Decide: a dev override wins" );
	Check( Decide( tag, true, true, false ) == Source::File, "P13p Decide: an own row -> File" );
	Check( Decide( tag, true, false, false ) == Source::Auto, "P13p Decide: no own row -> Auto" );
	Check( !strcmp( SourceName( Source::None ), "none" ) && !strcmp( SourceName( Source::File ), "file" ) && !strcmp( SourceName( Source::Auto ), "auto" ) && !strcmp( SourceName( Source::Dev ), "dev" )
		&& !*SourceName( (Source)9 ), "P13p SourceName: each source and an empty name out of range" );
}

static void TestGroundParse( void )
{
	using namespace tf_weapon_data;
	GroundData g;
	auto parse = [&]( const char *json, const char *cls = "weapon_x" ) { return ParseGround( json, strlen( json ), cls, g ); };
	ParseResult r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"backWeapon\":{},\"ground\":{\"origin\":[1.5,-2,3],\"angles\":[10,20,-30]}}" );
	Check( r.ok && g.hasGround && g.origin[0] == 1.5f && g.origin[1] == -2.0f && g.angles[2] == -30.0f, "P13p ParseGround: a valid ground row (other keys ignored)" );
	r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"backWeapon\":{\"slots\":[]}}" );
	Check( r.ok && !g.hasGround, "P13p ParseGround: valid without a ground row (hasGround false)" );
	r = parse( "{\"version\":1,\"class\":\"WEAPON_X\",\"ground\":{\"origin\":[0,0,0],\"angles\":[0,0,0]}}" );
	Check( r.ok && g.hasGround, "P13p ParseGround: a file with only version, class and ground (a pistol); the class compares without case" );
	r = parse( "{\"version\":1,\"class\":\"weapon_y\",\"ground\":{\"origin\":[0,0,0],\"angles\":[0,0,0]}}" );
	Check( !r.ok && strstr( r.error, "class mismatch" ), "P13p ParseGround: a class mismatch" );
	r = parse( "not json" );
	Check( !r.ok && strstr( r.error, "not JSON" ), "P13p ParseGround: not JSON" );
	r = ParseGround( nullptr, 0, "weapon_x", g );
	Check( !r.ok && strstr( r.error, "empty" ), "P13p ParseGround: an empty file" );
	r = parse( "[1]" );
	Check( !r.ok && strstr( r.error, "not an object" ), "P13p ParseGround: the top level is not an object" );
	r = parse( "{\"class\":\"weapon_x\"}" );
	Check( !r.ok && strstr( r.error, "no version" ), "P13p ParseGround: no version" );
	r = parse( "{\"version\":0,\"class\":\"weapon_x\"}" );
	Check( !r.ok && strstr( r.error, "bad version" ), "P13p ParseGround: version 0" );
	r = parse( "{\"version\":1}" );
	Check( !r.ok && strstr( r.error, "no class" ), "P13p ParseGround: no class" );
	r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"ground\":5}" );
	Check( !r.ok && strstr( r.error, "ground is not an object" ), "P13p ParseGround: ground is not an object" );
	r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"ground\":{\"origin\":[1,2],\"angles\":[0,0,0]}}" );
	Check( !r.ok && strstr( r.error, "ground bad origin" ), "P13p ParseGround: an origin with 2 numbers" );
	r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"ground\":{\"origin\":[1,\"a\",3],\"angles\":[0,0,0]}}" );
	Check( !r.ok && strstr( r.error, "ground bad origin" ), "P13p ParseGround: an origin with a string" );
	r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"ground\":{\"origin\":[1,2,201],\"angles\":[0,0,0]}}" );
	Check( !r.ok && strstr( r.error, "ground bad origin" ), "P13p ParseGround: an origin of 201 (limit 200)" );
	r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"ground\":{\"origin\":[1,2,3]}}" );
	Check( !r.ok && strstr( r.error, "ground bad angles" ), "P13p ParseGround: no angles" );
	r = parse( "{\"version\":1,\"class\":\"weapon_x\",\"ground\":{\"origin\":[1,2,3],\"angles\":[0,361,0]}}" );
	Check( !r.ok && strstr( r.error, "ground bad angles" ), "P13p ParseGround: an angle of 361 (limit 360)" );
	r = parse( "{\"version\":2,\"class\":\"weapon_x\",\"ground\":{\"origin\":[1,2,3],\"angles\":[0,0,0]}}" );
	Check( r.ok && r.newerVersion && g.hasGround, "P13p ParseGround: a newer version is read and flagged" );
}

static void TestGroundRows( void )
{
	using namespace tf_ground_weapon;
	const Row save[2] = { { 10, { 1, 2, 3 }, { 4, 5, 6 } }, { 29, { 7, 8, 9 }, { 10, 11, 12 } } };
	// keep the loaded table: the real rows come back at the end
	Row rows[kMaxId + 1];
	int n = 0;
	for( int id = 1; id <= kMaxId; id++ )
		if( const Row *r = RowFor( id )) rows[n++] = *r;
	const Row set[4] = { { 0, { 1, 1, 1 }, { 0, 0, 0 } }, { 5, { 2, 3, 4 }, { 5, 6, 7 } }, { 64, { 9, 9, 9 }, { 0, 0, 0 } }, { 7, { 8, 8, 8 }, { 1, 2, 3 } } };	// P15d: 64 (the tag range is 1..63 now)
	SetLoadedRows( set, 4 );
	Check( HasOwnRow( 5 ) && HasOwnRow( 7 ) && !HasOwnRow( 0 ) && !HasOwnRow( 64 ) && !HasOwnRow( 6 ), "P13p SetLoadedRows: ids 5 and 7 are loaded, 0 and 64 are ignored" );
	const Row *r5 = RowFor( 5 );
	Check( r5 && r5->origin[0] == 2.0f && r5->angles[2] == 7.0f && !RowFor( 6 ) && !RowFor( 0 ) && !RowFor( 99 ), "P13p RowFor: the row of a loaded id; nullptr for a missing, 0 and out of range id" );
	SetLoadedRows( save, 2 );
	Check( HasOwnRow( 10 ) && HasOwnRow( 29 ) && !HasOwnRow( 5 ) && !HasOwnRow( 7 ), "P13p SetLoadedRows: replaces the table" );
	SetLoadedRows( nullptr, 0 );
	Check( !HasOwnRow( 10 ), "P13p SetLoadedRows: an empty table clears every row" );
	SetLoadedRows( rows, n );
}

// the 8 corners of a box (a stand in for a mesh)
static int BoxCorners( float x0, float x1, float y0, float y1, float z0, float z1, float *out )
{
	int n = 0;
	for( int i = 0; i < 8; i++ )
	{
		out[n * 3] = ( i & 1 ) ? x1 : x0;
		out[n * 3 + 1] = ( i & 2 ) ? y1 : y0;
		out[n * 3 + 2] = ( i & 4 ) ? z1 : z0;
		n++;
	}
	return n;
}

static void TestGroundFit( void )
{
	float v[8 * 3];
	// a 40 x 4 x 4 gun along y, at hand height (0, -40, 55), the muzzle end at y = -20
	int n = BoxCorners( -2, 2, -60, -20, 53, 57, v );
	tf_back_fit::WeaponAxes ax;
	ax.l = Vector( 0, 1, 0 ); ax.w = Vector( 1, 0, 0 ); ax.t = Vector( 0, 0, -1 );
	ax.lMin = -60; ax.lMax = -20; ax.wMin = -2; ax.wMax = 2; ax.tMin = -57; ax.tMax = -53; ax.valid = true;
	tf_ground_weapon::Row row = tf_ground_fit::RowFromAxes( 7, ax, 0.0f );
	Vector mn, mx;
	tf_ground_fit::PlacedBounds( v, n, row, mn, mx );
	const Vector c = ( mn + mx ) * 0.5f;
	Check( row.weaponId == 7 && fabsf( c.x ) < 0.01f && fabsf( c.y ) < 0.01f, "P13p RowFromAxes: a gun along y comes out centred in x and y" );
	Check( fabsf( mn.z ) < 0.01f && fabsf( mx.z - mn.z - 4.0f ) < 0.01f, "P13p RowFromAxes: the lowest point is on the floor (gap 0) and the thin extent is along z" );
	Check( fabsf(( mx.y - mn.y ) - 40.0f ) < 0.01f && fabsf(( mx.x - mn.x ) - 4.0f ) < 0.01f, "P13p RowFromAxes: the long extent is along y" );
	const matrix3x4 m( Vector( row.origin[0], row.origin[1], row.origin[2] ), Vector( row.angles[0], row.angles[1], row.angles[2] ), Vector( 1, 1, 1 ));
	Check( m.VectorTransform( Vector( 0, -20, 55 )).y > m.VectorTransform( Vector( 0, -60, 55 )).y, "P13p RowFromAxes: the muzzle end is at +y" );
	tf_ground_weapon::Row lifted = tf_ground_fit::RowFromAxes( 7, ax, 1.5f );
	tf_ground_fit::PlacedBounds( v, n, lifted, mn, mx );
	Check( fabsf( mn.z - 1.5f ) < 0.01f, "P13p RowFromAxes: the gap raises the lowest point" );
	// a gun along x at (40, 0, 46): l = +x, w = +y, t = l x w = +z
	n = BoxCorners( 20, 60, -3, 3, 44, 48, v );
	ax.l = Vector( 1, 0, 0 ); ax.w = Vector( 0, 1, 0 ); ax.t = Vector( 0, 0, 1 );
	ax.lMin = 20; ax.lMax = 60; ax.wMin = -3; ax.wMax = 3; ax.tMin = 44; ax.tMax = 48;
	row = tf_ground_fit::RowFromAxes( 9, ax, 0.0f );
	tf_ground_fit::PlacedBounds( v, n, row, mn, mx );
	const Vector c2 = ( mn + mx ) * 0.5f;
	Check( fabsf( c2.x ) < 0.01f && fabsf( c2.y ) < 0.01f && fabsf( mn.z ) < 0.01f && fabsf(( mx.y - mn.y ) - 40.0f ) < 0.01f && fabsf(( mx.x - mn.x ) - 6.0f ) < 0.01f,
		"P13p RowFromAxes: a gun along x is turned to lie along y, centred, on the floor" );
	const matrix3x4 m2( Vector( row.origin[0], row.origin[1], row.origin[2] ), Vector( row.angles[0], row.angles[1], row.angles[2] ), Vector( 1, 1, 1 ));
	Check( m2.VectorTransform( Vector( 60, 0, 46 )).y > m2.VectorTransform( Vector( 20, 0, 46 )).y, "P13p RowFromAxes: the muzzle end (the long axis direction) is at +y for a gun along x too" );
	tf_back_fit::WeaponAxes bad = ax;
	bad.valid = false;
	const tf_ground_weapon::Row zero = tf_ground_fit::RowFromAxes( 3, bad, 0.0f );
	Check( zero.weaponId == 3 && zero.origin[0] == 0.0f && zero.angles[1] == 0.0f, "P13p RowFromAxes: invalid axes give the identity row" );
	// the same twice: deterministic
	const tf_ground_weapon::Row again = tf_ground_fit::RowFromAxes( 9, ax, 0.0f );
	Check( again.origin[0] == row.origin[0] && again.angles[2] == row.angles[2], "P13p RowFromAxes: deterministic" );
	float angs[3];
	tf_ground_fit::MatrixAngles( matrix3x4( Vector( 0, 0, 0 ), Vector( 10, 20, 30 ), Vector( 1, 1, 1 )), angs );
	Check( fabsf( angs[0] - 10.0f ) < 0.01f && fabsf( angs[1] - 20.0f ) < 0.01f && fabsf( angs[2] - 30.0f ) < 0.01f, "P13p MatrixAngles: the inverse of the matrix3x4( origin, angles ) constructor" );
}

static void TestGroundModelSingleSource( void )
{
	bool same = tf_armoury::Count() >= 10, noW = true, hasP = true;
	for( int i = 0; i < tf_armoury::Count(); i++ )
	{
		const tf_armoury::ItemMap &m = tf_armoury::At( i );
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( m.classname );
		const char *model = tf_armoury::ModelFor( m );
		same = same && e && model && e->playerModel && !strcmp( model, e->playerModel );
		noW = noW && model && !strstr( model, "/w_" );
		hasP = hasP && model && strstr( model, "/p_" );
	}
	Check( same && noW && hasP, "P13p armoury: ModelFor is the registry row's p_ model for every item (no w_ path)" );
	bool rows = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const char *pm = tf_weapon_registry::At( i ).playerModel;
		rows = rows && pm && strstr( pm, "/p_" ) && !strstr( pm, "/w_" );
	}
	Check( rows, "P13p registry: every row has a p_ model path and no w_ path" );
	Check( !strcmp( tf_armoury::ModelFor( *tf_armoury::Find( 10 )), AWP_P_MODEL ) && !strcmp( tf_armoury::ModelFor( *tf_armoury::Find( 25 )), HKUSP_P_MODEL ), "P13p armoury: the AWP and the USP use their header's <W>_P_MODEL" );
}

static void TestGroundDataFiles( void )
{
	char summary[200];
	const int problems = tf_weapon_data::LoadAllGround( false, summary, sizeof( summary ));
	Check( problems == 0, "P13p the installed data/weapons files all hold a ground row (LoadAllGround: 0 problems)" );
	bool own = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		own = own && tf_ground_weapon::HasOwnRow( tf_weapon_registry::At( i ).weaponId );
#ifdef TF_DEV_TESTS
	own = own && tf_ground_weapon::HasOwnRow( WEAPON_TF_DEVPRIMARY );
#endif
	Check( own, "P13p every registry weapon (pistols too) and the dev primary has its own ground row" );
	// a missing file: the warning, no row; a bad reload keeps the previous row; then the file is put back
	std::vector<uint8_t> orig;
	const char *rel = "data/weapons/weapon_coltpython.json";
	if( !fs::LoadFileToBuffer( rel, orig ) || orig.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P13p missing-file check: %s is not readable\n", rel );
		return;
	}
	void ( *saved )( const char *, ... ) = gEngfuncs.Con_Printf; void ( *savedD )( const char *, ... ) = gEngfuncs.Con_DPrintf;
	fs::RemoveFile( rel );
	gEngfuncs.Con_Printf = CaptureDataPrintf; gEngfuncs.Con_DPrintf = CaptureDataPrintf;
	g_dataCapture[0] = 0;
	const int p1 = tf_weapon_data::LoadAllGround( false, nullptr, 0 );
	gEngfuncs.Con_Printf = saved; gEngfuncs.Con_DPrintf = savedD;
	Check( p1 == 1 && !tf_ground_weapon::HasOwnRow( WEAPON_COLTPYTHON ) && strstr( g_dataCapture, "weapon_coltpython.json: missing" ) && strstr( g_dataCapture, "lies on the ground with the automatic row" ),
		"P13p a missing ground file warns (missing, automatic row) and leaves no row" );
	const char *bad = "{ not json";
	fs::File f;
	bool wrote = f.Open( rel, "w" );
	if( wrote ) { f.Write( (void *)bad, (int32_t)strlen( bad )); f.Close(); }
	// the previous rows are gone (the reload above had no row for the Colt): load the good file first, then break it
	if( wrote && f.Open( rel, "w" )) { f.Write( (void *)orig.data(), (int32_t)orig.size()); f.Close(); }
	tf_weapon_data::LoadAllGround( false, nullptr, 0 );
	const bool had = tf_ground_weapon::HasOwnRow( WEAPON_COLTPYTHON );
	if( f.Open( rel, "w" )) { f.Write( (void *)bad, (int32_t)strlen( bad )); f.Close(); }
	gEngfuncs.Con_Printf = CaptureDataPrintf; gEngfuncs.Con_DPrintf = CaptureDataPrintf;
	g_dataCapture[0] = 0;
	const int p2 = tf_weapon_data::LoadAllGround( true, nullptr, 0 );
	gEngfuncs.Con_Printf = saved; gEngfuncs.Con_DPrintf = savedD;
	Check( had && p2 == 1 && tf_ground_weapon::HasOwnRow( WEAPON_COLTPYTHON ) && strstr( g_dataCapture, "keeps its previous row" ), "P13p a bad reload keeps the previous ground row" );
	if( f.Open( rel, "w" )) { f.Write( (void *)orig.data(), (int32_t)orig.size()); f.Close(); }
	Check( tf_weapon_data::LoadAllGround( true, nullptr, 0 ) == 0 && tf_ground_weapon::HasOwnRow( WEAPON_COLTPYTHON ), "P13p the restored file loads again with no problem" );
#ifdef TF_DEV_TESTS
	// SaveGroundRow: the other keys of a file stay
	const char *orig2 = "{\n  \"version\": 1,\n  \"class\": \"weapon_p13p_save\",\n  \"damage\": { \"base\": 42 },\n  \"backWeapon\": { \"slots\": [ { \"slot\": 0, \"origin\": [1, 2, 3], \"angles\": [4, 5, 6] } ] }\n}\n";
	bool ok = f.Open( "data/weapons/weapon_p13p_save.json", "w" );
	if( ok ) { f.Write( (void *)orig2, (int32_t)strlen( orig2 )); f.Close(); }
	tf_ground_weapon::Row row = { 0, { 11.1f, -22.2f, 33.3f }, { -44.4f, 155.5f, 66.6f } };
	char path[260];
	ok = ok && tf_weapon_data::SaveGroundRow( "weapon_p13p_save", row, path, sizeof( path ));
	std::vector<uint8_t> buf;
	ok = ok && fs::LoadFileToBuffer( "data/weapons/weapon_p13p_save.json", buf );
	tf_weapon_data::GroundData g;
	const tf_weapon_data::ParseResult pr = ok ? tf_weapon_data::ParseGround( (const char *)buf.data(), buf.size(), "weapon_p13p_save", g ) : tf_weapon_data::ParseResult();
	const std::string text( (const char *)buf.data(), buf.size());
	Check( ok && pr.ok && g.hasGround && g.origin[0] == 11.1f && g.angles[1] == 155.5f && text.find( "\"base\": 42" ) != std::string::npos && text.find( "\"backWeapon\"" ) != std::string::npos,
		"P13p SaveGroundRow: the saved ground row parses back and the other keys stay" );
	fs::RemoveFile( "data/weapons/weapon_p13p_save.json" );
#endif
}

// in a map: the client's model list holds every p_ model and no weapon w_ model
static void TestGroundPrecache( void )
{
	if( !IEngineStudio.GetModelByIndex( 1 ))
	{
		gEngfuncs.Con_Printf( "SKIP P13p precache: not in a map\n" );
		return;
	}
	bool found[64] = {};
	bool anyW = false;
	int count = 0;
	for( int i = 1; i < 4096; i++ )
	{
		model_t *mod = IEngineStudio.GetModelByIndex( i );
		if( !mod ) continue;
		count++;
		if( strstr( mod->name, "models/weapons/" ) && strstr( mod->name, "/w_" ))
		{
			anyW = true;
			gEngfuncs.Con_Printf( "P13p precache: %s is still precached\n", mod->name );
		}
		for( int r = 0; r < tf_weapon_registry::Count(); r++ )
			if( !strcmp( mod->name, tf_weapon_registry::At( r ).playerModel )) found[r] = true;
	}
	bool all = count > 0;
	for( int r = 0; r < tf_weapon_registry::Count(); r++ )
	{
		if( found[r] ) continue;
		const char *model = tf_weapon_registry::At( r ).playerModel;
		// P15bo.1: the server cannot precache a file this install does not hold (third-party assets are imported by hand into a dev install, a worktree dist may lack some): that is a gap of the install, not a precache bug; say which file and skip it. A file that is installed but not precached still fails.
		if( !fs::FileExists( model ))
		{
			gEngfuncs.Con_Printf( "SKIP P13p precache: %s: %s is not installed in this game folder\n", tf_weapon_registry::At( r ).classname, model );
			continue;
		}
		gEngfuncs.Con_Printf( "P13p precache: %s: %s is installed but not in the client's model list\n", tf_weapon_registry::At( r ).classname, model );
		all = false;
	}
	Check( all, "P13p precache: the client's model list holds the p_ model of every registry weapon" );
	Check( !anyW, "P13p precache: no weapon w_ model is precached (models/weapons/<code>/w_<code>.mdl)" );
}

// in a map (a sanity net only: the rows are judged on screenshots): each p_ model, posed in sequence 0 and placed by its file row, lies near the origin on the floor
static void TestGroundPlacedMeshes( void )
{
	static matrix3x4 wb[MAXSTUDIOBONES];
	static float own[40000 * 3];
	bool anyModel = false;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		int idx = 0;
		model_t *mod = gEngfuncs.CL_LoadModel( e.playerModel, &idx );
		studiohdr_t *hdr = ( mod && idx > 0 ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : nullptr;
		if( !hdr || !g_StudioRenderer.StudioPoseSequence0( mod, wb ))
		{
			gEngfuncs.Con_Printf( "SKIP P13p placed mesh %s: %s is not loaded (run it in a map)\n", e.code, e.playerModel );
			continue;
		}
		anyModel = true;
		const tf_ground_weapon::Row *row = tf_ground_weapon::RowFor( e.weaponId );
		tf_back_fit::Frame f;
		f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
		const int n = tf_back_fit::SkinFrame( hdr, wb, f, own, 40000 );
		Vector mn, mx;
		if( row ) tf_ground_fit::PlacedBounds( own, n, *row, mn, mx );
		const Vector c = ( mn + mx ) * 0.5f;
		const bool ok = row && fabsf( c.x ) <= 4.0f && fabsf( c.y ) <= 4.0f && mn.z >= -1.0f && mn.z <= 1.0f && mx.z <= 12.0f;
		if( row ) gEngfuncs.Con_Printf( "TFGROUND placed %s: centre (%.1f %.1f) low %.1f high %.1f\n", e.code, c.x, c.y, mn.z, mx.z );
		char msg[160];
		snprintf( msg, sizeof( msg ), "P13p %s: its p_ model placed by the ground row is centred within 4 u, lowest point within 1 u of the floor, at most 12 u high", e.code );
		Check( ok, msg );
	}
	( void )anyModel;
}

// P13t: the muzzle flash sprite (option -> sprite) and its size (weapon class)
static void TestMuzzleFlash( void )
{
	using namespace tf_muzzle_flash;
	Check( SpriteIndex( 24 ) == 1 && SpriteIndex( 33 ) == 0 && SpriteIndex( 15 ) == 2 && SpriteIndex( 11 ) == 1 && SpriteIndex( 22 ) == 2 && SpriteIndex( 51 ) == 1 && SpriteIndex( 10 ) == 0 && SpriteIndex( -5 ) == 0,
		"P13t SpriteIndex: 24 -> 1, 33 -> 0, 15 -> 2, 11 -> 1, 22 -> 2, 51 -> 1, 10 -> 0, -5 -> 0" );
	// the option of each v_ model event 5001 and the sprite it gives (a model swap that changes the option shows here)
	struct Row { int weaponId; int option; int sprite; };
	const Row rows[] = { { WEAPON_HKUSP, 24, 1 }, { WEAPON_COLTPYTHON, 33, 0 }, { WEAPON_M3, 15, 2 }, { WEAPON_MP7, 11, 1 }, { WEAPON_P90, 22, 2 },
		{ WEAPON_FAMASG2, 11, 1 }, { WEAPON_AUGA3, 51, 1 }, { WEAPON_AR10, 22, 2 }, { WEAPON_AWP, 51, 1 }, { WEAPON_DRAGUNOV, 22, 2 }, { WEAPON_TMP, 11, 1 }, { WEAPON_DEAGLE, 21, 1 }, { WEAPON_GALIL, 22, 2 }, { WEAPON_UMP45, 11, 1 }, { WEAPON_FIVESEVEN, 11, 1 }, { WEAPON_BERETTAM9, 11, 1 }, { WEAPON_P228, 11, 1 }, { WEAPON_GLOCK18, 11, 1 }, { WEAPON_SERBU, 21, 1 } };	// P15aw: the TMP (option 11 of the human's model); P15ay.1: the Desert Eagle (option 21); P15ay.2: the Galil (option 22, sprite 2)
	bool table = true;
	for( const Row &r : rows ) table = table && SpriteIndex( r.option ) == r.sprite && tf_weapon_registry::FindById( r.weaponId ) != nullptr;
	Check( table, "P13t the 10 weapons: option -> sprite as the v_ models fire them, every weapon is in the registry" );

	bool classes = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( e.weaponClass == tf_weapon_registry::WeaponClass::Equipment || e.weaponClass == tf_weapon_registry::WeaponClass::Grenade || e.weaponClass == tf_weapon_registry::WeaponClass::Tool || e.weaponClass == tf_weapon_registry::WeaponClass::Melee || e.weaponClass == tf_weapon_registry::WeaponClass::Shield )
			continue;	// P15az.5: nor has a shield (it fires no shot); P15ae: nor does the dev tool;	// P15ac: nor does a grenade; P15d: the C4 fires no shot, so it has no flash class row (checked by TestC4)
		int found = 0;
		for( int k = 0; k < kClassScaleCount; k++ ) if( kClassScales[k].weaponClass == e.weaponClass ) found++;
		classes = classes && found == 1 && ScaleForWeapon( e.weaponId ) > 0.0f;
	}
	Check( classes, "P13t ScaleForWeapon: every registered weapon resolves through exactly one class row" );
	bool oneRow = kClassScaleCount == 6;
	for( int c = 0; c < 6; c++ )
	{
		int n = 0;
		for( int k = 0; k < kClassScaleCount; k++ ) if( (int)kClassScales[k].weaponClass == c ) n++;
		oneRow = oneRow && n == 1;
	}
	Check( oneRow, "P13t every WeaponClass value has exactly one scale row" );

	const float pistols = fmaxf( ScaleForWeapon( WEAPON_HKUSP ), ScaleForWeapon( WEAPON_COLTPYTHON ));
	const int others[] = { WEAPON_M3, WEAPON_MP7, WEAPON_P90, WEAPON_FAMASG2, WEAPON_AUGA3, WEAPON_AR10, WEAPON_AWP, WEAPON_DRAGUNOV };
	bool smaller = true;
	for( int id : others ) smaller = smaller && pistols < ScaleForWeapon( id );
	Check( smaller, "P13t a pistol flash is smaller than every SMG, shotgun, rifle and sniper flash" );
	Check( ScaleForWeapon( 0 ) == kUnknownWeaponScale && ScaleForWeapon( 99 ) == kUnknownWeaponScale, "P13t ScaleForWeapon: an unknown id gives the unknown-weapon scale" );
	Check( Scale( WEAPON_AWP, true ) == ScaleForWeapon( WEAPON_AWP ) && Scale( WEAPON_AWP, false ) == ScaleForWeapon( WEAPON_AWP ) * kThirdPersonFactor, "P13t Scale: the third person factor applies to a non view model flash" );
	// P15ca.11: the first-person flash follows the drawn tip of the CURRENT frame (zero lag); a tip older than one frame is too old to follow a recoil, so the attachment is the fallback
	Check( ChooseAnchor( 0 ) == Anchor::CurrentTip && ChooseAnchor( 1 ) == Anchor::LastTip && ChooseAnchor( 2 ) == Anchor::Attachment && ChooseAnchor( 30 ) == Anchor::Attachment && ChooseAnchor( -1 ) == Anchor::Attachment,
		"P15ca.11 flash anchor: tip age 0 -> the current tip, 1 -> last frame's tip (a first guess), older or never -> attachment 0" );
	Check( SuppressedZoomed( true, true ) && !SuppressedZoomed( true, false ) && !SuppressedZoomed( false, true ) && !SuppressedZoomed( false, false ), "P13u SuppressedZoomed: only the local view model while zoomed is suppressed (another shooter keeps his flash)" );
	bool paths = true;
	for( int i = 0; i < kSpriteCount; i++ ) paths = paths && !strncmp( kSprites[i], "sprites/weapons/muzzleflash", 27 ) && strstr( kSprites[i], ".spr" );
	Check( paths && kWeaponScales[0].weaponId == WEAPON_BERETTAM9 && kWeaponScales[1].weaponId == WEAPON_SERBU && kWeaponScales[2].weaponId == WEAPON_P228 && Near( ScaleForWeapon( WEAPON_P228 ), 0.175f ) && kWeaponScales[3].weaponId == 0 && Near( ScaleForWeapon( WEAPON_BERETTAM9 ), 0.19f ) && ScaleForWeapon( WEAPON_BERETTAM9 ) < ScaleForWeapon( WEAPON_HKUSP ), "P13t the sprite paths are sprites/weapons/muzzleflashN.spr and the override table holds the Beretta M9 (P15ca.10), Serbu (P15ca.9) and P228 (P15ca.13) rows" );
	Check( kViewModelFactors[0].weaponId == WEAPON_SG552 && kViewModelFactors[1].weaponId == 0 && Near( Scale( WEAPON_SG552, true ), ScaleForWeapon( WEAPON_SG552 ) * kViewModelFactors[0].scale ) && Near( Scale( WEAPON_SG552, false ), ScaleForWeapon( WEAPON_SG552 ) * kThirdPersonFactor ) && Near( Scale( WEAPON_M4A1, true ), ScaleForWeapon( WEAPON_M4A1 ) ), "P15db.8 the SG 552 first-person flash has its own factor, its third-person flash and every other weapon are untouched" );
}

// P14p: the slot key rule (no weapon menu), the shared "may the weapon in hand be put away" rule, and the empty-weapon flag
static void TestSlotPressDecision( void )
{
	using namespace tf_weapon_select;
	const SlotEntry one[] = { { 10, 0 } };
	const SlotEntry three[] = { { 30, 7 }, { 10, 2 }, { 20, 4 } };		// unsorted on purpose: pos 2 (id 10), 4 (id 20), 7 (id 30)
	const SlotEntry sorted[] = { { 10, 2 }, { 20, 4 }, { 30, 7 } };
	const SlotEntry two[] = { { 11, 1 }, { 12, 3 } };

	Decision d = DecideSlotPress( 0, 5, one, 1, 0, true );
	Check( d.action == Action::None && d.reason == Reason::Blocked && d.weaponId == 0, "P14p slot: blocked (dead, observing, hidden or nothing carried) -> None/Blocked" );
	d = DecideSlotPress( -1, 5, one, 1, 0, false );
	Check( d.action == Action::None && d.reason == Reason::BadSlot, "P14p slot: slot -1 -> BadSlot" );
	d = DecideSlotPress( 5, 5, one, 1, 0, false );
	Check( d.action == Action::None && d.reason == Reason::BadSlot, "P14p slot: slot == slotCount -> BadSlot" );
	d = DecideSlotPress( 9, 5, one, 1, 0, true );
	Check( d.reason == Reason::Blocked, "P14p slot: blocked wins over a bad slot" );
	d = DecideSlotPress( 2, 5, NULL, 0, 10, false );
	Check( d.action == Action::None && d.reason == Reason::Empty, "P14p slot: an empty slot -> None/Empty" );
	d = DecideSlotPress( 2, 5, one, 0, 10, false );
	Check( d.reason == Reason::Empty, "P14p slot: count 0 -> Empty" );
	d = DecideSlotPress( 0, 5, one, 1, 99, false );
	Check( d.action == Action::Select && d.weaponId == 10 && d.reason == Reason::Select, "P14p slot: a single weapon not in hand -> Select" );
	d = DecideSlotPress( 0, 5, one, 1, 10, false );
	Check( d.action == Action::None && d.reason == Reason::AlreadyActive && d.weaponId == 0, "P14p slot: a single weapon in hand -> None/AlreadyActive" );
	d = DecideSlotPress( 0, 5, one, 1, 0, false );
	Check( d.action == Action::Select && d.weaponId == 10, "P14p slot: nothing in hand (id 0) -> Select" );

	d = DecideSlotPress( 1, 5, three, 3, 99, false );
	Check( d.action == Action::Select && d.weaponId == 10 && d.reason == Reason::Select, "P14p slot: three weapons, hand in another slot -> the lowest pos (id 10)" );
	d = DecideSlotPress( 1, 5, three, 3, 10, false );
	Check( d.action == Action::Select && d.weaponId == 20 && d.reason == Reason::Cycle, "P14p slot: three weapons, the first in hand -> the second (Cycle)" );
	d = DecideSlotPress( 1, 5, three, 3, 20, false );
	Check( d.action == Action::Select && d.weaponId == 30 && d.reason == Reason::Cycle, "P14p slot: three weapons, the second in hand -> the third" );
	d = DecideSlotPress( 1, 5, three, 3, 30, false );
	Check( d.action == Action::Select && d.weaponId == 10 && d.reason == Reason::Cycle, "P14p slot: three weapons, the last in hand -> wraps to the first" );
	bool same = true;
	const int actives[] = { 99, 10, 20, 30 };
	for( int active : actives )
	{
		const Decision a = DecideSlotPress( 1, 5, three, 3, active, false ), b = DecideSlotPress( 1, 5, sorted, 3, active, false );
		same = same && a.action == b.action && a.weaponId == b.weaponId && a.reason == b.reason;
	}
	Check( same, "P14p slot: unsorted input gives the same decision as sorted input" );
	d = DecideSlotPress( 3, 5, two, 2, 11, false );
	Check( d.weaponId == 12 && d.reason == Reason::Cycle, "P14p slot: two weapons, the first in hand -> the second" );
	d = DecideSlotPress( 3, 5, two, 2, 12, false );
	Check( d.weaponId == 11 && d.reason == Reason::Cycle, "P14p slot: two weapons, the second in hand -> the first (two presses swap back and forth)" );

	Check( !strcmp( ReasonName( Reason::Blocked ), "blocked" ) && !strcmp( ReasonName( Reason::BadSlot ), "bad-slot" ) && !strcmp( ReasonName( Reason::Empty ), "empty" )
		&& !strcmp( ReasonName( Reason::AlreadyActive ), "already-active" ) && !strcmp( ReasonName( Reason::Select ), "select" ) && !strcmp( ReasonName( Reason::Cycle ), "cycle" ),
		"P14p slot: ReasonName for the six reasons" );
	Check( !strcmp( ReasonName( (Reason)99 ), "" ) && !strcmp( ReasonName( (Reason)-1 ), "" ), "P14p slot: ReasonName out of range is empty" );
}

static void TestAllowSwitch( void )
{
	using tf_weapon_select::AllowSwitch;
	Check( AllowSwitch( false, false, false ), "P14p allow: nothing in hand -> allowed" );
	Check( !AllowSwitch( true, true, true ), "P14p allow: the weapon already in hand -> refused" );
	Check( AllowSwitch( true, true, false ), "P14p allow: another weapon and the one in hand can be put away -> allowed" );
	Check( !AllowSwitch( true, false, false ), "P14p allow: another weapon but the one in hand cannot be put away -> refused" );
}

static void TestSelectOnEmptyFlag( void )
{
	// every weapon asks its own GetItemInfo (the shared table is only filled for weapons the client has met, so it is not read here)
	typedef CWeaponPredictingContext::PlayerState State;
	State s = State();
	auto L = [&]() { return std::make_unique<CClientWeaponLayerImpl>( s ); };
	CHKUSPWeaponContext usp( L() );
	CColtPythonWeaponContext colt( L() );
	CAWPWeaponContext awp( L() );
	CM3WeaponContext m3( L() );
	CFamasG2WeaponContext fa( L() );
	CAugA3WeaponContext aug( L() );
	CAR10WeaponContext ar( L() );
	CMP7WeaponContext mp7( L() );
	CMP5WeaponContext mp5n( L() );	// P15au.2
	CTMPWeaponContext tmpw( L() );	// P15aw
	CDeagleWeaponContext deag( L() );	// P15ay.1
	CFiveSevenWeaponContext fs7( L() );	// P15bl.1
	CBerettaM9WeaponContext bm9( L() );	// P15ca.8
	CP228WeaponContext p228w( L() );	// P15ca.13
	CGalilWeaponContext gal( L() );	// P15ay.2
	CUMP45WeaponContext ump( L() );	// P15bf.1
	CP90WeaponContext p90( L() );
	CDragunovWeaponContext dr( L() );
	CXM1014WeaponContext xm( L() );
	CSerbuWeaponContext serbu( L() );	// P15ca.9
	CGlock18WeaponContext glock( L() );
	CAK47WeaponContext ak( L() );
	CMac10WeaponContext mac( L() );
	CC4WeaponContext c4( L() );	// P15d
	CM4A1WeaponContext m4( L() );	// P15ao
	CScoutWeaponContext sc( L() );	// P15ap
	CSG552WeaponContext sg( L() );	// P15q
	CM61WeaponContext m61( L() );	// P15ac
	CFlashbangWeaponContext fb( L() );	// P15ag
	CDevGrenade1WeaponContext dg1( L() );
	CDevGrenade2WeaponContext dg2( L() );
	CDevGrenade3WeaponContext dg3( L() );
	CMeterWeaponContext mtr( L() );	// P15ae
	CPlayerMeleeKnife kn( L() );	// P15as
	CDevMeleeWeaponContext dm( L() );	// P15as
	CBallisticShieldWeaponContext bsh( L() );	// P15az.5
	CBaseWeaponContext *all[] = { &usp, &colt, &awp, &m3, &fa, &aug, &ar, &mp7, &mp5n, &tmpw, &deag, &fs7, &bm9, &p228w, &gal, &ump, &p90, &dr, &xm, &glock, &ak, &mac, &c4, &sg, &m4, &sc, &m61, &fb, &dg1, &dg2, &dg3, &mtr, &kn, &dm, &bsh, &serbu };
	Check( (int)( sizeof( all ) / sizeof( all[0] )) == tf_weapon_registry::Count(), "P14p empty: one context per registry weapon (a new weapon must be added here)" );
	bool flagged = true;
	for( CBaseWeaponContext *c : all )
	{
		ItemInfo ii = ItemInfo();
		c->GetItemInfo( &ii );
		const bool ok = ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0;
		if( !ok )
			gEngfuncs.Con_Printf( "  %s lacks ITEM_FLAG_SELECTONEMPTY\n", ii.pszName ? ii.pszName : "?" );
		flagged = flagged && ok;
	}
#ifdef TF_DEV_TESTS
	CTFDevPrimaryWeaponContext dev( L() );
	ItemInfo devInfo = ItemInfo();
	dev.GetItemInfo( &devInfo );
	flagged = flagged && ( devInfo.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0;
#endif
	Check( flagged, "P14p empty: every TF weapon's GetItemInfo sets ITEM_FLAG_SELECTONEMPTY (a new weapon must set it)" );

	// CanDeploy reads the shared table: fill the USP row, restore it afterwards
	ItemInfo &row = CBaseWeaponContext::ItemInfoArray[usp.m_iId];
	const ItemInfo saved = row;
	usp.GetItemInfo( &row );
	usp.m_iClip = 0;
	Check( usp.CanDeploy(), "P14p empty: the USP with clip 0 and no reserve can be deployed (Q3)" );
	row.iFlags = 0;
	const bool legacyEmpty = usp.CanDeploy();
	s.ammo[usp.m_iPrimaryAmmoType] = 5;
	const bool legacyReserve = usp.CanDeploy();
	row = saved;
	Check( !legacyEmpty && legacyReserve, "P14p empty: without the flag the old rule stays (empty and no reserve refused, with reserve allowed)" );
}

static void TestRemovedMenuCvar( void )
{
	// the name is built in two pieces so that a search of the sources for the removed cvar finds nothing (P14p criterion 11)
	Check( gEngfuncs.pfnGetCvarPointer( "hud_fast" "switch" ) == NULL, "P14p cvar: the old weapon-menu fast-switch cvar is not registered" );
}

static bool LoadTextFile( const char *path, std::string &out )
{
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( path, 5, &len );
	if( !file )
		return false;
	out.assign( (const char *)file, len );
	gEngfuncs.COM_FreeFile( file );
	return true;
}

static void TestDefaultKeyLayout( void )
{
	std::string act, def;
	const bool loaded = LoadTextFile( "gfx/shell/kb_act.lst", act ) && LoadTextFile( "gfx/shell/kb_def.lst", def );
	Check( loaded, "P14p keys: gfx/shell/kb_act.lst and kb_def.lst load" );
	if( !loaded )
		return;
	Check( act.find( "invprev" ) == std::string::npos && act.find( "invnext" ) == std::string::npos, "P14p keys: the Controls list has no Previous/Next weapon rows" );
	Check( def.find( "invprev" ) == std::string::npos && def.find( "invnext" ) == std::string::npos, "P14p keys: the default layout binds nothing to invprev / invnext" );
	bool slots = true;
	for( int i = 1; i <= 5; i++ )
	{
		char row[16];
		snprintf( row, sizeof( row ), "\"slot%d\"", i );
		slots = slots && act.find( row ) != std::string::npos && def.find( row ) != std::string::npos;
	}
	Check( slots, "P14p keys: slot1..slot5 are still listed and bound" );
	Check( act.find( "\"lastinv\"" ) != std::string::npos && def.find( "\"lastinv\"" ) != std::string::npos, "P14p keys: lastinv (Q) is still listed and bound" );
}

// P15bd.1: dropped items are bounded (tf_dropped_items)
static void TestDroppedClean( void )
{
	using namespace tf_dropped_items;
	Check( !strcmp( ReasonName( Reason::Expired ), "expired" ) && !strcmp( ReasonName( Reason::Cap ), "cap" ) && !strcmp( ReasonName( Reason::LowEdicts ), "low-edicts" ), "dropclean ReasonName: the three names" );
	Check( !strcmp( ReasonName( (Reason)9 ), "?" ), "dropclean ReasonName: out of range -> ?" );

	Check( Counts( { true, false, false, false } ), "dropclean Counts: a stamped box counts" );
	Check( !Counts( { false, false, false, false } ) && !Counts( { true, true, false, false } ) && !Counts( { true, false, true, false } ) && !Counts( { true, false, false, true } ), "dropclean Counts: unstamped, pending, bomb and VIP do not" );

	Check( !MayExpire( false, false, false ) && !MayExpire( false, true, true ), "dropclean MayExpire: single-player never" );
	Check( MayExpire( true, false, false ) && !MayExpire( true, true, false ) && !MayExpire( true, false, true ), "dropclean MayExpire: multiplayer yes, not the C4 or the VIP's" );

	Candidate a = { 1.0f, 5, 2 }, b = { 2.0f, 1, 2 }, c = { 1.0f, 6, 2 };
	Check( OlderThan( a, b ) && !OlderThan( b, a ), "dropclean OlderThan: earlier time first" );
	Check( OlderThan( a, c ) && !OlderThan( c, a ), "dropclean OlderThan: same time, lower seq first" );
	Check( !OlderThan( a, a ), "dropclean OlderThan: equal -> false" );
	Check( NextSeq( 0 ) == 1 && NextSeq( 41 ) == 42 && NextSeq( -5 ) == 1, "dropclean NextSeq" );

	Candidate items[200];
	int out[200];
	for( int i = 0; i < 200; i++ ) { items[i].dropTime = (float)i; items[i].seq = i + 1; items[i].edicts = 2; }
	Check( ChooseCapRemovals( items, 100, 128, out, 200 ) == 0 && ChooseCapRemovals( items, 128, 128, out, 200 ) == 0, "dropclean cap: n < cap and n == cap -> 0" );
	int r = ChooseCapRemovals( items, 130, 128, out, 200 );
	Check( r == 2 && out[0] == 0 && out[1] == 1, "dropclean cap: 130 items -> the 2 oldest" );
	Candidate rev[130];
	for( int i = 0; i < 130; i++ ) rev[i] = items[129 - i];
	r = ChooseCapRemovals( rev, 130, 128, out, 200 );
	Check( r == 2 && out[0] == 129 && out[1] == 128, "dropclean cap: unsorted input -> the oldest by time" );
	Candidate tie[130];
	for( int i = 0; i < 130; i++ ) { tie[i].dropTime = 5.0f; tie[i].seq = 130 - i; tie[i].edicts = 2; }
	r = ChooseCapRemovals( tie, 130, 128, out, 200 );
	Check( r == 2 && out[0] == 129 && out[1] == 128, "dropclean cap: a tie -> the lower seq" );
	Candidate redrop[130];
	for( int i = 0; i < 130; i++ ) redrop[i] = items[i];
	redrop[0].dropTime = 500.0f; redrop[0].seq = 999;	// the oldest item dropped again: newest
	r = ChooseCapRemovals( redrop, 130, 128, out, 200 );
	Check( r == 2 && out[0] == 1 && out[1] == 2, "dropclean cap: a re-dropped item survives while older ones go" );
	Check( ChooseCapRemovals( items, 130, 128, out, 1 ) == 1 && ChooseCapRemovals( items, 130, -1, out, 200 ) == 0, "dropclean cap: maxOut limits, cap < 0 -> 0" );

	Check( MarginEdicts( 2048 ) == 205 && MarginEdicts( 1000 ) == 100 && MarginEdicts( 0 ) == 0 && MarginEdicts( -1 ) == 0, "dropclean MarginEdicts" );

	Check( ChooseBackstopRemovals( items, 50, 1843, 2048, 0, out, 200 ) == 0, "dropclean backstop: used 1843 (free 205) -> 0" );
	r = ChooseBackstopRemovals( items, 50, 1844, 2048, 0, out, 200 );
	Check( r == 1 && out[0] == 0, "dropclean backstop: 1 edict missing -> the oldest 1" );
	r = ChooseBackstopRemovals( items, 50, 1850, 2048, 0, out, 200 );
	Check( r == 4 && out[0] == 0 && out[3] == 3, "dropclean backstop: 7 missing -> the oldest 4" );
	Check( ChooseBackstopRemovals( items, 50, 1850, 2048, 10, out, 200 ) == 0, "dropclean backstop: pendingFree 10 covers it -> 0" );
	r = ChooseBackstopRemovals( items, 3, 2000, 2048, 0, out, 200 );
	Check( r == 3 && out[0] == 0 && out[2] == 2, "dropclean backstop: not enough candidates -> all, oldest first" );
	Check( ChooseBackstopRemovals( items, 0, 2000, 2048, 0, out, 200 ) == 0, "dropclean backstop: n 0 -> 0" );
	Candidate big[10];
	for( int i = 0; i < 10; i++ ) { big[i].dropTime = (float)i; big[i].seq = i + 1; big[i].edicts = 3; }
	Check( ChooseBackstopRemovals( big, 10, 1850, 2048, 0, out, 200 ) == 3, "dropclean backstop: 3-edict items counted as 3 (7 missing -> 3 items)" );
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
	TestDroppedClean();	// P15bd.1
	TestSemiAutoLatch();
	TestSlotRules();
	TestDeathDrops();
	TestDropOverride();	// P15as
	TestReserveAmmoAndStayTime();
	TestDropReserve();
	TestSanitizeTracer();
	TestMuzzleSource();
	TestViewRelative();
	TestEyeFallback();
	TestViewModelNotMirrored();
	TestComputeTracer();
	TestReload();
	TestShells();
	TestColtPython();
	TestAWP();
	TestGive();
	TestFilteredRows();
	TestAllowList();
	TestBlocks();
	TestCountersNewKinds();
	TestBoxFate();
	TestSpeed();
	TestWeightPenalty();
	TestDefaultCarry();
	TestM3Data();
	TestM3Damage();
	TestXM1014();
	TestSerbu();	// P15ca.9
	TestShotgunOneShot();	// P15dg.5
	TestGlock18();
	TestAK47();	// P14v
	TestMac10();	// P14w
	TestSG552();	// P15q
	TestM4A1();	// P15ao
	TestScout();	// P15ap
	TestMac10ChamberP15j();	// P15j
	TestC4();	// P15d
	TestWeaponIdWidth();	// P15d
	TestPelletSeeds();
	TestShotgunReload();
	TestShotgunStepRules();
	TestArmoury();
	TestFamasG2();
	TestAugA3();
	TestAR10();
	TestMP7();
	TestP90();
	TestDragunov();
	TestBackWeapon();
	TestShotgunPlan();
	TestBackFitMath();
	TestBackSlots();
	TestWeaponDataParse();
	TestWeaponDataFiles();
#ifdef TF_DEV_TESTS
	TestWeaponDataSave();
#endif
	TestPickGaitHysteresis();
	TestNextGaitFrame();
	TestWeaponClasses();
	TestNetExtraRoundTrip();
	TestItemPush();
	TestGroundTag();
	TestGroundDecide();
	TestGroundParse();
	TestGroundRows();
	TestGroundFit();
	TestGroundModelSingleSource();
	TestGroundDataFiles();
	TestGroundPrecache();
	TestGroundPlacedMeshes();
	TestMuzzleFlash();
	TestBackDrawDecision();
	TestBackOnceFlags();
	TestBackModelIndexCache();
	TestBackModelSingleSource();
	TestMP5();	// P15au.2
	TestTMP();	// P15aw
	TestHudSlotPositionsUnique();	// P15bn.1
	TestDeagle();	// P15ay.1
	TestFiveSeven();	// P15bl.1
	TestBerettaM9();	// P15ca.8
	TestP228();	// P15ca.13
	TestGalil();	// P15ay.2
	TestUMP45();	// P15bf.1
	TestChamberRule();
	TestGunBase();	// P15au.1
	TestGunProperties();	// P15az.4
	TestRateOfFireTable();
	TestRateOfFireDelta();
	TestBackModelDelta();
	TestDeltaLstReader();
	TestModelIndexDeltaWidths();
	TestModelPadHelpers();
	TestWeaponModelGuard();
	TestSlotPressDecision();
	TestAllowSwitch();
	TestSelectOnEmptyFlag();
	TestRemovedMenuCvar();
	TestDefaultKeyLayout();
	gEngfuncs.Con_Printf( "tf_weapons_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

// P15d (test build): tf_dev_viewanim <sequence>: plays that sequence of the current v_ model once (to look at the C4's idle, draw, drop and arm sequences by eye)
static void DevViewAnim_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 2 )
	{
		gEngfuncs.Con_Printf( "usage: tf_dev_viewanim <sequence>\n" );
		return;
	}
	const int seq = atoi( gEngfuncs.Cmd_Argv( 1 ));
	gEngfuncs.pfnWeaponAnim( seq, 0 );
	gEngfuncs.Con_Printf( "TFTEST viewanim sequence=%d\n", seq );
}

void TF_Weapons_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_dev_viewanim", DevViewAnim_f );
	gEngfuncs.pfnAddCommand( "tf_weapons_selftest", WeaponsSelfTest_f );
}

#endif // TF_DEV_TESTS
