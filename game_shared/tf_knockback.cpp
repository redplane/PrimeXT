/*
tf_knockback.cpp - Tactical Force P15cd.3 (see tf_knockback.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_knockback.h"
#include <math.h>

namespace tf_knockback
{
float MaxPush( tf_damage_kind::Kind k )
{
	switch( k )
	{
	case tf_damage_kind::Kind::Bullet:
	case tf_damage_kind::Kind::Melee: return kHitMaxMps * kInchesPerMeter;
	case tf_damage_kind::Kind::Explosion: return kBlastMaxMps * kInchesPerMeter;
	case tf_damage_kind::Kind::Concussion: return 0.0f;
	default: return -1.0f;
	}
}

float PushSpeed( tf_damage_kind::Kind k, float damage, float legacyForce )
{
	if( k == tf_damage_kind::Kind::Other )
		return legacyForce > 0.0f ? legacyForce : 0.0f;	// also false for NaN
	const float cap = MaxPush( k );
	if( !( damage > 0.0f ) || !( cap > 0.0f ))	// negative, zero and NaN damage, and concussion
		return 0.0f;
	const float share = damage >= kFullPushDamage ? 1.0f : damage / kFullPushDamage;
	return cap * share;
}

float ZombieShoveMax( tf_damage_kind::Kind k )
{
	switch( k )
	{
	case tf_damage_kind::Kind::Bullet:
	case tf_damage_kind::Kind::Melee: return kZombieHitMaxMps * kInchesPerMeter;
	case tf_damage_kind::Kind::Explosion: return kZombieBlastMaxMps * kInchesPerMeter;
	default: return 0.0f;
	}
}

float ZombieShoveSpeed( tf_damage_kind::Kind k, float damage )
{
	const float cap = ZombieShoveMax( k );
	if( !( damage > 0.0f ) || !( cap > 0.0f ))
		return 0.0f;
	const float full = k == tf_damage_kind::Kind::Explosion ? kZombieBlastFullDamage : kZombieHitFullDamage;
	float share = damage >= full ? 1.0f : damage / full;
	if( share < kZombieMinShare )
		share = kZombieMinShare;
	return cap * share;
}

ShoveOut ZombieShove( const ShoveIn &in )
{
	ShoveOut o = { false, in.vx, in.vy, 0.0f, 0.0f };
	if( !( in.now == in.now ) || ( in.lastShoveAt >= 0.0f && in.now - in.lastShoveAt < kZombieShoveInterval ))
		return o;
	const float len = sqrtf( in.awayX * in.awayX + in.awayY * in.awayY );
	if( !( len > 1.0e-6f ) || len > 3.0e38f )
		return o;
	if( !( in.strength > 0.0f ) || in.strength > 3.0e38f )
		return o;
	const float push = ZombieShoveSpeed( in.kind, in.damage ) * in.strength;
	if( !( push > 0.0f ) || !( in.vx == in.vx ) || !( in.vy == in.vy ))
		return o;
	const float ax = in.awayX / len, ay = in.awayY / len;
	float vx = in.vx, vy = in.vy;
	const float toward = -( vx * ax + vy * ay );	// his speed toward the attacker is removed first
	if( toward > 0.0f )
	{
		vx += ax * toward;
		vy += ay * toward;
	}
	vx += ax * push;
	vy += ay * push;
	const float cap = ZombieShoveMax( in.kind ) * in.strength, along = vx * ax + vy * ay;
	if( along > cap )	// his speed away from the attacker never exceeds the maximum; the sideways part is kept
	{
		vx -= ax * ( along - cap );
		vy -= ay * ( along - cap );
	}
	o.shoved = true;
	o.vx = vx;
	o.vy = vy;
	o.push = push;
	o.staggerUntil = in.stagger ? in.now + kZombieStaggerSeconds : 0.0f;
	return o;
}

bool InAirOnClimb( bool onGround, float riseSinceTakeoffU, float sinceTakeoffS )
{
	if( onGround || !( riseSinceTakeoffU == riseSinceTakeoffU ) || !( sinceTakeoffS == sinceTakeoffS ))
		return false;
	return riseSinceTakeoffU >= kClimbAirRiseU && sinceTakeoffS <= kClimbAirWindowS;
}

bool OnNarrowLedge( bool onGround, float floorBesideU, float dropBesideU )
{
	if( !onGround || !( floorBesideU == floorBesideU ) || !( dropBesideU == dropBesideU ))
		return false;
	return floorBesideU < kNarrowLedgeU && dropBesideU >= kLedgeDropU;
}

bool ShoveAllowedClimbing( bool inAirOnClimb, bool onClimbLedge )
{
	return !inAirOnClimb && !onClimbLedge;
}
}
