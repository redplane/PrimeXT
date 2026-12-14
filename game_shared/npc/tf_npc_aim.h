/*
tf_npc_aim.h - Tactical Force P14d: the NPC aim error (pure, no engine calls)
An NPC has a minimum and a maximum accuracy (percent). 100 % aims straight at the target, 0 % deviates up to 45 degrees in any direction.
The current accuracy rises from the minimum to the maximum while the NPC keeps its enemy in its view cone (aim-in time). The weapon spread
and the sustained-fire rule are applied on top by the caller and never cancelled by this error.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "nav/tf_nav_types.h"

namespace tf_npc_aim
{
constexpr float kMaxDeviationDeg = 45.0f;		// at 0 % accuracy
constexpr float kLostSightReset = 1.0f;			// s without sight: the aim-in time restarts

float ClampPercent( float p );				// [0, 100]; NaN -> 0
// min > max is swapped; aimInTime <= 0 (or NaN) -> max; aimTime < 0 or NaN -> 0
float CurrentAccuracy( float minAcc, float maxAcc, float aimTime, float aimInTime );
float ConeHalfAngleDeg( float accuracy );		// 45 x ( 1 - accuracy / 100 )
// A direction inside the cone around `axis` (any length, normalised inside; a zero axis gives +X). rollA picks the radius (0..1, uniform over
// the disc of the cone), rollB the direction around the axis (0..1). Unit result, angle to the axis <= ConeHalfAngleDeg( accuracy ).
tf_nav::Vec3 Deviate( const tf_nav::Vec3 &axis, float accuracy, float rollA, float rollB );
// P15bb.3: the same disc sampling with the cone half-angle given in degrees (Deviate = DeviateByCone( ConeHalfAngleDeg( accuracy ) ), bit for bit)
tf_nav::Vec3 DeviateByCone( const tf_nav::Vec3 &axis, float coneDeg, float rollA, float rollB );
// Q16: grows while the enemy is visible inside the view cone and the NPC stands still; pauses while it is hidden for < 1 s, outside the
// cone or while the NPC moves; resets to 0 once it has not been seen for kLostSightReset seconds. Never negative.
float AdvanceAimTime( float aimTime, float dt, bool enemyVisibleInCone, bool selfStill, float sinceSeen );

// P14n: the pitch (degrees, positive = looking DOWN like v_angle) from the gun to a point dz above (negative: below) it and horiz away; clamped to +-maxDeg.
// Non-finite input -> 0. The model's firing sequences blend -45..45 and the head controller -30..30.
float PitchToward( float dz, float horiz, float maxDeg );
}
