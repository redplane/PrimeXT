/*
tf_rate_of_fire.cpp - Tactical Force P15x: rate of fire range, pick and shot interval (pure, shared by both DLLs)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_rate_of_fire.h"
#include "weapons/aug_a1.h"

namespace tf_rate_of_fire
{
Range MakeRange( int minRpm, int maxRpm )
{
	if( minRpm <= 0 || maxRpm <= 0 )
		return kNone;
	if( minRpm > kMaxRpm )
		minRpm = kMaxRpm;
	if( maxRpm > kMaxRpm )
		maxRpm = kMaxRpm;
	if( minRpm > maxRpm )
	{
		const int t = minRpm;
		minRpm = maxRpm;
		maxRpm = t;
	}
	return { minRpm, maxRpm };
}

int Pick( const Range &r, int roll )
{
	if( !IsDefined( r ))
		return 0;
	if( roll < r.minRpm )
		return r.minRpm;
	if( roll > r.maxRpm )
		return r.maxRpm;
	return roll;
}

bool NeedsPick( const Range &r, int current )
{
	return IsDefined( r ) && current == 0;
}

int FromState( const Range &r, int raw )
{
	if( !IsDefined( r ) || raw <= 0 )
		return 0;
	return Pick( r, raw );
}

float IntervalFor( int rpm )
{
	return rpm > 0 ? 60.0f / (float)rpm : 0.0f;
}

float ShotInterval( int rpm, float fallback )
{
	return rpm > 0 ? IntervalFor( rpm ) : fallback;
}

Range RangeFor( int weaponId )
{
	if( weaponId == WEAPON_AUGA1 )
		return MakeRange( AUGA1_MIN_RPM, AUGA1_MAX_RPM );
	return kNone;
}
}
