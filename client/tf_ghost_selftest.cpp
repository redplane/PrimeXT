/*
tf_ghost_selftest.cpp - tf_ghost_selftest console command (Tactical Force P15cf.2)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure Ghost rules (game_shared/tf_ghost_rules.h) against the Create server map rule. P15cf.6 to P15cf.8 add to it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_ghost_rules.h"
#include "tf_create_server.h"
#include "tf_game_mode.h"
#include "tf_loadout_choice.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include <string.h>

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestMapRule( void )
{
	const char *const maps[] = { "de_dust2_cz", "DE_Nuke", "cs_office", "CS_Italy", "as_oilrig", "AS_x", "fy_iceworld", "aim_map", "crossfire", "tf_arena", "", nullptr };
	const bool want[] = { true, true, true, true, true, true, false, false, false, false, false, false };
	bool ok = true, agree = true;
	for( int i = 0; i < 12; i++ )
	{
		ok = ok && tf_ghost_rules::MapAllowsGhost( maps[i] ) == want[i];
		agree = agree && tf_ghost_rules::MapAllowsGhost( maps[i] ) == tf_create_server::MapFits( tf_create_server::GamePlay::Ghost, maps[i] );
	}
	Check( ok, "MapAllowsGhost: de_ cs_ as_ (any case) yes; fy_ aim_ others empty nullptr no" );
	Check( agree, "MapAllowsGhost agrees with MapFits( Ghost ) over 12 names" );
}

// Ghost's round rules per map prefix: the mission of the prefix, the same as Default (decision 15)
void TestMissions( void )
{
	using namespace tf_game_mode;
	Check( Resolve( "ghost", "de_x", true ).mode == Mode::BombDefuse && Resolve( "", "de_x", true ).mode == Mode::BombDefuse, "Ghost on de_: the Default bomb defuse mission" );
	Check( Resolve( "ghost", "as_x", true ).mode == Mode::VipAssassination && Resolve( "", "as_x", true ).mode == Mode::VipAssassination, "Ghost on as_: the Default VIP mission" );
	Check( Resolve( "ghost", "cs_x", true ).mode == Mode::Elimination && Resolve( "", "cs_x", true ).mode == Mode::Elimination, "Ghost on cs_: elimination as Default" );
	Check( PlaysTeamRounds( Resolve( "ghost", "de_x", true ).mode ) && PlaysTeamRounds( Resolve( "ghost", "as_x", true ).mode ) && PlaysTeamRounds( Resolve( "ghost", "cs_x", true ).mode ), "Ghost plays team rounds on every fitting map" );
}

// P15cf.6 (D6.1): what a Rebel of a Ghost match may carry, over every row of the registry
void TestGhostMayCarry( void )
{
	using WC = tf_weapon_registry::WeaponClass;
	const bool k = tf_ghost_rules::GhostMayCarry( (int)WC::Melee, false, true ), fl = tf_ghost_rules::GhostMayCarry( (int)WC::Grenade, false, true );
	Check( k && tf_ghost_rules::GhostMayCarry( (int)WC::Melee, false, false ), "GhostMayCarry: the knife (melee) yes, with or without a shield allowed" );
	Check( fl && tf_ghost_rules::GhostMayCarry( (int)WC::Grenade, false, false ), "GhostMayCarry: the flashbang (a grenade that is not a frag) yes" );
	Check( !tf_ghost_rules::GhostMayCarry( (int)WC::Grenade, true, true ), "GhostMayCarry: the M61 (a frag) no" );
	Check( tf_ghost_rules::GhostMayCarry( (int)WC::Equipment, false, false ), "GhostMayCarry: the C4 (equipment) yes" );
	Check( tf_ghost_rules::GhostMayCarry( (int)WC::Shield, false, true ) && !tf_ghost_rules::GhostMayCarry( (int)WC::Shield, false, false ), "GhostMayCarry: the shield only when the map allows it" );
	bool guns = true, sawGun = false, registry = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const tf_grenade::Def *gd = tf_grenade::DefFor( e.weaponId );
		const bool frag = gd && gd->blastKind == tf_grenade::BlastKind::Frag;
		const bool gun = e.weaponClass == WC::Pistol || e.weaponClass == WC::Shotgun || e.weaponClass == WC::Rifle || e.weaponClass == WC::MarksmanRifle || e.weaponClass == WC::SniperRifle || e.weaponClass == WC::SubmachineGun;
		if( gun )
		{
			sawGun = true;
			guns = guns && !tf_ghost_rules::GhostMayCarry( (int)e.weaponClass, frag, true );
		}
		if( e.weaponClass == WC::Tool )
			registry = registry && !tf_ghost_rules::GhostMayCarry( (int)e.weaponClass, frag, true );
	}
	Check( sawGun && guns && registry, "GhostMayCarry: every pistol, shotgun, rifle, marksman, sniper and SMG row of the registry no, and the tools" );
}

const tf_loadout_choice::Choice *Row( const char *classname )
{
	return tf_loadout_choice::FindByClassname( classname );
}

// P15cf.6 (D6.2): the filter of the spawn loadout
void TestFilterLoadout( void )
{
	using namespace tf_loadout_choice;
	auto full = [&]( const char *primary, int flash ) {
		Loadout l;
		memset( &l, 0, sizeof( l ));
		l.slot[(int)Slot::Primary] = Row( primary );
		l.slot[(int)Slot::Secondary] = Row( "weapon_hkusp" );
		l.slot[(int)Slot::Melee] = Row( "weapon_knife" );
		l.slot[(int)Slot::Explosive] = Row( "weapon_m61" );
		l.slot[(int)Slot::Flash] = flash > 0 ? Row( "weapon_flashbang" ) : nullptr;
		l.slot[(int)Slot::Armor] = Row( "item_assaultsuit" );
		for( int s = 0; s < kSlotCount; s++ )
			l.count[s] = l.slot[s] ? 1 : 0;
		l.count[(int)Slot::Explosive] = flash > 0 ? 2 : 0;
		l.count[(int)Slot::Flash] = flash;
		return l;
	};
	Loadout l = full( "weapon_ak47", 3 );
	const int cleared = tf_ghost_rules::FilterLoadout( l, true );
	Check( cleared == 4 && !l.slot[(int)Slot::Primary] && !l.slot[(int)Slot::Secondary] && !l.slot[(int)Slot::Explosive] && !l.slot[(int)Slot::Armor], "FilterLoadout: a full profile (AK-47, USP, M61, flashbangs, armour) on de_: gun, pistol, frag and armour cleared (4)" );
	Check( l.slot[(int)Slot::Melee] && !strcmp( l.slot[(int)Slot::Melee]->classname, "weapon_knife" ) && l.slot[(int)Slot::Flash] && l.count[(int)Slot::Flash] == 3, "FilterLoadout: the knife and the 3 flashbangs stay" );
	l = full( "weapon_ballisticshield", 3 );
	tf_ghost_rules::FilterLoadout( l, true );
	Check( l.slot[(int)Slot::Primary] && !strcmp( l.slot[(int)Slot::Primary]->classname, "weapon_ballisticshield" ), "FilterLoadout: the shield stays where the map allows it (de_ / cs_)" );
	l = full( "weapon_ballisticshield", 3 );
	tf_ghost_rules::FilterLoadout( l, false );
	Check( !l.slot[(int)Slot::Primary] && l.slot[(int)Slot::Melee] && l.count[(int)Slot::Flash] == 3, "FilterLoadout: the shield is cleared on an as_ map, the knife and flashbangs stay" );
	l = full( "weapon_ak47", 0 );
	tf_ghost_rules::FilterLoadout( l, true );
	Check( !l.slot[(int)Slot::Flash] && l.count[(int)Slot::Flash] == 0 && !l.slot[(int)Slot::Primary], "FilterLoadout: a loadout without a flashbang gets none (nothing added in its place)" );
	Loadout e;
	memset( &e, 0, sizeof( e ));
	Check( tf_ghost_rules::FilterLoadout( e, true ) == 0 && !e.slot[(int)Slot::Melee] && !e.slot[(int)Slot::Flash], "FilterLoadout: an empty loadout stays empty (the server adds the knife)" );
	Check( tf_ghost_rules::ShieldAllowedOn( "de_dust2_cz" ) && tf_ghost_rules::ShieldAllowedOn( "CS_Italy" ) && !tf_ghost_rules::ShieldAllowedOn( "as_oilrig" ) && !tf_ghost_rules::ShieldAllowedOn( "AS_Tundra" ), "ShieldAllowedOn: de_ and cs_ yes, as_ no (any case)" );
}

void GhostSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestMapRule();
	TestMissions();
	TestGhostMayCarry();
	TestFilterLoadout();
	gEngfuncs.Con_Printf( "tf_ghost_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Ghost_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_ghost_selftest", GhostSelfTest_f );
}

#endif // TF_DEV_TESTS
