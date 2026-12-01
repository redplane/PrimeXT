/*
tf_npc_selftest.cpp - tf_npc_selftest console command (Tactical Force P14c)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure NPC modules in game_shared/npc:
the type table, speeds, the weapon pose, the loadout pick and the test spawn rule.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "npc/tf_npc_types.h"
#include "npc/tf_npc_loadout.h"
#include "npc/tf_npc_spawn_rule.h"
#include <string.h>
#include <math.h>
#include <limits>

using namespace tf_npc;
using tf_weapon_registry::WeaponClass;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

void TestNpcTypes( void )
{
	const NpcType *t = FindType( "blackops" );
	Check( t != nullptr && FindType( "BLACKOPS" ) == t && FindTypeByClassname( "npc_blackops" ) == t && FindTypeByClassname( "NPC_BLACKOPS" ) == t, "TestNpcTypes: lookup by code and classname (case-insensitive) returns one row" );
	Check( FindType( "nobody" ) == nullptr && FindType( "" ) == nullptr && FindType( nullptr ) == nullptr && FindTypeByClassname( "monster_hgrunt" ) == nullptr && FindTypeByClassname( nullptr ) == nullptr, "TestNpcTypes: unknown, empty and null -> nullptr" );
	if( !t ) return;
	Check( !strcmp( t->model, "models/npc/blackops/blackops.mdl" ) && !strcmp( t->classname, "npc_blackops" ), "TestNpcTypes: model path and classname" );
	Check( t->abilities == tf_nav::kAbilityFootOnly && ( t->abilities & tf_nav::kAbilityWalk ) && ( t->abilities & tf_nav::kAbilityRun ), "TestNpcTypes: abilities are walk | run" );
	Check( !( t->abilities & ( tf_nav::kAbilityJump | tf_nav::kAbilitySwim | tf_nav::kAbilityCrouchMove | tf_nav::kAbilityLadder | tf_nav::kAbilityDrop )), "TestNpcTypes: no jump, swim, crouch, ladder or drop" );
	Check( Near( t->maxHealth, 100.0f ) && t->defaultTeam == 1 && Near( t->smgChance, 50.0f ), "TestNpcTypes: max health 100, default team 1, SMG chance 50" );
	Check( t->weaponsBlankValue == 2 && t->headCount == 3 && t->weaponsBodygroup != t->headBodygroup, "TestNpcTypes: weapons blank value 2, 3 heads, distinct body groups" );
	bool allNames = true;
	for( int pose = 0; pose < (int)WeaponPose::Count; pose++ )
		for( int a = 0; a < (int)AnimAction::Count; a++ )
			if( !AnimName( *t, (WeaponPose)pose, (AnimAction)a, 0 )) allNames = false;
	Check( allNames, "TestNpcTypes: every SMG and sniper animation has a name" );
	Check( !strcmp( AnimName( *t, WeaponPose::Smg, AnimAction::AimStand, 0 ), "standing_mp5" ) && !strcmp( AnimName( *t, WeaponPose::Sniper, AnimAction::AimStand, 0 ), "standing_m40a1" )
		&& !strcmp( AnimName( *t, WeaponPose::Smg, AnimAction::Run, 0 ), "Run_New" ), "TestNpcTypes: pose-specific and shared animation names" );
	Check( AnimName( *t, WeaponPose::Smg, AnimAction::Walk, 1 ) == nullptr && AnimName( *t, WeaponPose::Smg, AnimAction::Walk, 2 ) == nullptr && AnimName( *t, WeaponPose::Count, AnimAction::Idle, 0 ) == nullptr
		&& AnimName( *t, WeaponPose::Smg, AnimAction::Count, 0 ) == nullptr, "TestNpcTypes: no second alternative, out of range -> nullptr" );
	Check( TypeCount() == 1 && &TypeAt( 0 ) == t && &TypeAt( 99 ) == t, "TestNpcTypes: one type, TypeAt clamps" );
}

void TestNpcSpeeds( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( Near( RunSpeed( 0.0f ), 225.0f ) && Near( WalkSpeed( 0.0f ), 120.0f ), "TestNpcSpeeds: penalty 0 -> run 225, walk 120" );
	Check( Near( RunSpeed( 40.0f ), 185.0f ) && Near( WalkSpeed( 40.0f ), 120.0f ), "TestNpcSpeeds: the AWP penalty 40 -> run 185, walk 120" );
	Check( Near( RunSpeed( 200.0f ), 120.0f ) && Near( WalkSpeed( 200.0f ), 120.0f ), "TestNpcSpeeds: penalty 200 -> the floor 120 for both" );
	Check( Near( RunSpeed( nan ), 225.0f ) && Near( WalkSpeed( nan ), 120.0f ) && Near( RunSpeed( -5.0f ), 225.0f ), "TestNpcSpeeds: NaN and negative penalty -> run 225, walk 120" );
	const tf_weapon_registry::WeaponEntry *awp = tf_weapon_registry::FindByCode( "awp" );
	Check( awp && Near( RunSpeed( tf_speed::PenaltyFromWeight( awp->weightKg )), 185.0f ), "TestNpcSpeeds: the registry weight of the AWP gives run 185" );
	bool walkOk = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const float run = RunSpeed( tf_speed::PenaltyFromWeight( tf_weapon_registry::At( i ).weightKg ));
		const float walk = WalkSpeed( tf_speed::PenaltyFromWeight( tf_weapon_registry::At( i ).weightKg ));
		if( !( walk <= run && walk <= kWalkKeySpeed && walk >= tf_speed::kMinMaxSpeed )) walkOk = false;
	}
	Check( walkOk, "TestNpcSpeeds: for every registry weapon walk <= min( 120, run ) and >= the floor" );
	Check( Near( ClampChance( -5.0f ), 0.0f ) && Near( ClampChance( 150.0f ), 100.0f ) && Near( ClampChance( nan ), 50.0f ) && Near( ClampChance( 0.0f ), 0.0f )
		&& Near( ClampChance( 100.0f ), 100.0f ) && Near( ClampChance( 37.5f ), 37.5f ), "TestNpcSpeeds: ClampChance" );
}

void TestPoseFor( void )
{
	Check( PoseFor( WeaponClass::SubmachineGun ) == WeaponPose::Smg && PoseFor( WeaponClass::SniperRifle ) == WeaponPose::Sniper && PoseFor( WeaponClass::MarksmanRifle ) == WeaponPose::Sniper
		&& PoseFor( WeaponClass::Pistol ) == WeaponPose::Smg && PoseFor( WeaponClass::Shotgun ) == WeaponPose::Smg && PoseFor( WeaponClass::Rifle ) == WeaponPose::Smg, "TestPoseFor: every weapon class" );
}

void TestLoadout( void )
{
	using namespace tf_npc_loadout;
	const char *yes[] = { "mp7", "p90", "awp", "ar-10", "dragunov" }, *no[] = { "hk-usp", "colt-python", "m3", "famas-g2", "aug-a2" };
	bool canUse = true, cannot = true;
	for( const char *c : yes ) { const auto *e = tf_weapon_registry::FindByCode( c ); if( !e || !NpcCanUse( *e )) canUse = false; }
	for( const char *c : no ) { const auto *e = tf_weapon_registry::FindByCode( c ); if( !e || NpcCanUse( *e )) cannot = false; }
	Check( canUse && cannot, "TestLoadout: NpcCanUse true for MP7, P90, AWP, AR-10, Dragunov; false for USP, Colt, M3, FAMAS, AUG" );
	Check( CountClass( true ) == 2 && CountClass( false ) == 3, "TestLoadout: 2 SMGs and 3 snipers today" );

	// the class split
	Check( PickWeapon( 50.0f, 0.49f, 0.0f )->weaponClass == WeaponClass::SubmachineGun && PickWeapon( 50.0f, 0.5f, 0.0f )->weaponClass == WeaponClass::SniperRifle, "TestLoadout: chance 50 splits at roll 0.5" );
	Check( PickWeapon( 0.0f, 0.0f, 0.0f )->weaponClass == WeaponClass::SniperRifle && PickWeapon( 0.0f, 0.9999f, 0.5f )->weaponClass == WeaponClass::SniperRifle, "TestLoadout: chance 0 is always a sniper" );
	Check( PickWeapon( 100.0f, 0.0f, 0.0f )->weaponClass == WeaponClass::SubmachineGun && PickWeapon( 100.0f, 0.9999f, 0.5f )->weaponClass == WeaponClass::SubmachineGun, "TestLoadout: chance 100 is always an SMG" );
	Check( PickWeapon( 30.0f, 0.29f, 0.0f )->weaponClass == WeaponClass::SubmachineGun && PickWeapon( 30.0f, 0.3f, 0.0f )->weaponClass == WeaponClass::SniperRifle, "TestLoadout: chance 30 splits at roll 0.3" );
	Check( PickWeapon( -10.0f, 0.0f, 0.0f )->weaponClass == WeaponClass::SniperRifle && PickWeapon( 500.0f, 0.99f, 0.0f )->weaponClass == WeaponClass::SubmachineGun, "TestLoadout: a chance out of range is clamped" );

	// uniform inside the class, every eligible weapon reachable, boundaries
	const auto *first = PickWeapon( 0.0f, 0.0f, 0.0f ), *last = PickWeapon( 0.0f, 0.0f, 0.99999f );
	Check( first && last && first != last && PickWeapon( 0.0f, 0.0f, 1.0f ) == last && PickWeapon( 0.0f, 0.0f, -1.0f ) == first, "TestLoadout: item roll 0 -> first, just below 1 -> last, out of range clamped" );
	bool seen[16] = {};
	for( int c = 0; c < 2; c++ )
		for( int i = 0; i < 100; i++ )
		{
			const auto *e = PickWeapon( c ? 100.0f : 0.0f, 0.0f, (float)i / 100.0f );
			if( e ) seen[e->weaponId & 15] = true;
		}
	bool all = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		if( NpcCanUse( tf_weapon_registry::At( i )) && !seen[tf_weapon_registry::At( i ).weaponId & 15] ) all = false;
	Check( all, "TestLoadout: a sweep of the item roll reaches every eligible weapon" );

	// empty class fallback and none
	Check( PickWeaponIn( 100.0f, 0.0f, 0.0f, kAllowSniper )->weaponClass == WeaponClass::SniperRifle && PickWeaponIn( 0.0f, 0.99f, 0.0f, kAllowSmg )->weaponClass == WeaponClass::SubmachineGun
		&& PickWeaponIn( 50.0f, 0.1f, 0.0f, kAllowSmg | kAllowSniper ) != nullptr, "TestLoadout: an empty class falls back to the other" );
	Check( PickWeaponIn( 50.0f, 0.1f, 0.0f, 0 ) == nullptr, "TestLoadout: no usable class -> nullptr" );

	// ForCode
	Check( ForCode( "awp" ) && ForCode( "AWP" ) && ForCode( "m3" ) == nullptr && ForCode( "" ) == nullptr && ForCode( nullptr ) == nullptr && ForCode( "aug-a2" ) == nullptr && ForCode( "nope" ) == nullptr, "TestLoadout: ForCode accepts snipers and SMGs only, case-insensitive" );
	bool models = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const auto &e = tf_weapon_registry::At( i );
		if( NpcCanUse( e ) && ( !e.playerModel || !*e.playerModel || !( e.weightKg > 0.0f ))) models = false;
	}
	Check( models, "TestLoadout: every eligible row has a p_ model and a weight" );
}

void TestSpawnRule( void )
{
	using namespace tf_npc_spawn_rule;
	Check( !strcmp( TestSpawnClass( true ), "info_player_start" ) && !strcmp( TestSpawnClass( false ), "info_player_deathmatch" ), "TestSpawnRule: both branches" );
	int out[32];
	Check( PickDistinct( 10, 4, 1, out ) == 4 && PickDistinct( 0, 4, 1, out ) == 0 && PickDistinct( 3, 0, 1, out ) == 0 && PickDistinct( -2, 5, 1, out ) == 0 && PickDistinct( 3, 5, 1, nullptr ) == 0, "TestSpawnRule: want > available, want 0, available 0, negative, no buffer" );
	bool distinct = true, inRange = true;
	for( unsigned seed = 0; seed < 50; seed++ )
	{
		const int n = PickDistinct( 8, 20, seed, out );
		if( n != 8 ) distinct = false;
		for( int i = 0; i < n; i++ )
		{
			if( out[i] < 0 || out[i] >= 20 ) inRange = false;
			for( int j = 0; j < i; j++ ) if( out[i] == out[j] ) distinct = false;
		}
	}
	Check( distinct && inRange, "TestSpawnRule: distinct indices in range for 50 seeds" );
	int a[8], b[8], c[8];
	PickDistinct( 8, 20, 7, a ); PickDistinct( 8, 20, 7, b ); PickDistinct( 8, 20, 8, c );
	Check( !memcmp( a, b, sizeof( a )) && memcmp( a, c, sizeof( a )) != 0, "TestSpawnRule: deterministic per seed, different seeds differ" );
	int all[20];
	Check( PickDistinct( 20, 20, 3, all ) == 20, "TestSpawnRule: want == available returns all" );
}

void NpcSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNpcTypes();
	TestNpcSpeeds();
	TestPoseFor();
	TestLoadout();
	TestSpawnRule();
	gEngfuncs.Con_Printf( "tf_npc_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Npc_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_npc_selftest", NpcSelfTest_f );
}

#endif // TF_DEV_TESTS
