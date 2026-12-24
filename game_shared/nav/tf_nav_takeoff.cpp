/*
tf_nav_takeoff.cpp - Tactical Force P15cb.6: when an agent on a jump link leaves the ground (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_takeoff.h"

#include <math.h>

namespace tf_nav
{
float TakeoffProbeDistance( float rise, bool crouchJump, float gravity, float runSpeed )
{
	if( gravity < 100.0f ) gravity = 800.0f;
	const float v = 268.3f;			// the jump speed of the player (playermove: sqrt( 2 x 800 x 45 )), the same at any gravity
	const float apex = v * v / ( 2.0f * gravity );
	float r = rise - ( crouchJump ? 18.0f : 0.0f );
	if( r <= 0.0f ) return kTakeoffProbe;
	if( r > apex * 0.97f ) r = apex * 0.97f;
	const float t = ( v - sqrtf( v * v - 2.0f * gravity * r )) / gravity;		// the time the legs need to lift the feet by r
	float d = 16.0f + runSpeed * t;
	if( d < kTakeoffProbe ) d = kTakeoffProbe;
	if( d > 72.0f ) d = 72.0f;
	return d;
}

bool TakeoffNow( float horizDist, bool wallAhead, bool clearAbove )
{
	if( horizDist <= kTakeoffNear )
		return true;
	return wallAhead && clearAbove;
}

#ifdef TF_DEV_TESTS
static bool s_legacyJump = false;
void SetLegacyJumpStyle( bool on ) { s_legacyJump = on; }
#endif

bool LinkNeedsCrouchJump( float rise )
{
#ifdef TF_DEV_TESTS
	if( s_legacyJump )
		return false;
#endif
	return rise > kStandJumpMax;
}

int LedgeHeights( float nodeRise, bool crouchJump, float *out, int maxOut )
{
	const float reach = crouchJump ? kJumpReachCrouch : kJumpReachStand;
	int n = 0;
	for( float h = ( nodeRise > 0.0f ? nodeRise : 0.0f ) + 2.0f; h <= reach + 0.001f && n < maxOut; h += kLedgeStep )
		if( out )
			out[n++] = h;
		else
			n++;
	return n;
}

bool TakeoffAtLedge( float gap, float trueRise, bool crouchJump, float gravity, float runSpeed )
{
	const float reach = crouchJump ? kJumpReachCrouch : kJumpReachStand;
	if( trueRise > reach )
		return false;
	return gap < TakeoffProbeDistance( trueRise, crouchJump, gravity, runSpeed );
}
}
