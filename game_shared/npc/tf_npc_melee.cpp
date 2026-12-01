/*
tf_npc_melee.cpp - Tactical Force P14r: the zombie's bare-hand attacks (see tf_npc_melee.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_melee.h"
#include <math.h>

namespace tf_npc_melee
{
const Spec &SpecOf( Attack a )
{
	static const Spec none = { 0.0f, 0.0f, 0.0f };
	switch( a )
	{
	case Attack::Primary: return kPrimary;
	case Attack::Secondary: return kSecondary;
	default: return none;
	}
}

Attack Choose( float reachDist, bool primaryReady, bool secondaryReady, float roll )
{
	if( !( reachDist == reachDist ) || reachDist < 0.0f )
		return Attack::None;
	if( secondaryReady && reachDist <= kSecondary.reach && roll == roll && roll < kSecondaryChance )
		return Attack::Secondary;
	if( primaryReady && reachDist <= kPrimary.reach )
		return Attack::Primary;
	return Attack::None;
}

bool Ready( float now, float nextAt )
{
	return now == now && nextAt == nextAt && now >= nextAt;
}

float ReachDistance( const tf_nav::Vec3 &eye, const tf_nav::Vec3 &boxMin, const tf_nav::Vec3 &boxMax )
{
	auto axis = []( float p, float lo, float hi ) -> float
	{
		if( hi < lo ) { const float t = lo; lo = hi; hi = t; }
		return p < lo ? lo - p : ( p > hi ? p - hi : 0.0f );
	};
	const float dx = axis( eye.x, boxMin.x, boxMax.x );
	const float dy = axis( eye.y, boxMin.y, boxMax.y );
	const float dz = axis( eye.z, boxMin.z, boxMax.z );
	return sqrtf( dx * dx + dy * dy + dz * dz );
}

const char *AttackName( Attack a )
{
	switch( a )
	{
	case Attack::Primary: return "primary";
	case Attack::Secondary: return "secondary";
	default: return "none";
	}
}
}
