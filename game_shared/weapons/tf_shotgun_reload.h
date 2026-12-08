/*
tf_shotgun_reload.h - Tactical Force P12d: the shell-by-shell shotgun reload as a pure state machine (both DLLs)
Phases (stored in CBaseWeaponContext::m_fInSpecialReload): Idle 0, Start 1 (start_reload animation), Insert 2 (one shell per
insert), After 3 (the pump, after_reload animation). Step() is evaluated once per frame before the base fire/reload checks.
Tactical Force rule (unlike CS): Fire pressed or held during an insert lets that insert finish (the shell counts), then
after_reload plays and no shot is fired; Fire during start_reload goes straight to after_reload with no shell; clicks during
after_reload are ignored, and after it a fresh press is needed to fire (the caller latches the trigger while Fire is held).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_shotgun_reload
{
enum Phase { kIdle = 0, kStart = 1, kInsert = 2, kAfter = 3 };	// = m_fInSpecialReload
enum class Anim { None, Start, Insert, After };

struct Timing { float start, insert, after, idleAfter; };	// seconds: the M3 uses { 0.55, 0.45, 1.0, 1.5 }

struct In
{
	int phase;
	bool interrupt;		// Fire was seen during the current insert
	bool fireHeld;		// IN_ATTACK is down this frame
	bool phaseDone;		// the phase deadline has passed
	int clip, maxClip, reserve;
};

struct Out
{
	int phase;
	bool interrupt;		// the new value of the interrupt flag
	bool addShell;		// move one round from the reserve into the clip
	Anim anim;		// the animation to start now (None = keep playing)
	float delay;		// the new phase length; for After -> Idle (anim None) it is the idle time to set
	bool setsAttackTime;	// next primary/secondary attack = deadline (blocks the base fire code during a phase)
	bool holdLatch;		// latch the trigger: Fire is held, a fresh press is needed
};

// maxClip >= 1 && 0 <= clip < maxClip && reserve > 0 (a full magazine or no reserve: nothing to do)
inline bool CanStart( int clip, int maxClip, int reserve )
{
	return maxClip >= 1 && clip >= 0 && clip < maxClip && reserve > 0;
}

// P13g: the whole visible reload of a shell-by-shell weapon: start + one insert per shell + the pump (after_reload)
inline float PlannedDuration( int clip, int maxClip, int reserve, const Timing &t )
{
	int n = maxClip - clip;
	if( reserve < n ) n = reserve;
	if( n < 1 ) n = 1;
	return t.start + n * t.insert + t.after;
}

inline Out Begin( const Timing &t )
{
	return Out{ kStart, false, false, Anim::Start, t.start, true, false };
}

// P15ai: startRunsToEnd = true (the M3): a pull during Start is remembered and Start finishes, then the end animation plays with no
// shell (P15ak: the XM1014 too). false (the default, the pre-P15ai behaviour, no weapon since P15ak): a pull during Start goes straight to the pump.
struct Rules { bool startRunsToEnd = false; };

inline Out Step( const In &in, const Timing &t, const Rules &rules = Rules() )
{
	switch( in.phase )
	{
	case kStart:
		if( rules.startRunsToEnd )
		{
			const bool pulled = in.interrupt || in.fireHeld;
			if( !in.phaseDone )	// Start keeps playing; the pull is remembered
				return Out{ kStart, pulled, false, Anim::None, 0.0f, false, false };
			if( pulled )		// Start is over: the end animation, no shell
				return Out{ kAfter, false, false, Anim::After, t.after, true, in.fireHeld };
		}
		else if( in.fireHeld )	// OQ-M8: straight to the pump, no shell
			return Out{ kAfter, false, false, Anim::After, t.after, true, true };
		if( !in.phaseDone )
			return Out{ kStart, false, false, Anim::None, 0.0f, false, false };
		if( CanStart( in.clip, in.maxClip, in.reserve ))
			return Out{ kInsert, false, false, Anim::Insert, t.insert, true, false };
		return Out{ kAfter, false, false, Anim::After, t.after, true, false };

	case kInsert:
		if( !in.phaseDone )	// the insert keeps playing; a press or a hold is remembered (OQ-M10)
			return Out{ kInsert, in.interrupt || in.fireHeld, false, Anim::None, 0.0f, false, false };
		{
			const bool add = in.clip < in.maxClip && in.reserve > 0;	// the insert counts, even when interrupted
			const bool stop = in.interrupt || in.fireHeld || in.clip + 1 >= in.maxClip || in.reserve - 1 <= 0;
			if( stop )
				return Out{ kAfter, false, add, Anim::After, t.after, true, in.fireHeld };
			return Out{ kInsert, false, add, Anim::Insert, t.insert, true, in.fireHeld };
		}

	case kAfter:
		if( !in.phaseDone )	// clicks are ignored (OQ-M9)
			return Out{ kAfter, false, false, Anim::None, 0.0f, false, in.fireHeld };
		return Out{ kIdle, false, false, Anim::None, t.idleAfter, false, in.fireHeld };	// held through: no shot (OQ-M10)

	case kIdle:
	default:	// any other value is repaired to Idle
		return Out{ kIdle, false, false, Anim::None, 0.0f, false, false };
	}
}

inline const char *PhaseName( int phase )
{
	switch( phase )
	{
	case kIdle: return "idle";
	case kStart: return "start";
	case kInsert: return "insert";
	case kAfter: return "after";
	}
	return "?";
}
}
