/*
tf_reload.h - Tactical Force P11f: reload arithmetic with an optional round in the chamber (pure, no engine calls)
A weapon that can chamber a round reloads to magazine + 1 when at least one round is loaded, and to the magazine size when empty.
Shared by the server and the client prediction through CBaseWeaponContext, so both always agree.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_reload
{

constexpr bool kDefaultCanChamberRound = true;	// [human] 2026-12-04 (P15v): almost every weapon keeps a round in the chamber; M3, XM1014 and Colt Python pass false

// The loaded count a reload aims for. A no-clip weapon (maxClip < 1) -> maxClip. With a chamber and at least 1 loaded -> maxClip + 1.
// Otherwise (no chamber, or empty) -> maxClip.
inline int ReloadTarget( int maxClip, bool canChamber, int clip )
{
	if( maxClip < 1 )
		return maxClip;
	return ( canChamber && clip >= 1 ) ? maxClip + 1 : maxClip;
}

// Rounds a reload adds: clamp( target - clip, 0, reserve ). 0 for clip < 0, reserve <= 0, or clip >= target.
inline int RoundsToLoad( int maxClip, bool canChamber, int clip, int reserve )
{
	if( clip < 0 || reserve <= 0 )
		return 0;
	const int target = ReloadTarget( maxClip, canChamber, clip );
	const int need = target - clip;
	if( need <= 0 )
		return 0;
	return need < reserve ? need : reserve;
}

inline bool CanReload( int maxClip, bool canChamber, int clip, int reserve )
{
	return RoundsToLoad( maxClip, canChamber, clip, reserve ) > 0;
}

}
