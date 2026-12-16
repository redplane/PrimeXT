/*
tf_armour_selftest.cpp - tf_armour_selftest console command (Tactical Force P15bv.3)
Compiled only when TF_DEV_TESTS is defined. Exercises the pure Counter-Strike armour model (game_shared/tf_armour); the same code runs in
single-player and multiplayer, for humans, bots and the VIP (the live hits are the server stages of tf_test_armour_hit).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_armour.h"
#include "weapons/tf_weapon_registry.h"
#include <math.h>

namespace
{
using tf_loadout_choice::ArmorKind;
using namespace tf_armour;
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b ) { return fabsf( a - b ) < 0.001f; }

void TestArmourProtects( void )
{
	bool body = true, head = true, legs = true;
	const ArmorKind kinds[3] = { ArmorKind::None, ArmorKind::Kevlar, ArmorKind::KevlarHelmet };
	for( ArmorKind k : kinds )
	{
		for( int g : { 0, 2, 3, 4, 5 } )
			body = body && Protects( g, k );
		legs = legs && !Protects( 6, k ) && !Protects( 7, k ) && !Protects( 8, k );
	}
	head = !Protects( 1, ArmorKind::None ) && !Protects( 1, ArmorKind::Kevlar ) && Protects( 1, ArmorKind::KevlarHelmet );
	Check( body, "P15bv.3 Protects: generic, chest, stomach and both arms are protected by every armour" );
	Check( head, "P15bv.3 Protects: the head only with the helmet" );
	Check( legs, "P15bv.3 Protects: the legs and the shield group never" );
	Check( Protects( 9, ArmorKind::Kevlar ) && Protects( -1, ArmorKind::Kevlar ) && Protects( 99, ArmorKind::None ), "P15bv.3 Protects: an out-of-range group counts as generic" );
}

void TestArmourAbsorb( void )
{
	Result r = Absorb( 40.0f, 100.0f, 2, ArmorKind::Kevlar, false, 1.0f );
	Check( Near( r.healthDamage, 20.0f ) && Near( r.armourLeft, 90.0f ) && r.kindLeft == ArmorKind::Kevlar, "P15bv.3 Absorb: armour 100, 40 on the chest -> health 20, armour 90" );
	r = Absorb( 120.0f, 100.0f, 1, ArmorKind::Kevlar, false, 1.0f );
	Check( Near( r.healthDamage, 120.0f ) && Near( r.armourLeft, 100.0f ) && r.kindLeft == ArmorKind::Kevlar, "P15bv.3 Absorb: a 120 head hit on Kevlar is not reduced, the armour is untouched" );
	r = Absorb( 120.0f, 100.0f, 1, ArmorKind::KevlarHelmet, false, 1.0f );
	Check( Near( r.healthDamage, 60.0f ) && Near( r.armourLeft, 70.0f ) && r.kindLeft == ArmorKind::KevlarHelmet, "P15bv.3 Absorb: the same head hit with the helmet -> health 60, armour 70" );
	r = Absorb( 40.0f, 0.0f, 2, ArmorKind::Kevlar, false, 1.0f );
	Check( Near( r.healthDamage, 40.0f ) && Near( r.armourLeft, 0.0f ), "P15bv.3 Absorb: no armour, no change" );
	r = Absorb( 40.0f, 100.0f, 0, ArmorKind::Kevlar, true, 1.0f );
	Check( Near( r.healthDamage, 40.0f ) && Near( r.armourLeft, 100.0f ), "P15bv.3 Absorb: fall and drowning are never reduced" );
	r = Absorb( 40.0f, 100.0f, 6, ArmorKind::KevlarHelmet, false, 1.0f );
	Check( Near( r.healthDamage, 40.0f ) && Near( r.armourLeft, 100.0f ), "P15bv.3 Absorb: the legs are not protected" );
	r = Absorb( 40.0f, 100.0f, 8, ArmorKind::KevlarHelmet, false, 1.0f );
	Check( Near( r.healthDamage, 40.0f ) && Near( r.armourLeft, 100.0f ), "P15bv.3 Absorb: the shield group is not protected" );
	r = Absorb( 100.0f, 5.0f, 2, ArmorKind::KevlarHelmet, false, 1.0f );
	Check( Near( r.healthDamage, 90.0f ) && Near( r.armourLeft, 0.0f ) && r.kindLeft == ArmorKind::None, "P15bv.3 Absorb: armour 5, 100 on the chest -> health 90, armour 0, the helmet is gone" );
	r = Absorb( 120.0f, r.armourLeft, 1, r.kindLeft, false, 1.0f );
	Check( Near( r.healthDamage, 120.0f ), "P15bv.3 Absorb: a head hit after the armour ran out is full" );
	r = Absorb( 40.0f, 100.0f, 2, ArmorKind::Kevlar, false, 1.55f );
	Check( Near( r.healthDamage, 40.0f * 0.775f ) && Near( r.armourLeft, 100.0f - ( 40.0f - 31.0f ) * 0.5f ), "P15bv.3 Absorb: penetration 1.55 -> the health share is 0.775" );
	r = Absorb( 40.0f, 100.0f, 2, ArmorKind::Kevlar, false, 0.5f );
	Check( Near( r.healthDamage, 10.0f ) && Near( r.armourLeft, 85.0f ), "P15bv.3 Absorb: penetration 0.5 -> the health share is 0.25" );
	r = Absorb( 40.0f, 100.0f, 2, ArmorKind::Kevlar, false, 50.0f );
	Check( Near( r.healthDamage, 40.0f ) && Near( r.armourLeft, 100.0f ), "P15bv.3 Absorb: a huge penetration never makes health take more than the damage" );
	r = Absorb( 40.0f, 100.0f, 2, ArmorKind::Kevlar, false, 0.0f );
	Check( Near( r.healthDamage, 20.0f ), "P15bv.3 Absorb: a penetration of 0 or less means the default 1.0" );
	r = Absorb( 0.0f, 100.0f, 2, ArmorKind::Kevlar, false, 1.0f );
	Check( Near( r.healthDamage, 0.0f ) && Near( r.armourLeft, 100.0f ), "P15bv.3 Absorb: damage 0 -> 0" );
	r = Absorb( -5.0f, 100.0f, 2, ArmorKind::Kevlar, false, 1.0f );
	Check( Near( r.healthDamage, 0.0f ) && Near( r.armourLeft, 100.0f ), "P15bv.3 Absorb: negative damage counts as 0" );
	r = Absorb( NAN, 100.0f, 2, ArmorKind::Kevlar, false, 1.0f );
	Check( Near( r.healthDamage, 0.0f ), "P15bv.3 Absorb: NaN damage counts as 0" );
	r = Absorb( 40.0f, -3.0f, 2, ArmorKind::Kevlar, false, 1.0f );
	Check( Near( r.healthDamage, 40.0f ) && Near( r.armourLeft, 0.0f ), "P15bv.3 Absorb: negative armour counts as none" );
	r = Absorb( 40.0f, 100.0f, 2, ArmorKind::None, false, 1.0f );
	Check( Near( r.healthDamage, 20.0f ), "P15bv.3 Absorb: kind None with armour protects the body like Kevlar" );
	r = Absorb( 120.0f, 100.0f, 1, ArmorKind::None, false, 1.0f );
	Check( Near( r.healthDamage, 120.0f ), "P15bv.3 Absorb: kind None does not protect the head" );
	bool ratios = Near( kRatio, 0.5f ) && Near( kBonus, 0.5f );
	Check( ratios, "P15bv.3 model: ARMOR_RATIO 0.5 and ARMOR_BONUS 0.5 (CS 1.6 / CS:S)" );
}

void TestArmourPenetration( void )
{
	bool all = Near( PenetrationFor( 0 ), 1.0f ) && Near( PenetrationFor( -1 ), 1.0f ) && Near( PenetrationFor( 9999 ), 1.0f );
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		all = all && Near( PenetrationFor( tf_weapon_registry::At( i ).weaponId ), 1.0f );
	Check( all, "P15bv.3 PenetrationFor: 1.0 for every registry weapon and any other id (Q-PEN, the hook stays)" );
}

void ArmourSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestArmourProtects();
	TestArmourAbsorb();
	TestArmourPenetration();
	gEngfuncs.Con_Printf( "tf_armour_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Armour_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_armour_selftest", ArmourSelfTest_f );
}

#endif // TF_DEV_TESTS
