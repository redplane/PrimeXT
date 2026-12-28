/*
tf_npc_corpse.h - Tactical Force P14h: when an NPC's corpse is removed (engine-free, header only)
The corpse is removed tf_npc_corpse_time seconds (default 15, 0 keeps it) after its death animation ends; if the animation never ends,
the count starts at the latest kCorpseFailsafe seconds after death.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <math.h>

namespace tf_npc
{
constexpr float kDefaultCorpseTime = 15.0f;	// [human 2026-12-01] seconds after the death animation ends
constexpr float kMaxCorpseTime = 3600.0f;
constexpr float kCorpseFailsafe = 5.0f;		// the count starts at the latest this long after death

// NaN or < 0 -> 0 (keep); > kMaxCorpseTime -> kMaxCorpseTime
inline float ClampCorpseTime( float seconds )
{
	if( !( seconds == seconds ) || seconds < 0.0f )
		return 0.0f;
	return seconds > kMaxCorpseTime ? kMaxCorpseTime : seconds;
}

// The time the corpse is removed, or -1 when it stays (the clamped setting is 0).
inline float CorpseRemoveAt( float animEndTime, float seconds )
{
	const float s = ClampCorpseTime( seconds );
	return s > 0.0f ? animEndTime + s : -1.0f;
}

// P14o: a dead human NPC ends on the floor under it (never hanging, never sunk). gap = origin height above the floor straight below it.
constexpr float kCorpseGroundTol = 0.5f;
constexpr float kCorpseFallAccel = 800.0f;	// u/s^2 of the fall of a body that hangs on a box edge
constexpr float kCorpseMaxDrop = 2048.0f;

constexpr float kCorpseBoneRadius = 3.5f;	// the body thickness around a bone origin (a lying back is about this far above the floor)
constexpr float kCorpseIgnoreSink = 24.0f;	// a bone this far below the floor trace is inside a wall or under an overhang: not counted
constexpr float kCorpseMaxRestMove = 48.0f;	// the most the final settle moves a body up or down to make it rest

inline bool CorpseGrounded( float gap )
{
	return gap == gap && gap >= -kCorpseGroundTol && gap <= kCorpseGroundTol;
}

// One step of the fall: the distance to move DOWN this frame (negative: raise a sunk body at once). speed is the fall speed (u/s), kept between calls.
// Grounded or non-finite input -> 0 and speed 0. Never moves further than the gap.
inline float CorpseFallStep( float gap, float &speed, float dt )
{
	if( !( gap == gap ) || !( dt == dt ) || CorpseGrounded( gap ) || dt <= 0.0f )
	{
		speed = 0.0f;
		return 0.0f;
	}
	if( gap < 0.0f )
	{
		speed = 0.0f;
		return gap;
	}
	speed += kCorpseFallAccel * dt;
	const float step = speed * dt;
	return step < gap ? step : gap;
}

// The move DOWN (negative: UP) that makes the lowest point of the body touch what is under it, given its clearance (see CNpcBase::BodyRestClearance).
// Within the grounded tolerance, NaN or no clearance (>= 9000) -> 0; clamped to +-kCorpseMaxRestMove.
inline float CorpseRestMove( float clearance )
{
	if( !( clearance == clearance ) || clearance >= 9000.0f || CorpseGrounded( clearance ))
		return 0.0f;
	return clearance > kCorpseMaxRestMove ? kCorpseMaxRestMove : ( clearance < -kCorpseMaxRestMove ? -kCorpseMaxRestMove : clearance );
}

// P15cq.2a: the body origin that puts the BOTTOM of the body's box on the floor a hull rests on. A hull trace returns the hull's centre; the floor is hullHalf (36 u standing hull, 18 u head
// hull) below it and the origin is -minsZ above the floor (0 for a feet origin, 36 / 18 for a centred one). Before, the origin was the hull centre minus the box centre, which left a
// feet-origin body 17.5 u above the lower floor after a relocation.
inline float CorpseHullHalfHeight( bool headHull ) { return headHull ? 18.0f : 36.0f; }
inline float CorpseOriginOnHull( float hullCentreZ, float hullHalf, float minsZ ) { return hullCentreZ - hullHalf - minsZ; }

// The failsafe starts the count when the animation did not end in time.
inline bool CorpseFailsafeDue( float now, float failsafeAt, bool armed )
{
	return !armed && failsafeAt > 0.0f && now >= failsafeAt;
}

// P15o phase B: a body on a support too thin for its lying footprint (a narrow ledge, rail, wall trim) must not stay there. The footprint is sampled at
// Two tests, both must pass. Hull: 5 samples with the engine hull (the server drops the body's own box, shifted, up to 28 u: a line would miss a player-clip brush, the invisible top of a
// crate): the box where it is, shifted 32 u along the body axis both ways and 24 u to each side. A sample is supported when the box comes to rest not more
// than kCorpseSupportTol below the body (a stair step, a ramp end pass; a drop does not). The head and feet beyond the +-32 may overhang.
constexpr int kCorpseSamples = 5;
constexpr int kCorpseMinSupported = 5;		// of 5: all of them (a body half over an edge is pushed off, it never hangs)
constexpr float kCorpseSupportTol = 20.0f;
constexpr float kCorpseSlideSpeed = 140.0f;	// u/s, the push toward the air side
constexpr int kCorpseMaxSlideTries = 8;
constexpr float kCorpseSlideFailsafe = 2.0f;	// s: still on the strip after this -> moved off at once

// i = 0..4: along the axis -32, +32, the centre (2), across -24, +24
inline void CorpseSampleOffset( int i, float &along, float &across )
{
	static const float a[kCorpseSamples] = { -32.0f, 32.0f, 0.0f, 0.0f, 0.0f };
	static const float c[kCorpseSamples] = { 0.0f, 0.0f, 0.0f, -24.0f, 24.0f };
	if( i < 0 || i >= kCorpseSamples ) { along = across = 0.0f; return; }
	along = a[i];
	across = c[i];
}

// the same 5 samples for the line test of the visible surface (the edge of an awning or of a wall top has no hull of its own that reaches 32 u): the
// centre, 16 u along the axis both ways, 12 u to each side
inline void CorpseLineOffset( int i, float &along, float &across )
{
	static const float a[kCorpseSamples] = { -16.0f, 16.0f, 0.0f, 0.0f, 0.0f };
	static const float c[kCorpseSamples] = { 0.0f, 0.0f, 0.0f, -12.0f, 12.0f };
	if( i < 0 || i >= kCorpseSamples ) { along = across = 0.0f; return; }
	along = a[i];
	across = c[i];
}

inline bool CorpseSampleSupported( float floorZ, float restZ )
{
	return floorZ == floorZ && restZ == restZ && floorZ >= restZ - kCorpseSupportTol;
}

inline int CorpseSupportCount( const float *floorZ, int n, float restZ )
{
	if( !floorZ || n <= 0 )
		return 0;
	int k = 0;
	for( int i = 0; i < n; i++ )
		if( CorpseSampleSupported( floorZ[i], restZ ))
			k++;
	return k;
}

inline bool CorpseSupported( const float *floorZ, int n, float restZ )
{
	if( !floorZ || n != kCorpseSamples || !CorpseSampleSupported( floorZ[2], restZ ))
		return false;
	return CorpseSupportCount( floorZ, n, restZ ) >= kCorpseMinSupported;
}

// The horizontal unit direction toward the unsupported samples (the way the body overhangs); when they cancel out, toward the lowest one; false when all are supported or only the centre is unsupported.
inline bool CorpseSlideDir( const float *floorZ, int n, float restZ, float yawDeg, float &dx, float &dy )
{
	dx = dy = 0.0f;
	if( !floorZ || n != kCorpseSamples || !( yawDeg == yawDeg ))
		return false;
	const float r = yawDeg * 3.14159265f / 180.0f;
	const float cs = cosf( r ), sn = sinf( r );
	float sx = 0.0f, sy = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		if( CorpseSampleSupported( floorZ[i], restZ ))
			continue;
		float al, ac;
		CorpseSampleOffset( i, al, ac );
		sx += al * cs - ac * sn;
		sy += al * sn + ac * cs;
	}
	float len = sqrtf( sx * sx + sy * sy );
	if( !( len > 1e-3f ))
	{
		// the overhangs cancel out (both ends over air): go toward the lowest unsupported sample
		int low = -1;
		for( int i = 0; i < n; i++ )
			if( !CorpseSampleSupported( floorZ[i], restZ ) && ( low < 0 || !( floorZ[i] >= floorZ[low] )))
				low = i;
		if( low < 0 )
			return false;
		float al, ac;
		CorpseSampleOffset( low, al, ac );
		sx = al * cs - ac * sn;
		sy = al * sn + ac * cs;
		len = sqrtf( sx * sx + sy * sy );
		if( !( len > 1e-3f ))
			return false;
	}
	dx = sx / len;
	dy = sy / len;
	return true;
}

inline float CorpseSlideStep( float speed, float dt )
{
	if( !( speed == speed ) || !( dt == dt ) || dt <= 0.0f )
		return 0.0f;
	return ( speed + kCorpseFallAccel * dt ) * dt;
}
}
