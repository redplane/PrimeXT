/*
tf_damage_kind_selftest.cpp - tf_damage_kind_selftest console command (Tactical Force P15cd.2 / P15cd.3)
Compiled only when TF_DEV_TESTS is defined. Exercises the pure damage-kind module (game_shared/tf_damage_kind) and the pure knockback rule
(game_shared/tf_knockback); the same code runs in single-player and multiplayer, for humans and bots (the live hits are the server stages of tf_test_knockback).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "dmg_types.h"
#include "tf_damage_kind.h"
#include "tf_knockback.h"
#include "weapons/tf_speed.h"
#include <math.h>
#include <limits>

namespace
{
using tf_damage_kind::Kind;
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) < eps; }

tf_damage_kind::Masks M( void ) { return tf_damage_kind::Masks{ DMG_BULLET, DMG_SLASH, DMG_CLUB, DMG_BLAST, DMG_CONCUSSION }; }

void TestFromBits( void )
{
	const tf_damage_kind::Masks m = M();
	Check( tf_damage_kind::FromBits( DMG_BULLET, m ) == Kind::Bullet, "P15cd FromBits: DMG_BULLET -> bullet" );
	Check( tf_damage_kind::FromBits( DMG_SLASH, m ) == Kind::Melee && tf_damage_kind::FromBits( DMG_CLUB, m ) == Kind::Melee, "P15cd FromBits: DMG_SLASH and DMG_CLUB -> melee" );
	Check( tf_damage_kind::FromBits( DMG_BLAST, m ) == Kind::Explosion && tf_damage_kind::FromBits( DMG_BLAST | DMG_NEVERGIB, m ) == Kind::Explosion, "P15cd FromBits: DMG_BLAST (with DMG_NEVERGIB) -> explosion" );
	Check( tf_damage_kind::FromBits( DMG_CONCUSSION, m ) == Kind::Concussion && DMG_CONCUSSION == DMG_SONIC, "P15cd FromBits: DMG_CONCUSSION (= DMG_SONIC) -> concussion" );
	Check( tf_damage_kind::FromBits( DMG_CONCUSSION | DMG_BLAST, m ) == Kind::Concussion, "P15cd FromBits: concussion beats explosion" );
	Check( tf_damage_kind::FromBits( DMG_BULLET | DMG_BLAST, m ) == Kind::Explosion, "P15cd FromBits: explosion beats bullet" );
	Check( tf_damage_kind::FromBits( DMG_BULLET | DMG_SLASH, m ) == Kind::Bullet, "P15cd FromBits: bullet beats melee" );
	Check( tf_damage_kind::FromBits( DMG_FALL, m ) == Kind::Other && tf_damage_kind::FromBits( DMG_GENERIC, m ) == Kind::Other
		&& tf_damage_kind::FromBits( DMG_DROWN, m ) == Kind::Other && tf_damage_kind::FromBits( DMG_ACID | DMG_BURN | DMG_CRUSH, m ) == Kind::Other, "P15cd FromBits: fall, generic, drown, acid, burn, crush -> other" );
	Check( !strcmp( tf_damage_kind::Name( Kind::Other ), "other" ) && !strcmp( tf_damage_kind::Name( Kind::Bullet ), "bullet" ) && !strcmp( tf_damage_kind::Name( Kind::Melee ), "melee" )
		&& !strcmp( tf_damage_kind::Name( Kind::Explosion ), "explosion" ) && !strcmp( tf_damage_kind::Name( Kind::Concussion ), "concussion" )
		&& !strcmp( tf_damage_kind::Name( Kind::Count ), "" ), "P15cd Name: every kind, and Count is empty" );
}

void TestPushSpeed( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( Near( tf_knockback::PushSpeed( Kind::Bullet, 0, 150 ), 0.0f ) && Near( tf_knockback::PushSpeed( Kind::Bullet, 30, 150 ), 2.95f )
		&& Near( tf_knockback::PushSpeed( Kind::Bullet, 100, 150 ), 9.84f ) && Near( tf_knockback::PushSpeed( Kind::Bullet, 460, 150 ), 9.84f ), "P15cd PushSpeed: bullet 0 / 30 / 100 / 460 -> 0 / 2.95 / 9.84 / 9.84 u/s" );
	Check( Near( tf_knockback::PushSpeed( Kind::Melee, 30, 150 ), 2.95f ) && Near( tf_knockback::PushSpeed( Kind::Melee, 300, 150 ), 9.84f ), "P15cd PushSpeed: melee follows the hit rule" );
	Check( Near( tf_knockback::PushSpeed( Kind::Explosion, 15, 150 ), 8.86f ) && Near( tf_knockback::PushSpeed( Kind::Explosion, 100, 150 ), 59.06f ) && Near( tf_knockback::PushSpeed( Kind::Explosion, 150, 150 ), 59.06f ), "P15cd PushSpeed: explosion 15 / 100 / 150 -> 8.86 / 59.06 / 59.06 u/s" );
	Check( Near( tf_knockback::PushSpeed( Kind::Concussion, 150, 150 ), 0.0f ) && Near( tf_knockback::PushSpeed( Kind::Concussion, 15, 75 ), 0.0f ), "P15cd PushSpeed: concussion never pushes" );
	Check( Near( tf_knockback::PushSpeed( Kind::Other, 30, 150 ), 150.0f ) && Near( tf_knockback::PushSpeed( Kind::Other, 30, -5 ), 0.0f ) && Near( tf_knockback::PushSpeed( Kind::Other, 30, nan ), 0.0f ), "P15cd PushSpeed: other passes the legacy force through, negative and NaN -> 0" );
	Check( Near( tf_knockback::PushSpeed( Kind::Bullet, -10, 150 ), 0.0f ) && Near( tf_knockback::PushSpeed( Kind::Bullet, nan, 150 ), 0.0f ) && Near( tf_knockback::PushSpeed( Kind::Explosion, nan, 150 ), 0.0f ) && Near( tf_knockback::PushSpeed( Kind::Explosion, -1, 150 ), 0.0f ), "P15cd PushSpeed: negative and NaN damage -> 0" );
}

void TestCaps( void )
{
	Check( tf_knockback::MaxPush( Kind::Bullet ) < tf_speed::kMinMaxSpeed && tf_knockback::MaxPush( Kind::Melee ) < tf_speed::kMinMaxSpeed
		&& tf_knockback::MaxPush( Kind::Explosion ) < tf_speed::kMinMaxSpeed, "P15cd caps: every push cap is below the walk speed (68.75 u/s)" );
	Check( tf_knockback::MaxPush( Kind::Bullet ) < tf_speed::kBaseMaxSpeed * 0.1f, "P15cd caps: a hit pushes less than a tenth of the run speed (small)" );
	Check( Near( tf_knockback::MaxPush( Kind::Bullet ), 9.84f ) && Near( tf_knockback::MaxPush( Kind::Melee ), 9.84f ) && Near( tf_knockback::MaxPush( Kind::Explosion ), 59.06f )
		&& Near( tf_knockback::MaxPush( Kind::Concussion ), 0.0f ) && tf_knockback::MaxPush( Kind::Other ) < 0.0f, "P15cd MaxPush: 9.84 / 9.84 / 59.06 / 0 / legacy (-1)" );
	Check( !tf_knockback::kDeathToss, "P15cd Q3.2: the random upward toss of a killed body is off" );
}

void DamageKindSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestFromBits();
	TestPushSpeed();
	TestCaps();
	gEngfuncs.Con_Printf( "tf_damage_kind_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_DamageKind_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_damage_kind_selftest", DamageKindSelfTest_f );
}

#endif // TF_DEV_TESTS
