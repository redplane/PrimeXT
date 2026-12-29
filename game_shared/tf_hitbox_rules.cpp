/*
tf_hitbox_rules.cpp - Tactical Force P15ct.9: see tf_hitbox_rules.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hitbox_rules.h"
#include <math.h>

namespace tf_hitbox_rules
{
int SkipLastBox( const int *groups, int count )
{
	if( !groups || count <= 0 )
		return 0;
	return groups[count - 1] == kHitShield ? 1 : 0;
}

bool ShieldBoxNotLast( const int *groups, int count )
{
	if( !groups || count <= 1 )
		return false;
	for( int i = 0; i < count - 1; i++ )
		if( groups[i] == kHitShield )
			return true;
	return false;
}

bool SegmentMeetsCylinder( const float a[3], const float b[3], const float origin[3], float radius, float zMin, float zMax )
{
	// the slab of z first, as a parameter interval of the segment
	float t0 = 0.0f, t1 = 1.0f;
	const float lo = origin[2] + zMin, hi = origin[2] + zMax;
	const float dz = b[2] - a[2];
	if( fabsf( dz ) < 1e-9f )
	{
		if( a[2] < lo || a[2] > hi )
			return false;
	}
	else
	{
		float ta = ( lo - a[2] ) / dz, tb = ( hi - a[2] ) / dz;
		if( ta > tb ) { const float t = ta; ta = tb; tb = t; }
		if( ta > t0 ) t0 = ta;
		if( tb < t1 ) t1 = tb;
		if( t0 > t1 )
			return false;
	}
	// then the circle: the closest approach of the horizontal segment piece [t0, t1] to the axis
	const float px = a[0] - origin[0], py = a[1] - origin[1];
	const float dx = b[0] - a[0], dy = b[1] - a[1];
	const float dd = dx * dx + dy * dy;
	float t = 0.0f;
	if( dd > 1e-12f )
		t = -( px * dx + py * dy ) / dd;
	if( t < t0 ) t = t0;
	if( t > t1 ) t = t1;
	const float cx = px + dx * t, cy = py + dy * t;
	return cx * cx + cy * cy <= radius * radius;
}

BoxClass ClassOf( int group )
{
	if( group == kHitShield )
		return BoxClass::Shield;
	if( group >= 4 && group <= 7 )
		return BoxClass::Limb;
	return BoxClass::Core;
}
}
