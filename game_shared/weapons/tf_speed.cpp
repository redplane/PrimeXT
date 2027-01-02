/*
tf_speed.cpp - Tactical Force P11p: Counter-Strike movement speed (see tf_speed.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_speed.h"
#include "tf_zombie_class.h"

namespace tf_speed
{

float PenaltyFromWeight( float kg )
{
	if( !( kg > 0.0f ))
		return 0.0f;
	return kg * kPenaltyPerKg;
}

float SpeedFromPenalty( float penalty )
{
	if( !( penalty > 0.0f ))	// negative, zero or NaN
		return kBaseMaxSpeed;

	const float speed = kBaseMaxSpeed - penalty;	// +inf gives -inf
	if( !( speed > kMinMaxSpeed ))
		return kMinMaxSpeed;
	return speed;
}

float ZoomPenalty( float weightPenalty )
{
	const float top = SpeedFromPenalty( weightPenalty );
	const float penalty = top - ZoomedSpeed( top );
	return penalty > 0.0f ? penalty : 0.0f;
}

bool IsFrozenSpeed( float v )
{
	return v > 0.0f && v <= kFrozenReadLimit;
}

static float SafeFactor( float f )
{
	return ( f > 0.0f && f < 3.0e38f ) ? f : 1.0f;	// NaN, zero, negative, +inf count as 1
}

SpeedFactors FactorsFromKey( const char *value )
{
	return ( value && value[0] == '1' && value[1] == '\0' ) ? kGhostFactors : kPlainFactors;
}

float GhostFactorFromKey( const char *value )
{
	return FactorsFromKey( value ).run;
}

SpeedFactors FactorsFromKeys( const char *ghostValue, const char *zombieValue )
{
	const SpeedFactors ghost = FactorsFromKey( ghostValue );
	if( ghost.run != kPlainFactors.run || ghost.crouch != kPlainFactors.crouch )
		return ghost;
	bool inSkill = false;
	const tf_zombie_class::Def *z = tf_zombie_class::FromPhysKey( zombieValue, inSkill );
	if( !z )
		return kPlainFactors;
	const float speed = ( inSkill && z->skill.speed > z->runSpeed ) ? z->skill.speed : z->runSpeed;
	return { speed / kBaseMaxSpeed, z->crouchFactor };
}

SpeedFactors FactorsFromKeys( const char *ghostValue, const char *zombieValue, const char *staggerValue )
{
	SpeedFactors f = FactorsFromKeys( ghostValue, zombieValue );
	if( f.run == kPlainFactors.run && f.crouch == kPlainFactors.crouch )	// no ghost, no zombie: the stagger key means nothing
		return f;
	const SpeedFactors ghost = FactorsFromKey( ghostValue );
	if( ghost.run != kPlainFactors.run || ghost.crouch != kPlainFactors.crouch )	// a ghost is never staggered
		return f;
	if( staggerValue && staggerValue[0] == '1' && staggerValue[1] == '\0' )
	{
		f.run *= kZombieStaggerRunFactor;
		f.crouch *= kZombieStaggerRunFactor;
	}
	return f;
}

float CrouchMoveScale( float maxspeed, SpeedFactors f )
{
	if( !( maxspeed > 0.0f ) || IsFrozenSpeed( maxspeed ))	// no limit, NaN, negative, or the plant / defuse freeze
		return kCrouchFactor;
	const float run = SafeFactor( f.run ), crouch = SafeFactor( f.crouch );
	const float scale = kMinCrouchSpeed * crouch / maxspeed;
	if( scale >= 1.0f )
		return 1.0f;
	const float floorScale = kCrouchFactor * crouch / run;	// the plain 0.333 for plain factors (bit-identical)
	return scale > floorScale ? scale : floorScale;
}

float WalkCommandScale( float inputMagnitude, float walkTop )
{
	if( !( walkTop > 0.0f ) || walkTop > 3.0e38f )	// NaN, zero, negative, +inf: no cap to apply
		return 1.0f;
	if( !( inputMagnitude > walkTop ) || inputMagnitude > 3.0e38f )	// no input, NaN, within the walk, +inf: nothing to normalise
		return 1.0f;
	return walkTop / inputMagnitude;
}

bool FootstepHeard( bool onLadder, float speed2d )
{
	return onLadder || speed2d > kRunThreshold;	// NaN compares false
}

float CrouchCommandScale( float maxspeed, float inputMagnitude, SpeedFactors f )
{
	const float plain = CrouchMoveScale( maxspeed, f );
	if( !( maxspeed > 0.0f ) || maxspeed > 3.0e38f || IsFrozenSpeed( maxspeed ))	// no limit, NaN, negative, +inf, or the plant / defuse freeze
		return plain;
	if( !( inputMagnitude > 0.0f ) || inputMagnitude > 3.0e38f )	// no input, NaN, negative, +inf: nothing to normalise
		return plain;
	const float top = maxspeed * plain;	// the crouch top speed (49.1 u/s for every maxspeed above it)
	const float walk = kMinMaxSpeed < maxspeed ? kMinMaxSpeed : maxspeed;
	const float full = walk * kCrouchFullInput;
	const float target = inputMagnitude >= full ? top : top * inputMagnitude / full;
	return target / inputMagnitude;
}

float EffectiveMaxSpeed( bool alive, bool observing, bool hasActiveWeapon, float weaponPenalty, bool frozen, float speedFactor )
{
	if( !alive || observing )
		return 0.0f;
	if( frozen )
		return kFrozenSpeed;
	return SpeedFromPenalty( hasActiveWeapon ? weaponPenalty : 0.0f ) * SafeFactor( speedFactor );
}

}
