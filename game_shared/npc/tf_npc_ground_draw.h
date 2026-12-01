/*
tf_npc_ground_draw.h - Tactical Force P14n: the pure rules of the draw-only NPC grounding and contact shadow

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <math.h>
#include <string.h>
#include <ctype.h>

namespace tf_npc_ground
{
constexpr float kMaxSnap = 18.0f;		// one stair step
constexpr float kSnapRate = 160.0f;		// u/s the drawn offset moves toward its target
constexpr float kMinGap = 0.5f;
constexpr float kMaxZSpeed = 200.0f;		// not while falling or jumping
constexpr float kGaitRootWeight = 1.0f;		// the root bone weight in an NPC legs layer: 1, because the root carries the HEIGHT (idle1 30, standing_mp5 26.8, the reload kneel down to 4) and 0.5 sank the reload
constexpr float kShadowMinNormalZ = 0.7071f;	// no contact shadow on a floor steeper than 45 degrees

// "models/npc/" prefix, case-insensitive; nullptr -> false
inline bool IsNpcModel( const char *modelName )
{
	static const char prefix[] = "models/npc/";
	if( !modelName ) return false;
	for( size_t i = 0; i < sizeof( prefix ) - 1; i++ )
	{
		if( !modelName[i] ) return false;
		char c = modelName[i] == '\\' ? '/' : (char)tolower( (unsigned char)modelName[i] );
		if( c != prefix[i] ) return false;
	}
	return true;
}

// gap = distance from the origin down to the floor under it
inline float TargetOffset( float gap, float zSpeed )
{
	if( !isfinite( gap ) || !isfinite( zSpeed )) return 0.0f;
	if( gap <= kMinGap || gap > kMaxSnap ) return 0.0f;
	if( fabsf( zSpeed ) >= kMaxZSpeed ) return 0.0f;
	return -gap;
}

inline float StepOffset( float current, float target, float dt )
{
	if( !isfinite( current )) current = 0.0f;
	if( !isfinite( target ) || !isfinite( dt ) || dt <= 0.0f ) return current;
	// a target above the current offset (the origin dropped onto the floor, or the NPC stands on it) is taken at once: the drawn height
	// is then already the floor height, so there is no pop; only the sink toward a lower floor is eased
	if( target >= current ) return target;
	const float step = kSnapRate * dt;
	return ( current - target <= step ) ? target : current - step;
}

inline bool ShadowFloorOk( float normalZ ) { return isfinite( normalZ ) && normalZ >= kShadowMinNormalZ; }
}
