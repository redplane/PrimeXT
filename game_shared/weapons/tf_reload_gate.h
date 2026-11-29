/*
tf_reload_gate.h - Tactical Force P12i: no reload during the shoot animation; an early reload is queued
The pure decision CBaseWeaponContext::ItemPostFrame runs, so the self-test drives exactly what the game runs.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <cmath>

namespace tf_reload_gate
{
// Same rule as CBaseWeaponContext::CanAttack for a countdown timer: due when less than 1 ms is left.
inline bool Due( float timeLeft ) { return std::floor( timeLeft * 1000.0 ) <= 0.0; }

struct In
{
	bool reloadHeld;	// IN_RELOAD down, the weapon has a clip and m_fInReload is 0
	bool queued;		// m_fReloadQueued
	bool animOver;		// Due( m_flShootAnimEnd )
	bool inReload;		// m_fInReload (defensive: a running reload never keeps a queue)
};
struct Out
{
	bool queued;		// the new m_fReloadQueued
	bool startReload;	// call Reload() now
	bool newlyQueued;	// log "queued" (0 -> 1)
	bool fromQueue;		// the start comes from the queue (log "start")
};

inline Out Decide( const In &in )
{
	if( in.inReload )
		return { false, false, false, false };
	if( !in.reloadHeld && !in.queued )
		return { false, false, false, false };
	if( !in.animOver )
		return { true, false, in.reloadHeld && !in.queued, false };	// wait; several presses are one queue
	return { false, true, false, in.queued };				// start now, as if R were pressed now
}

// The automatic reload of an empty weapon (no fire button down) waits for the last-round animation as well.
inline bool AutoReloadDue( int clip, bool noAutoReloadFlag, bool cycleOver, bool animOver )
{
	return clip == 0 && !noAutoReloadFlag && cycleOver && animOver;
}
}
