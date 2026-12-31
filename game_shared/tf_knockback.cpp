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

namespace
{
// P15cw.1: one row per gun kind (the human: a shotgun pushes harder than every other gun); a shotgun pull counts per pull, all its pellets summed
const GunShove kGunShove[] = {
	{ tf_magazines::Kind::Shotgun, 1.75f, 60.0f },
	{ tf_magazines::Kind::SecondaryShotgun, 1.75f, 60.0f },
	{ tf_magazines::Kind::Sniper, 1.2f, 30.0f },
	{ tf_magazines::Kind::Rifle, 1.0f, 30.0f },
	{ tf_magazines::Kind::Marksman, 1.0f, 30.0f },
	{ tf_magazines::Kind::Smg, 0.9f, 30.0f },
	{ tf_magazines::Kind::Pistol, 0.8f, 30.0f },
};
const GunShove kNoGun = { tf_magazines::Kind::None, 1.0f, 30.0f };
}

int GunShoveRowCount( void )
{
	return (int)( sizeof( kGunShove ) / sizeof( kGunShove[0] ));
}

const GunShove &GunShoveRowAt( int i )
{
	return kGunShove[i];
}

const GunShove &GunShoveFor( tf_magazines::Kind k )
{
	for( int i = 0; i < GunShoveRowCount(); i++ )
		if( kGunShove[i].kind == k )
			return kGunShove[i];
	return kNoGun;
}

float ZombieShoveMax( tf_damage_kind::Kind k, tf_magazines::Kind gun )
{
	switch( k )
	{
	case tf_damage_kind::Kind::Bullet: return kZombieHitMaxMps * kInchesPerMeter * GunShoveFor( gun ).scale;
	case tf_damage_kind::Kind::Melee: return kZombieHitMaxMps * kInchesPerMeter;
	case tf_damage_kind::Kind::Explosion: return kZombieBlastMaxMps * kInchesPerMeter;
	default: return 0.0f;
	}
}

float ZombieShoveSpeed( tf_damage_kind::Kind k, float damage, tf_magazines::Kind gun )
{
	const float cap = ZombieShoveMax( k, gun );
	if( !( damage > 0.0f ) || !( cap > 0.0f ))
		return 0.0f;
	const float full = k == tf_damage_kind::Kind::Explosion ? kZombieBlastFullDamage : ( k == tf_damage_kind::Kind::Bullet ? GunShoveFor( gun ).fullDamage : kZombieHitFullDamage );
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
	const float push = ZombieShoveSpeed( in.kind, in.damage, in.gun ) * in.strength;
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
	const float cap = ZombieShoveMax( in.kind, in.gun ) * in.strength, along = vx * ax + vy * ay;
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
