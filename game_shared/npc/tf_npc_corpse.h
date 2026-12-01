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

// The failsafe starts the count when the animation did not end in time.
inline bool CorpseFailsafeDue( float now, float failsafeAt, bool armed )
{
	return !armed && failsafeAt > 0.0f && now >= failsafeAt;
}
}
