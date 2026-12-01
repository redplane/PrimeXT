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

// The failsafe starts the count when the animation did not end in time.
inline bool CorpseFailsafeDue( float now, float failsafeAt, bool armed )
{
	return !armed && failsafeAt > 0.0f && now >= failsafeAt;
}
}
