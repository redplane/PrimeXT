/*
tf_npc_aim.cpp - Tactical Force P14d: the NPC aim error (see tf_npc_aim.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_aim.h"
#include <math.h>

namespace tf_npc_aim
{
namespace
{
float Clamp01( float v )
{
	if( !( v == v ) || v < 0.0f ) return 0.0f;
	return v > 1.0f ? 1.0f : v;
}
const float kPi = 3.14159265358979f;
}

float ClampPercent( float p )
{
	if( !( p == p ) || p < 0.0f ) return 0.0f;
	return p > 100.0f ? 100.0f : p;
}

float CurrentAccuracy( float minAcc, float maxAcc, float aimTime, float aimInTime )
{
	float lo = ClampPercent( minAcc ), hi = ClampPercent( maxAcc );
	if( lo > hi )
	{
		const float t = lo;
		lo = hi;
		hi = t;
	}
	if( !( aimInTime > 0.0f ))
		return hi;
	return lo + ( hi - lo ) * Clamp01( aimTime / aimInTime );
}

float ConeHalfAngleDeg( float accuracy )
{
	return kMaxDeviationDeg * ( 1.0f - ClampPercent( accuracy ) / 100.0f );
}

tf_nav::Vec3 Deviate( const tf_nav::Vec3 &axis, float accuracy, float rollA, float rollB )
{
	return DeviateByCone( axis, ConeHalfAngleDeg( accuracy ), rollA, rollB );
}

tf_nav::Vec3 DeviateByCone( const tf_nav::Vec3 &axis, float coneDeg, float rollA, float rollB )
{
	const float len = sqrtf( axis.x * axis.x + axis.y * axis.y + axis.z * axis.z );
	if( !( len > 1e-6f ))
		return tf_nav::MakeVec3( 1.0f, 0.0f, 0.0f );
	const tf_nav::Vec3 a = tf_nav::MakeVec3( axis.x / len, axis.y / len, axis.z / len );
	const float cone = coneDeg * kPi / 180.0f;
	if( !( cone > 0.0f ))
		return a;

	// an orthonormal pair perpendicular to the axis
	const tf_nav::Vec3 helper = fabsf( a.z ) < 0.9f ? tf_nav::MakeVec3( 0.0f, 0.0f, 1.0f ) : tf_nav::MakeVec3( 1.0f, 0.0f, 0.0f );
	tf_nav::Vec3 u = tf_nav::MakeVec3( a.y * helper.z - a.z * helper.y, a.z * helper.x - a.x * helper.z, a.x * helper.y - a.y * helper.x );
	const float ul = sqrtf( u.x * u.x + u.y * u.y + u.z * u.z );
	u = tf_nav::MakeVec3( u.x / ul, u.y / ul, u.z / ul );
	const tf_nav::Vec3 v = tf_nav::MakeVec3( a.y * u.z - a.z * u.y, a.z * u.x - a.x * u.z, a.x * u.y - a.y * u.x );

	const float angle = cone * sqrtf( Clamp01( rollA ));	// uniform over the disc of the cone
	const float phi = 2.0f * kPi * Clamp01( rollB );
	const float s = sinf( angle ), c = cosf( angle ), cp = cosf( phi ), sp = sinf( phi );
	const tf_nav::Vec3 r = tf_nav::MakeVec3( a.x * c + ( u.x * cp + v.x * sp ) * s, a.y * c + ( u.y * cp + v.y * sp ) * s, a.z * c + ( u.z * cp + v.z * sp ) * s );
	const float rl = sqrtf( r.x * r.x + r.y * r.y + r.z * r.z );
	return tf_nav::MakeVec3( r.x / rl, r.y / rl, r.z / rl );
}

float AdvanceAimTime( float aimTime, float dt, bool enemyVisibleInCone, bool selfStill, float sinceSeen )
{
	if( !( aimTime > 0.0f )) aimTime = 0.0f;
	if( sinceSeen >= kLostSightReset )
		return 0.0f;
	if( enemyVisibleInCone && selfStill && dt > 0.0f )
		return aimTime + dt;
	return aimTime;
}

float PitchToward( float dz, float horiz, float maxDeg )
{
	if( !isfinite( dz ) || !isfinite( horiz ) || !isfinite( maxDeg ) || maxDeg < 0.0f )
		return 0.0f;
	const float deg = -atan2f( dz, horiz < 0.0f ? 0.0f : horiz ) * 57.29578f;
	return deg > maxDeg ? maxDeg : ( deg < -maxDeg ? -maxDeg : deg );
}
}
