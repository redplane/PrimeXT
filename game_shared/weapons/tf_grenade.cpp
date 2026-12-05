/*
tf_grenade.cpp - Tactical Force P15ac: player grenades, the pure rules (see tf_grenade.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_grenade.h"
#endif
#include <math.h>

namespace tf_grenade
{
namespace
{
const Def kDefs[] = {
	{ WEAPON_M61, M61_CODE, M61_AMMO, M61_GRENADE_SLOT, M61_MAX_CARRY, M61_FUSE_TIME, M61_BLAST_RADIUS_M * kInchesPerMeter, M61_MAX_DAMAGE, 1.0f, M61_SHAKE_RADIUS_M * kInchesPerMeter, M61_SHAKE_AMPLITUDE, M61_SHAKE_FREQUENCY, M61_SHAKE_DURATION },
#ifdef TF_DEV_TESTS
	{ WEAPON_TF_DEVGRENADE1, TF_DEVGRENADE1_CODE, TF_DEVGRENADE1_AMMO, 1, 2, 4.0f, 5.0f * kInchesPerMeter, 50.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f },
	{ WEAPON_TF_DEVGRENADE2, TF_DEVGRENADE2_CODE, TF_DEVGRENADE2_AMMO, 2, 2, 4.0f, 5.0f * kInchesPerMeter, 50.0f, 1.0f, 10.0f * kInchesPerMeter, 8.0f, 100.0f, 1.0f },
	{ WEAPON_TF_DEVGRENADE3, TF_DEVGRENADE3_CODE, TF_DEVGRENADE3_AMMO, 3, 2, 4.0f, 5.0f * kInchesPerMeter, 50.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f },
#endif
};
constexpr float kBusyMin = 0.001f;
constexpr float kDegToRad = 3.14159265358979f / 180.0f;
float Dot( const V3 &a, const V3 &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float Len( const V3 &a ) { return sqrtf( Dot( a, a )); }
}

float MaxThrowSpeed() { return sqrtf( kMaxThrowRange * kRealGravity ); }

int Count() { return (int)( sizeof( kDefs ) / sizeof( kDefs[0] )); }
const Def &At( int i ) { return kDefs[i]; }

const Def *DefFor( int weaponId )
{
	for( const Def &d : kDefs )
		if( d.weaponId == weaponId )
			return &d;
	return nullptr;
}

bool IsValid( const Def &d )
{
	return d.grenadeSlot >= 1 && d.grenadeSlot <= kGrenadeSlots && d.maxCarry >= 1 && d.maxCarry <= kMaxPerSlot && d.fuseSeconds > 0.0f
		&& d.blastRadius > 0.0f && d.maxDamage > 0.0f && d.throwPower > 0.0f && d.throwPower <= 1.0f
		&& d.shakeRadius >= 0.0f && d.shakeAmplitude >= 0.0f && d.shakeAmplitude <= kMaxShakeAmplitude && d.shakeFrequency >= 0.0f && d.shakeDuration >= 0.0f;
}

int HudPosition( const Def &d, int orderInSlot ) { return ( d.grenadeSlot - 1 ) * 4 + orderInSlot; }

float LaunchPitch( float viewPitch )
{
	// the engine's pitch is negative looking up: the loft raises the throw by kThrowLoftDeg
	float p = viewPitch - kThrowLoftDeg;
	if( p > kMaxPitchDeg ) p = kMaxPitchDeg;
	if( p < -kMaxPitchDeg ) p = -kMaxPitchDeg;
	return p;
}

V3 LaunchVelocity( const V3 &dir, float power, const V3 &playerVel )
{
	const float s = MaxThrowSpeed() * power;
	V3 v = { dir.x * s + playerVel.x, dir.y * s + playerVel.y, dir.z * s + playerVel.z };
	const float len = Len( v ), cap = MaxThrowSpeed();
	if( len > cap )
	{
		const float k = cap / len;
		v.x *= k; v.y *= k; v.z *= k;
	}
	return v;
}

float FlatRange( float speed, float elevationDeg, float g )
{
	return g > 0.0f ? speed * speed * sinf( 2.0f * elevationDeg * kDegToRad ) / g : 0.0f;
}

float GravityScale( float svGravity ) { return svGravity > 0.0f ? kRealGravity / svGravity : 1.0f; }

V3 BounceVelocity( const V3 &vIn, const V3 &n )
{
	const bool floor = n.z > kFloorNormalZ;
	const float keep = floor ? kFloorTangentKeep : kWallTangentKeep;
	const float e = floor ? kFloorRestitution : kWallRestitution;
	const float vn = Dot( vIn, n );
	const V3 vt = { vIn.x - n.x * vn, vIn.y - n.y * vn, vIn.z - n.z * vn };
	return { vt.x * keep - n.x * vn * e, vt.y * keep - n.y * vn * e, vt.z * keep - n.z * vn * e };
}

V3 PreClipVelocity( const V3 &vIn, const V3 &n )
{
	const float keep = n.z > kFloorNormalZ ? kFloorTangentKeep : kWallTangentKeep;
	const float vn = Dot( vIn, n );
	return { ( vIn.x - n.x * vn ) * keep + n.x * vn, ( vIn.y - n.y * vn ) * keep + n.y * vn, ( vIn.z - n.z * vn ) * keep + n.z * vn };
}

float BounceFriction( const V3 &n ) { return 1.0f - ( n.z > kFloorNormalZ ? kFloorRestitution : kWallRestitution ); }

float RollAvelocity( float groundSpeed )
{
	if( !( groundSpeed > 0.0f ))
		return 0.0f;
	const float dps = groundSpeed / kRollRadius / kDegToRad;
	return dps > kMaxRollDegPerSec ? kMaxRollDegPerSec : dps;
}

float ShakeAmplitudeAt( float distance, const Def &d )
{
	if( !( d.shakeRadius > 0.0f ) || !( d.shakeAmplitude > 0.0f ))
		return 0.0f;
	if( !( distance > 0.0f ))
		return d.shakeAmplitude;	// negative, zero and NaN: the centre
	if( distance >= d.shakeRadius )
		return 0.0f;
	return d.shakeAmplitude * ( 1.0f - distance / d.shakeRadius );
}

unsigned short ShakeFixed( float value, float scale )
{
	const float v = value * scale;
	if( !( v > 0.0f ))
		return 0;
	if( v >= 65535.0f )
		return 65535;
	return (unsigned short)v;
}

float BlastDamageAt( float distance, const Def &d )
{
	if( !( distance > 0.0f ))
		return d.maxDamage;	// negative, zero and NaN: the centre
	if( distance >= d.blastRadius )
		return 0.0f;
	return d.maxDamage * ( 1.0f - distance / d.blastRadius );
}

Pickup DecidePickup( bool sameTypeHeld, int heldCount, int maxCarry, bool otherTypeInGrenadeSlot, int offered )
{
	if( offered <= 0 || otherTypeInGrenadeSlot )
		return { PickupKind::Refuse, 0 };
	if( sameTypeHeld )
	{
		const int room = maxCarry - heldCount;
		if( room <= 0 )
			return { PickupKind::Refuse, 0 };
		return { PickupKind::AmmoOnly, offered < room ? offered : room };
	}
	return { PickupKind::Take, offered < maxCarry ? offered : maxCarry };
}

GiveKind DecideGive( bool sameTypeHeld, int heldCount, int maxCarry, bool otherTypeInGrenadeSlot )
{
	if( sameTypeHeld )
		return heldCount >= maxCarry ? GiveKind::IgnoreFull : GiveKind::AddOne;
	return otherTypeInGrenadeSlot ? GiveKind::DropOtherThenGive : GiveKind::GiveNew;
}

const char *PickupKindName( PickupKind k )
{
	switch( k )
	{
	case PickupKind::Take: return "take";
	case PickupKind::AmmoOnly: return "ammo-only";
	case PickupKind::Refuse: return "refuse";
	}
	return "";
}

const char *GiveKindName( GiveKind k )
{
	switch( k )
	{
	case GiveKind::GiveNew: return "give-new";
	case GiveKind::AddOne: return "add-one";
	case GiveKind::IgnoreFull: return "ignore-full";
	case GiveKind::DropOtherThenGive: return "drop-other-then-give";
	}
	return "";
}

StepOut Step( const StepIn &in )
{
	const bool phaseEnded = in.phaseLeft <= 0.0f;
	switch( in.state )
	{
	case State::Idle:
		if( in.attack && in.count >= 1 )
			return { State::PinPulling, Action::StartPullPin };
		return { State::Idle, Action::None };
	case State::PinPulling:
		if( !phaseEnded )
			return { State::PinPulling, Action::None };
		if( in.attack )
			return { State::Armed, Action::None };
		return { State::Throwing, Action::Release };	// let go during pullpin: the throw follows its end (CS)
	case State::Armed:
		if( !in.attack )
			return { State::Throwing, Action::Release };
		return { State::Armed, Action::None };
	case State::Throwing:
		if( !phaseEnded )
			return { State::Throwing, Action::None };
		if( in.switchDeferred )
			return in.count >= 1 ? StepOut{ State::Idle, Action::StartHolster } : StepOut{ State::Idle, Action::SwitchNow };
		return in.count >= 1 ? StepOut{ State::Drawing, Action::StartDraw } : StepOut{ State::Idle, Action::Retire };
	case State::Drawing:
		if( phaseEnded )
			return { State::Idle, Action::None };
		return { State::Drawing, Action::None };
	case State::Cooking:
		break;
	}
	return { State::Idle, Action::None };
}

float BusyLeft( State s, float phaseLeft )
{
	switch( s )
	{
	case State::Idle: return 0.0f;
	case State::Armed: return kArmedBusy;
	case State::PinPulling:
	case State::Throwing:
	case State::Drawing: return phaseLeft > kBusyMin ? phaseLeft : kBusyMin;	// busy until the state machine has moved on (the next frame's Step)
	case State::Cooking: break;
	}
	return 0.0f;
}

bool PinOut( State s ) { return s == State::Armed; }

const char *StateName( State s )
{
	switch( s )
	{
	case State::Idle: return "idle";
	case State::PinPulling: return "pullpin";
	case State::Armed: return "armed";
	case State::Throwing: return "throw";
	case State::Drawing: return "draw";
	case State::Cooking: return "cooking";
	}
	return "";
}

const char *ActionName( Action a )
{
	switch( a )
	{
	case Action::None: return "none";
	case Action::StartPullPin: return "start-pullpin";
	case Action::Release: return "release";
	case Action::StartDraw: return "start-draw";
	case Action::StartHolster: return "start-holster";
	case Action::SwitchNow: return "switch-now";
	case Action::Retire: return "retire";
	}
	return "";
}

int PackNet( State s ) { return (int)s; }

State NetState( int raw )
{
	if( raw < (int)State::Idle || raw > (int)State::Drawing )	// the reserved Cooking is never read back
		return State::Idle;
	return (State)raw;
}
}
