/*
tf_npc_selftest.cpp - tf_npc_selftest console command (Tactical Force P14c, P14d)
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
#include "npc/tf_npc_weapon.h"
#include "npc/tf_npc_aim.h"
#include "npc/tf_npc_team.h"
#include "npc/tf_npc_goto.h"
#include "weapons/tf_accuracy.h"
#include "weapons/tf_ballistics.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/awp.h"
#include "weapons/ar10.h"
#include "weapons/dragunov.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/m3.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a2.h"
#include <stdio.h>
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

// ---- P14d ----------------------------------------------------------------------------------------------------------

void TestNpcWeaponSpecs( void )
{
	using namespace tf_npc_weapon;
	const Spec *mp7 = SpecFor( WEAPON_MP7 ), *p90 = SpecFor( WEAPON_P90 ), *awp = SpecFor( WEAPON_AWP ), *ar10 = SpecFor( WEAPON_AR10 ), *dra = SpecFor( WEAPON_DRAGUNOV );
	Check( mp7 && p90 && awp && ar10 && dra && Count() == 5, "TestNpcWeaponSpecs: rows for MP7, P90, AWP, AR-10, Dragunov and no more" );
	Check( mp7 && p90 && Near( mp7->cycleTime, MP7_CYCLE_TIME, 0.0001f ) && mp7->clip == MP7_MAX_CLIP && Near( mp7->reloadTime, MP7_RELOAD_TIME ) && Near( mp7->distance, MP7_DISTANCE ) && mp7->tracer == MP7_TRACER
		&& Near( p90->cycleTime, P90_CYCLE_TIME, 0.0001f ) && p90->clip == P90_MAX_CLIP && Near( p90->reloadTime, P90_RELOAD_TIME ) && Near( p90->distance, P90_DISTANCE ) && p90->tracer == P90_TRACER, "TestNpcWeaponSpecs: SMG rows equal the weapon header constants" );
	Check( awp && ar10 && dra && Near( awp->cycleTime, AWP_CYCLE_TIME ) && awp->clip == AWP_MAX_CLIP && Near( awp->reloadTime, AWP_RELOAD_TIME ) && Near( awp->distance, AWP_DISTANCE )
		&& Near( ar10->cycleTime, AR10_CYCLE_TIME ) && ar10->clip == AR10_MAX_CLIP && Near( ar10->reloadTime, AR10_RELOAD_TIME ) && Near( ar10->distance, AR10_DISTANCE )
		&& Near( dra->cycleTime, DRAGUNOV_CYCLE_TIME ) && dra->clip == DRAGUNOV_MAX_CLIP && Near( dra->reloadTime, DRAGUNOV_RELOAD_TIME ) && Near( dra->distance, DRAGUNOV_DISTANCE ), "TestNpcWeaponSpecs: sniper rows equal the weapon header constants" );
	bool bullets = true, sounds = true, poses = true;
	for( int i = 0; i < Count(); i++ )
	{
		const Spec &s = At( i );
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( s.weaponId );
		bullets = bullets && tf_ballistics::GetBulletDef( s.bulletType ) != nullptr && s.pellets == 1;
		char expect[96];
		snprintf( expect, sizeof( expect ), "weapons/%s/%s.wav", e ? e->code : "?", e ? e->code : "?" );
		sounds = sounds && e && s.fireSound && !strcmp( s.fireSound, expect );
		poses = poses && e && s.pose == PoseFor( e->weaponClass );
	}
	Check( bullets, "TestNpcWeaponSpecs: every row has a bullet table row and one pellet" );
	Check( sounds, "TestNpcWeaponSpecs: the fire sound is weapons/<code>/<code>.wav" );
	Check( poses, "TestNpcWeaponSpecs: the pose of a row is the pose of the weapon class" );
	Check( SpecFor( WEAPON_HKUSP ) == nullptr && SpecFor( WEAPON_COLTPYTHON ) == nullptr && SpecFor( WEAPON_M3 ) == nullptr && SpecFor( WEAPON_FAMASG2 ) == nullptr && SpecFor( WEAPON_AUGA2 ) == nullptr
		&& SpecFor( 0 ) == nullptr && SpecFor( -5 ) == nullptr && SpecFor( 9999 ) == nullptr, "TestNpcWeaponSpecs: no row for USP, Colt, M3, FAMAS, AUG, 0, negative and unknown ids" );
	Check( &At( -1 ) == &At( 0 ) && &At( 99 ) == &At( 0 ), "TestNpcWeaponSpecs: At clamps" );
	bool picked = true;
	for( int i = 0; i <= 100; i++ )
		for( int c = 0; c < 2; c++ )
		{
			const tf_weapon_registry::WeaponEntry *e = tf_npc_loadout::PickWeapon( c == 0 ? 0.0f : 100.0f, 0.5f, i / 101.0f );
			picked = picked && e && SpecFor( e->weaponId ) != nullptr;
		}
	Check( picked, "TestNpcWeaponSpecs: every weapon PickWeapon returns has a row" );
}

void TestCombatStyles( void )
{
	using namespace tf_npc_weapon;
	const CombatStyle &smg = StyleFor( WeaponPose::Smg ), &sn = StyleFor( WeaponPose::Sniper );
	Check( smg.reactionMin <= smg.reactionMax && sn.reactionMin <= sn.reactionMax && smg.burstPauseMin <= smg.burstPauseMax && sn.burstPauseMin <= sn.burstPauseMax
		&& smg.burstMin <= smg.burstMax && sn.burstMin <= sn.burstMax, "TestCombatStyles: min <= max for reaction, pause and burst" );
	Check( sn.burstMax == 1 && sn.burstMin == 1 && smg.burstMin == 3 && smg.burstMax == 6, "TestCombatStyles: SMG bursts of 3 to 6, sniper single shots" );
	Check( sn.zoomed && sn.crouchToFire && !smg.zoomed && !smg.crouchToFire, "TestCombatStyles: zoomed and crouched for the sniper only" );
	Check( Near( smg.engageRange, 1200.0f ) && Near( smg.sightRange, 2048.0f ) && Near( sn.engageRange, 4096.0f ) && Near( sn.sightRange, 4096.0f ), "TestCombatStyles: ranges 1200 / 2048 and 4096 / 4096" );
	Check( Near( smg.aimInTime, 2.0f ) && Near( sn.aimInTime, 3.0f ) && Near( smg.reactionMin, 0.4f ) && Near( smg.reactionMax, 0.7f ) && Near( sn.reactionMin, 0.8f ) && Near( sn.reactionMax, 1.2f )
		&& Near( smg.burstPauseMin, 0.25f ) && Near( smg.burstPauseMax, 0.5f ), "TestCombatStyles: aim-in, reaction and pause numbers" );
}

void TestNpcTeam( void )
{
	using namespace tf_npc_team;
	Check( Relationship( 1, 1, true, true ) == Relation::Ally && Relationship( 0, 0, true, true ) == Relation::Ally, "TestNpcTeam: same team >= 0 -> ally" );
	Check( Relationship( 1, 2, true, true ) == Relation::Enemy && Relationship( 2, 1, true, true ) == Relation::Enemy, "TestNpcTeam: different teams -> enemy" );
	Check( Relationship( 1, -1, true, true ) == Relation::Enemy && Relationship( -1, 1, true, true ) == Relation::Enemy && Relationship( -1, -1, true, true ) == Relation::Enemy, "TestNpcTeam: no team is hostile to every NPC, other no-team NPCs included" );
	Check( Relationship( 1, -1, false, true ) == Relation::Enemy && Relationship( -1, -1, false, true ) == Relation::Enemy && Relationship( 1, 1, false, true ) == Relation::Enemy, "TestNpcTeam: a living player is an enemy whatever the teams" );
	Check( Relationship( 1, 2, true, false ) == Relation::Ignore && Relationship( 1, 1, true, false ) == Relation::Ignore && Relationship( 1, -1, false, false ) == Relation::Ignore, "TestNpcTeam: a dead target, a spectator is ignored" );
	Check( !SameTeam( -1, -1 ) && SameTeam( 2, 2 ) && SameTeam( 0, 0 ) && !SameTeam( 1, 2 ) && !SameTeam( -1, 1 ) && kNoTeam == -1, "TestNpcTeam: SameTeam" );
}

float AngleBetweenDeg( const tf_nav::Vec3 &a, const tf_nav::Vec3 &b )
{
	float d = a.x * b.x + a.y * b.y + a.z * b.z;
	if( d > 1.0f ) d = 1.0f;
	if( d < -1.0f ) d = -1.0f;
	return acosf( d ) * 180.0f / 3.14159265f;
}

void TestNpcAim( void )
{
	using namespace tf_npc_aim;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( Near( CurrentAccuracy( 60.0f, 97.0f, 0.0f, 2.0f ), 60.0f ) && Near( CurrentAccuracy( 60.0f, 97.0f, 1.0f, 2.0f ), 78.5f ) && Near( CurrentAccuracy( 60.0f, 97.0f, 2.0f, 2.0f ), 97.0f ) && Near( CurrentAccuracy( 60.0f, 97.0f, 9.0f, 2.0f ), 97.0f ),
		"TestNpcAim: accuracy at aim time 0 = min, half = midpoint, full and beyond = max" );
	Check( Near( CurrentAccuracy( 97.0f, 60.0f, 0.0f, 2.0f ), 60.0f ) && Near( CurrentAccuracy( 97.0f, 60.0f, 2.0f, 2.0f ), 97.0f ), "TestNpcAim: min > max is swapped" );
	Check( Near( CurrentAccuracy( 60.0f, 97.0f, 1.0f, 0.0f ), 97.0f ) && Near( CurrentAccuracy( 60.0f, 97.0f, 1.0f, -3.0f ), 97.0f ) && Near( CurrentAccuracy( 60.0f, 97.0f, 1.0f, nan ), 97.0f ), "TestNpcAim: aim-in time <= 0 or NaN -> max" );
	Check( Near( CurrentAccuracy( 60.0f, 97.0f, -1.0f, 2.0f ), 60.0f ) && Near( CurrentAccuracy( 60.0f, 97.0f, nan, 2.0f ), 60.0f ) && Near( CurrentAccuracy( nan, 50.0f, 2.0f, 2.0f ), 50.0f ) && Near( CurrentAccuracy( -20.0f, 300.0f, 2.0f, 2.0f ), 100.0f ), "TestNpcAim: negative / NaN aim time and out-of-range percents are clamped" );
	Check( Near( ClampPercent( -1.0f ), 0.0f ) && Near( ClampPercent( 101.0f ), 100.0f ) && Near( ClampPercent( nan ), 0.0f ) && Near( ClampPercent( 42.0f ), 42.0f ), "TestNpcAim: ClampPercent" );
	Check( Near( ConeHalfAngleDeg( 0.0f ) , 45.0f ) && Near( ConeHalfAngleDeg( 100.0f ), 0.0f ) && Near( ConeHalfAngleDeg( 50.0f ), 22.5f ) && Near( ConeHalfAngleDeg( 250.0f ), 0.0f ) && Near( ConeHalfAngleDeg( -5.0f ), 45.0f ), "TestNpcAim: cone half angle 45 x ( 1 - acc / 100 )" );

	const tf_nav::Vec3 axes[] = { tf_nav::MakeVec3( 1, 0, 0 ), tf_nav::MakeVec3( 0, 0, 1 ), tf_nav::MakeVec3( 0, 0, -1 ), tf_nav::MakeVec3( 3, -4, 2 ) };
	const float rolls[][2] = { { 0, 0 }, { 1, 1 }, { 0, 1 }, { 1, 0 }, { 0.5f, 0.25f }, { 1, 0.5f }, { 0.3f, 0.9f } };
	const float accs[] = { 0.0f, 25.0f, 60.0f, 97.0f };
	bool inCone = true, unit = true, reachesEdge = false;
	for( const tf_nav::Vec3 &ax : axes )
	{
		const float l = sqrtf( ax.x * ax.x + ax.y * ax.y + ax.z * ax.z );
		const tf_nav::Vec3 n = tf_nav::MakeVec3( ax.x / l, ax.y / l, ax.z / l );
		for( float acc : accs )
			for( const float *r : rolls )
			{
				const tf_nav::Vec3 d = Deviate( ax, acc, r[0], r[1] );
				const float len = sqrtf( d.x * d.x + d.y * d.y + d.z * d.z );
				unit = unit && Near( len, 1.0f, 0.001f );
				const float ang = AngleBetweenDeg( n, d );
				inCone = inCone && ang <= ConeHalfAngleDeg( acc ) + 0.05f;
				if( acc == 0.0f && r[0] == 1.0f && ang > 44.9f ) reachesEdge = true;
			}
	}
	Check( inCone && unit, "TestNpcAim: Deviate keeps the angle inside the cone and the result a unit vector (axes incl. vertical, roll corners)" );
	Check( reachesEdge, "TestNpcAim: at 0 % the roll corner reaches 45 degrees" );
	const tf_nav::Vec3 s = Deviate( tf_nav::MakeVec3( 0, 5, 0 ), 100.0f, 0.7f, 0.2f );
	Check( Near( s.x, 0.0f, 0.0001f ) && Near( s.y, 1.0f, 0.0001f ) && Near( s.z, 0.0f, 0.0001f ), "TestNpcAim: at 100 % Deviate returns the normalised axis" );
	const tf_nav::Vec3 z = Deviate( tf_nav::MakeVec3( 0, 0, 0 ), 0.0f, 0.5f, 0.5f );
	Check( Near( z.x, 1.0f ) && Near( z.y, 0.0f ) && Near( z.z, 0.0f ), "TestNpcAim: a zero axis gives +X" );
	const tf_nav::Vec3 c0 = Deviate( tf_nav::MakeVec3( 1, 0, 0 ), 0.0f, 0.0f, 0.5f );
	Check( Near( c0.x, 1.0f, 0.0001f ), "TestNpcAim: radius roll 0 stays on the axis even at 0 %" );

	Check( Near( AdvanceAimTime( 0.5f, 0.1f, true, true, 0.0f ), 0.6f ), "TestNpcAim: grows while visible in the cone and still" );
	Check( Near( AdvanceAimTime( 0.5f, 0.1f, false, true, 0.4f ), 0.5f ) && Near( AdvanceAimTime( 0.5f, 0.1f, true, false, 0.0f ), 0.5f ) && Near( AdvanceAimTime( 0.5f, 0.1f, false, true, 0.999f ), 0.5f ), "TestNpcAim: pauses hidden for < 1 s, while moving" );
	Check( Near( AdvanceAimTime( 0.5f, 0.1f, true, true, 1.0f ), 0.0f ) && Near( AdvanceAimTime( 0.5f, 0.1f, false, false, 5.0f ), 0.0f ), "TestNpcAim: resets after 1 s unseen" );
	Check( Near( AdvanceAimTime( -2.0f, 0.1f, false, true, 0.0f ), 0.0f ) && Near( AdvanceAimTime( nan, 0.1f, true, true, 0.0f ), 0.1f ) && Near( AdvanceAimTime( 0.5f, -0.1f, true, true, 0.0f ), 0.5f ) && Near( AdvanceAimTime( 0.5f, 0.0f, true, true, 0.0f ), 0.5f ), "TestNpcAim: never negative, a non-positive dt changes nothing" );
}

void TestNpcReserve( void )
{
	using namespace tf_npc_weapon;
	int clip = 0, reserve = -1;
	Check( Reload( 30, clip, reserve ) == 30 && clip == 30 && reserve == -1, "TestNpcReserve: unlimited (-1) fills the magazine and stays -1" );
	clip = 10; reserve = 100;
	Check( Reload( 30, clip, reserve ) == 20 && clip == 30 && reserve == 80, "TestNpcReserve: reserve 100 takes the deficit" );
	clip = 0; reserve = 5;
	Check( Reload( 30, clip, reserve ) == 5 && clip == 5 && reserve == 0, "TestNpcReserve: reserve 5 takes 5" );
	clip = 0; reserve = 0;
	Check( Reload( 30, clip, reserve ) == 0 && clip == 0 && reserve == 0, "TestNpcReserve: reserve 0 loads nothing" );
	clip = 0; reserve = -7;
	Check( Reload( 30, clip, reserve ) == 0 && clip == 0 && reserve == 0, "TestNpcReserve: a negative reserve other than -1 counts as 0" );
	clip = 30; reserve = 50;
	Check( Reload( 30, clip, reserve ) == 0 && clip == 30 && reserve == 50, "TestNpcReserve: a full magazine takes nothing" );
	clip = 35; reserve = 50;
	Check( Reload( 30, clip, reserve ) == 0 && clip == 35 && reserve == 50, "TestNpcReserve: a magazine above the size takes nothing" );
	clip = -3; reserve = 4;
	Check( Reload( 30, clip, reserve ) == 4 && clip == 4 && reserve == 0, "TestNpcReserve: a negative clip counts as 0" );
	clip = 0; reserve = 10;
	Check( Reload( 0, clip, reserve ) == 0 && clip == 0 && reserve == 10, "TestNpcReserve: clip size 0 loads nothing" );
	Check( OutOfAmmo( 0, 0 ) && !OutOfAmmo( 1, 0 ) && !OutOfAmmo( 0, 5 ) && !OutOfAmmo( 0, -1 ) && !OutOfAmmo( 5, -1 ) && OutOfAmmo( 0, -4 ) && OutOfAmmo( -1, 0 ), "TestNpcReserve: OutOfAmmo" );
}

void TestNpcSustained( void )
{
	// an NPC drives tf_accuracy exactly as a player's weapon context does: the same rows, no NPC override
	const tf_accuracy::Sustained dflt = tf_accuracy::kDefaultSustained;
	const tf_accuracy::Sustained mp7 = tf_accuracy::SustainedFor( WEAPON_MP7 ), ar10 = tf_accuracy::SustainedFor( WEAPON_AR10 );
	Check( Near( mp7.drop, dflt.drop ) && Near( mp7.minAccuracy, 70.0f ) && Near( mp7.stableTime, 1.5f ), "TestNpcSustained: the MP7 row is the default 1 % / 70 % / 1.5 s" );
	Check( Near( ar10.drop, 5.0f ), "TestNpcSustained: the AR-10 drops 5 % per shot" );
	const tf_accuracy::Profile *p = tf_accuracy::GetProfile( WEAPON_MP7 );
	tf_accuracy::State st;
	tf_accuracy::ResetState( *p, st );
	const tf_accuracy::Movement still = { true, false, 0.0f };
	bool drops = true;
	float first = 0.0f, last = 0.0f;
	for( int i = 0; i < 10; i++ )
	{
		const float before = st.sustained;
		const float spread = tf_accuracy::ConsumeShot( *p, tf_accuracy::FireMode::Primary, st, still, &mp7 );
		if( i == 0 ) first = spread;
		last = spread;
		drops = drops && Near( st.sustained, before - 1.0f, 0.02f );
	}
	Check( drops && Near( st.sustained, 90.0f, 0.1f ), "TestNpcSustained: 10 MP7 shots drop 1 % each" );
	Check( last > first, "TestNpcSustained: a 100 % aim (no NPC error) still gets a wider spread under sustained fire" );
	for( int i = 0; i < 60; i++ )
		tf_accuracy::ConsumeShot( *p, tf_accuracy::FireMode::Primary, st, still, &mp7 );
	Check( Near( st.sustained, 70.0f, 0.1f ), "TestNpcSustained: the loss floors at the 70 % minimum" );
	// recovery: still, the whole range takes the stable time (1.2 s crouched); moving pauses it
	tf_accuracy::State a = st, b = st, m = st;
	const tf_accuracy::Movement duck = { true, true, 0.0f }, moving = { true, false, 200.0f };
	for( int i = 0; i < 30; i++ )
	{
		tf_accuracy::AdvanceSustained( mp7, a, 0.1f, still ); tf_accuracy::AdvanceAge( a, 0.1f );
		tf_accuracy::AdvanceSustained( mp7, b, 0.1f, duck ); tf_accuracy::AdvanceAge( b, 0.1f );
		tf_accuracy::AdvanceSustained( mp7, m, 0.1f, moving ); tf_accuracy::AdvanceAge( m, 0.1f );
	}
	Check( Near( a.sustained, 100.0f, 0.1f ) && Near( b.sustained, 100.0f, 0.1f ) && Near( m.sustained, 70.0f, 0.1f ), "TestNpcSustained: back to 100 % after 3 s standing or crouched, no recovery while moving" );
	tf_accuracy::State c = st, d = st;
	for( int i = 0; i < 12; i++ )
	{
		tf_accuracy::AdvanceSustained( mp7, c, 0.1f, still ); tf_accuracy::AdvanceAge( c, 0.1f );
		tf_accuracy::AdvanceSustained( mp7, d, 0.1f, duck ); tf_accuracy::AdvanceAge( d, 0.1f );
	}
	Check( d.sustained > c.sustained, "TestNpcSustained: crouching recovers faster" );
	bool snipers = true;
	const int ids[] = { WEAPON_AWP, WEAPON_DRAGUNOV, WEAPON_AR10 };
	for( int id : ids )
	{
		const tf_accuracy::Sustained s = tf_accuracy::SustainedFor( id );
		snipers = snipers && s.minAccuracy < 100.0f && s.drop > 0.0f && s.stableTime > 0.0f;
	}
	Check( snipers, "TestNpcSustained: a sniper or marksman row never keeps its accuracy (drop > 0, floor < 100)" );
}

void TestNpcTypeRow( void )
{
	const NpcType *t = FindType( "blackops" );
	Check( t && Near( t->minAccuracy, 60.0f ) && Near( t->maxAccuracy, 97.0f ) && t->reserveAmmo == -1 && t->grenadeStrategy == nullptr && t->minAccuracy <= t->maxAccuracy, "TestNpcTypeRow: accuracy 60 / 97, unlimited reserve, null grenade slot" );
}

void TestNpcGoto( void )
{
	using namespace tf_npc_goto;
	float dx, dy;
	Candidate( 0, 0.0f, dx, dy );
	Check( CandidateCount() == 32 && Near( dx, -170.0f ) && Near( dy, 0.0f, 0.01f ), "TestNpcGoto: candidate 0 is 170 u behind an NPC facing yaw 0" );
	Candidate( 0, 90.0f, dx, dy );
	Check( Near( dx, 0.0f, 0.01f ) && Near( dy, -170.0f ), "TestNpcGoto: behind follows the NPC yaw (facing north: behind is south)" );
	bool lengths = true;
	for( int i = 0; i < CandidateCount(); i++ )
	{
		Candidate( i, 37.0f, dx, dy );
		const float len = sqrtf( dx * dx + dy * dy );
		const float expect = i / 8 == 0 ? 170.0f : ( i / 8 == 1 ? 130.0f : ( i / 8 == 2 ? 100.0f : 220.0f ));
		lengths = lengths && Near( len, expect, 0.01f );
	}
	Candidate( 7, 0.0f, dx, dy );
	Check( lengths && Near( dx, 170.0f ) && Near( dy, 0.0f, 0.01f ), "TestNpcGoto: ring distances 170 / 130 / 100 / 220, the front comes last in a ring" );
	float ax, ay, bx, by, cx, cy, ex, ey;
	Candidate( -4, 0.0f, ax, ay ); Candidate( 0, 0.0f, bx, by );
	Candidate( 999, 0.0f, cx, cy ); Candidate( CandidateCount() - 1, 0.0f, ex, ey );
	Check( Near( ax, bx ) && Near( ay, by ) && Near( cx, ex ) && Near( cy, ey ), "TestNpcGoto: an index out of the list is clamped" );
	Check( Near( YawToward( 1.0f, 0.0f ), 0.0f ) && Near( YawToward( 0.0f, 1.0f ), 90.0f ) && Near( YawToward( -1.0f, 0.0f ), 180.0f ) && Near( YawToward( 0.0f, -1.0f ), 270.0f ), "TestNpcGoto: YawToward the four axes in 0..360" );
}

void NpcSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNpcTypes();
	TestNpcSpeeds();
	TestPoseFor();
	TestLoadout();
	TestSpawnRule();
	TestNpcWeaponSpecs();
	TestCombatStyles();
	TestNpcTeam();
	TestNpcAim();
	TestNpcReserve();
	TestNpcSustained();
	TestNpcTypeRow();
	TestNpcGoto();
	gEngfuncs.Con_Printf( "tf_npc_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Npc_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_npc_selftest", NpcSelfTest_f );
}

#endif // TF_DEV_TESTS
