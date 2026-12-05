/*
tf_aim_distance.cpp - Tactical Force P15ad: the dev aim-distance tool, the pure part (see tf_aim_distance.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_aim_distance.h"
#include <math.h>
#include <stdio.h>

namespace tf_aim_distance
{
Mode ModeFromCvar( float value )
{
	if( !( value > 0.0f ))
		return Mode::Off;	// 0, negative and NaN
	return value >= 1.5f && value < 2.5f ? Mode::Barrel : Mode::Eye;
}

Source SourceFor( tf_weapon_registry::WeaponClass weaponClass, bool hasWeapon, bool hasMuzzleCapture, int muzzleAgeFrames )
{
	using tf_weapon_registry::WeaponClass;
	if( !hasWeapon || weaponClass == WeaponClass::Grenade || weaponClass == WeaponClass::Equipment )
		return Source::Hand;
	if( !hasMuzzleCapture || muzzleAgeFrames < 0 || muzzleAgeFrames > kMaxMuzzleAgeFrames )
		return Source::Hand;
	return Source::Muzzle;
}

const char *SourceName( Source s ) { return s == Source::Muzzle ? "muzzle" : "hand"; }

V3 HandPoint( const V3 &eye, const V3 &forward, const V3 &right, const V3 &up )
{
	return { eye.x + forward.x * kHandForward + right.x * kHandRight + up.x * kHandUp,
		eye.y + forward.y * kHandForward + right.y * kHandRight + up.y * kHandUp,
		eye.z + forward.z * kHandForward + right.z * kHandRight + up.z * kHandUp };
}

float UnitsToMeters( float units ) { return units * kMetersPerUnit; }

int FormatReadout( char *out, int outSize, bool hit, float units )
{
	if( !out || outSize <= 0 )
		return 0;
	int n;
	if( hit && units >= 0.0f && isfinite( units ))
		n = snprintf( out, outSize, "%d Unit - %.2f meter", (int)lroundf( units ), UnitsToMeters( units ));
	else
		n = snprintf( out, outSize, "--- Unit - --- meter" );
	out[outSize - 1] = '\0';
	if( n < 0 )
		n = 0;
	return n < outSize ? n : outSize - 1;
}

int TextTopOffset( int crosshairExtentPx )
{
	const int below = ( crosshairExtentPx > 0 ? crosshairExtentPx : 0 ) + 8;
	return below > kMinTextTop ? below : kMinTextTop;
}
}
