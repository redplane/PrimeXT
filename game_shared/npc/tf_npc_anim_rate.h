/*
tf_npc_anim_rate.h - Tactical Force P14n: the playback rate of an NPC walk or run sequence (pure)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <math.h>

namespace tf_npc
{
// wantedSpeed / groundSpeed, but a run never plays slower than runRateMin (the sprint authored for 519 u/s looked like slow motion at
// 0.41x) and a walk never faster than walkRateMax. Ground speed <= 1 or a non-finite input -> 1.
inline float LocomotionRate( float wantedSpeed, float groundSpeed, bool run, float runRateMin, float walkRateMax )
{
	if( !isfinite( wantedSpeed ) || !isfinite( groundSpeed ) || !isfinite( runRateMin ) || !isfinite( walkRateMax ) || groundSpeed <= 1.0f )
		return 1.0f;
	const float ratio = wantedSpeed / groundSpeed;
	if( run )
		return ratio < runRateMin ? runRateMin : ratio;
	return ratio > walkRateMax ? walkRateMax : ratio;
}
}
