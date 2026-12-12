/*
tf_speed.cpp - Tactical Force P11p: Counter-Strike movement speed (see tf_speed.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_speed.h"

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

bool IsFrozenSpeed( float v )
{
	return v > 0.0f && v <= kFrozenReadLimit;
}

float CrouchMoveScale( float maxspeed )
{
	if( !( maxspeed > 0.0f ) || IsFrozenSpeed( maxspeed ))	// no limit, NaN, negative, or the plant / defuse freeze
		return kCrouchFactor;
	const float scale = kMinCrouchSpeed / maxspeed;
	if( scale >= 1.0f )
		return 1.0f;
	return scale > kCrouchFactor ? scale : kCrouchFactor;
}

float EffectiveMaxSpeed( bool alive, bool observing, bool hasActiveWeapon, float weaponPenalty, bool frozen )
{
	if( !alive || observing )
		return 0.0f;
	if( frozen )
		return kFrozenSpeed;
	return SpeedFromPenalty( hasActiveWeapon ? weaponPenalty : 0.0f );
}

}
