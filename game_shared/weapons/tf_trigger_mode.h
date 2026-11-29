/*
tf_trigger_mode.h - Tactical Force P12i: firing modes (Semi / Full-Auto) as pure data and pure decisions
A weapon type states the modes it supports (a mask of single-bit flags) and its default; every weapon instance holds exactly one current
mode, always inside the mask. The name is "trigger mode" in code (tf_accuracy::FireMode already means primary / secondary attack).
Networked in weapon_data_t.m_iWeaponState, which is 2 bits in delta.lst: a third mode flag (for example Burst = 4) must widen that
field there first.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>

namespace tf_trigger
{
enum TriggerMode : uint8_t			// single-bit flags; further modes take the next free bit
{
	kNone     = 0,				// never a valid current mode
	kSemi     = 1u << 0,			// one shot per fresh press
	kFullAuto = 1u << 1,			// a held Fire repeats at the cycle time
};
using ModeMask = uint8_t;			// a combination of TriggerMode flags
constexpr ModeMask kKnownModes = kSemi | kFullAuto;

struct ModeDef { ModeMask supported; TriggerMode defaultMode; };	// fixed per weapon type

constexpr bool IsSingleKnownMode( int v ) { return v != 0 && ( v & ( v - 1 )) == 0 && ( v & ~(int)kKnownModes ) == 0; }
constexpr bool IsSupported( const ModeDef &d, int v ) { return IsSingleKnownMode( v ) && ( v & d.supported ) == v; }
constexpr bool IsValidDef( const ModeDef &d ) { return d.supported != 0 && ( d.supported & ~(int)kKnownModes ) == 0 && IsSupported( d, d.defaultMode ); }

constexpr ModeDef kSemiOnly   = { kSemi, kSemi };			// all four TF weapons
constexpr ModeDef kLegacyAuto = { kFullAuto, kFullAuto };		// a context that states nothing (the HL cycler): today's behaviour
static_assert( IsValidDef( kSemiOnly ), "P12i A3: the default mode is in the supported mask" );
static_assert( IsValidDef( kLegacyAuto ), "P12i A3: the default mode is in the supported mask" );

// A2, set path: returns the new current mode; `accepted` false (and the current mode returned unchanged) for 0, two flags, an unknown
// flag or a flag outside the mask.
inline TriggerMode TrySet( const ModeDef &d, TriggerMode current, int requested, bool &accepted )
{
	accepted = IsSupported( d, requested );
	return accepted ? (TriggerMode)requested : current;
}

// A2, state path (save, network): a supported value is taken; anything else gives d.defaultMode and `replaced` = true.
inline TriggerMode FromState( const ModeDef &d, int raw, bool &replaced )
{
	replaced = !IsSupported( d, raw );
	return replaced ? d.defaultMode : (TriggerMode)raw;
}

inline const char *ModeName( int v )
{
	switch( v )
	{
	case kNone: return "none";
	case kSemi: return "semi";
	case kFullAuto: return "full-auto";
	}
	return "invalid";
}

// The trigger decision of CBaseWeaponContext::ItemPostFrame. The latch means "a fresh press is needed".
constexpr bool ShouldFire( TriggerMode mode, bool attackHeld, int latch, bool cycleReady )
{
	return IsSingleKnownMode( mode ) && attackHeld && cycleReady && !latch;
}

// After a PrimaryAttack call: Semi latches (one shot per click); Full-Auto keeps whatever the weapon code latched (a dry click).
constexpr int LatchAfterAttack( TriggerMode mode, int latch )
{
	return mode == kSemi ? 1 : latch;
}
}
