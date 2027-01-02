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
#include "npc/tf_npc_weapon.h"
#include "npc/tf_npc_aim.h"
#include "npc/tf_npc_team.h"
#include "npc/tf_npc_goto.h"
#include "npc/tf_npc_mission.h"
#include "npc/tf_npc_break.h"
#include "npc/tf_npc_corpse.h"
#include "npc/tf_npc_player.h"
#include "npc/tf_npc_melee.h"
#include "npc/tf_npc_anim_rate.h"
#include "npc/tf_npc_ground_draw.h"
#include "tf_gait_mask.h"
#include "weapons/tf_net_models.h"
#include "filesystem_utils.h"
#include <vector>
#include "weapons/tf_accuracy.h"
#include "weapons/knife.h"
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
#include "weapons/aug_a3.h"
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
	Check( Near( t->maxHealth, 100.0f ) && t->defaultTeam == tf_team::kBlackOps && t->defaultTeam == 12 && Near( t->smgChance, 50.0f ), "TestNpcTypes: max health 100, default team 12 (tf_team::kBlackOps), SMG chance 50" );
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
	Check( Near( RunSpeed( 0.0f ), 147.5f ) && Near( WalkSpeed( 0.0f ), 68.75f ), "TestNpcSpeeds: penalty 0 -> run 147.5, walk 68.75" );
	Check( Near( RunSpeed( 20.0f ), 127.5f ) && Near( WalkSpeed( 20.0f ), 68.75f ), "TestNpcSpeeds: penalty 20 -> run 127.5, walk 68.75" );
	Check( Near( RunSpeed( 200.0f ), 68.75f ) && Near( WalkSpeed( 200.0f ), 68.75f ), "TestNpcSpeeds: penalty 200 -> the floor 68.75 for both" );
	Check( Near( RunSpeed( nan ), 147.5f ) && Near( WalkSpeed( nan ), 68.75f ) && Near( RunSpeed( -5.0f ), 147.5f ), "TestNpcSpeeds: NaN and negative penalty -> run 147.5, walk 68.75" );
	const tf_weapon_registry::WeaponEntry *awp = tf_weapon_registry::FindByCode( "awp" );
	Check( awp && Near( RunSpeed( tf_speed::PenaltyFromWeight( awp->weightKg )), 123.151f, 0.001f ), "TestNpcSpeeds: the registry weight of the AWP (6.5 kg, P15dd.3) gives run 123.2" );
	bool walkOk = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const float run = RunSpeed( tf_speed::PenaltyFromWeight( tf_weapon_registry::At( i ).weightKg ));
		const float walk = WalkSpeed( tf_speed::PenaltyFromWeight( tf_weapon_registry::At( i ).weightKg ));
		if( !( walk <= run && walk <= kWalkKeySpeed && walk >= tf_speed::kMinMaxSpeed )) walkOk = false;
	}
	Check( walkOk, "TestNpcSpeeds: for every registry weapon walk <= min( 68.75, run ) and >= the floor" );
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
	const char *yes[] = { "mp-7", "p-90", "awp", "ar-10", "dragunov" }, *no[] = { "hk-usp", "colt-python", "m-3", "famas-g2", "aug-a3" };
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
	Check( ForCode( "awp" ) && ForCode( "AWP" ) && ForCode( "m-3" ) == nullptr && ForCode( "" ) == nullptr && ForCode( nullptr ) == nullptr && ForCode( "aug-a3" ) == nullptr && ForCode( "nope" ) == nullptr, "TestLoadout: ForCode accepts snipers and SMGs only, case-insensitive" );
	bool models = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const auto &e = tf_weapon_registry::At( i );
		if( NpcCanUse( e ) && ( !e.playerModel || !*e.playerModel || !( e.weightKg > 0.0f ))) models = false;
	}
	Check( models, "TestLoadout: every eligible row has a p_ model and a weight" );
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
	Check( SpecFor( WEAPON_HKUSP ) == nullptr && SpecFor( WEAPON_COLTPYTHON ) == nullptr && SpecFor( WEAPON_M3 ) == nullptr && SpecFor( WEAPON_FAMASG2 ) == nullptr && SpecFor( WEAPON_AUGA3 ) == nullptr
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

void TestNpcAccuracy( void )
{
	// P15dg.3: an NPC drives tf_accuracy exactly as a player's gun does: the same row of the weapon table, no optic, never zoomed (the NPC aim error is separate)
	struct Row { int id; float mx, mn, dr; };
	const Row rows[] = { { WEAPON_MP7, 93, 76, 3 }, { WEAPON_P90, 91, 70, 2 }, { WEAPON_AWP, 98, 55, 10 }, { WEAPON_AR10, 88, 65, 5 }, { WEAPON_DRAGUNOV, 88, 65, 5 } };
	bool same = true;
	for( const Row &r : rows )
	{
		const tf_accuracy::WeaponAccuracy *w = tf_accuracy::AccuracyFor( r.id );
		same = same && w && tf_npc_weapon::SpecFor( r.id ) && Near( w->maxAccuracy, r.mx ) && Near( w->minAccuracy, r.mn ) && Near( w->drop, r.dr ) && Near( w->restoreTime, 0.15f );
	}
	Check( same, "TestNpcAccuracy: the five NPC guns (MP7, P90, AWP, AR-10, Dragunov) use the player's rows 93/76/3, 91/70/2, 98/55/10, 88/65/5, 88/65/5 at 0.15 s per point" );
	const tf_accuracy::WeaponAccuracy *mp7 = tf_accuracy::AccuracyFor( WEAPON_MP7 ), *awp = tf_accuracy::AccuracyFor( WEAPON_AWP );
	const tf_accuracy::Optic none = tf_accuracy::kNoOptic;
	const tf_accuracy::Movement still = { true, false, 0.0f }, duck = { true, true, 0.0f }, walk = { true, false, 60.0f }, moving = { true, false, 200.0f };

	// a new weapon is rested (MarkRested at spawn); 10 standing MP7 shots: 88, 85, 82, 79, 76, then the floor
	tf_accuracy::AccuracyState st;
	st.deficit = 9.0f; st.shots = 4; st.age = 0.2f;
	tf_accuracy::MarkRested( st );
	Check( Near( st.deficit, 0.0f ) && st.shots == 0 && Near( st.age, tf_accuracy::kAgeCap ), "TestNpcAccuracy: MarkRested at spawn: deficit 0, no shots, rested age" );
	float acc[10];
	for( int i = 0; i < 10; i++ )
	{
		acc[i] = tf_accuracy::ShotAccuracy( *mp7, none, false, st, still );
		tf_accuracy::ConsumeAccuracyShot( *mp7, none, false, false, st, still );
	}
	Check( Near( acc[0], 88.0f, 0.01f ) && Near( acc[1], 85.0f, 0.01f ) && Near( acc[2], 82.0f, 0.01f ) && Near( acc[3], 79.0f, 0.01f ) && Near( acc[4], 76.0f, 0.01f ) && Near( acc[9], 76.0f, 0.01f ),
		"TestNpcAccuracy: 10 standing MP7 shots fire at 88, 85, 82, 79, 76 % and then at the 76 % floor" );
	Check( Near( tf_accuracy::SpreadForPercent( acc[0] ), 0.03f, 1e-4f ) && tf_accuracy::SpreadForPercent( acc[9] ) > tf_accuracy::SpreadForPercent( acc[0] ), "TestNpcAccuracy: the first MP7 spread is 0.03 (88 %), sustained fire is wider" );
	Check( Near( st.deficit, 17.0f, 0.01f ), "TestNpcAccuracy: the deficit floors at max - min = 17" );

	// the restore waits for the NPC's next-shot time: 1 s of cycle, then 0.3 s ready = 2 points (0.15 s per point)
	tf_accuracy::AccuracyState a = st;
	float now = 0.0f;
	const float nextShot = 1.0f, dt = 0.1f;
	for( int i = 0; i < 10; i++ )
	{
		now += dt;
		tf_accuracy::AdvanceAccuracy( *mp7, none, false, a, dt, still, tf_accuracy::ReadySeconds( nextShot - now, dt, false ));
	}
	Check( Near( a.deficit, 17.0f, 0.01f ), "TestNpcAccuracy: no restore until the NPC's next-shot time" );
	for( int i = 0; i < 3; i++ )
	{
		now += dt;
		tf_accuracy::AdvanceAccuracy( *mp7, none, false, a, dt, still, tf_accuracy::ReadySeconds( nextShot - now, dt, false ));
	}
	Check( Near( a.deficit, 15.0f, 0.05f ), "TestNpcAccuracy: after the next-shot time the MP7 restores 1 point per 0.15 s (0.3 s = 2 points)" );
	for( int i = 0; i < 100; i++ )
		tf_accuracy::AdvanceAccuracy( *mp7, none, false, a, dt, still, dt );
	Check( Near( a.deficit, 5.0f, 0.01f ) && Near( tf_accuracy::Current( *mp7, none, false, a, still ), 88.0f, 0.01f ), "TestNpcAccuracy: standing, the restore stops at max - 5 (88 %)" );

	// a moving NPC restores nothing; a walking shot is 5 points lower, a run 20, the deficit is not touched by the penalty
	tf_accuracy::AccuracyState m = st;
	for( int i = 0; i < 30; i++ )
		tf_accuracy::AdvanceAccuracy( *mp7, none, false, m, dt, moving, dt );
	Check( Near( m.deficit, 17.0f, 0.01f ), "TestNpcAccuracy: a moving NPC does not restore (it pauses)" );
	tf_accuracy::AccuracyState w = a;
	const float rested = tf_accuracy::ShotAccuracy( *mp7, none, false, w, still );
	const float walking = tf_accuracy::ShotAccuracy( *mp7, none, false, w, walk );
	tf_accuracy::ConsumeAccuracyShot( *mp7, none, false, false, w, walk );
	Check( Near( rested - walking, 5.0f, 0.01f ) && Near( w.deficit, 8.0f, 0.01f ), "TestNpcAccuracy: a walking NPC shot is 5 points lower and the deficit still grows by the drop only (5 -> 8)" );

	// the crouched, still sniper: rested 98 %, the next shot 88 % (drop 10); rested again crouched and idle for 1 s and 1.5 s of restore
	tf_accuracy::AccuracyState sn;
	tf_accuracy::MarkRested( sn );
	const float first = tf_accuracy::ShotAccuracy( *awp, none, false, sn, duck );
	tf_accuracy::ConsumeAccuracyShot( *awp, none, false, false, sn, duck );
	const float second = tf_accuracy::ShotAccuracy( *awp, none, false, sn, duck );
	Check( Near( first, 98.0f, 0.01f ) && Near( second, 88.0f, 0.01f ) && Near( tf_accuracy::SpreadForPercent( first ), 0.005f, 1e-4f ), "TestNpcAccuracy: the crouched still AWP NPC fires its rested shot at 98 % (spread 0.005), the next at 88 %" );
	for( int i = 0; i < 100; i++ )	// 1.0 s crouched idle, ready the whole time: the slow restore runs down to deficit 5
		tf_accuracy::AdvanceAccuracy( *awp, none, false, sn, 0.01f, duck, 0.01f );
	for( int i = 0; i < 100; i++ )	// then the crouched rate (0.12 s per point) down to 0
		tf_accuracy::AdvanceAccuracy( *awp, none, false, sn, 0.01f, duck, 0.01f );
	Check( Near( tf_accuracy::Current( *awp, none, false, sn, duck ), 98.0f, 0.01f ), "TestNpcAccuracy: crouched and idle the AWP NPC is back at 98 %" );
	Check( tf_accuracy::AccuracyFor( WEAPON_KNIFE ) == nullptr && tf_npc_weapon::SpecFor( WEAPON_KNIFE ) == nullptr, "TestNpcAccuracy: a weapon with no accuracy row is not an NPC gun (no spread, nothing to restore)" );
}

void TestNpcTypeRow( void )
{
	const NpcType *t = FindType( "blackops" );
	Check( t && Near( t->minAccuracy, 60.0f ) && Near( t->maxAccuracy, 97.0f ) && t->reserveAmmo == -1 && t->grenadeStrategy == nullptr && t->minAccuracy <= t->maxAccuracy, "TestNpcTypeRow: accuracy 60 / 97, unlimited reserve, null grenade slot" );
}

// ---- P14n: grounding and the firing legs ----
void TestNpcLocomotionRate( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	Check( Near( LocomotionRate( 213.0f, 519.0f, true, 0.7f, 3.0f ), 0.7f ), "TestNpcLocomotionRate: a run below the floor (0.41) plays at the floor" );
	Check( Near( LocomotionRate( 519.0f, 400.0f, true, 0.7f, 3.0f ), 1.2975f, 0.001f ) && Near( LocomotionRate( 280.0f, 400.0f, true, 0.7f, 3.0f ), 0.7f ), "TestNpcLocomotionRate: a run above the floor keeps its ratio; exactly at the floor stays" );
	Check( Near( LocomotionRate( 120.0f, 42.0f, false, 0.7f, 3.0f ), 2.857f, 0.001f ) && Near( LocomotionRate( 200.0f, 42.0f, false, 0.7f, 3.0f ), 3.0f ), "TestNpcLocomotionRate: the walk keeps 2.85 and is capped at 3.0" );
	Check( Near( LocomotionRate( 20.0f, 42.0f, false, 0.7f, 3.0f ), 0.476f, 0.001f ), "TestNpcLocomotionRate: a slow walk is not raised (the floor is for the run only)" );
	Check( Near( LocomotionRate( 100.0f, 0.0f, true, 0.7f, 3.0f ), 1.0f ) && Near( LocomotionRate( 100.0f, -5.0f, false, 0.7f, 3.0f ), 1.0f ) && Near( LocomotionRate( 100.0f, 1.0f, true, 0.7f, 3.0f ), 1.0f ), "TestNpcLocomotionRate: ground speed 0, negative or 1 -> 1" );
	Check( Near( LocomotionRate( nan, 100.0f, true, 0.7f, 3.0f ), 1.0f ) && Near( LocomotionRate( 100.0f, nan, false, 0.7f, 3.0f ), 1.0f ) && Near( LocomotionRate( inf, 100.0f, true, 0.7f, 3.0f ), 1.0f ) && Near( LocomotionRate( 100.0f, 100.0f, true, nan, 3.0f ), 1.0f ), "TestNpcLocomotionRate: NaN or infinity -> 1" );
}

void TestNpcGroundDraw( void )
{
	using namespace tf_npc_ground;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( IsNpcModel( "models/npc/blackops/blackops.mdl" ) && IsNpcModel( "MODELS/NPC/x.mdl" ) && IsNpcModel( "models\\npc\\x.mdl" ), "TestNpcGroundDraw: IsNpcModel true for the prefix, any case, either slash" );
	Check( !IsNpcModel( "models/player/x.mdl" ) && !IsNpcModel( "models/npcs/x.mdl" ) && !IsNpcModel( "models/npc" ) && !IsNpcModel( "" ) && !IsNpcModel( nullptr ), "TestNpcGroundDraw: IsNpcModel false for other folders, a short name, empty and nullptr" );
	Check( Near( TargetOffset( 0.0f, 0.0f ), 0.0f ) && Near( TargetOffset( 0.4f, 0.0f ), 0.0f ) && Near( TargetOffset( 0.5f, 0.0f ), 0.0f ), "TestNpcGroundDraw: TargetOffset 0 at gap 0, 0.4 and the 0.5 boundary" );
	Check( Near( TargetOffset( 0.6f, 0.0f ), -0.6f ) && Near( TargetOffset( 16.0f, 0.0f ), -16.0f ) && Near( TargetOffset( 18.0f, 0.0f ), -18.0f ), "TestNpcGroundDraw: TargetOffset is -gap at 0.6, 16 and the 18 boundary" );
	Check( Near( TargetOffset( 18.1f, 0.0f ), 0.0f ) && Near( TargetOffset( -3.0f, 0.0f ), 0.0f ), "TestNpcGroundDraw: TargetOffset 0 above one step (18.1) and below the origin" );
	Check( Near( TargetOffset( 10.0f, 199.0f ), -10.0f ) && Near( TargetOffset( 10.0f, 200.0f ), 0.0f ) && Near( TargetOffset( 10.0f, -250.0f ), 0.0f ), "TestNpcGroundDraw: TargetOffset 0 for a fast vertical speed (199 applies, 200 and -250 do not)" );
	Check( Near( TargetOffset( nan, 0.0f ), 0.0f ) && Near( TargetOffset( 10.0f, nan ), 0.0f ), "TestNpcGroundDraw: TargetOffset NaN -> 0" );
	Check( Near( StepOffset( 0.0f, -16.0f, 0.05f ), -8.0f ) && Near( StepOffset( -8.0f, -16.0f, 0.05f ), -16.0f ) && Near( StepOffset( -15.0f, -16.0f, 0.05f ), -16.0f ), "TestNpcGroundDraw: StepOffset sinks at 160 u/s and never passes the target" );
	Check( Near( StepOffset( -16.0f, 0.0f, 0.001f ), 0.0f ) && Near( StepOffset( -4.0f, -2.0f, 0.001f ), -2.0f ), "TestNpcGroundDraw: StepOffset takes a target above the current offset at once (no sinking under the floor)" );
	Check( Near( StepOffset( -5.0f, -16.0f, 0.0f ), -5.0f ) && Near( StepOffset( -5.0f, -16.0f, -1.0f ), -5.0f ) && Near( StepOffset( -5.0f, -5.0f, 0.1f ), -5.0f ) && Near( StepOffset( nan, -5.0f, 0.0f ), 0.0f ), "TestNpcGroundDraw: StepOffset dt 0 or negative keeps, same target keeps, NaN current -> 0" );
}

void TestNpcTypeAnimColumns( void )
{
	const NpcType *t = FindType( "blackops" );
	Check( t && t->runRateMin > 0.0f && t->runRateMin <= 1.0f && t->walkRateMax >= 1.0f && t->fireLegs && *t->fireLegs, "TestNpcTypeAnimColumns: the Black Ops row has a run floor in (0, 1], a walk cap >= 1 and a legs sequence" );
	if( !t ) return;
	Check( FireLegsFor( *t, AnimAction::AimStand ) == t->fireLegs && FireLegsFor( *t, AnimAction::Reload ) == t->fireLegs, "TestNpcTypeAnimColumns: FireLegsFor gives the legs for the standing aim (and fire) and the reload" );
	Check( !FireLegsFor( *t, AnimAction::AimCrouch ) && !FireLegsFor( *t, AnimAction::Idle ) && !FireLegsFor( *t, AnimAction::CombatIdle ) && !FireLegsFor( *t, AnimAction::Walk ) && !FireLegsFor( *t, AnimAction::Run ), "TestNpcTypeAnimColumns: FireLegsFor gives none for the crouch, idle, combat idle, walk and run" );
	NpcType none = *t;
	none.fireLegs = nullptr;
	NpcType empty = *t;
	empty.fireLegs = "";
	Check( !FireLegsFor( none, AnimAction::AimStand ) && !FireLegsFor( empty, AnimAction::Reload ), "TestNpcTypeAnimColumns: a row without a legs sequence (null or empty) gives none" );
}

struct GBone { char name[32]; int parent; };
void TestNpcGaitNoRoot( void )
{
	GBone s[5];
	memset( s, 0, sizeof( s ));
	const char *names[5] = { "Bip01", "Bip01 Pelvis", "Bip01 Spine", "Bip01 L Thigh", "Bip01 Head" };
	const int parents[5] = { -1, 0, 1, 1, 2 };
	for( int i = 0; i < 5; i++ ) { strncpy( s[i].name, names[i], 31 ); s[i].parent = parents[i]; }
	float w[5], n[5];
	tf_gait::BuildGaitWeights( s, 5, w );
	tf_gait::BuildGaitWeights( s, 5, n, 0.0f );
	float h[5];
	tf_gait::BuildGaitWeights( s, 5, h, 0.5f );
	Check( w[0] == 1.0f && w[1] == 1.0f && w[3] == 1.0f && w[2] == 0.0f && w[4] == 0.0f, "TestNpcGaitNoRoot: the default (a player) keeps the root in the gait" );
	Check( n[0] == 0.0f && n[1] == 1.0f && n[3] == 1.0f && n[2] == 0.0f && n[4] == 0.0f, "TestNpcGaitNoRoot: root weight 0 drops only the root" );
	Check( h[0] == 0.5f && h[1] == 1.0f && h[3] == 1.0f && h[2] == 0.0f, "TestNpcGaitNoRoot: root weight 0.5 gives the root half" );
}

void TestNpcAimPitch( void )
{
	using tf_npc_aim::PitchToward;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( Near( PitchToward( 0.0f, 100.0f, 45.0f ), 0.0f ), "TestNpcAimPitch: a target at the same height -> 0" );
	Check( Near( PitchToward( -50.0f, 100.0f, 45.0f ), 26.565f, 0.01f ) && PitchToward( -50.0f, 100.0f, 45.0f ) > 0.0f, "TestNpcAimPitch: a target below -> positive (looking down)" );
	Check( Near( PitchToward( 50.0f, 100.0f, 45.0f ), -26.565f, 0.01f ), "TestNpcAimPitch: a target above -> negative (looking up)" );
	Check( Near( PitchToward( -500.0f, 100.0f, 45.0f ), 45.0f ) && Near( PitchToward( 500.0f, 100.0f, 30.0f ), -30.0f ), "TestNpcAimPitch: clamped to the limit both ways" );
	Check( Near( PitchToward( -10.0f, 0.0f, 45.0f ), 45.0f ) && Near( PitchToward( -10.0f, -5.0f, 45.0f ), 45.0f ), "TestNpcAimPitch: no horizontal distance (or a negative one) -> straight down, clamped" );
	Check( Near( PitchToward( nan, 1.0f, 45.0f ), 0.0f ) && Near( PitchToward( 1.0f, nan, 45.0f ), 0.0f ) && Near( PitchToward( 1.0f, 1.0f, nan ), 0.0f ) && Near( PitchToward( -5.0f, 1.0f, -1.0f ), 0.0f ), "TestNpcAimPitch: NaN input or a negative limit -> 0" );
}

// ---- P14o: a dead body lies on the floor ----
void TestNpcCorpseGrounded( void )
{
	using namespace tf_npc;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( CorpseGrounded( 0.0f ) && CorpseGrounded( 0.5f ) && CorpseGrounded( -0.5f ) && !CorpseGrounded( 0.6f ) && !CorpseGrounded( -0.6f ) && !CorpseGrounded( nan ), "TestNpcCorpseGrounded: grounded within 0.5 u either way, not beyond, not NaN" );
	float speed = 0.0f;
	Check( Near( CorpseFallStep( 0.2f, speed, 0.1f ), 0.0f ) && Near( speed, 0.0f ), "TestNpcCorpseGrounded: a grounded body does not move and its fall speed is 0" );
	speed = 99.0f;
	Check( Near( CorpseFallStep( -5.0f, speed, 0.1f ), -5.0f ) && Near( speed, 0.0f ), "TestNpcCorpseGrounded: a sunk body (gap -5) is raised by 5 at once" );
	speed = 0.0f;
	const float s1 = CorpseFallStep( 16.0f, speed, 0.1f );
	Check( Near( speed, 80.0f ) && Near( s1, 8.0f ), "TestNpcCorpseGrounded: a hanging body (gap 16) falls 8 u in the first 0.1 s (speed 80)" );
	float gap = 16.0f;
	int steps = 0;
	speed = 0.0f;
	while( !CorpseGrounded( gap ) && steps < 100 ) { gap -= CorpseFallStep( gap, speed, 0.1f ); steps++; }
	Check( Near( gap, 0.0f, 0.001f ) && steps <= 3, "TestNpcCorpseGrounded: a 16 u hang reaches the floor exactly (never below it) within 3 steps" );
	speed = 0.0f;
	Check( Near( CorpseFallStep( 3.0f, speed, 1.0f ), 3.0f ), "TestNpcCorpseGrounded: one long step never passes the floor" );
	speed = 0.0f;
	Check( Near( CorpseFallStep( nan, speed, 0.1f ), 0.0f ) && Near( CorpseFallStep( 5.0f, speed, nan ), 0.0f ) && Near( CorpseFallStep( 5.0f, speed, 0.0f ), 0.0f ) && Near( CorpseFallStep( 5.0f, speed, -1.0f ), 0.0f ), "TestNpcCorpseGrounded: NaN gap, NaN or non-positive dt -> 0" );
	// every human NPC type takes the shared base path: the rule has no per-type switch (the row has no field for it) and each row is a real type
	bool all = TypeCount() > 0;
	for( int i = 0; i < TypeCount(); i++ )
	{
		const NpcType &t = TypeAt( i );
		all = all && t.classname && !strncmp( t.classname, "npc_", 4 ) && FindTypeByClassname( t.classname ) == &t && FindType( t.code ) == &t;
	}
	Check( Near( CorpseRestMove( 0.3f ), 0.0f ) && Near( CorpseRestMove( 12.0f ), 12.0f ) && Near( CorpseRestMove( -15.0f ), -15.0f ) && Near( CorpseRestMove( 200.0f ), 48.0f ) && Near( CorpseRestMove( -200.0f ), -48.0f ), "TestNpcCorpseGrounded: CorpseRestMove is 0 when touching, the clearance when hanging (down) or sunk (up), clamped to 48" );
	Check( Near( CorpseRestMove( 10000.0f ), 0.0f ) && Near( CorpseRestMove( nan ), 0.0f ), "TestNpcCorpseGrounded: CorpseRestMove with no traceable bone or NaN -> 0" );
	// P15cq.2a: a body relocated onto the floor a hull rests on has its box bottom on that floor, whatever the box (feet origin, centred origin, standing or head hull)
	Check( Near( CorpseOriginOnHull( 118.0f, CorpseHullHalfHeight( true ), 0.0f ), 100.0f ) && Near( CorpseOriginOnHull( 136.0f, CorpseHullHalfHeight( false ), 0.0f ), 100.0f ), "TestNpcCorpseGrounded: a feet-origin body (mins.z 0) relocated by the head hull or the standing hull sits at the floor (100), not 17.5 u above it" );
	Check( Near( CorpseOriginOnHull( 136.0f, CorpseHullHalfHeight( false ), -36.0f ), 136.0f ) && Near( CorpseOriginOnHull( 118.0f, CorpseHullHalfHeight( true ), -18.0f ), 118.0f ), "TestNpcCorpseGrounded: a centred-origin body (mins.z -36 / -18) sits one half height above the floor (as before)" );
	Check( all, "TestNpcCorpseGrounded: every NPC type row is a registered npc_ class (CNpcBase::SettleCorpse is the one path: no type can opt out)" );
}

void TestNpcDeltaGait( void )
{
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P14n delta: delta.lst is not readable\n" );
		return;
	}
	const tf_net_models::FieldInfo e = tf_net_models::FindField( (const char *)buf.data(), buf.size(), "entity_state_t", "gaitsequence" );
	const tf_net_models::FieldInfo p = tf_net_models::FindField( (const char *)buf.data(), buf.size(), "entity_state_player_t", "gaitsequence" );
	Check( e.status == tf_net_models::FieldStatus::Ok && !e.isSigned && e.bits >= 8 && p.status == tf_net_models::FieldStatus::Ok, "TestNpcDeltaGait: delta.lst sends gaitsequence (8 bits, unsigned) for entity_state_t as well as for the player" );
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

// ---- P14f: missions ----
void TestMissionParse( void )
{
	using namespace tf_npc_mission;
	MissionMask m = 99;
	bool unk = true;
	Check( Parse( "3", m, &unk ) && m == 3 && !unk, "TestMissionParse: \"3\" is Hunt|Patrol" );
	Check( Parse( "0", m ) && m == 0, "TestMissionParse: \"0\" is the empty mission (guard)" );
	Check( Parse( "7", m ) && m == kKnown, "TestMissionParse: \"7\" is all three" );
	Check( Parse( "1|2", m ) && m == 3, "TestMissionParse: numbers joined with |" );
	Check( Parse( "hunt|patrol", m ) && m == ( kHunt | kPatrol ), "TestMissionParse: names hunt|patrol" );
	Check( Parse( "HUNT | defend", m ) && m == ( kHunt | kDefend ), "TestMissionParse: mixed case and spaces" );
	Check( Parse( "hunt,patrol", m ) && m == ( kHunt | kPatrol ), "TestMissionParse: comma separated" );
	Check( Parse( "  patrol\t", m ) && m == kPatrol, "TestMissionParse: leading and trailing blanks" );
	Check( Parse( "hunt|nonsense", m, &unk ) && m == kHunt && unk, "TestMissionParse: an unknown name is skipped and reported" );
	m = 55;
	Check( !Parse( "nonsense", m, &unk ) && m == 55 && unk, "TestMissionParse: only unknown names -> false, out untouched" );
	Check( !Parse( "", m ) && !Parse( nullptr, m ) && !Parse( "  |, ", m ) && m == 55, "TestMissionParse: empty, null and separators only -> false" );
	Check( Parse( "4096", m ) && m == 4096 && ( m & kKnown ) == 0, "TestMissionParse: a number keeps unknown bits (outside kKnown)" );
	Check( !Parse( "99999999999", m, &unk ) && unk, "TestMissionParse: a number over 32 bits is refused" );
	Check( !Parse( "-1", m ), "TestMissionParse: a negative number is not a name or a number" );
	Check( Parse( "3|8", m ) && m == 11, "TestMissionParse: unknown bit kept next to known ones" );
	char buf[64];
	Check( Format( 0, buf, sizeof( buf )) == 4 && !strcmp( buf, "none" ), "TestMissionParse: Format 0 -> none" );
	Check( Format( kHunt, buf, sizeof( buf )) == 4 && !strcmp( buf, "hunt" ), "TestMissionParse: Format hunt" );
	Check( Format( kPatrol, buf, sizeof( buf )) == 6 && !strcmp( buf, "patrol" ), "TestMissionParse: Format patrol" );
	Check( Format( kDefend, buf, sizeof( buf )) == 6 && !strcmp( buf, "defend" ), "TestMissionParse: Format defend" );
	Check( Format( 3, buf, sizeof( buf )) == 11 && !strcmp( buf, "hunt|patrol" ), "TestMissionParse: Format hunt|patrol" );
	Check( Format( 7, buf, sizeof( buf )) > 0 && !strcmp( buf, "hunt|patrol|defend" ), "TestMissionParse: Format all three in a fixed order" );
	Check( Format( 0x100, buf, sizeof( buf )) == 4 && !strcmp( buf, "none" ), "TestMissionParse: Format drops unknown bits" );
	Check( Format( 7, buf, 8 ) == 7 && !strcmp( buf, "hunt|pa" ), "TestMissionParse: Format truncates and terminates" );
	buf[0] = 'x';
	Check( Format( 7, buf, 1 ) == 0 && buf[0] == 0 && Format( 7, buf, 0 ) == 0 && Format( 7, nullptr, 8 ) == 0, "TestMissionParse: Format size 1, size 0 and null" );
	Check( Near( ClampRadius( 0.0f ), 128.0f ) && Near( ClampRadius( 128.0f ), 128.0f ) && Near( ClampRadius( 512.0f ), 512.0f ) && Near( ClampRadius( 4096.0f ), 4096.0f ) && Near( ClampRadius( 99999.0f ), 4096.0f )
		&& Near( ClampRadius( std::numeric_limits<float>::quiet_NaN()), 512.0f ), "TestMissionParse: ClampRadius 128..4096, NaN -> 512" );
	Check( Near( ClampHuntAfter( -5.0f ), 0.0f ) && Near( ClampHuntAfter( 20.0f ), 20.0f ) && Near( ClampHuntAfter( 9999.0f ), 600.0f ) && Near( ClampHuntAfter( std::numeric_limits<float>::quiet_NaN()), 20.0f ), "TestMissionParse: ClampHuntAfter 0..600, NaN -> 20" );
}

void TestIdleGoal( void )
{
	using namespace tf_npc_mission;
	auto goal = [&]( MissionMask mask, float since, bool avail, bool inArea ) { Inputs in = { mask, since, 20.0f, avail, inArea }; return ChooseIdleGoal( in ); };
	Check( goal( 0, 999, true, true ) == IdleGoal::Guard, "TestIdleGoal: no bit -> Guard, whatever else is true" );
	Check( goal( kPatrol, 999, true, true ) == IdleGoal::Patrol, "TestIdleGoal: Patrol -> Patrol" );
	Check( goal( kHunt, 0, true, false ) == IdleGoal::Hunt, "TestIdleGoal: Hunt hunts at once" );
	Check( goal( kHunt, 0, false, false ) == IdleGoal::Patrol, "TestIdleGoal: Hunt with nothing to hunt patrols" );
	Check( goal( kHunt | kPatrol, 19.9f, true, true ) == IdleGoal::Patrol, "TestIdleGoal: Patrol|Hunt just below hunt_after patrols" );
	Check( goal( kHunt | kPatrol, 20.0f, true, true ) == IdleGoal::Hunt, "TestIdleGoal: Patrol|Hunt at hunt_after hunts" );
	Check( goal( kHunt | kPatrol, 60.0f, true, true ) == IdleGoal::Hunt, "TestIdleGoal: Patrol|Hunt well after hunt_after hunts" );
	Check( goal( kHunt | kPatrol, 60.0f, false, false ) == IdleGoal::Patrol, "TestIdleGoal: Patrol|Hunt with nothing to hunt patrols" );
	{
		Inputs in = { kHunt | kPatrol, 0.0f, 0.0f, true, true };
		Check( ChooseIdleGoal( in ) == IdleGoal::Hunt, "TestIdleGoal: hunt_after 0 hunts at once" );
	}
	Check( goal( kDefend, 999, true, true ) == IdleGoal::Wander, "TestIdleGoal: Defend -> Wander" );
	Check( goal( kDefend | kPatrol, 0, true, true ) == IdleGoal::PatrolInArea, "TestIdleGoal: Defend|Patrol -> Patrol inside the area" );
	Check( goal( kDefend | kHunt, 0, true, true ) == IdleGoal::Hunt, "TestIdleGoal: Defend|Hunt hunts an enemy inside the area" );
	Check( goal( kDefend | kHunt, 0, true, false ) == IdleGoal::Wander, "TestIdleGoal: Defend|Hunt ignores an enemy outside the area" );
	Check( goal( kDefend | kHunt, 0, false, false ) == IdleGoal::Wander, "TestIdleGoal: Defend|Hunt with nobody wanders" );
	Check( goal( kDefend | kHunt | kPatrol, 5.0f, true, true ) == IdleGoal::PatrolInArea, "TestIdleGoal: all three patrol inside the area before hunt_after" );
	Check( goal( kDefend | kHunt | kPatrol, 25.0f, true, true ) == IdleGoal::Hunt, "TestIdleGoal: all three hunt inside the area after hunt_after" );
	Check( goal( kDefend | kHunt | kPatrol, 25.0f, true, false ) == IdleGoal::PatrolInArea, "TestIdleGoal: all three ignore an enemy outside the area" );
	Check( goal( kHunt | 0x100, 0, true, false ) == IdleGoal::Hunt && goal( 0x100, 0, true, true ) == IdleGoal::Guard, "TestIdleGoal: unknown bits are ignored by the rules" );
	Check( !strcmp( IdleGoalName( IdleGoal::Guard ), "guard" ) && !strcmp( IdleGoalName( IdleGoal::Wander ), "wander" ) && !strcmp( IdleGoalName( IdleGoal::Patrol ), "patrol" )
		&& !strcmp( IdleGoalName( IdleGoal::PatrolInArea ), "patrol_area" ) && !strcmp( IdleGoalName( IdleGoal::Hunt ), "hunt" ) && !strcmp( IdleGoalName( (IdleGoal)77 ), "?" ), "TestIdleGoal: IdleGoalName of every value and an out-of-range one" );
}

// a line of ten nodes 100 u apart on x (0..900), linked both ways (nodes 0..9); two more nodes 5000 u away form a second component (10, 11);
// node 12 hangs 500 u above the anchor with no link (a component of one)
tf_nav::Graph MissionGraph( void )
{
	tf_nav::Graph g;
	auto add = [&]( float x, float y, float z )
	{
		tf_nav::Node n = {};
		n.origin = tf_nav::MakeVec3( x, y, z );
		n.floor = n.origin;
		return g.AddNode( n );
	};
	auto link = [&]( int a, int b )
	{
		tf_nav::Link l = {};
		l.to = (int16_t)b;
		g.AddLink( a, l );
		l.to = (int16_t)a;
		g.AddLink( b, l );
	};
	for( int i = 0; i < 10; i++ )
		add( 100.0f * i, 0.0f, 0.0f );
	for( int i = 0; i < 9; i++ )
		link( i, i + 1 );
	const int a = add( 5000.0f, 0.0f, 0.0f ), b = add( 5100.0f, 0.0f, 0.0f );
	link( a, b );
	add( 0.0f, 0.0f, 500.0f );
	return g;
}

void TestArea( void )
{
	using namespace tf_npc_mission;
	const tf_nav::Vec3 anchor = tf_nav::MakeVec3( 0, 0, 0 );
	Check( InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 300, 0, 0 )) && !InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 300.5f, 0, 0 )), "TestArea: InsideArea at the radius edge" );
	Check( InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 0, 0, 128 )) && !InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 0, 0, 129 )) && InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 0, 0, -128 )) && !InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 0, 0, -129 )), "TestArea: InsideArea height 128 above and below" );
	Check( InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 200, 200, 0 )) && !InsideArea( anchor, 300.0f, tf_nav::MakeVec3( 220, 220, 0 )), "TestArea: InsideArea is a 2D distance (a diagonal)" );
	Check( Near( LeashRadius( kDefend, 512.0f ), 640.0f ) && Near( LeashRadius( kDefend | kHunt, 512.0f ), 640.0f ) && LeashRadius( kHunt, 512.0f ) > 1.0e8f && LeashRadius( 0, 512.0f ) > 1.0e8f, "TestArea: LeashRadius radius + 128 with Defend, very large without" );

	const tf_nav::Graph g = MissionGraph();
	const tf_nav::AbilityMask am = tf_nav::kAbilityFootOnly;
	Check( ClampGoal( g, anchor, 300.0f, 2, am ) == 2, "TestArea: ClampGoal leaves a goal inside the area unchanged" );
	Check( ClampGoal( g, anchor, 300.0f, 7, am ) == 3, "TestArea: ClampGoal moves a goal outside to the nearest area node" );
	Check( ClampGoal( g, anchor, 300.0f, -1, am ) == 0, "TestArea: ClampGoal with no desired node takes the node nearest to the anchor" );
	Check( ClampGoal( g, anchor, 300.0f, 999, am ) == 0, "TestArea: ClampGoal with an invalid desired node takes the node nearest to the anchor" );
	Check( ClampGoal( g, anchor, 300.0f, 12, am ) == 0, "TestArea: ClampGoal moves a goal above the area (height) down into it" );
	Check( ClampGoal( g, tf_nav::MakeVec3( 0, 5000, 0 ), 100.0f, 2, am ) == -1, "TestArea: ClampGoal on an area with no node -> -1" );
	Check( ClampGoal( g, anchor, 300.0f, 2, 0 ) == -1, "TestArea: ClampGoal with an ability mask that allows nothing -> -1" );

	bool wanderOk = true, differ = false;
	int first = -2;
	for( int k = 0; k < 20; k++ )
	{
		const int n = PickWanderNode( g, 0, am, tf_nav::MakeVec3( 450, 0, 0 ), 1000.0f, 150.0f, 350.0f, (float)k / 20.0f );
		const float d = n >= 0 ? tf_nav::Dist3( g.At( n ).floor, g.At( 0 ).floor ) : -1.0f;
		wanderOk = wanderOk && n >= 0 && d >= 150.0f && d <= 350.0f;
		if( first == -2 ) first = n; else if( n != first ) differ = true;
	}
	Check( wanderOk && differ, "TestArea: PickWanderNode stays in minDist..maxDist and the roll picks different nodes" );
	{
		bool inside = true;
		for( int k = 0; k < 20; k++ )
		{
			const int n = PickWanderNode( g, 1, am, anchor, 300.0f, 64.0f, 256.0f, (float)k / 20.0f );
			inside = inside && n >= 0 && InsideArea( anchor, 300.0f, g.At( n ).floor ) && n != 1;
		}
		Check( inside, "TestArea: PickWanderNode result lies inside the area" );
	}
	Check( PickWanderNode( g, 0, am, anchor, 300.0f, 700.0f, 900.0f, 0.5f ) >= 0, "TestArea: PickWanderNode falls back to any other area node when none is in range" );
	Check( PickWanderNode( g, 0, am, anchor, 50.0f, 64.0f, 256.0f, 0.5f ) == -1, "TestArea: PickWanderNode with only the start node in the area -> -1" );
	Check( PickWanderNode( g, -1, am, anchor, 300.0f, 64.0f, 256.0f, 0.5f ) == -1 && PickWanderNode( g, 0, 0, anchor, 300.0f, 64.0f, 256.0f, 0.5f ) == -1, "TestArea: PickWanderNode from an invalid or not allowed node -> -1" );
	Check( PickWanderNode( g, 10, am, tf_nav::MakeVec3( 5050, 0, 0 ), 300.0f, 64.0f, 256.0f, 0.5f ) == 11 && PickWanderNode( g, 10, am, anchor, 300.0f, 64.0f, 256.0f, 0.5f ) == -1, "TestArea: PickWanderNode never crosses into another component" );
	Check( PickWanderNode( g, 0, am, anchor, 300.0f, 64.0f, 256.0f, -1.0f ) >= 0 && PickWanderNode( g, 0, am, anchor, 300.0f, 64.0f, 256.0f, 5.0f ) >= 0, "TestArea: PickWanderNode clamps a roll outside [0,1)" );

	bool blurOk = true;
	for( int k = 0; k < 20; k++ )
	{
		const int n = BlurNode( g, 5, am, 384.0f, (float)k / 20.0f );
		blurOk = blurOk && n >= 0 && n <= 9 && tf_nav::Dist3( g.At( n ).floor, g.At( 5 ).floor ) <= 384.0f;
	}
	Check( blurOk, "TestArea: BlurNode stays within 384 u and in the same component" );
	Check( BlurNode( g, 5, am, 0.0f, 0.5f ) == 5, "TestArea: BlurNode with radius 0 returns the node itself" );
	Check( BlurNode( g, 12, am, 384.0f, 0.5f ) == 12 && BlurNode( g, 10, am, 384.0f, 0.99f ) == 11 && BlurNode( g, 10, am, 384.0f, 0.0f ) == 10, "TestArea: BlurNode of a small component and the roll ends (0, 0.99)" );
	Check( BlurNode( g, -1, am, 384.0f, 0.5f ) == -1 && BlurNode( g, 99, am, 384.0f, 0.5f ) == -1 && BlurNode( g, 5, 0, 384.0f, 0.5f ) == -1, "TestArea: BlurNode of an invalid node -> -1" );
}

void TestHuntTarget( void )
{
	using namespace tf_npc_mission;
	HuntCandidate c[4] = { { 5, 900.0f, true, true }, { 3, 400.0f, true, false }, { 7, 400.0f, true, true }, { 2, 10.0f, false, true } };
	Check( ChooseHuntTarget( c, 4, false ) == 1, "TestHuntTarget: lowest cost wins, an unreachable one is skipped, a tie takes the lower entity index" );
	Check( ChooseHuntTarget( c, 4, true ) == 2, "TestHuntTarget: requireInArea skips the one outside" );
	c[2].reachable = false;
	Check( ChooseHuntTarget( c, 4, true ) == 0, "TestHuntTarget: requireInArea with the nearer ones unusable takes the remaining one" );
	c[0].inArea = false;
	Check( ChooseHuntTarget( c, 4, true ) == -1, "TestHuntTarget: nobody inside and reachable -> -1" );
	HuntCandidate none[2] = { { 1, 5.0f, false, true }, { 2, 6.0f, false, true } };
	Check( ChooseHuntTarget( none, 2, false ) == -1, "TestHuntTarget: all unreachable -> -1" );
	Check( ChooseHuntTarget( none, 0, false ) == -1 && ChooseHuntTarget( nullptr, 3, false ) == -1 && ChooseHuntTarget( none, -1, false ) == -1, "TestHuntTarget: empty list, null list and negative count -> -1" );
	HuntCandidate one[1] = { { 9, 123.0f, true, true } };
	Check( ChooseHuntTarget( one, 1, true ) == 0 && ChooseHuntTarget( one, 1, false ) == 0, "TestHuntTarget: a single candidate" );
	HuntCandidate tie[2] = { { 8, 50.0f, true, true }, { 4, 50.0f, true, true } };
	Check( ChooseHuntTarget( tie, 2, false ) == 1, "TestHuntTarget: tie -> lower entity index regardless of the list order" );
	HuntCandidate bad[2] = { { 1, -3.0f, true, true }, { 2, std::numeric_limits<float>::quiet_NaN(), true, true } };
	Check( ChooseHuntTarget( bad, 2, false ) == -1, "TestHuntTarget: a negative or NaN cost is not a path" );
	HuntCandidate zero[2] = { { 6, 0.0f, true, true }, { 3, 1.0f, true, true } };
	Check( ChooseHuntTarget( zero, 2, false ) == 0, "TestHuntTarget: a zero cost (same node) is the lowest" );
}


// ---- P14g: breaking an obstacle ----
tf_npc_break::BreakableInfo Crate( float health = 60.0f )
{
	tf_npc_break::BreakableInfo b = {};
	b.isBreakable = true;
	b.takesDamage = true;
	b.health = health;
	b.material = 1;
	return b;
}

void TestBreakQualify( void )
{
	using namespace tf_npc_break;
	BreakableInfo b = Crate();
	Check( Qualifies( b, 300.0f ), "TestBreakQualify: a func_breakable crate of 60 health qualifies" );
	b = Crate(); b.isBreakable = false;
	Check( !Qualifies( b, 300.0f ), "TestBreakQualify: neither a breakable nor a pushable does not" );
	b.isPushableBreakable = true;
	Check( Qualifies( b, 300.0f ), "TestBreakQualify: a breakable func_pushable qualifies" );
	b = Crate(); b.triggerOnly = true;
	Check( !Qualifies( b, 300.0f ), "TestBreakQualify: a trigger-only breakable does not" );
	b = Crate(); b.takesDamage = false;
	Check( !Qualifies( b, 300.0f ), "TestBreakQualify: one that takes no damage does not" );
	Check( !Qualifies( Crate( 0.0f ), 300.0f ) && !Qualifies( Crate( -5.0f ), 300.0f ), "TestBreakQualify: health 0 or below does not" );
	Check( Qualifies( Crate( 300.0f ), 300.0f ) && !Qualifies( Crate( 301.0f ), 300.0f ) && !Qualifies( Crate( 5000.0f ), 300.0f ), "TestBreakQualify: the health limit is inclusive" );
	Check( Qualifies( Crate( 5000.0f ), 10000.0f ), "TestBreakQualify: a higher limit lets a strong one in" );
	b = Crate(); b.material = kMaterialUnbreakableGlass;
	Check( !Qualifies( b, 300.0f ), "TestBreakQualify: unbreakable glass does not" );
	int ok = 0;
	for( int m = 0; m <= 9; m++ )
	{
		b = Crate(); b.material = m;
		if( m != kMaterialUnbreakableGlass && Qualifies( b, 300.0f )) ok++;
	}
	Check( ok == 9, "TestBreakQualify: every other material qualifies" );
	Check( !Qualifies( Crate( std::numeric_limits<float>::quiet_NaN()), 300.0f ), "TestBreakQualify: NaN health does not" );

	const tf_nav::Vec3 mn = tf_nav::MakeVec3( -16, -16, 0 ), mx = tf_nav::MakeVec3( 16, 16, 32 );
	const float mag = 60.0f;		// blast radius 150
	Check( ExplosiveSafe( tf_nav::MakeVec3( 0, 0, 0 ), mn, mx, 0.0f, nullptr, 0 ), "TestBreakQualify: magnitude 0 is never unsafe" );
	Check( !ExplosiveSafe( tf_nav::MakeVec3( 100, 0, 0 ), mn, mx, mag, nullptr, 0 ), "TestBreakQualify: an NPC 84 u from the box edge is inside the blast" );
	Check( ExplosiveSafe( tf_nav::MakeVec3( 300, 0, 0 ), mn, mx, mag, nullptr, 0 ), "TestBreakQualify: an NPC 284 u away is safe" );
	Check( ExplosiveSafe( tf_nav::MakeVec3( 166, 0, 0 ), mn, mx, mag, nullptr, 0 ), "TestBreakQualify: exactly at the radius (box edge + 150) is safe" );
	Check( !ExplosiveSafe( tf_nav::MakeVec3( 165, 0, 0 ), mn, mx, mag, nullptr, 0 ), "TestBreakQualify: just inside the radius is unsafe" );
	const tf_nav::Vec3 inside[1] = { tf_nav::MakeVec3( 50, 0, 0 ) }, outside[1] = { tf_nav::MakeVec3( 400, 0, 0 ) };
	Check( !ExplosiveSafe( tf_nav::MakeVec3( 300, 0, 0 ), mn, mx, mag, inside, 1 ), "TestBreakQualify: an ally inside the blast makes it unsafe" );
	Check( ExplosiveSafe( tf_nav::MakeVec3( 300, 0, 0 ), mn, mx, mag, outside, 1 ), "TestBreakQualify: an ally outside does not" );
	Check( ExplosiveSafe( tf_nav::MakeVec3( 300, 0, 0 ), mn, mx, mag, inside, 0 ) && ExplosiveSafe( tf_nav::MakeVec3( 300, 0, 0 ), mn, mx, mag, nullptr, 3 ), "TestBreakQualify: ally count 0 or a null list is ignored" );
	const tf_nav::Vec3 bigMx = tf_nav::MakeVec3( 400, 16, 32 );
	Check( !ExplosiveSafe( tf_nav::MakeVec3( 500, 0, 0 ), mn, bigMx, mag, nullptr, 0 ) && ExplosiveSafe( tf_nav::MakeVec3( 600, 0, 0 ), mn, bigMx, mag, nullptr, 0 ), "TestBreakQualify: the distance is to the nearest point of a large box, not to its centre" );
	Check( Near( tf_npc_break::ClampChance( 30.0f ), 30.0f ) && Near( tf_npc_break::ClampChance( -4.0f ), 0.0f ) && Near( tf_npc_break::ClampChance( 400.0f ), 100.0f ) && Near( tf_npc_break::ClampChance( std::numeric_limits<float>::quiet_NaN()), kDefaultChance ), "TestBreakQualify: ClampChance" );
	Check( Near( ClampMaxHealth( 0.0f ), 1.0f ) && Near( ClampMaxHealth( 1e9f ), 100000.0f ) && Near( ClampMaxHealth( 300.0f ), 300.0f ) && Near( ClampMaxHealth( std::numeric_limits<float>::quiet_NaN()), kDefaultMaxHealth ), "TestBreakQualify: ClampMaxHealth" );
	Check( Near( ClampGiveUp( 1.0f ), 5.0f ) && Near( ClampGiveUp( 999.0f ), 120.0f ) && Near( ClampGiveUp( 15.0f ), 15.0f ) && Near( ClampGiveUp( std::numeric_limits<float>::quiet_NaN()), kDefaultGiveUp ), "TestBreakQualify: ClampGiveUp" );
}

void TestBreakDecide( void )
{
	using namespace tf_npc_break;
	const SearchOutcome none = { false, 0.0f, false }, plain = { true, 300.0f, false }, shortcut = { true, 100.0f, true }, longer = { true, 400.0f, true }, noBreakable = { true, 100.0f, false };
	const GoalKind kinds[] = { GoalKind::Hunt, GoalKind::Chase, GoalKind::Search, GoalKind::Investigate, GoalKind::Return, GoalKind::Patrol, GoalKind::Wander };
	bool onlyWay = true, noWay = true, needAny = true;
	for( GoalKind k : kinds )
	{
		const bool walks = k == GoalKind::Patrol || k == GoalKind::Wander;
		onlyWay = onlyWay && Decide( none, shortcut, k, 99.0f, 0.0f ) == ( walks ? Choice::NoPath : Choice::Break );
		noWay = noWay && Decide( none, none, k, 0.0f, 100.0f ) == Choice::NoPath;
		needAny = needAny && Decide( plain, shortcut, k, 10.0f, 30.0f ) == Choice::Break && Decide( plain, shortcut, k, 90.0f, 30.0f ) == Choice::Detour;
	}
	Check( onlyWay, "TestBreakDecide: no clear route -> Break for every goal but patrol and wander (NoPath)" );
	Check( noWay, "TestBreakDecide: no route at all -> NoPath for every goal kind" );
	Check( needAny, "TestBreakDecide: a cheaper route through a breakable rolls for every goal kind (below the chance Break, above Detour)" );
	Check( Decide( plain, shortcut, GoalKind::Hunt, 29.99f, 30.0f ) == Choice::Break && Decide( plain, shortcut, GoalKind::Hunt, 30.0f, 30.0f ) == Choice::Detour, "TestBreakDecide: roll equal to the chance is a Detour (Break when roll < chance)" );
	Check( Decide( plain, shortcut, GoalKind::Hunt, 0.0f, 0.0f ) == Choice::Detour && Decide( plain, shortcut, GoalKind::Hunt, 99.99f, 100.0f ) == Choice::Break, "TestBreakDecide: chance 0 never breaks and chance 100 always does" );
	Check( Decide( plain, shortcut, GoalKind::Hunt, 5.0f, 400.0f ) == Choice::Break && Decide( plain, shortcut, GoalKind::Hunt, 5.0f, -3.0f ) == Choice::Detour, "TestBreakDecide: the chance is clamped" );
	Check( Decide( plain, longer, GoalKind::Hunt, 0.0f, 100.0f ) == Choice::Detour, "TestBreakDecide: a route through the breakable that is not cheaper is a Detour, no roll" );
	Check( Decide( plain, noBreakable, GoalKind::Hunt, 0.0f, 100.0f ) == Choice::Detour, "TestBreakDecide: a break search that uses no breakable is a Detour" );
	Check( Decide( plain, none, GoalKind::Hunt, 0.0f, 100.0f ) == Choice::Detour, "TestBreakDecide: only the clear route exists -> Detour" );
	Check( NeedsRoll( plain, shortcut ) && !NeedsRoll( plain, longer ) && !NeedsRoll( none, shortcut ) && !NeedsRoll( plain, none ) && !NeedsRoll( plain, noBreakable ), "TestBreakDecide: NeedsRoll only when both exist and the breakable route is cheaper" );
}

void TestRollMemo( void )
{
	using namespace tf_npc_break;
	RollMemo m;
	bool broke = false;
	Check( !m.Lookup( 7, 3, 0.0f, broke ), "TestRollMemo: empty memo misses" );
	m.Store( 7, 3, 10.0f, true );
	Check( m.Lookup( 7, 3, 10.0f, broke ) && broke, "TestRollMemo: the same (breakable, goal) is reused" );
	Check( !m.Lookup( 8, 3, 10.0f, broke ) && !m.Lookup( 7, 4, 10.0f, broke ), "TestRollMemo: another breakable or goal misses" );
	Check( m.Lookup( 7, 3, 39.9f, broke ) && !m.Lookup( 7, 3, 40.0f, broke ), "TestRollMemo: kept 30 s, gone at 30 s" );
	Check( !m.Lookup( 7, 3, 5.0f, broke ), "TestRollMemo: time going backwards (a load) misses" );
	m.Store( 7, 3, 20.0f, false );
	Check( m.Lookup( 7, 3, 21.0f, broke ) && !broke, "TestRollMemo: storing the same key again overwrites it" );
	m.Clear();
	m.Store( 1, 1, 100.0f, true ); m.Store( 2, 1, 101.0f, true ); m.Store( 3, 1, 102.0f, false ); m.Store( 4, 1, 103.0f, true );
	m.Store( 5, 1, 104.0f, true );
	Check( !m.Lookup( 1, 1, 105.0f, broke ) && m.Lookup( 2, 1, 105.0f, broke ) && m.Lookup( 3, 1, 105.0f, broke ) && !broke && m.Lookup( 4, 1, 105.0f, broke ) && m.Lookup( 5, 1, 105.0f, broke ), "TestRollMemo: capacity 4, the fifth store replaces the oldest" );
	m.Clear();
	Check( !m.Lookup( 5, 1, 105.0f, broke ), "TestRollMemo: Clear empties it" );
}

void TestGiveUp( void )
{
	using namespace tf_npc_break;
	GiveUp g = { 100.0f, 0, 0, 60.0f };
	Check( !ShouldGiveUp( g, 100.0f, 15.0f, 60.0f ) && !ShouldGiveUp( g, 114.9f, 15.0f, 60.0f ), "TestGiveUp: before the time limit it goes on" );
	Check( ShouldGiveUp( g, 115.0f, 15.0f, 10.0f ), "TestGiveUp: at the time limit it gives up even with progress" );
	Check( !ShouldGiveUp( g, 103.0f, 1.0f, 60.0f ) && ShouldGiveUp( g, 105.0f, 1.0f, 60.0f ), "TestGiveUp: the limit is clamped to 5 s at the least" );
	g.magazines = 1;
	Check( !ShouldGiveUp( g, 101.0f, 15.0f, 60.0f ), "TestGiveUp: one magazine without damage is not enough" );
	g.magazines = 2;
	Check( ShouldGiveUp( g, 101.0f, 15.0f, 60.0f ) && ShouldGiveUp( g, 101.0f, 15.0f, 70.0f ), "TestGiveUp: two magazines without lowering the health give up (also when it regenerated)" );
	Check( !ShouldGiveUp( g, 101.0f, 15.0f, 59.0f ), "TestGiveUp: two magazines but the health is below the baseline: not yet" );
	GiveUp h = { 0.0f, 0, 0, 60.0f };
	NoteMagazine( h, 60.0f );
	Check( h.magazines == 1 && Near( h.healthAtStart, 60.0f ), "TestGiveUp: a magazine with no damage adds one" );
	NoteMagazine( h, 40.0f );
	Check( h.magazines == 0 && Near( h.healthAtStart, 40.0f ), "TestGiveUp: a magazine that lowered the health resets the count and the baseline" );
	NoteMagazine( h, 40.0f ); NoteMagazine( h, 41.0f );
	Check( h.magazines == 2 && ShouldGiveUp( h, 1.0f, 15.0f, 41.0f ), "TestGiveUp: two more magazines without damage give up" );
}

void TestAimPoints( void )
{
	using namespace tf_npc_break;
	tf_nav::Vec3 p[9];
	const tf_nav::Vec3 mn = tf_nav::MakeVec3( -16, -32, 0 ), mx = tf_nav::MakeVec3( 16, 32, 64 );
	Check( AimPoints( mn, mx, p ) == 9, "TestAimPoints: 9 points" );
	Check( Near( p[0].x, 0.0f ) && Near( p[0].y, 0.0f ) && Near( p[0].z, 32.0f ), "TestAimPoints: the centre comes first" );
	bool inside = true, quarter = true;
	for( int i = 1; i < 9; i++ )
	{
		inside = inside && p[i].x >= mn.x && p[i].x <= mx.x && p[i].y >= mn.y && p[i].y <= mx.y && p[i].z >= mn.z && p[i].z <= mx.z;
		quarter = quarter && Near( fabsf( p[i].x ), 4.0f ) && Near( fabsf( p[i].y ), 8.0f ) && Near( fabsf( p[i].z - 32.0f ), 8.0f );
	}
	Check( inside && quarter, "TestAimPoints: the other 8 are at a quarter of the half extents, inside the box" );
	int signs = 0;
	for( int i = 1; i < 9; i++ )
		signs |= 1 << (( p[i].x > 0 ? 1 : 0 ) | ( p[i].y > 0 ? 2 : 0 ) | ( p[i].z > 32.0f ? 4 : 0 ));
	Check( signs == 0xFF, "TestAimPoints: every sign combination appears once" );
	const tf_nav::Vec3 flat = tf_nav::MakeVec3( 5, 5, 5 );
	Check( AimPoints( flat, flat, p ) == 9 && Near( p[0].x, 5.0f ) && Near( p[8].z, 5.0f ), "TestAimPoints: a zero-size box gives its point nine times" );
}

void TestNpcCorpse( void )
{
	using namespace tf_npc;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( Near( ClampCorpseTime( nan ), 0.0f ) && Near( ClampCorpseTime( -1.0f ), 0.0f ) && Near( ClampCorpseTime( 0.0f ), 0.0f ), "TestNpcCorpse: ClampCorpseTime NaN, negative and 0 -> 0" );
	Check( Near( ClampCorpseTime( 15.0f ), 15.0f ) && Near( ClampCorpseTime( 3600.0f ), 3600.0f ) && Near( ClampCorpseTime( 5000.0f ), 3600.0f ), "TestNpcCorpse: ClampCorpseTime 15 and 3600 kept, 5000 -> 3600" );
	Check( Near( CorpseRemoveAt( 100.0f, 15.0f ), 115.0f ), "TestNpcCorpse: CorpseRemoveAt( 100, 15 ) = 115" );
	Check( Near( CorpseRemoveAt( 100.0f, 0.0f ), -1.0f ) && Near( CorpseRemoveAt( 100.0f, -3.0f ), -1.0f ) && Near( CorpseRemoveAt( 100.0f, nan ), -1.0f ), "TestNpcCorpse: 0, negative and NaN seconds keep the corpse (-1)" );
	Check( Near( CorpseRemoveAt( 100.0f, 9999.0f ), 3700.0f ), "TestNpcCorpse: CorpseRemoveAt( 100, 9999 ) = 3700 (clamped)" );
	Check( CorpseFailsafeDue( 10.0f, 5.0f, false ) && CorpseFailsafeDue( 5.0f, 5.0f, false ), "TestNpcCorpse: failsafe due when not armed and the time has come" );
	Check( !CorpseFailsafeDue( 10.0f, 5.0f, true ) && !CorpseFailsafeDue( 4.0f, 5.0f, false ) && !CorpseFailsafeDue( 10.0f, 0.0f, false ), "TestNpcCorpse: failsafe not due when armed, too early, or not set" );
	Check( Near( kDefaultCorpseTime, 15.0f ) && Near( kCorpseFailsafe, 5.0f ), "TestNpcCorpse: default 15 s, failsafe 5 s" );
}

void TestBreakCost( void )
{
	using namespace tf_npc_break;
	Check( Near( BreakCost( 60.0f, 400.0f, 250.0f ), 37.5f ), "TestBreakCost: 60 health at 400 dps and run speed 250 is 37.5" );
	Check( Near( BreakCost( 0.0f, 400.0f, 250.0f ), 0.0f ) && Near( BreakCost( -3.0f, 400.0f, 250.0f ), 0.0f ), "TestBreakCost: nothing to break costs nothing" );
	Check( Near( BreakCost( 60.0f, 0.0f, 250.0f ), kHugeCost ) && Near( BreakCost( 60.0f, -1.0f, 250.0f ), kHugeCost ) && Near( BreakCost( 60.0f, std::numeric_limits<float>::quiet_NaN(), 250.0f ), kHugeCost ), "TestBreakCost: no damage output is the huge cost" );
	Check( BreakCost( 1e9f, 1.0f, 250.0f ) <= kHugeCost, "TestBreakCost: a very large health stays finite" );
	Check( BreakCost( 120.0f, 400.0f, 250.0f ) > BreakCost( 60.0f, 400.0f, 250.0f ) && BreakCost( 60.0f, 800.0f, 250.0f ) < BreakCost( 60.0f, 400.0f, 250.0f ), "TestBreakCost: grows with health and shrinks with damage per second" );
	Check( Near( BreakCost( 60.0f, 400.0f, -5.0f ), 0.0f ), "TestBreakCost: a negative run speed counts as 0" );
}

void TestMissionTypeRow( void )
{
	const NpcType *t = FindType( "blackops" );
	Check( t && t->defaultMission == tf_npc_mission::kPatrol && ( t->defaultMission & ~tf_npc_mission::kKnown ) == 0, "TestMissionTypeRow: blackops defaults to Patrol (Q7), no unknown bits" );
}

// P14q: the Idle mission bit, its place in the combination table and the pure helpers of the behaviour
void TestIdleMission( void )
{
	using namespace tf_npc_mission;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( kIdle == 32 && ( kIdle & kKnown ) == 0 && kAllKnown == ( kKnown | kIdle ) && kKnown == 7, "TestIdleMission: kIdle is bit 5, outside kKnown (the P14f table), kAllKnown adds it" );
	MissionMask m = 0;
	Check( Parse( "idle", m ) && m == kIdle && Parse( "IDLE", m ) && m == kIdle && Parse( "32", m ) && m == kIdle, "TestIdleMission: Parse idle, IDLE and 32" );
	Check( Parse( "hunt|idle", m ) && m == 33 && Parse( "idle,defend", m ) && m == 36, "TestIdleMission: Parse idle next to other names" );
	char buf[64];
	Check( Format( kIdle, buf, sizeof( buf )) == 4 && !strcmp( buf, "idle" ), "TestIdleMission: Format idle" );
	Check( Format( kIdle | kDefend, buf, sizeof( buf )) > 0 && !strcmp( buf, "defend|idle" ), "TestIdleMission: Format defend|idle (idle last)" );
	Check( Format( kAllKnown, buf, sizeof( buf )) > 0 && !strcmp( buf, "hunt|patrol|defend|idle" ), "TestIdleMission: Format every known bit in a fixed order" );
	Check( Format( 7, buf, sizeof( buf )) > 0 && !strcmp( buf, "hunt|patrol|defend" ), "TestIdleMission: Format 7 is unchanged" );

	auto goal = [&]( MissionMask mask, float since, bool avail, bool inArea ) { Inputs in = { mask, since, 20.0f, avail, inArea }; return ChooseIdleGoal( in ); };
	Check( goal( kIdle, 999, true, true ) == IdleGoal::Idle && goal( kIdle, 0, false, false ) == IdleGoal::Idle, "TestIdleMission: Idle alone -> Idle, whatever else is true" );
	Check( goal( kIdle | kDefend, 999, true, true ) == IdleGoal::Idle, "TestIdleMission: Idle|Defend -> Idle (the spot is the Defend anchor)" );
	Check( goal( kIdle | kPatrol, 0, true, true ) == IdleGoal::Patrol, "TestIdleMission: Idle|Patrol -> Patrol (activities win)" );
	Check( goal( kIdle | kHunt, 0, true, false ) == IdleGoal::Hunt && goal( kIdle | kHunt, 0, false, false ) == IdleGoal::Patrol, "TestIdleMission: Idle|Hunt hunts with a target, else patrols" );
	Check( goal( kIdle | kHunt | kPatrol, 19.9f, true, true ) == IdleGoal::Patrol && goal( kIdle | kHunt | kPatrol, 20.0f, true, true ) == IdleGoal::Hunt, "TestIdleMission: Idle|Hunt|Patrol below and at hunt_after" );
	Check( goal( kIdle | kDefend | kHunt, 0, true, true ) == IdleGoal::Hunt && goal( kIdle | kDefend | kHunt, 0, true, false ) == IdleGoal::Wander, "TestIdleMission: Idle|Defend|Hunt in and out of the area" );
	Check( goal( kIdle | kDefend | kPatrol, 0, true, true ) == IdleGoal::PatrolInArea, "TestIdleMission: Idle|Defend|Patrol -> Patrol inside the area" );
	Check( goal( kIdle | 0x100, 0, true, true ) == IdleGoal::Idle && goal( 0, 999, true, true ) == IdleGoal::Guard, "TestIdleMission: an unknown bit next to Idle is ignored, mission 0 stays Guard" );
	Check( !strcmp( IdleGoalName( IdleGoal::Idle ), "idle" ) && kIdleGoalReturn > (int)IdleGoal::Idle, "TestIdleMission: IdleGoalName idle; the return sentinel is outside the IdleGoal values" );

	Check( Near( IdleLookDelay( 0.0f ), 3.0f ) && Near( IdleLookDelay( 1.0f ), 6.0f ) && Near( IdleLookDelay( 0.5f ), 4.5f ), "TestIdleMission: IdleLookDelay 3 .. 6 s" );
	Check( Near( IdleLookDelay( -1.0f ), 3.0f ) && Near( IdleLookDelay( 2.0f ), 6.0f ) && Near( IdleLookDelay( nan ), 3.0f ), "TestIdleMission: IdleLookDelay clamps the roll, NaN -> 3 s" );
	bool inRange = true, turnOk = true, sideOk = true;
	for( float cur = 0.0f; cur < 360.0f; cur += 45.0f )
		for( int a = 0; a <= 10; a++ )
			for( int b = 0; b <= 10; b++ )
			{
				const float side = (float)a / 10.0f, turn = (float)b / 10.0f;
				const float y = IdleLookYaw( cur, side, turn );
				if( !( y >= 0.0f && y < 360.0f )) inRange = false;
				float d = fabsf( y - cur );
				if( d > 180.0f ) d = 360.0f - d;
				if( d < 45.0f - 0.01f || d > 180.0f + 0.01f ) turnOk = false;
				float signedDiff = y - cur;
				while( signedDiff > 180.0f ) signedDiff -= 360.0f;
				while( signedDiff <= -180.0f ) signedDiff += 360.0f;
				if( d < 179.99f && ( side < 0.5f ) != ( signedDiff > 0.0f )) sideOk = false;	// 180 degrees has no side
			}
	Check( inRange, "TestIdleMission: IdleLookYaw is always in [0, 360)" );
	Check( turnOk, "TestIdleMission: IdleLookYaw turns 45 to 180 degrees (shortest arc)" );
	Check( sideOk, "TestIdleMission: IdleLookYaw turns left below 0.5, right from 0.5" );
	Check( Near( IdleLookYaw( 350.0f, 0.0f, 0.0f ), 35.0f ) && Near( IdleLookYaw( 10.0f, 0.9f, 0.0f ), 325.0f ) && Near( IdleLookYaw( 0.0f, 0.2f, 1.0f ), 180.0f ), "TestIdleMission: IdleLookYaw wraps (350 + 45, 10 - 45, 0 + 180)" );
	Check( Near( IdleLookYaw( 90.0f, nan, nan ), 135.0f ) && Near( IdleLookYaw( nan, 0.0f, 0.0f ), 45.0f ), "TestIdleMission: IdleLookYaw NaN rolls -> a 45 degree left turn, NaN yaw -> 0" );
	Check( IdleWantsReturn( 97.0f, false ) && !IdleWantsReturn( 96.0f, false ) && !IdleWantsReturn( 500.0f, true ) && !IdleWantsReturn( nan, false ), "TestIdleMission: IdleWantsReturn beyond 96 u unless it idles here, NaN -> false" );
	Check( SettingMask( "3", 3.0f ) == 3 && SettingMask( "3.5", 3.5f ) == 3 && SettingMask( "idle", 0.0f ) == kIdle && SettingMask( "hunt|idle", 0.0f ) == 33, "TestIdleMission: SettingMask a number, a fraction, names" );
	Check( SettingMask( "8", 8.0f ) == 0 && SettingMask( "-1", -1.0f ) == 0 && SettingMask( "", nan ) == 0 && SettingMask( nullptr, nan ) == 0 && SettingMask( "", 1e12f ) == kAllKnown, "TestIdleMission: SettingMask drops unknown bits, negatives and NaN; a huge number is clamped" );
}

// P14r: the player-model NPC type table
void TestNpcPlayerTypes( void )
{
	using namespace tf_npc_player;
	const PlayerNpcType *z = FindByCode( "zombie" );
	Check( z && z == FindByClassname( "npc_zombie" ) && z == FindByCode( "ZOMBIE" ) && z == FindByClassname( "NPC_Zombie" ), "TestNpcPlayerTypes: the zombie row by code and classname, any case" );
	Check( z && !strcmp( z->model, "models/npc/zombie/zombie.mdl" ) && !strcmp( z->classname, "npc_zombie" ), "TestNpcPlayerTypes: zombie model and classname" );
	const tf_nav::AbilityMask want = tf_nav::kAbilityWalk | tf_nav::kAbilityRun | tf_nav::kAbilityCrouchMove | tf_nav::kAbilityJump | tf_nav::kAbilitySwim | tf_nav::kAbilityDrop;
	Check( z && z->abilities == 0x5F && z->abilities == want && ( z->abilities & tf_nav::kAbilityLadder ) == 0, "TestNpcPlayerTypes: abilities 0x5F: walk run crouch jump swim drop, no ladder" );
	Check( z && z->maxHealth == 100.0f && z->defaultTeam == tf_team::kZombie && z->defaultTeam == 13 && z->defaultMission == tf_npc_mission::kHunt, "TestNpcPlayerTypes: health 100, team 13 (tf_team::kZombie), mission hunt" );
	Check( z && z->runSpeed == tf_speed::kBaseMaxSpeed && z->walkSpeed == tf_speed::kMinMaxSpeed && z->runSpeed == 147.5f && z->walkSpeed == 68.75f && z->faction == tf_npc_team::kFactionZombie && !z->holdsWeapon, "TestNpcPlayerTypes: run 147.5, walk 68.75 (the player speeds), zombie faction, no weapon" );
	Check( FindByCode( nullptr ) == nullptr && FindByCode( "" ) == nullptr && FindByCode( "nobody" ) == nullptr && FindByClassname( "npc_blackops" ) == nullptr && FindByClassname( nullptr ) == nullptr, "TestNpcPlayerTypes: unknown, empty and null -> nullptr" );
	const PlayerNpcType *dev = FindByCode( "devplayer" );
	Check( dev && dev->holdsWeapon && dev->faction == tf_npc_team::kFactionNone && Count() == 2, "TestNpcPlayerTypes: the test-build devplayer row holds weapons" );
	Check( &At( -5 ) == &At( 0 ) && &At( 99 ) == &At( Count() - 1 ) && &At( 0 ) == z, "TestNpcPlayerTypes: At clamps" );
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( fabsf( CrouchSpeed( 250.0f ) - 83.25f ) < 0.01f && SwimSpeed( 250.0f ) == 200.0f, "TestNpcPlayerTypes: CrouchSpeed 83.25, SwimSpeed 200" );
	Check( CrouchSpeed( nan ) == 0.0f && SwimSpeed( nan ) == 0.0f && CrouchSpeed( -1.0f ) == 0.0f && SwimSpeed( -5.0f ) == 0.0f, "TestNpcPlayerTypes: NaN and negative speeds -> 0" );
	Check( tf_npc::TypeCount() == 1, "TestNpcPlayerTypes: the Black Ops table still has one row" );
}

// P14r: the player animation names an NPC plays and the weapon extension rule
void TestNpcPlayerAnim( void )
{
	using namespace tf_npc_player;
	char out[64];
	Check( UpperSequence( UpperAction::Aim, false, "knife", out, sizeof( out )) && !strcmp( out, "ref_aim_knife" ), "TestNpcPlayerAnim: ref_aim_knife" );
	Check( UpperSequence( UpperAction::Aim, true, "knife", out, sizeof( out )) && !strcmp( out, "crouch_aim_knife" ), "TestNpcPlayerAnim: crouch_aim_knife" );
	Check( UpperSequence( UpperAction::Shoot, false, "knife", out, sizeof( out )) && !strcmp( out, "ref_shoot_knife" ) && UpperSequence( UpperAction::Shoot, true, "mp5", out, sizeof( out )) && !strcmp( out, "crouch_shoot_mp5" ), "TestNpcPlayerAnim: shoot sequences" );
	Check( UpperSequence( UpperAction::Reload, false, "ak47", out, sizeof( out )) && !strcmp( out, "ref_reload_ak47" ) && UpperSequence( UpperAction::Reload, true, "ak47", out, sizeof( out )) && !strcmp( out, "crouch_reload_ak47" ), "TestNpcPlayerAnim: reload sequences" );
	Check( !UpperSequence( UpperAction::Aim, false, nullptr, out, sizeof( out )) && out[0] == 0 && !UpperSequence( UpperAction::Aim, false, "", out, sizeof( out )) && out[0] == 0, "TestNpcPlayerAnim: null and empty ext -> false and an empty string" );
	Check( !UpperSequence( UpperAction::Aim, false, "knife", nullptr, 8 ) && !UpperSequence( UpperAction::Aim, false, "knife", out, 0 ), "TestNpcPlayerAnim: null out and a zero buffer -> false" );
	char small[8];
	Check( !UpperSequence( UpperAction::Aim, false, "knife", small, sizeof( small )) && small[0] == 0, "TestNpcPlayerAnim: a buffer that is too small -> false and an empty string" );
	Check( !strcmp( ExtensionFor( nullptr ), "knife" ), "TestNpcPlayerAnim: no weapon -> knife" );
	// every registry row against the literal list (keeps the table in step with the DefaultDeploy extensions of the weapons)
	struct Row { const char *code, *ext; };
	static const Row list[] = { { "meter", "ak47" }, { "hk-usp", "onehanded" }, { "colt-python", "onehanded" }, { "glock-18", "onehanded" }, { "m-3", "shotgun" }, { "xm-1014", "shotgun" }, { "serbu-shorty", "shotgun" }, { "mp-7", "mp5" }, { "mp5-navy", "mp5" }, { "tmp", "onehanded" }, { "deagle", "onehanded" }, { "five-seven", "onehanded" }, { "beretta-m9", "onehanded" }, { "p228", "onehanded" }, { "galil", "ak47" }, { "ump-45", "mp5" }, { "p-90", "carbine" },
		{ "famas-g2", "ak47" }, { "aug-a3", "carbine" }, { "ar-10", "ak47" }, { "awp", "ak47" }, { "dragunov", "ak47" }, { "ak-47", "ak47" }, { "mac-10", "onehanded" }, { "c4", "c4" }, { "sg-552", "ak47" }, { "m4a1", "ak47" }, { "scout", "ak47" }, { "m-61", "grenade" }, { "flashbang", "grenade" }, { "dev-grenade-1", "grenade" }, { "dev-grenade-2", "grenade" }, { "dev-grenade-3", "grenade" }, { "knife", "knife" }, { "dev-melee", "knife" }, { "ballistic-shield", "shielded" } };	// P15ac (flagged): the grenades hold "grenade"	// P15d: the C4 (Equipment) holds "c4"
	bool all = true;
	int seen = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		bool found = false;
		for( const Row &r : list )
			if( !strcmp( r.code, e.code ))
			{
				found = true;
				seen++;
				if( strcmp( ExtensionFor( &e ), r.ext )) { all = false; gEngfuncs.Con_Printf( "  ext mismatch %s: %s (want %s)\n", e.code, ExtensionFor( &e ), r.ext ); }
			}
		if( !found ) { all = false; gEngfuncs.Con_Printf( "  registry weapon %s has no literal extension row\n", e.code ); }
	}
	Check( all && seen == (int)( sizeof( list ) / sizeof( list[0] )), "TestNpcPlayerAnim: ExtensionFor of every registry row matches the literal list" );
}

// P14r: the bare-hand attacks
void TestNpcMelee( void )
{
	using namespace tf_npc_melee;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( kPrimary.damage == 15.0f && kPrimary.reach == 48.0f && kPrimary.interval == 0.4f && kSecondary.damage == 65.0f && kSecondary.reach == 32.0f && kSecondary.interval == 1.1f, "TestNpcMelee: the specs 15 / 48 / 0.4 and 65 / 32 / 1.1" );
	Check( SpecOf( Attack::Primary ).damage == 15.0f && SpecOf( Attack::Secondary ).reach == 32.0f && SpecOf( Attack::None ).damage == 0.0f && SpecOf( Attack::None ).reach == 0.0f && SpecOf( Attack::None ).interval == 0.0f, "TestNpcMelee: SpecOf, None -> zeros" );
	Check( Choose( 20.0f, true, true, 0.2f ) == Attack::Secondary, "TestNpcMelee: in 32 with both ready and a low roll -> secondary" );
	Check( Choose( 20.0f, true, true, 0.34f ) == Attack::Primary && Choose( 20.0f, true, true, 0.3333f ) == Attack::Secondary, "TestNpcMelee: roll 0.34 -> primary, just under a third -> secondary" );
	Check( Choose( 20.0f, true, false, 0.0f ) == Attack::Primary, "TestNpcMelee: secondary not ready -> primary" );
	Check( Choose( 40.0f, true, true, 0.0f ) == Attack::Primary, "TestNpcMelee: 40 u is beyond the secondary reach -> primary even with roll 0" );
	Check( Choose( 48.0f, true, true, 0.0f ) == Attack::Primary && Choose( 48.01f, true, true, 0.0f ) == Attack::None, "TestNpcMelee: 48 u -> primary, 48.01 -> none" );
	Check( Choose( 32.0f, true, true, 0.0f ) == Attack::Secondary && Choose( 32.01f, true, true, 0.0f ) == Attack::Primary, "TestNpcMelee: the secondary reach is 32" );
	Check( Choose( 20.0f, false, true, 0.9f ) == Attack::None, "TestNpcMelee: primary not ready and the roll fails -> none" );
	Check( Choose( 20.0f, false, true, 0.1f ) == Attack::Secondary, "TestNpcMelee: primary not ready, the roll wins -> secondary" );
	Check( Choose( 20.0f, false, false, 0.0f ) == Attack::None, "TestNpcMelee: neither ready -> none" );
	Check( Choose( nan, true, true, 0.0f ) == Attack::None && Choose( -1.0f, true, true, 0.0f ) == Attack::None, "TestNpcMelee: NaN or negative distance -> none" );
	Check( Choose( 30.0f, true, true, nan ) == Attack::Primary, "TestNpcMelee: NaN roll at 30 u -> primary" );
	Check( Ready( 5.0f, 5.0f ) && Ready( 5.1f, 5.0f ) && !Ready( 4.9f, 5.0f ) && !Ready( nan, 1.0f ) && !Ready( 1.0f, nan ), "TestNpcMelee: Ready at, after, before, NaN" );
	using tf_nav::MakeVec3;
	const tf_nav::Vec3 lo = MakeVec3( -16, -16, -36 ), hi = MakeVec3( 16, 16, 36 );
	Check( ReachDistance( MakeVec3( 0, 0, 0 ), lo, hi ) == 0.0f && ReachDistance( MakeVec3( 16, 16, 36 ), lo, hi ) == 0.0f, "TestNpcMelee: ReachDistance inside or on the box is 0" );
	Check( Near( ReachDistance( MakeVec3( 46, 0, 0 ), lo, hi ), 30.0f ) && Near( ReachDistance( MakeVec3( -46, 0, 0 ), lo, hi ), 30.0f ), "TestNpcMelee: ReachDistance along x" );
	Check( Near( ReachDistance( MakeVec3( 0, 46, 0 ), lo, hi ), 30.0f ) && Near( ReachDistance( MakeVec3( 0, 0, 66 ), lo, hi ), 30.0f ) && Near( ReachDistance( MakeVec3( 0, 0, -66 ), lo, hi ), 30.0f ), "TestNpcMelee: ReachDistance along y and z" );
	Check( Near( ReachDistance( MakeVec3( 19, 20, 40 ), lo, hi ), sqrtf( 9.0f + 16.0f + 16.0f )), "TestNpcMelee: ReachDistance to a corner is the 3D distance" );
	Check( Near( ReachDistance( MakeVec3( 3, 0, 0 ), MakeVec3( 1, 1, 1 ), MakeVec3( 1, 1, 1 )), sqrtf( 4.0f + 1.0f + 1.0f )) && ReachDistance( MakeVec3( 0, 0, 0 ), hi, lo ) == 0.0f, "TestNpcMelee: a degenerate box is a point; swapped corners still work" );
	Check( !strcmp( AttackName( Attack::None ), "none" ) && !strcmp( AttackName( Attack::Primary ), "primary" ) && !strcmp( AttackName( Attack::Secondary ), "secondary" ), "TestNpcMelee: AttackName" );
	// the rates: 10 s in 10 ms steps, each attack by its own timer (nextAt += interval)
	int primaries = 0, secondaries = 0;
	float nextP = 0.0f, nextS = 0.0f;
	for( int i = 0; i < 1000; i++ )
	{
		const float now = (float)i * 0.01f + 0.0001f;
		if( Ready( now, nextP ) ) { primaries++; nextP += kPrimary.interval; }
		if( Ready( now, nextS ) ) { secondaries++; nextS += kSecondary.interval; }
	}
	Check( primaries >= 24 && primaries <= 25 && secondaries >= 9 && secondaries <= 10, "TestNpcMelee: 10 s of timers give 25 primaries and 9 or 10 secondaries" );
	// the secondary share over a spread of rolls, both ready and in reach: a third
	int sec = 0;
	for( int i = 0; i < 3000; i++ )
		if( Choose( 20.0f, true, true, ((float)i + 0.5f ) / 3000.0f ) == Attack::Secondary ) sec++;
	Check( sec >= 999 && sec <= 1001, "TestNpcMelee: one roll in three picks the secondary" );
}

// P14r fix: a player-model NPC ducks into a nook only a crouched player fits in, and stands again once there is room (only a duck of its own)
void TestAutoDuckStep( void )
{
	using namespace tf_npc_player;
	Check( AutoDuckStep( false, false, false, true ) == DuckStep::Duck, "TestAutoDuckStep: standing, blocked, the crouched hull fits: duck" );
	Check( AutoDuckStep( false, false, true, true ) == DuckStep::Keep && AutoDuckStep( false, false, false, false ) == DuckStep::Keep, "TestAutoDuckStep: standing, clear or a wall for both hulls: keep" );
	Check( AutoDuckStep( true, true, true, true ) == DuckStep::Stand && AutoDuckStep( true, true, false, true ) == DuckStep::Keep, "TestAutoDuckStep: its own duck stands only when the standing hull is clear" );
	Check( AutoDuckStep( true, false, true, true ) == DuckStep::Keep, "TestAutoDuckStep: a crouch-link duck is never undone here" );
}

// P14d / P14r fix: the team numbers (tf_team.h) are shared by players and NPCs; the Black Ops (12) and the zombies (13) spare their own and fight each other
void TestTeamNumbers( void )
{
	using namespace tf_npc_team;
	Check( tf_team::kNone == -1 && kNoTeam == tf_team::kNone && tf_team::kBlackOps == 12 && tf_team::kZombie == 13, "TestTeamNumbers: none -1, Black Ops 12, zombies 13" );
	const Party bo = { tf_team::kBlackOps, kFactionNone }, z = { tf_team::kZombie, kFactionZombie };
	Check( Relationship( bo, bo, true, true ) == Relation::Ally && Relationship( z, z, true, true ) == Relation::Ally, "TestTeamNumbers: a Black Ops spares a Black Ops, a zombie a zombie" );
	Check( Relationship( bo, z, true, true ) == Relation::Enemy && Relationship( z, bo, true, true ) == Relation::Enemy, "TestTeamNumbers: the Black Ops and the zombies fight each other" );
}

// P14r: zombies are allies of each other (a faction), the rest is the P14d rule
void TestNpcFaction( void )
{
	using namespace tf_npc_team;
	const Party zA = { -1, kFactionZombie }, zB = { 3, kFactionZombie }, zC = { 5, kFactionZombie }, bo = { -1, kFactionNone }, boT = { 3, kFactionNone }, boU = { 4, kFactionNone };
	Check( Relationship( zA, zA, true, true ) == Relation::Ally && Relationship( zA, zB, true, true ) == Relation::Ally && Relationship( zB, zC, true, true ) == Relation::Ally, "TestNpcFaction: a zombie is an ally of every zombie, whatever the teams" );
	const Party zP = { -1, kFactionZombie };
	Check( Relationship( zA, zP, false, true ) == Relation::Enemy, "TestNpcFaction: a living player is an enemy (even with a faction number)" );
	Check( Relationship( zA, bo, true, true ) == Relation::Enemy && Relationship( zB, boU, true, true ) == Relation::Enemy, "TestNpcFaction: a zombie attacks a non-zombie NPC of another team or none" );
	Check( Relationship( zB, boT, true, true ) == Relation::Ally, "TestNpcFaction: a zombie spares a non-zombie NPC of its own team >= 0" );
	Check( Relationship( bo, zA, true, true ) == Relation::Enemy && Relationship( boU, zB, true, true ) == Relation::Enemy && Relationship( boT, zB, true, true ) == Relation::Ally, "TestNpcFaction: the Black Ops shoot a zombie of another team or none, spare one of their team" );
	Check( Relationship( zA, zA, true, false ) == Relation::Ignore && Relationship( zA, bo, true, false ) == Relation::Ignore && Relationship( zA, bo, false, false ) == Relation::Ignore, "TestNpcFaction: a dead target is ignored" );
	Check( Relationship( bo, bo, true, true ) == Relation::Enemy && Relationship( boT, boT, true, true ) == Relation::Ally && Relationship( boT, boU, true, true ) == Relation::Enemy, "TestNpcFaction: faction 0 is no faction (the P14d rule)" );
	bool same = true;
	for( int s = -1; s <= 2; s++ )
		for( int o = -1; o <= 2; o++ )
			for( int npc = 0; npc <= 1; npc++ )
				for( int alive = 0; alive <= 1; alive++ )
				{
					const Party a = { s, kFactionNone }, b = { o, kFactionNone };
					if( Relationship( a, b, npc != 0, alive != 0 ) != Relationship( s, o, npc != 0, alive != 0 )) same = false;
				}
	Check( same, "TestNpcFaction: the 4-argument overload equals the Party one with faction 0" );
}

// P14r: the zombie says "patrol" for the Defend mission
void TestMissionNames( void )
{
	using namespace tf_npc_mission;
	MissionMask m = 0;
	bool unknown = false;
	const NameTable &z = ZombieNames();
	Check( Parse( "idle", m, z ) && m == kIdle && Parse( "hunt", m, z ) && m == kHunt && Parse( "patrol", m, z ) && m == kDefend, "TestMissionNames: zombie idle, hunt, patrol (= Defend)" );
	Check( Parse( "hunt|patrol", m, z ) && m == ( kHunt | kDefend ) && Parse( "PATROL", m, z ) && m == kDefend, "TestMissionNames: zombie hunt|patrol, any case" );
	Check( Parse( "4", m, z ) && m == kDefend, "TestMissionNames: a number is a number" );
	unknown = false;
	Check( Parse( "hunt|defend", m, z, &unknown ) && m == kHunt && unknown, "TestMissionNames: the word defend is not a zombie name (reported, skipped)" );
	Check( !Parse( "defend", m, z ), "TestMissionNames: defend alone parses to nothing for the zombie" );
	char buf[64];
	Check( Format( kDefend, z, buf, sizeof( buf )) == 6 && !strcmp( buf, "patrol" ), "TestMissionNames: Format Defend -> patrol" );
	Check( Format( kPatrol, z, buf, sizeof( buf )) > 0 && !strcmp( buf, "2" ), "TestMissionNames: Format of the bit the table has no name for -> its number" );
	Check( Format( kHunt | kDefend, z, buf, sizeof( buf )) > 0 && !strcmp( buf, "hunt|patrol" ) && Format( kIdle, z, buf, sizeof( buf )) > 0 && !strcmp( buf, "idle" ), "TestMissionNames: Format hunt|patrol, idle" );
	Check( Format( 0, z, buf, sizeof( buf )) > 0 && !strcmp( buf, "none" ), "TestMissionNames: Format 0 -> none" );
	Check( Format( kAllKnown, DefaultNames(), buf, sizeof( buf )) > 0 && !strcmp( buf, "hunt|patrol|defend|idle" ) && Format( 7, buf, sizeof( buf )) > 0 && !strcmp( buf, "hunt|patrol|defend" ), "TestMissionNames: the default table gives exactly the P14f / P14q strings" );
	Check( Parse( "patrol", m ) && m == kPatrol && Parse( "defend", m, DefaultNames()) && m == kDefend, "TestMissionNames: the default table: patrol is Patrol, defend is Defend" );
}

void NpcSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNpcTypes();
	TestNpcSpeeds();
	TestPoseFor();
	TestLoadout();
	TestNpcWeaponSpecs();
	TestCombatStyles();
	TestNpcTeam();
	TestNpcAim();
	TestNpcReserve();
	TestNpcAccuracy();
	TestNpcTypeRow();
	TestNpcLocomotionRate();
	TestNpcGroundDraw();
	TestNpcTypeAnimColumns();
	TestNpcDeltaGait();
	TestNpcCorpseGrounded();
	TestNpcAimPitch();
	TestNpcGaitNoRoot();
	TestNpcGoto();
	TestMissionParse();
	TestIdleGoal();
	TestArea();
	TestHuntTarget();
	TestMissionTypeRow();
	TestIdleMission();
	TestNpcPlayerTypes();
	TestNpcPlayerAnim();
	TestNpcMelee();
	TestNpcFaction();
	TestAutoDuckStep();
	TestTeamNumbers();
	TestMissionNames();
	TestBreakQualify();
	TestBreakDecide();
	TestRollMemo();
	TestGiveUp();
	TestAimPoints();
	TestBreakCost();
	TestNpcCorpse();
	gEngfuncs.Con_Printf( "tf_npc_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Npc_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_npc_selftest", NpcSelfTest_f );
}

#endif // TF_DEV_TESTS
