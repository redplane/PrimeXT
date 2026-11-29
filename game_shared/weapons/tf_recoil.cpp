/*
tf_recoil.cpp - Tactical Force P12g: shared view-kick (recoil) curve

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_recoil.h"
#include <math.h>

namespace tf_recoil
{

// ease-out rise 0 -> 1 over riseTime (slope 0 at the peak), then (1 - u)^2 down to 0 at totalTime (slope 0 at the end: no snap)
float Shape( const KickDef &d, float t )
{
	if( t < 0.0f || t >= d.totalTime )
		return 0.0f;
	if( t < d.riseTime )
	{
		const float v = 1.0f - t / d.riseTime;
		return 1.0f - v * v;
	}
	const float u = ( t - d.riseTime ) / ( d.totalTime - d.riseTime );
	const float v = 1.0f - u;
	return v * v;
}

float QuantizeAngle( float deg )
{
	return (float)( floor( (double)deg / (double)kAngleStep + 0.5 ) * (double)kAngleStep );
}

Kick Start( const KickDef &d, float unitRandom )
{
	const float r = unitRandom < -1.0f ? -1.0f : ( unitRandom > 1.0f ? 1.0f : unitRandom );
	Kick k;
	k.pitch = QuantizeAngle( d.pitch );
	k.yaw = QuantizeAngle( r * d.yawMax );
	return k;
}

bool Active( const Kick &k )
{
	return k.pitch != 0.0f || k.yaw != 0.0f;
}

void Offset( const KickDef &d, const Kick &k, float t, float &pitch, float &yaw )
{
	const float s = Shape( d, t );
	pitch = k.pitch * s;
	yaw = k.yaw * s;
	if( s == 0.0f )
		pitch = yaw = 0.0f;	// exactly +0, never -0
}

void CsKickBack( const CsKickParams &p, int shots, float unitRandomFlip, float &punchX, float &punchY, int &direction )
{
	float front, side;
	if( shots <= 1 )
	{
		front = p.upBase;
		side = p.latBase;
	}
	else
	{
		front = (float)shots * p.upMod + p.upBase;
		side = (float)shots * p.latMod + p.latBase;
	}
	punchX -= front;
	if( punchX < -p.upMax )
		punchX = -p.upMax;
	if( direction == 1 )
	{
		punchY += side;
		if( punchY > p.latMax )
			punchY = p.latMax;
	}
	else
	{
		punchY -= side;
		if( punchY < -p.latMax )
			punchY = -p.latMax;
	}
	// CS: if( !RANDOM_LONG( 0, dirChange )) m_iDirection = !m_iDirection  (one chance in dirChange + 1)
	if( unitRandomFlip * (float)( p.dirChange + 1 ) < 1.0f )
		direction = direction ? 0 : 1;
}

void CsSniperPunch( float up, float side, float &punchX, float &punchY )
{
	punchX -= up + punchX * 0.25f;
	punchY += side;
}

}
