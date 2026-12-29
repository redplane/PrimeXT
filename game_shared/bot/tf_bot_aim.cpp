/*
tf_bot_aim.cpp - Tactical Force P15bb.3: a bot's accuracy as a hit share (see tf_bot_aim.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_aim.h"
#include "npc/tf_npc_aim.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include <math.h>

namespace tf_bot
{
namespace
{
const float kPi = 3.14159265358979f;
struct Knot { float p, model; };
// measured on the real hit boxes (tf_test_botaim rayacc, a player 20 m away facing the bot): the model accuracy whose real share equals p.
// P15ct.9 re-measured it: the hit boxes now follow the drawn pose (the old table was measured on the engine's pose: no gait layer, the wrong blend). 6000 rays a model accuracy 30 .. 100 with
// tf_test_botaim ident 1 (the table switched off, so the axis is the rectangle model accuracy itself), on the target tf_test_botaim ray shoots at (the default pistol holder; a rifle holder's
// shares are a few points higher standing: his arms and gun cover more of the silhouette), de_dust2, inverted at the knots below. The crouched share tops out at 89.7 % (model accuracy 90), so
// its 90 % knot is that. The old values: standing 36.1 / 46.9 / 54.6 / 63.4 / 75.4 / 84.0 / 92.9 / 97.2, crouched 36.3 / 50.3 / 60.2 / 67.0 / 75.4 / 79.9 / 84.8.
const Knot kStanding[] = { { 0.0f, 0.0f }, { 40.0f, 43.2f }, { 50.0f, 51.3f }, { 60.0f, 58.9f }, { 70.0f, 69.4f }, { 80.0f, 83.7f }, { 85.0f, 90.7f }, { 88.0f, 92.4f }, { 90.0f, 93.6f } };
const Knot kCrouched[] = { { 0.0f, 0.0f }, { 40.0f, 33.8f }, { 50.0f, 42.8f }, { 60.0f, 54.0f }, { 70.0f, 61.4f }, { 80.0f, 69.5f }, { 85.0f, 75.0f }, { 88.0f, 81.5f }, { 90.0f, 90.0f } };
// the integral of sqrt( r^2 - t^2 ) from 0 to x ( 0 <= x <= r )
double Seg( double r, double x )
{
	double s = x / r;
	if( s > 1.0 ) s = 1.0;
	return 0.5 * ( x * sqrt( fmax( 0.0, r * r - x * x )) + r * r * asin( s ));
}
}

bool IsBoltAction( int weaponId )
{
	return weaponId == WEAPON_AWP || weaponId == WEAPON_SCOUT;
}

AccuracyRange BotAccuracyRange( Difficulty d, int weaponId )
{
	const DifficultyRow &row = RowFor( d );
	AccuracyRange r = { row.aimMin, row.aimMax };
	if( d == Difficulty::Expert && IsBoltAction( weaponId ))
		r.high = kBoltActionExpertHigh;
	return r;
}

float BotAimAccuracy( Difficulty d, int weaponId, float timeOnTarget )
{
	const AccuracyRange r = BotAccuracyRange( d, weaponId );
	return tf_npc_aim::CurrentAccuracy( r.low, r.high, timeOnTarget, RowFor( d ).aimIn );
}

float DiscInRectShare( float radius, float halfW, float halfH )
{
	if( !( radius > 0.0f ) || !( halfW > 0.0f ) || !( halfH > 0.0f ))
		return 1.0f;
	if( radius <= halfW && radius <= halfH )
		return 1.0f;
	const double r = radius, a = halfW, b = halfH;
	const double xa = a < r ? a : r;
	double q;	// the first quadrant of the disc inside the rectangle
	if( r <= b )
		q = Seg( r, xa );
	else
	{
		const double x0 = sqrt( r * r - b * b );	// below x0 the circle is above the rectangle top
		q = x0 >= xa ? b * xa : b * x0 + Seg( r, xa ) - Seg( r, x0 );
	}
	const double share = 4.0 * q / ( (double)kPi * r * r );
	return (float)( share < 0.0 ? 0.0 : share > 1.0 ? 1.0 : share );
}

float BotAimRadius( float accuracyPct, float halfW, float halfH )
{
	const float minHalf = halfW < halfH ? halfW : halfH;
	const float capRadius = kAimRefRange * tanf( tf_npc_aim::kMaxDeviationDeg * kPi / 180.0f );
	if( !( accuracyPct == accuracyPct ) || accuracyPct <= 0.0f )
		return capRadius;
	if( accuracyPct >= 100.0f )
		return minHalf;
	const float want = accuracyPct / 100.0f;
	float lo = minHalf, hi = capRadius;
	for( int i = 0; i < 30; i++ )
	{
		const float mid = 0.5f * ( lo + hi );
		if( DiscInRectShare( mid, halfW, halfH ) >= want )
			lo = mid;
		else
			hi = mid;
	}
	return lo;
}

#ifdef TF_DEV_TESTS
bool g_modelAccuracyIdentity = false;
#endif

float ModelAccuracy( float accuracyPct, bool targetCrouched )
{
#ifdef TF_DEV_TESTS
	if( g_modelAccuracyIdentity )
		return tf_npc_aim::ClampPercent( accuracyPct );
#endif
	const Knot *k = targetCrouched ? kCrouched : kStanding;
	const int n = targetCrouched ? (int)( sizeof( kCrouched ) / sizeof( kCrouched[0] )) : (int)( sizeof( kStanding ) / sizeof( kStanding[0] ));
	const float p = tf_npc_aim::ClampPercent( accuracyPct );
	if( p >= k[n - 1].p )
		return k[n - 1].model;
	for( int i = 1; i < n; i++ )
		if( p <= k[i].p )
			return k[i - 1].model + ( k[i].model - k[i - 1].model ) * ( p - k[i - 1].p ) / ( k[i].p - k[i - 1].p );
	return k[n - 1].model;
}

float BotAimRadiusFor( float accuracyPct, bool targetCrouched )
{
	const float hw = kBodyHalfWidth, hh = targetCrouched ? kBodyHalfHeightCrouched : kBodyHalfHeight;
	const float p = tf_npc_aim::ClampPercent( accuracyPct );
	if( p >= kPerfectFrom )
	{
		const float r90 = BotAimRadius( ModelAccuracy( kPerfectFrom, targetCrouched ), hw, hh );
		const float core = targetCrouched ? kBodyCoreRadiusCrouched : kBodyCoreRadius;
		return r90 + ( core - r90 ) * ( p - kPerfectFrom ) / ( 100.0f - kPerfectFrom );
	}
	return BotAimRadius( ModelAccuracy( p, targetCrouched ), hw, hh );
}

float BotAimConeDeg( float accuracyPct, bool targetCrouched )
{
	const float deg = atanf( BotAimRadiusFor( accuracyPct, targetCrouched ) / kAimRefRange ) * 180.0f / kPi;
	return deg > tf_npc_aim::kMaxDeviationDeg ? tf_npc_aim::kMaxDeviationDeg : deg;
}

Vec3 BotAimDirection( const Vec3 &axis, float accuracyPct, bool targetCrouched, float rollA, float rollB )
{
	return tf_npc_aim::DeviateByCone( axis, BotAimConeDeg( accuracyPct, targetCrouched ), rollA, rollB );
}
}
