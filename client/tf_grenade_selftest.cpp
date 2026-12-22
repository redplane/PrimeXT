/*
tf_grenade_selftest.cpp - tf_grenade_selftest console command (Tactical Force P15ac)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure grenade rules (tf_grenade), the queued switch rule
(tf_weapon_switch Defer), the grenade animation set, the M61 weapon context driven frame by frame and the registry / ammo / loadout rows.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "client_weapon_layer_impl.h"
#include "weapon_context.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/hk_usp.h"
#include "weapons/tf_dev_grenade.h"
#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_ammo.h"
#include "tf_view_tilt.h"
#include "weapons/tf_weapon_pose.h"
#include "weapons/tf_armoury.h"
#include "weapons/tf_loadout.h"
#include "weapons/tf_carry.h"
#include "bot/tf_bot_combat.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <memory>

using namespace tf_grenade;

void TF_Flashbang_SelfTest( int *passed, int *failed );	// client/tf_flashbang_selftest.cpp

namespace
{
int g_passed, g_failed;
typedef CWeaponPredictingContext::PlayerState PState;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( double a, double b, double eps = 0.01 ) { return fabs( a - b ) <= eps; }
const char *Fmt( const char *f, double v ) { static char buf[4][200]; static int i = 0; i = ( i + 1 ) & 3; snprintf( buf[i], sizeof( buf[i] ), f, v ); return buf[i]; }

const Def *M61Row() { return DefFor( WEAPON_M61 ); }

void TestGrenadeTable( void )
{
	bool valid = true, slots = true, carry = true, unique = true, hud = true;
	for( int i = 0; i < Count(); i++ )
	{
		const Def &d = At( i );
		valid = valid && IsValid( d );
		slots = slots && d.grenadeSlot >= 1 && d.grenadeSlot <= kGrenadeSlots;
		carry = carry && d.maxCarry <= kMaxPerSlot;
		hud = hud && HudPosition( d, 0 ) >= 0 && HudPosition( d, 0 ) < 16;
		for( int j = i + 1; j < Count(); j++ )
			unique = unique && At( j ).weaponId != d.weaponId && strcmp( At( j ).ammoName, d.ammoName ) && strcmp( At( j ).code, d.code );
	}
	Check( Count() >= 1 && valid && slots && carry, "P15ac table: every row is valid, slot 1..3, max carry <= 2" );
	Check( unique && hud, "P15ac table: ids, codes and ammo names are unique, the HUD position is below 16" );
	const Def *m = M61Row();
	Check( m && m->grenadeSlot == 1 && m->maxCarry == 5 && Near( m->fuseSeconds, 4.0 ) && Near( m->blastRadius, 314.96, 0.1 ) && Near( m->maxDamage, 150.0 ) && Near( m->throwPower, 1.0 )
		&& Near( m->shakeRadius, 708.66, 0.1 ) && Near( m->throwRange, 472.44, 0.1 ) && Near( m->runThrowRange, 590.55, 0.1 ),
		"P15af table: the M61 row is slot 1, max 2, fuse 4.0 s, radius 8 m = 314.96 u, damage 150, throw power 1.0, shake 18 m = 708.66 u, throw range 12 m = 472.44 u, 15 m = 590.55 u at a run" );
	Check( DefFor( WEAPON_HKUSP ) == nullptr && DefFor( 0 ) == nullptr, "P15ac table: DefFor of a gun is null" );
	Def bad = *m;
	bool allBad = true;
	bad.grenadeSlot = 0; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.grenadeSlot = 4; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.maxCarry = 0; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.maxCarry = 6; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.fuseSeconds = 0; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.blastRadius = 0; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.maxDamage = 0; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.throwPower = 0; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.throwPower = 1.5f; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.throwRange = 0; allBad = allBad && !IsValid( bad ); bad = *m;
	bad.throwRange = m->runThrowRange + 1.0f; allBad = allBad && !IsValid( bad );
	Check( allBad, "P15ac table: IsValid refuses slot 0 / 4, max 0 / 3, fuse 0, radius 0, damage 0, throw power 0 / 1.5, throw range 0 or above the run range (P15af)" );
	bool shakeOk = true, rangeOk = true;
	for( int i = 0; i < Count(); i++ )
	{
		shakeOk = shakeOk && ( At( i ).shakeRadius == 0.0f || At( i ).shakeRadius >= At( i ).blastRadius );
		rangeOk = rangeOk && Near( At( i ).throwRange, 472.44, 0.1 ) && Near( At( i ).runThrowRange, 590.55, 0.1 );
	}
	Check( shakeOk && rangeOk, "P15af table: every row shakes at least as far as it blasts (or not at all) and throws 12 m / 15 m (the dev grenades as the M61)" );
	Check( HudPosition( At( 0 ), 0 ) == ( At( 0 ).grenadeSlot - 1 ) * 4 && HudPosition( *m, 1 ) == 1, "P15ac table: HudPosition = ( grenade slot - 1 ) * 4 + order" );
}

float BestElevation( float speed, float h, float g )	// degrees: the launch angle that lands farthest from the release height h
{
	return atan2f( speed, sqrtf( speed * speed + 2.0f * g * h )) * 180.0f / 3.14159265f;
}

float ElevationOf( const V3 &v ) { return atan2f( v.z, sqrtf( v.x * v.x + v.y * v.y )) * 180.0f / 3.14159265f; }
float SpeedOf( const V3 &v ) { return sqrtf( v.x * v.x + v.y * v.y + v.z * v.z ); }

void TestThrowPhysics( void )
{
	const float g = kRealGravity;
	const Def &d = *M61Row();
	const float runSpeed = 145.8f;
	Check( Near( LandingSpeedFor( 472.44f, 64.0f, g ), 399.2, 0.5 ) && Near( LandingSpeedFor( 590.55f, 64.0f, g ), 452.4, 0.5 ),
		"P15af throw: the cap for a 12 m landing from 64 u is 399.2 u/s, for 15 m 452.4 u/s" );
	Check( Near( LandingSpeedFor( 472.44f, 0.0f, g ), sqrtf( 472.44f * g ), 0.01 ) && LandingSpeedFor( 472.44f, -5.0f, g ) == LandingSpeedFor( 472.44f, 0.0f, g ) && LandingSpeedFor( 472.44f, NAN, g ) == LandingSpeedFor( 472.44f, 0.0f, g )
		&& LandingSpeedFor( 472.44f, 1000.0f, g ) == LandingSpeedFor( 472.44f, kMaxReleaseHeight, g ) && LandingSpeedFor( 0.0f, 64.0f, g ) == 0.0f && LandingSpeedFor( 100.0f, 64.0f, 0.0f ) == 0.0f,
		"P15af throw: from the floor the cap is sqrt( R g ); a negative or NaN height counts as 0, a huge one is clamped; no range or no gravity gives 0" );
	Check( Near( LandingRange( 400.0f, 30.0f, 0.0f, g ), FlatRange( 400.0f, 30.0f, g ), 0.01 ) && FlatRange( 100, 45, 0 ) == 0.0f && LandingRange( 100.0f, 45.0f, 0.0f, 0.0f ) == 0.0f
		&& LandingRange( 400.0f, -30.0f, 0.0f, g ) == 0.0f && LandingRange( 400.0f, -30.0f, 64.0f, g ) > 0.0f && LandingRange( 0.0f, 45.0f, 64.0f, g ) == 0.0f,
		"P15af throw: from the floor the landing equals v^2 sin( 2a ) / g; a throw down from the floor goes nowhere, from 64 u it lands; no gravity or no speed gives 0" );
	bool best = true, under = true;
	const float hs[4] = { 0.0f, 30.0f, 64.0f, 100.0f };
	for( int k = 0; k < 4; k++ )
	{
		const float R = 472.44f, sp = LandingSpeedFor( R, hs[k], g );
		float top = 0.0f;
		for( float a = -80.0f; a <= 80.0f; a += 0.5f )
		{
			const float r = LandingRange( sp, a, hs[k], g );
			if( r > top ) top = r;
			under = under && r <= R + 0.5f;
		}
		best = best && Near( top, R, 1.0 );
	}
	Check( best && under, "P15af throw: for h = 0, 30, 64, 100 u the best launch angle lands at 12 m (+-1 u) and no angle from -80 to 80 degrees lands beyond it" );
	const V3 fwd = { 1, 0, 0 };
	Check( RunFraction( { 145.8f, 0, 0 }, fwd, runSpeed ) == 1.0f && RunFraction( { 300, 0, 0 }, fwd, runSpeed ) == 1.0f && Near( RunFraction( { 68.75f, 0, 0 }, fwd, runSpeed ), 0.4715, 0.001 )
		&& RunFraction( { 0, 0, 0 }, fwd, runSpeed ) == 0.0f && RunFraction( { -145.8f, 0, 0 }, fwd, runSpeed ) == 0.0f && RunFraction( { 0, 145.8f, 0 }, fwd, runSpeed ) == 0.0f
		&& RunFraction( { 145.8f, 0, 0 }, { 0, 0, 1 }, runSpeed ) == 0.0f && RunFraction( { 145.8f, 0, 0 }, fwd, 0.0f ) == 0.0f && RunFraction( { 145.8f, 0, 0 }, fwd, -3.0f ) == 0.0f,
		"P15af throw: the run fraction is the forward speed over the run speed, clamped 0..1; standing, backward, sideways, a vertical throw or no run speed give 0" );
	Check( Near( RangeFor( d, 0.0f ), 472.44, 0.01 ) && Near( RangeFor( d, 1.0f ), 590.55, 0.01 ) && Near( RangeFor( d, 0.5f ), 531.5, 0.1 ) && RangeFor( d, -1.0f ) == RangeFor( d, 0.0f ) && RangeFor( d, 7.0f ) == RangeFor( d, 1.0f ) && RangeFor( d, NAN ) == RangeFor( d, 0.0f ),
		"P15af throw: the range is 12 m standing, 15 m at a full run, linear between, clamped" );

	// ThrowVelocity on the M61 row
	const float el = 41.1f * 3.14159265f / 180.0f;
	const V3 dir41 = { cosf( el ), 0, sinf( el ) };
	ThrowIn in = { dir41, 1.0f, { 0, 0, 0 }, runSpeed, 64.0f };
	ThrowOut o = ThrowVelocity( d, in );
	float rm = LandingRange( SpeedOf( o.velocity ), ElevationOf( o.velocity ), 64.0f, g ) / kInchesPerMeter;
	Check( Near( rm, 12.0, 0.05 ) && Near( o.speedCap, 399.2, 0.5 ) && o.runFraction == 0.0f && Near( o.range, 472.44, 0.01 ), Fmt( "P15af throw: standing at the best angle (41.1 degrees) lands at 12.0 m (%.3f)", rm ));
	in.playerVel = { runSpeed, 0, 0 };
	o = ThrowVelocity( d, in );
	const float elRun = BestElevation( o.speedCap, 64.0f, g ) * 3.14159265f / 180.0f;
	in.dir = { cosf( elRun ), 0, sinf( elRun ) };
	o = ThrowVelocity( d, in );
	rm = LandingRange( SpeedOf( o.velocity ), ElevationOf( o.velocity ), 64.0f, g ) / kInchesPerMeter;
	Check( Near( rm, 15.0, 0.05 ) && Near( o.speedCap, 452.4, 0.5 ) && o.runFraction == 1.0f, Fmt( "P15af throw: a full forward run lands at 15.0 m (%.3f)", rm ));
	in.playerVel = { 68.75f, 0, 0 };
	o = ThrowVelocity( d, in );
	in.dir = { cosf( BestElevation( o.speedCap, 64.0f, g ) * 3.14159265f / 180.0f ), 0, sinf( BestElevation( o.speedCap, 64.0f, g ) * 3.14159265f / 180.0f ) };
	o = ThrowVelocity( d, in );
	rm = LandingRange( SpeedOf( o.velocity ), ElevationOf( o.velocity ), 64.0f, g ) / kInchesPerMeter;
	Check( Near( rm, 13.4, 0.1 ), Fmt( "P15af throw: walking forward (68.75 u/s) lands at 13.4 m (%.3f)", rm ));
	in.dir = dir41;
	in.playerVel = { -runSpeed, 0, 0 };
	o = ThrowVelocity( d, in );
	rm = LandingRange( SpeedOf( o.velocity ), ElevationOf( o.velocity ), 64.0f, g ) / kInchesPerMeter;
	Check( rm < 12.0f && o.runFraction == 0.0f, Fmt( "P15af throw: running backward lands short of 12 m (%.3f)", rm ));
	in.playerVel = { 0, runSpeed, 0 };
	o = ThrowVelocity( d, in );
	Check( SpeedOf( o.velocity ) <= o.speedCap + 0.01f && o.runFraction == 0.0f && Near( o.speedCap, 399.2, 0.5 ), "P15af throw: strafing at the run speed never raises the cap (the speed stays at or under the standing 399.2 u/s)" );
	in.playerVel = { 0, 0, 0 };
	in.power = 0.5f;
	o = ThrowVelocity( d, { { 1, 0, 0 }, 0.5f, { 0, 0, 0 }, runSpeed, 64.0f } );
	Check( Near( o.velocity.x, o.speedCap * 0.5f, 0.1 ), "P15af throw: power 0.5 throws at half the speed" );
	// a sweep of pseudo-random inputs: the landing never passes the range of its own run fraction (and never 15 m; 12 m when not moving forward)
	unsigned seed = 12345u;
	auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return ( ( seed >> 8 ) & 0xFFFF ) / 65535.0f; };
	bool sweepOk = true, standOk = true;
	for( int i = 0; i < 1000; i++ )
	{
		V3 dv = { rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f };
		const float l = SpeedOf( dv ) > 0.001f ? SpeedOf( dv ) : 1.0f;
		dv = { dv.x / l, dv.y / l, dv.z / l };
		ThrowIn ri = { dv, 1.0f, { ( rnd() * 2.0f - 1.0f ) * 400.0f, ( rnd() * 2.0f - 1.0f ) * 400.0f, ( rnd() * 2.0f - 1.0f ) * 400.0f }, runSpeed, rnd() * 128.0f };
		const ThrowOut ro = ThrowVelocity( d, ri );
		const float lr = LandingRange( SpeedOf( ro.velocity ), ElevationOf( ro.velocity ), ri.releaseHeight, g );
		sweepOk = sweepOk && lr <= ro.range + 0.5f && lr <= d.runThrowRange + 0.5f && SpeedOf( ro.velocity ) <= ro.speedCap + 0.01f;
		if( ro.runFraction == 0.0f )
			standOk = standOk && lr <= d.throwRange + 0.5f;
	}
	Check( sweepOk && standOk, "P15af throw: 1000 random throws (any direction, velocity up to 400 u/s incl. vertical, height 0..128 u): never beyond 15 m, never beyond 12 m when not running forward" );
	Check( Near( LaunchPitch( -89.0f ), -80.0f ) && Near( LaunchPitch( 0.0f ), -kThrowLoftDeg ) && Near( LaunchPitch( -35.0f ), -45.0f ) && Near( LaunchPitch( 90.0f ), 80.0f ) ,
		"P15ac throw: the launch pitch adds the 10 degree loft and clamps at +-80" );
	Check( Near( GravityScale( 800.0f ), 0.4826, 0.001 ) && GravityScale( 0 ) == 1.0f && GravityScale( -5 ) == 1.0f, "P15ac throw: gravity scale 386.09 / sv_gravity, 1 for a bad sv_gravity" );
}

void TestBounce( void )
{
	const V3 wall = { -1, 0, 0 };
	V3 o = BounceVelocity( { 800, 0, 0 }, wall );
	Check( Near( o.x, -0.45 * 800.0, 0.5 ) && Near( o.y, 0.0 ) && Near( o.z, 0.0 ), "P15ac bounce: a head-on hit at 800 u/s rebounds at 0.45 x 800 straight back" );
	const float c = cosf( 30.0f * 3.14159265f / 180.0f ), s = sinf( 30.0f * 3.14159265f / 180.0f );
	o = BounceVelocity( { 800 * c, 800 * s, 0 }, wall );
	Check( Near( o.x, -0.45 * 800 * c, 0.5 ) && Near( o.y, 0.70 * 800 * s, 0.5 ), "P15ac bounce: a 30 degree hit keeps 0.70 of the tangential part and reflects 0.45 of the normal part" );
	o = BounceVelocity( { 0, 0, -400 }, { 0, 0, 1 } );
	Check( Near( o.z, 0.30 * 400, 0.5 ), "P15ac bounce: a floor hit rebounds with 0.30" );
	o = BounceVelocity( { 400, 0, -100 }, { 0, 0, 1 } );
	Check( Near( o.x, 0.80 * 400, 0.5 ) && Near( o.z, 30.0, 0.5 ), "P15ac bounce: the floor keeps 0.80 of the tangential part" );
	Check( BounceVelocity( { 800, 0, 0 }, wall ).x < BounceVelocity( { 400, 0, 0 }, wall ).x * 1.0f && fabs( BounceVelocity( { 800, 0, 0 }, wall ).x ) > fabs( BounceVelocity( { 400, 0, 0 }, wall ).x ), "P15ac bounce: a stronger throw bounces back further" );
	// the touch (PreClipVelocity) + the engine clip ( backoff = 2 - friction ) give the BounceVelocity result
	const V3 vin = { 600, 200, -300 }, n = { 0, 0, 1 };
	const V3 pre = PreClipVelocity( vin, n );
	const float backoff = 2.0f - BounceFriction( n );
	const float d = pre.x * n.x + pre.y * n.y + pre.z * n.z;
	const V3 post = { pre.x - n.x * d * backoff, pre.y - n.y * d * backoff, pre.z - n.z * d * backoff };
	const V3 want = BounceVelocity( vin, n );
	Check( Near( post.x, want.x, 0.1 ) && Near( post.y, want.y, 0.1 ) && Near( post.z, want.z, 0.1 ), "P15ac bounce: PreClipVelocity + the engine clip equal BounceVelocity (the touch and the engine agree)" );
	Check( RollAvelocity( 0 ) == 0.0f && RollAvelocity( 1.3f ) > 50.0f && RollAvelocity( 100000.0f ) == kMaxRollDegPerSec && RollAvelocity( -5 ) == 0.0f, "P15ac bounce: the roll speed is 0 at rest, grows with the ground speed and is capped" );
}

void TestBlastFalloff( void )
{
	const Def &d = *M61Row();
	Check( Near( BlastDamageAt( 0, d ), 150.0 ) && Near( BlastDamageAt( 157.48f, d ), 75.0, 0.5 ) && Near( BlastDamageAt( 314.96f, d ), 0.0 ) && BlastDamageAt( 1000, d ) == 0.0f,
		"P15af blast: 150 at the centre, about 75 at 4 m, 0 at 8 m and beyond" );
	Check( BlastDamageAt( -5, d ) == 150.0f && BlastDamageAt( NAN, d ) == 150.0f, "P15ac blast: a negative or NaN distance counts as the centre" );
}

void TestShakeFalloff( void )
{
	const Def &d = *M61Row();
	Check( Near( d.shakeRadius, 18.0 * 39.37, 0.01 ) && Near( d.shakeAmplitude, 16.0 ) && Near( d.shakeFrequency, 150.0 ) && Near( d.shakeDuration, 1.5 ) && d.shakeRadius > d.blastRadius,
		"P15af shake: the M61 row is 18 m, amplitude 16, 150 Hz, 1.5 s, and the radius reaches past the 8 m blast" );
	Check( Near( ShakeAmplitudeAt( 0, d ), 16.0 ) && Near( ShakeAmplitudeAt( d.shakeRadius * 0.25f, d ), 12.0 ) && Near( ShakeAmplitudeAt( d.shakeRadius * 0.5f, d ), 8.0 ) && Near( ShakeAmplitudeAt( d.shakeRadius * 0.75f, d ), 4.0 )
		&& Near( ShakeAmplitudeAt( d.shakeRadius, d ), 0.0 ) && ShakeAmplitudeAt( d.shakeRadius + 1.0f, d ) == 0.0f && ShakeAmplitudeAt( 100000.0f, d ) == 0.0f,
		"P15ac shake: linear from 16 at the centre, 12 / 8 / 4 at a quarter / half / three quarters, 0 at the shake radius and beyond" );
	Check( ShakeAmplitudeAt( -5, d ) == 16.0f && ShakeAmplitudeAt( NAN, d ) == 16.0f && ShakeAmplitudeAt( 0.0f, d ) == 16.0f, "P15ac shake: a negative, zero or NaN distance counts as the centre" );
	float prev = 1e9f; bool mono = true;
	for( int i = 0; i <= 200; i++ ) { const float a = ShakeAmplitudeAt( d.shakeRadius * i / 200.0f, d ); mono = mono && a <= prev && a >= 0.0f; prev = a; }
	Check( mono, "P15ac shake: never rises with the distance (201 samples)" );
	Def none = d; none.shakeRadius = 0.0f;
	Def noAmp = d; noAmp.shakeAmplitude = 0.0f;
	Check( ShakeAmplitudeAt( 0, none ) == 0.0f && ShakeAmplitudeAt( 10, none ) == 0.0f && ShakeAmplitudeAt( 0, noAmp ) == 0.0f, "P15ac shake: a type without a radius or an amplitude never shakes" );
	Check( ShakeFixed( 16.0f, 4096.0f ) == 65535 && ShakeFixed( 8.0f, 4096.0f ) == 32768 && ShakeFixed( 25.0f, 4096.0f ) == 65535 && ShakeFixed( 1.5f, 4096.0f ) == 6144 && ShakeFixed( 150.0f, 256.0f ) == 38400
		&& ShakeFixed( -1.0f, 4096.0f ) == 0 && ShakeFixed( NAN, 4096.0f ) == 0 && ShakeFixed( 0.0f, 4096.0f ) == 0, "P15ac shake: the wire encoding (4.12 and 8.8 fixed, clamped to 16 bits, NaN and negative 0)" );
	Def bad = d; bad.shakeAmplitude = 17.0f;
	Def neg = d; neg.shakeRadius = -1.0f;
	Check( IsValid( d ) && !IsValid( bad ) && !IsValid( neg ), "P15ac shake: IsValid rejects an amplitude above 16 and a negative radius" );
	bool devOk = true;
	for( int i = 0; i < Count(); i++ ) devOk = devOk && IsValid( At( i )) && At( i ).shakeRadius >= 0.0f;
	Check( devOk, "P15ac shake: every table row has valid shake fields" );
}

void TestGrenadeCarryRules( void )
{
	bool ok = DecidePickup( false, 0, 2, true, 1 ).kind == PickupKind::Refuse && DecidePickup( true, 0, 2, true, 1 ).kind == PickupKind::Refuse;
	Pickup p = DecidePickup( true, 1, 2, false, 1 );
	ok = ok && p.kind == PickupKind::AmmoOnly && p.count == 1;
	p = DecidePickup( true, 1, 2, false, 2 );
	ok = ok && p.kind == PickupKind::AmmoOnly && p.count == 1;
	ok = ok && DecidePickup( true, 2, 2, false, 1 ).kind == PickupKind::Refuse && DecidePickup( true, 2, 2, false, 2 ).kind == PickupKind::Refuse;
	p = DecidePickup( false, 0, 2, false, 2 );
	ok = ok && p.kind == PickupKind::Take && p.count == 2;
	p = DecidePickup( false, 0, 2, false, 3 );
	ok = ok && p.kind == PickupKind::Take && p.count == 2;
	ok = ok && DecidePickup( false, 0, 2, false, 0 ).kind == PickupKind::Refuse;
	Check( ok, "P15ac pickup: another type refuses, the same type takes what fits under the max, an empty slot takes up to the max, nothing offered refuses" );
	Check( DecideGive( false, 0, 2, false ) == GiveKind::GiveNew && DecideGive( true, 1, 2, false ) == GiveKind::AddOne && DecideGive( true, 2, 2, false ) == GiveKind::IgnoreFull
		&& DecideGive( false, 0, 2, true ) == GiveKind::DropOtherThenGive, "P15ac give: none -> new, 1 of 2 -> add one, 2 -> ignored, another type in the slot -> drop it then give" );
	Check( !strcmp( PickupKindName( PickupKind::Take ), "take" ) && !strcmp( PickupKindName( PickupKind::AmmoOnly ), "ammo-only" ) && !strcmp( PickupKindName( PickupKind::Refuse ), "refuse" )
		&& !strcmp( GiveKindName( GiveKind::IgnoreFull ), "ignore-full" ) && !strcmp( GiveKindName( GiveKind::GiveNew ), "give-new" ) && !strcmp( GiveKindName( GiveKind::AddOne ), "add-one" )
		&& !strcmp( GiveKindName( GiveKind::DropOtherThenGive ), "drop-other-then-give" ) && !*PickupKindName( (PickupKind)9 ) && !*GiveKindName( (GiveKind)9 ), "P15ac names: pick-up and give kind names, empty out of range" );
}

void TestGrenadeStep( void )
{
	typedef tf_grenade::State GS;
	auto S = []( GS st, float left, bool attack, int count, bool deferred = false ) { StepIn in = { st, left, attack, false, count, deferred }; return Step( in ); };
	StepOut o = S( GS::Idle, 0, true, 2 );
	Check( o.state == GS::PinPulling && o.action == Action::StartPullPin, "P15ac step: Idle + Fire pulls the pin" );
	o = S( GS::Idle, 0, true, 0 );
	Check( o.state == GS::Idle && o.action == Action::None, "P15ac step: Idle + Fire with no grenade does nothing" );
	o = S( GS::Idle, 0, false, 2 );
	Check( o.state == GS::Idle && o.action == Action::None, "P15ac step: Idle without Fire does nothing" );
	o = S( GS::PinPulling, 0.5f, false, 2 );
	Check( o.state == GS::PinPulling && o.action == Action::None, "P15ac step: pullpin still running, Fire let go: no change yet" );
	o = S( GS::PinPulling, 0.0f, true, 2 );
	Check( o.state == GS::Armed && o.action == Action::None, "P15ac step: pullpin over with Fire held -> the pin is out (Armed)" );
	o = S( GS::PinPulling, 0.0f, false, 2 );
	Check( o.state == GS::Throwing && o.action == Action::Release, "P15ac step: Fire let go during pullpin -> the throw follows its end" );
	o = S( GS::Armed, 0, true, 2 );
	Check( o.state == GS::Armed && o.action == Action::None, "P15ac step: Armed + Fire held stays armed (no fuse runs)" );
	o = S( GS::Armed, 0, false, 2 );
	Check( o.state == GS::Throwing && o.action == Action::Release, "P15ac step: Armed + Fire let go -> release" );
	o = S( GS::Throwing, 0.3f, false, 1 );
	Check( o.state == GS::Throwing && o.action == Action::None, "P15ac step: throw running" );
	o = S( GS::Throwing, 0.0f, false, 1 );
	Check( o.state == GS::Drawing && o.action == Action::StartDraw, "P15ac step: throw over with a grenade left -> draw the next one" );
	o = S( GS::Throwing, 0.0f, false, 0 );
	Check( o.state == GS::Idle && o.action == Action::Retire, "P15ac step: throw over with none left -> the weapon retires" );
	o = S( GS::Throwing, 0.0f, false, 1, true );
	Check( o.state == GS::Idle && o.action == Action::StartHolster, "P15ac step: throw over with a queued switch and a grenade left -> holster at once (no draw)" );
	o = S( GS::Throwing, 0.0f, false, 0, true );
	Check( o.state == GS::Idle && o.action == Action::SwitchNow, "P15ac step: throw over with a queued switch and none left -> switch now" );
	o = S( GS::Drawing, 0.4f, true, 2 );
	Check( o.state == GS::Drawing && o.action == Action::None, "P15ac step: draw running ignores Fire" );
	o = S( GS::Drawing, 0.0f, true, 2 );
	Check( o.state == GS::Idle && o.action == Action::None, "P15ac step: draw over -> Idle" );
	o = S( GS::Cooking, 0, true, 2 );
	Check( o.state == GS::Idle && o.action == Action::None, "P15ac step: the reserved Cooking state is never entered, an arrival there falls back to Idle" );
	Check( BusyLeft( GS::Idle, 0.7f ) == 0.0f && Near( BusyLeft( GS::PinPulling, 0.7f ), 0.7 ) && Near( BusyLeft( GS::Throwing, 0.7f ), 0.7 ) && Near( BusyLeft( GS::Drawing, 0.7f ), 0.7 )
		&& BusyLeft( GS::Armed, 0 ) == 0.0f && BusyLeft( GS::PinReturning, 0.5f ) == 0.0f && Near( BusyLeft( GS::Drawing, -0.001f ), 0.001, 1e-6 ) && BusyLeft( GS::Cooking, 1 ) == 0.0f,
		"P15af step: BusyLeft is 0 in Idle, Armed and PinReturning (a switch holsters at once), the time left while a phase runs (at least 1 ms until Step has moved on)" );
	Check( PinOut( GS::Armed, 0.0f ) && PinOut( GS::PinReturning, 0.5f ) && !PinOut( GS::PinReturning, 0.0f ) && !PinOut( GS::PinReturning, -0.001f ) && !PinOut( GS::Idle, 0 ) && !PinOut( GS::PinPulling, 1 ) && !PinOut( GS::Throwing, 1 ) && !PinOut( GS::Drawing, 1 ),
		"P15af step: the pin is out in Armed and in PinReturning until it seats, never otherwise" );
	o = S( GS::PinPulling, 0.0f, true, 2, true );
	Check( o.state == GS::Armed && o.action == Action::None, "P15af step: pullpin over with a queued switch and Fire held -> Armed, nothing thrown" );
	o = S( GS::PinPulling, 0.0f, false, 2, true );
	Check( o.state == GS::Armed && o.action == Action::None, "P15af step: pullpin over with a queued switch and Fire let go -> Armed, NO release (the switch wins)" );
	o = S( GS::PinPulling, 0.5f, false, 2, true );
	Check( o.state == GS::PinPulling && o.action == Action::None, "P15af step: pullpin still running with a queued switch: nothing yet" );
	o = S( GS::Armed, 0, false, 2, true );
	Check( o.state == GS::Armed && o.action == Action::None, "P15af step: Armed with a queued switch and Fire up does not release before the holster starts" );
	o = S( GS::PinReturning, 0.5f, false, 2 );
	Check( o.state == GS::Idle && o.action == Action::None, "P15af step: PinReturning (never stepped while the holster runs) falls back to Idle, no action" );
	bool net = true;
	for( int i = 0; i <= (int)GS::Drawing; i++ )
		net = net && PackNet( (GS)i ) == i && NetState( i ) == (GS)i;
	Check( net && NetState( -1 ) == GS::Idle && NetState( 99 ) == GS::Idle && NetState( PackNet( GS::Cooking ) ) == GS::Idle && NetState( 6 ) == GS::PinReturning && PackNet( GS::PinReturning ) == 6 && PackNet( GS::PinReturning ) < 16,
		"P15af step: PackNet / NetState round trip incl. PinReturning (6, below the deferred bit 16); an invalid raw and the reserved Cooking read back as Idle" );
	Check( !strcmp( StateName( GS::Armed ), "armed" ) && !strcmp( StateName( GS::PinPulling ), "pullpin" ) && !strcmp( StateName( GS::Throwing ), "throw" ) && !strcmp( StateName( GS::Drawing ), "draw" )
		&& !strcmp( StateName( GS::Idle ), "idle" ) && !strcmp( StateName( GS::Cooking ), "cooking" ) && !strcmp( StateName( GS::PinReturning ), "pinreturn" ) && !*StateName( (GS)9 )
		&& !strcmp( ActionName( Action::Retire ), "retire" ) && !strcmp( ActionName( Action::StartHolster ), "start-holster" ) && !*ActionName( (Action)99 ), "P15ac step: state and action names" );
}

void TestSwitchDefer( void )
{
	using namespace tf_weapon_switch;
	RequestIn in = { true, true, 16, 18, 0, 0.0f, How::Holster };
	Check( OnRequest( in ) == Request::SwitchNow, "P15ac defer: a gun with no holster length switches now, as before (busy 0)" );
	in.holsterLen = 0.5f;
	Check( OnRequest( in ) == Request::StartHolster, "P15ac defer: a gun with a holster length starts it, as before (busy 0)" );
	in.activeBusyLeft = 0.5f;
	Check( OnRequest( in ) == Request::Defer, "P15ac defer: a request while the weapon in hand is busy is deferred" );
	in.how = How::Instant;
	Check( OnRequest( in ) == Request::SwitchNow, "P15ac defer: an instant (system) selection never waits" );
	in.how = How::Holster;
	in.pendingId = 18;
	Check( OnRequest( in ) == Request::Ignore, "P15ac defer: the pending target requested again is ignored" );
	in.requestedId = 20;
	Check( OnRequest( in ) == Request::Retarget, "P15ac defer: another weapon retargets the queued switch" );
	in.requestedId = 16;
	Check( OnRequest( in ) == Request::CancelHolster, "P15ac defer: the weapon in hand cancels the queued switch" );
	in.pendingId = 0;
	in.requestedId = 16;
	Check( OnRequest( in ) == Request::Ignore, "P15ac defer: the weapon in hand requested again is not a switch" );
	in.requestedId = 18;
	in.activeCanHolster = false;
	Check( OnRequest( in ) == Request::Ignore, "P15ac defer: a weapon that cannot be put away still refuses (the Q4 rule comes first)" );
	Check( DeferDue( 18, true, 0.0f ) && DeferDue( 18, true, -0.001f ) && !DeferDue( 18, true, 0.1f ) && !DeferDue( 0, true, 0.0f ) && !DeferDue( 18, false, 0.0f ), "P15ac defer: due only with a pending id, the flag set and nothing left to wait for" );
	Check( !strcmp( RequestName( Request::Defer ), "defer" ) && !strcmp( RequestName( Request::Ignore ), "ignore" ) && !*RequestName( (Request)99 ), "P15ac defer: RequestName( Defer ) is defer" );
}

void TestGrenadeAnimSet( void )
{
	using namespace tf_weapon_anim;
	const char *want[] = { "idle", "pullpin", "throw", "draw", "holster", "holster_pulledpin" };
	bool lab = true;
	for( int i = 0; i < kGrenadeRoleCount; i++ )
		lab = lab && !strcmp( GrenadeRoleLabel( (GrenadeRole)i ), want[i] );
	Check( lab && kGrenadeRoleCount == 6 && !*GrenadeRoleLabel( GrenadeRole::Count ), "P15af anims: the six grenade labels in order, empty out of range" );
	const GrenadeAnimSet none = ResolveGrenade( nullptr );
	bool allNone = true;
	for( int i = 0; i < kGrenadeRoleCount; i++ )
		allNone = allNone && none.seq[i] == -1;
	Check( allNone && GrenadeMissingMask( none ) == 63u, "P15ac anims: a null header resolves nothing" );
	char buf[64];
	GrenadeMissingLabels( 0, buf, sizeof( buf ));
	Check( !strcmp( buf, "none" ), "P15ac anims: an empty mask prints none" );
	GrenadeMissingLabels( 0x6u, buf, sizeof( buf ));
	Check( !strcmp( buf, "pullpin,throw" ), "P15ac anims: the missing labels are listed" );

	int idx = 0;
	gEngfuncs.CL_LoadModel( M61_V_MODEL, &idx );
	const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestGrenadeAnimSet (model): the M61 v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const GrenadeAnimSet set = ResolveGrenade( hdr );
	Check( GrenadeMissingMask( set ) == 0, "P15af anims: the installed v_m-61.mdl has idle, pullpin, throw, draw, holster and holster_pulledpin" );
	Check( tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)GrenadeRole::PullPin] ) && tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)GrenadeRole::Throw] ) && tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)GrenadeRole::Draw] )
		&& tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)GrenadeRole::Holster] ) && tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)GrenadeRole::HolsterPulledPin] ) && !tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)GrenadeRole::Idle] ),
		"P15af tilt: on the installed v_m-61.mdl pullpin, throw, draw, holster and holster_pulledpin tilt the view (P15r camera bone), idle does not" );
	Check( Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)GrenadeRole::PullPin] ), 1.463, 0.02 ) && Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)GrenadeRole::Throw] ), 0.933, 0.02 )
		&& Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)GrenadeRole::Draw] ), 1.0, 0.02 ) && Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)GrenadeRole::Holster] ), 0.8, 0.02 )
		&& Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)GrenadeRole::HolsterPulledPin] ), 1.0, 0.02 ),
		"P15af anims: pullpin 1.463 s, throw 0.933 s, draw 1.0 s, holster 0.8 s, holster_pulledpin 1.0 s" );
	const int pp = set.seq[(int)GrenadeRole::HolsterPulledPin];
	const mstudioseqdesc_t *descs = (const mstudioseqdesc_t *)( (const char *)hdr + hdr->seqindex );
	const float fps = tf_shoot_anim::SequenceFps( hdr, pp );
	Check( Near( fps, 83.0, 0.01 ) && descs[pp].numframes > M61_PIN_SEAT_FRAME && Near( (float)M61_PIN_SEAT_FRAME / fps, M61_PIN_SEAT_TIME, 0.01 ) && ( descs[set.seq[(int)GrenadeRole::Idle]].flags & STUDIO_LOOPING ),
		"P15af anims: holster_pulledpin runs at 83 fps (1.0 s) and has the pin-seat frame 40 (0.482 s); the idle is a loop" );
}

// the M61 context driven frame by frame (client prediction code, no server)
struct GrenSim
{
	PState state;
	std::unique_ptr<CM61WeaponContext> w;
	float dt = 0.01f;
	GrenSim( int count ) : state()
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 77;
		w = std::make_unique<CM61WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iPrimaryAmmoType = tf_ammo::ByName( M61_AMMO )->id;
		state.ammo[w->m_iPrimaryAmmoType] = count;
	}
	int Count() { return state.ammo[w->m_iPrimaryAmmoType]; }
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;
		if( state.nextAttack <= 0.0f )
			w->ItemPostFrame();
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->AdvanceTimers( dt );
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	tf_grenade::State St() { return w->GrenadeState(); }
};

void TestM61Context( void )
{
	GrenSim s( 2 );
	ItemInfo ii;
	memset( &ii, 0, sizeof( ii ));
	s.w->GetItemInfo( &ii );
	Check( ii.iSlot == 3 && ii.iPosition == 0 && ii.iMaxClip == WEAPON_NOCLIP && !strcmp( ii.pszAmmo1, "m61" ) && ii.iMaxAmmo1 == 5 && ii.iId == WEAPON_M61 && Near( s.w->WeightKg(), 0.45 )
		&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) && ( ii.iFlags & ITEM_FLAG_EXHAUSTIBLE ), "P15ac M61: HUD slot 3 (key 4), position 0, no clip, ammo m61 max 5 (P15bv.4), select-on-empty and exhaustible, 0.45 kg" );
	Check( !s.w->CanChamberRound() && !s.w->EjectsShells() && s.w->AsGun() == nullptr /* P15az.4: no gun state at all: no accuracy profile, no rate of fire range */ && s.w->UsesGrenadeAnims() && !s.w->UsesNamedAnims() && s.w->m_iDefaultAmmo == 1,
		"P15ac M61: no chamber, no shells, no accuracy profile, no rate of fire range, the grenade anim set and not the gun set, one grenade when new" );
	Check( s.w->AsGun() == nullptr && !s.w->IsGun(), "P15ac M61: P15az.4: it carries no sustained-fire accuracy properties (exempt: it fires no shot; the gun base owns them)" );

	s.w->Deploy();
	Check( s.St() == tf_grenade::State::Drawing && s.state.nextAttack > 0.9f && s.w->BusyAnimLeft() > 0.9f, "P15ac M61: deploy plays draw (1.0 s) and the weapon is busy" );
	s.Run( 120, 0 );
	Check( s.St() == tf_grenade::State::Idle && s.w->BusyAnimLeft() == 0.0f, "P15ac M61: the draw ends in Idle, not busy" );

	// count 2: pull, hold, release
	s.Run( 3, IN_ATTACK );
	Check( s.St() == tf_grenade::State::PinPulling && s.w->BusyAnimLeft() > 0.0f, "P15ac M61: Fire starts pullpin" );
	s.Run( 160, IN_ATTACK );
	Check( s.St() == tf_grenade::State::Armed && s.Count() == 2 && s.w->BusyAnimLeft() == 0.0f && s.w->IsPinOut() && s.w->GrenadeHolsterRole() == tf_weapon_anim::GrenadeRole::HolsterPulledPin,
		"P15af M61: holding Fire keeps the pin out (Armed), the count is unchanged, a switch is not deferred (busy 0) and holsters with holster_pulledpin" );
	s.Run( 300, IN_ATTACK );
	Check( s.St() == tf_grenade::State::Armed && s.Count() == 2, "P15ac M61: Fire held for 4.6 s more: still Armed (the fuse does not run in the hand)" );
	s.Frame( 0 );
	Check( s.St() == tf_grenade::State::Throwing && s.Count() == 1, "P15ac M61: Fire let go -> the throw plays and the count drops to 1" );
	s.Run( 100, 0 );
	Check( s.St() == tf_grenade::State::Drawing, "P15ac M61: after the throw the next grenade is drawn" );
	s.Run( 105, 0 );
	Check( s.St() == tf_grenade::State::Idle && s.Count() == 1, "P15ac M61: draw ends in Idle with 1 grenade" );

	// Fire2 is not an input
	s.Run( 20, IN_ATTACK2 );
	Check( s.St() == tf_grenade::State::Idle, "P15ac M61: Fire2 pressed or held in Idle does nothing (reserved for the future cooking)" );
	s.Run( 3, IN_ATTACK );
	s.Run( 160, IN_ATTACK );
	s.Run( 20, IN_ATTACK | IN_ATTACK2 );
	Check( s.St() == tf_grenade::State::Armed, "P15ac M61: Fire2 with Fire held changes nothing while armed" );
	// let go during pullpin of the last one
	s.Frame( 0 );
	Check( s.St() == tf_grenade::State::Throwing && s.Count() == 0, "P15ac M61: the last grenade is thrown, the count is 0" );
	s.Run( 100, 0 );
	Check( s.St() == tf_grenade::State::Idle, "P15ac M61: with none left the weapon retires (the server removes it; the client state is Idle)" );
	Check( !s.w->IsUseable(), "P15ac M61: IsUseable is false with no grenade" );

	// let go before pullpin ends: the throw follows the end of pullpin
	GrenSim q( 2 );
	q.w->Deploy();
	q.Run( 120, 0 );
	q.Run( 5, IN_ATTACK );
	q.Run( 10, 0 );
	Check( q.St() == tf_grenade::State::PinPulling && q.Count() == 2, "P15ac M61: let go during pullpin keeps pulling" );
	q.Run( 150, 0 );
	Check( q.Count() == 1 && ( q.St() == tf_grenade::State::Throwing || q.St() == tf_grenade::State::Drawing ), "P15ac M61: ... and the throw follows its end" );

	// the net extra round trip and CanHolster
	GrenSim a( 2 ), b( 2 );
	a.w->Deploy();
	a.Run( 120, 0 );
	a.Run( 3, IN_ATTACK );
	a.Run( 80, IN_ATTACK );
	a.w->SetSwitchDeferred( true );
	WeaponNetExtra ex;
	a.w->WriteNetExtra( ex );
	b.w->ReadNetExtra( ex );
	Check( b.St() == a.St() && Near( b.w->PhaseLeft(), a.w->PhaseLeft(), 0.01 ) && b.w->SwitchDeferred(), "P15ac M61: WriteNetExtra / ReadNetExtra round trip the state, the time left and the queued switch" );
	Check( a.w->CanHolster() && b.w->CanHolster(), "P15ac M61: CanHolster is true in every state (a busy grenade defers the switch instead)" );
	a.w->Holster();
	Check( a.St() == tf_grenade::State::Idle && !a.w->SwitchDeferred(), "P15ac M61: an instant switch with the pin out makes the grenade safe (Idle, nothing thrown, count unchanged)" );
	Check( a.Count() == 2, "P15ac M61: ... and the count is unchanged" );
	// a fallback holster length with no readable model
	Check( a.w->HolsterLength() == 0.0f, "P15af M61: with no readable model there is no holster animation, the switch is instant (as the named set); the model's holster is 0.8 s" );
	Check( Near( a.w->FallbackGrenadeAnimLength( tf_weapon_anim::GrenadeRole::HolsterPulledPin ), 1.0 ) && Near( a.w->FallbackGrenadeAnimLength( tf_weapon_anim::GrenadeRole::Holster ), 0.8 )
		&& Near( a.w->FallbackPinSeatTime(), 0.482 ) && a.w->PinSeatFrame() == 40 && Near( a.w->PinSeatTime(), 0.482 ),
		"P15af M61: the fallback lengths are holster 0.8 s, holster_pulledpin 1.0 s and the pin seats at 0.482 s (frame 40 at 83 fps)" );

	// the pin goes back in: Armed -> holster_pulledpin starts -> PinReturning, the pin seats at 0.482 s, the holster end makes the grenade safe, the count is unchanged (P15af)
	// (the player's next-attack timer carries the holster, so ItemPostFrame / Step does not run: the test sets it as the real switch does)
	GrenSim c( 2 );
	c.w->Deploy();
	c.Run( 120, 0 );
	Check( c.w->GrenadeHolsterRole() == tf_weapon_anim::GrenadeRole::Holster && !c.w->IsPinOut(), "P15af M61: in Idle the holster is the plain holster (pin in)" );
	c.Run( 3, IN_ATTACK );
	c.Run( 160, IN_ATTACK );
	Check( c.St() == tf_grenade::State::Armed, "P15af M61: the pin is out for the switch tests" );
	c.w->OnGrenadeHolsterStart();
	c.state.nextAttack = 1.0f;
	Check( c.St() == tf_grenade::State::PinReturning && c.w->IsPinOut() && c.w->IsPinOutPose() && Near( c.w->PhaseLeft(), 0.482, 0.001 ) && c.w->BusyAnimLeft() == 0.0f
		&& c.w->GrenadeHolsterRole() == tf_weapon_anim::GrenadeRole::HolsterPulledPin && c.Count() == 2, "P15af M61: a holster with the pin out enters PinReturning (the pin is still out until it seats)" );
	c.Run( 40, 0 );
	Check( c.St() == tf_grenade::State::PinReturning && c.w->IsPinOut() && c.w->IsPinOutPose() && c.w->ThrowInProgress(), "P15af M61: 0.4 s into holster_pulledpin the pin is still out (a drop is refused)" );
	c.Run( 10, 0 );
	Check( c.St() == tf_grenade::State::PinReturning && !c.w->IsPinOut() && !c.w->IsPinOutPose() && !c.w->ThrowInProgress() && c.Count() == 2, "P15af M61: after 0.5 s the pin is seated: safe, p_ pose idle, drop allowed, count unchanged" );
	WeaponNetExtra pr;
	c.w->WriteNetExtra( pr );
	GrenSim c2( 2 );
	c2.w->ReadNetExtra( pr );
	Check( c2.St() == tf_grenade::State::PinReturning && Near( c2.w->PhaseLeft(), 0.0, 0.01 ) && !c2.w->IsPinOut(), "P15af M61: PinReturning round trips through WriteNetExtra / ReadNetExtra" );
	c.w->Holster();
	Check( c.St() == tf_grenade::State::Idle && c.Count() == 2 && !c.w->IsPinOut(), "P15af M61: when the holster ends the grenade is Idle, safe, 2 grenades (the pin went back in)" );
	c.w->Deploy();
	Check( c.St() == tf_grenade::State::Drawing && !c.w->IsPinOut() && c.Count() == 2, "P15af M61: drawing the grenade again starts from draw with the pin in" );
	// reselecting the grenade during holster_pulledpin (Deploy again) draws it with the pin in
	GrenSim e( 2 );
	e.w->Deploy();
	e.Run( 120, 0 );
	e.Run( 3, IN_ATTACK );
	e.Run( 160, IN_ATTACK );
	e.w->OnGrenadeHolsterStart();
	e.state.nextAttack = 1.0f;
	e.Run( 30, 0 );
	e.w->Deploy();
	Check( e.St() == tf_grenade::State::Drawing && !e.w->IsPinOut() && e.Count() == 2, "P15af M61: reselecting the grenade during holster_pulledpin redeploys it: draw, pin in, count unchanged" );
	// OnGrenadeHolsterStart outside Armed changes nothing (the plain holster)
	GrenSim f( 2 );
	f.w->Deploy();
	f.Run( 120, 0 );
	f.w->OnGrenadeHolsterStart();
	Check( f.St() == tf_grenade::State::Idle, "P15af M61: starting a holster in Idle does not change the state" );
	// a switch queued during pullpin: Fire let go during it must NOT throw (the holster follows at once)
	GrenSim h( 2 );
	h.w->Deploy();
	h.Run( 120, 0 );
	h.Run( 5, IN_ATTACK );
	h.w->SetSwitchDeferred( true );
	h.Run( 10, 0 );
	Check( h.St() == tf_grenade::State::PinPulling && h.w->BusyAnimLeft() > 0.0f, "P15af M61: a queued switch during pullpin waits for its end (busy)" );
	h.Run( 150, 0 );
	Check( h.St() == tf_grenade::State::Armed && h.Count() == 2 && h.w->BusyAnimLeft() == 0.0f && h.w->SwitchDeferred(), "P15af M61: ... and at its end the pin is out, NOTHING is thrown (count 2) and the switch is due (busy 0)" );
	h.Run( 20, 0 );
	Check( h.St() == tf_grenade::State::Armed && h.Count() == 2, "P15af M61: ... with Fire up it stays armed until the holster starts (no release)" );
}

void TestGrenadeRegistry( void )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "m-61" );
	Check( e && !strcmp( e->classname, "weapon_m61" ) && e->weaponId == 34 && !strcmp( e->hudName, "M61" ) && e->weaponClass == tf_weapon_registry::WeaponClass::Grenade
		&& !strcmp( e->playerModel, M61_P_MODEL ) && Near( e->weightKg, 0.45 ) && e->lastShotAnim == -1 && !strcmp( e->holdExt, "grenade" ) && e->grenadeAnims && !e->namedAnims, "P15ac registry: the M61 row" );
	bool exclusive = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		exclusive = exclusive && !( tf_weapon_registry::At( i ).namedAnims && tf_weapon_registry::At( i ).grenadeAnims );
	Check( exclusive, "P15ac registry: no row has both the named gun set and the grenade set" );
	Check( !strcmp( tf_weapon_registry::WeaponClassName( tf_weapon_registry::WeaponClass::Grenade ), "grenade" ) && !tf_weapon_registry::HidesCrosshair( tf_weapon_registry::WeaponClass::Grenade )
		&& !tf_weapon_registry::HidesHipCrosshair( tf_weapon_registry::WeaponClass::Grenade ), "P15ac registry: the class name is grenade and its crosshair is shown" );
	Check( tf_bot::RateWeapon( (int)tf_weapon_registry::WeaponClass::Grenade, 200, tf_bot::Difficulty::Normal, tf_bot::Personality::Normal ) == 0.0f && tf_bot::kClassGrenade == (int)tf_weapon_registry::WeaponClass::Grenade,
		"P15ac registry: a bot rates a grenade 0 (bots do not throw yet)" );
	const tf_armoury::ItemMap *a = tf_armoury::Find( 15 );
	Check( a && !strcmp( a->classname, "weapon_m61" ), "P15ac registry: armoury item 15 is the M61" );
	const tf_ammo::AmmoType *am = tf_ammo::ByName( "m61" );
	Check( am && am->id == 26 && am->maxCarry == 5 && am->isGrenade && !am->pickupClass, "P15ac registry: ammo m61 is id 26, max carry 5 (P15bv.4), a grenade type with no ammo_ entity" );
	Check( tf_carry::DefaultCarryFor( WEAPON_M61 ) == 1 && M61_DEFAULT_CARRY == 1, "P15ac registry: a new M61 brings one grenade (DefaultCarry 1; the grenade rule gives it, not the reserve rule)" );
	const tf_loadout::SlotRule *r = tf_loadout::GetSlotRule( 3 );
	Check( r && r->slot == tf_loadout::Slot::Grenade && r->maxItems == 3 && r->droppable && !r->dropOnDeath, "P15ac registry: slot rule 3 is Grenade, max 3 (one per grenade slot), droppable, not dropped on death" );
	// the dev rows in the test build: one per grenade slot, each its own ammo
	bool dev = DefFor( WEAPON_TF_DEVGRENADE1 ) && DefFor( WEAPON_TF_DEVGRENADE2 ) && DefFor( WEAPON_TF_DEVGRENADE3 )
		&& DefFor( WEAPON_TF_DEVGRENADE1 )->grenadeSlot == 1 && DefFor( WEAPON_TF_DEVGRENADE2 )->grenadeSlot == 2 && DefFor( WEAPON_TF_DEVGRENADE3 )->grenadeSlot == 3
		&& tf_ammo::ByName( TF_DEVGRENADE1_AMMO )->id == 31 && tf_ammo::ByName( TF_DEVGRENADE2_AMMO )->id == 30 && tf_ammo::ByName( TF_DEVGRENADE3_AMMO )->id == 29;
	Check( dev, "P15ac registry: the three dev grenades are grenade slots 1, 2, 3 with ammo ids 31, 30, 29 (test build only)" );
}

void TestGrenadeDamageKind( void )
{
	using tf_damage_kind::Kind;
	Check( DamageKindFor( BlastKind::Frag ) == Kind::Explosion && DamageKindFor( BlastKind::Flash ) == Kind::Concussion && DamageKindFor( BlastKind::Count ) == Kind::Other, "P15cd.2 DamageKindFor: Frag -> explosion, Flash -> concussion, Count -> other" );
	bool all = true;
	for( int i = 0; i < Count(); i++ )
	{
		const Kind k = DamageKindFor( At( i ).blastKind );
		all = all && ( k == Kind::Explosion || k == Kind::Concussion );
	}
	Check( all, "P15cd.2 table: every grenade row (dev rows included in the test build) deals explosion or concussion damage" );
	const Def *m61 = DefFor( WEAPON_M61 ), *fb = DefFor( WEAPON_FLASHBANG );
	Check( m61 && fb && DamageKindFor( m61->blastKind ) == Kind::Explosion && DamageKindFor( fb->blastKind ) == Kind::Concussion, "P15cd.2 table: the M61 row is explosion damage, the flashbang row concussion damage" );
}

void TestGrenadePose( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( M61_P_MODEL, &idx );
	const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	Check( tf_weapon_pose::PoseSequence( nullptr, true ) == 0 && tf_weapon_pose::PoseSequence( nullptr, false ) == 0, "P15ac pose: a null header shows sequence 0" );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestGrenadePose (model): the M61 p_ model is not installed\n");
		return;
	}
	const int armed = tf_shoot_anim::FindSequenceByLabel( hdr, "idle_armed" ), idle = tf_shoot_anim::FindSequenceByLabel( hdr, "idle" );
	Check( armed >= 0 && idle >= 0 && tf_weapon_pose::PoseSequence( hdr, true ) == armed && tf_weapon_pose::PoseSequence( hdr, false ) == idle,
		"P15ac pose: the p_m-61 model shows idle_armed for the hand pose bit (pin out) and idle otherwise" );
}

void TestGrenadeModelsComplete( void )
{
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( !e.grenadeAnims || DefFor( e.weaponId ) == nullptr || e.weaponId >= 60 )
			continue;
		char path[128];
		snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e.code, e.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP TestGrenadeModelsComplete: %s v_ model not installed\n", e.code );
			continue;
		}
		char list[100], name[200];
		const uint32_t mask = tf_weapon_anim::GrenadeMissingMask( tf_weapon_anim::ResolveGrenade( hdr ));
		tf_weapon_anim::GrenadeMissingLabels( mask, list, sizeof( list ));
		snprintf( name, sizeof( name ), "P15af grenade model: %s v_ model has all 6 animations (missing: %s)", e.code, list );
		Check( mask == 0, name );
	}
}

void GrenadeSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestGrenadeTable();
	TestThrowPhysics();
	TestBounce();
	TestBlastFalloff();
	TestShakeFalloff();
	TestGrenadeCarryRules();
	TestGrenadeStep();
	TestSwitchDefer();
	TestGrenadeAnimSet();
	TestM61Context();
	TestGrenadeRegistry();
	TestGrenadeModelsComplete();
	TestGrenadePose();
	TestGrenadeDamageKind();
	TF_Flashbang_SelfTest( &g_passed, &g_failed );	// P15ag
	gEngfuncs.Con_Printf( "tf_grenade_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Grenade_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_grenade_selftest", GrenadeSelfTest_f );
}

#endif // TF_DEV_TESTS
