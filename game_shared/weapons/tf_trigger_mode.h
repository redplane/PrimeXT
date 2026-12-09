/*
tf_trigger_mode.h - Tactical Force P12i: firing modes (Semi / Full-Auto) as pure data and pure decisions
A weapon type states the modes it supports (a mask of single-bit flags) and its default; every weapon instance holds exactly one current
mode, always inside the mask. The name is "trigger mode" in code (tf_accuracy::FireMode already means primary / secondary attack).
P12o adds Burst (several rounds per pull), the idle rule of the switch_fire_mode command and the burst step decision, all pure.
Networked in weapon_data_t.m_iWeaponState, which is 6 bits in delta.lst (P12o): bits 0-2 the mode flag, bit 3 the switch latch,
bits 4-5 the burst rounds left (PackNetState). A fourth mode flag must widen that field there first.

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
	kBurst    = 1u << 2,			// P12o: `rounds` rounds per pull, then the trigger latches like Semi
};
using ModeMask = uint8_t;			// a combination of TriggerMode flags
constexpr ModeMask kKnownModes = kSemi | kFullAuto | kBurst;

// P12o: a burst is `rounds` rounds per pull; the 2nd round comes `firstGap` s after the 1st, each later one `laterGap` s after the
// previous; the next pull is allowed `cycle` s after the 1st round. All zero = no burst (every older ModeDef initialiser stays valid).
struct BurstDef { uint8_t rounds = 0; float firstGap = 0.0f; float laterGap = 0.0f; float cycle = 0.0f; };

struct ModeDef { ModeMask supported; TriggerMode defaultMode; BurstDef burst = {}; };	// fixed per weapon type

constexpr bool IsSingleKnownMode( int v ) { return v != 0 && ( v & ( v - 1 )) == 0 && ( v & ~(int)kKnownModes ) == 0; }
constexpr bool IsSupported( const ModeDef &d, int v ) { return IsSingleKnownMode( v ) && ( v & d.supported ) == v; }
// rounds in [2, 3] (the net field holds 0..3 rounds left), positive gaps, the cycle covers the rounds
// P12p: the mode of a weapon taken NEW from an armoury_entity. Priority Full-Auto > Semi; a mask with neither (a Burst-only
// weapon, none exists) keeps the weapon's own default. Always returns a supported flag for a valid def.
constexpr TriggerMode ArmouryMode( const ModeDef &d )
{
	return IsSupported( d, kFullAuto ) ? kFullAuto : IsSupported( d, kSemi ) ? kSemi : d.defaultMode;
}

constexpr bool IsValidBurst( const BurstDef &b )
{
	return b.rounds >= 2 && b.rounds <= 3 && b.firstGap > 0.0f && b.laterGap > 0.0f
		&& b.cycle >= b.firstGap + ( b.rounds - 2 ) * b.laterGap;
}

// P15au.1 (human, 2026-12-10): the rounds one pull fires in Burst mode is a property of the gun type (CBasePlayerGun::BurstRounds); it is stored in the
// gun's burst table so that the timing is validated against it at compile time (IsValidBurst). The default is 3. Valid only with 2 or 3 rounds: the
// networked "burst rounds left" field is 2 bits (PackNetState, m_iWeaponState bits 4-5); a longer burst would first widen that field.
constexpr uint8_t kDefaultBurstRounds = 3;
constexpr BurstDef MakeBurst( float firstGap, float laterGap, float cycle, uint8_t rounds = kDefaultBurstRounds )
{
	return BurstDef{ rounds, firstGap, laterGap, cycle };
}
// P15au.1: the rounds one pull fires in Burst mode for this mode table; 0 when Burst is not supported.
constexpr int BurstRoundsOf( const ModeDef &d ) { return ( d.supported & kBurst ) ? d.burst.rounds : 0; }
constexpr bool SameBurst( const BurstDef &a, const BurstDef &b )
{
	return a.rounds == b.rounds && a.firstGap == b.firstGap && a.laterGap == b.laterGap && a.cycle == b.cycle;
}
static_assert( MakeBurst( 0.05f, 0.10f, 0.55f ).rounds == 3, "P15au.1: a burst that names no rounds fires 3" );
static_assert( MakeBurst( 0.075f, 0.075f, 0.55f, 2 ).rounds == 2, "P15au.1: a burst may name 2 rounds" );
constexpr bool IsValidDef( const ModeDef &d )
{
	return d.supported != 0 && ( d.supported & ~(int)kKnownModes ) == 0 && IsSupported( d, d.defaultMode )
		&& ( !( d.supported & kBurst ) || IsValidBurst( d.burst ));
}

constexpr ModeDef kSemiOnly   = { kSemi, kSemi };			// all four TF weapons
constexpr ModeDef kLegacyAuto = { kFullAuto, kFullAuto };		// a context that states nothing (the HL cycler): today's behaviour
constexpr ModeDef kFullAutoOnly = { kFullAuto, kFullAuto };	// P14v: the AK-47 (and the MAC-10): Full-Auto only, no switch; same value as kLegacyAuto, which keeps its "context states nothing" meaning
static_assert( IsValidDef( kSemiOnly ), "P12i A3: the default mode is in the supported mask" );
static_assert( IsValidDef( kLegacyAuto ), "P12i A3: the default mode is in the supported mask" );
static_assert( IsValidDef( kFullAutoOnly ), "P14v: the default mode is in the supported mask" );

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
	case kBurst: return "burst";
	}
	return "invalid";
}

// The trigger decision of CBaseWeaponContext::ItemPostFrame. The latch means "a fresh press is needed".
constexpr bool ShouldFire( TriggerMode mode, bool attackHeld, int latch, bool cycleReady )
{
	return IsSingleKnownMode( mode ) && attackHeld && cycleReady && !latch;
}

// After a PrimaryAttack call: Semi and Burst latch (one shot / one burst per click); Full-Auto keeps whatever the weapon code latched (a dry click).
constexpr int LatchAfterAttack( TriggerMode mode, int latch )
{
	return ( mode == kSemi || mode == kBurst ) ? 1 : latch;
}

// P12o HUD: the bullet icons above the ammo panel. 1 = Semi, 2 = Full-Auto, 3 = Burst, anything else nothing.
constexpr int BulletCount( int mode )
{
	return mode == kSemi ? 1 : mode == kFullAuto ? 2 : mode == kBurst ? 3 : 0;
}

// P12o cycle order: ascending bit order Semi -> Full-Auto -> Burst -> Semi, skipping unsupported modes. A single-mode mask returns
// `current` (the caller treats that as "nothing to switch"). An unsupported `current` gives the lowest supported flag.
constexpr TriggerMode NextSupported( const ModeDef &d, TriggerMode current )
{
	if( !IsSupported( d, current ))
	{
		for( int bit = 1; bit < 8; bit <<= 1 )
			if( d.supported & bit )
				return (TriggerMode)bit;
		return current;
	}
	const int index = current == kSemi ? 0 : current == kFullAuto ? 1 : 2;
	for( int step = 1; step <= 3; step++ )
	{
		const int bit = 1 << (( index + step ) % 3 );
		if( d.supported & bit )
			return (TriggerMode)bit;
	}
	return current;
}

// P12o idle rule. The first failing condition is reported, in this order.
enum class SwitchBlock : uint8_t { None = 0, Reload, Burst, Deploy, FireHeld, Cycle, Animation, SingleMode };
inline const char *SwitchBlockName( SwitchBlock b )
{
	switch( b )
	{
	case SwitchBlock::None: return "none";
	case SwitchBlock::Reload: return "reload";
	case SwitchBlock::Burst: return "burst";
	case SwitchBlock::Deploy: return "deploy";
	case SwitchBlock::FireHeld: return "fire-held";
	case SwitchBlock::Cycle: return "cycle";
	case SwitchBlock::Animation: return "animation";
	case SwitchBlock::SingleMode: return "single-mode";
	}
	return "";
}

struct IdleIn
{
	bool inReload;		// m_fInReload
	bool inSpecialReload;	// m_fInSpecialReload != 0 (M3 shell-by-shell phases)
	int burstLeft;		// m_iBurstLeft
	bool playerReady;	// the player's next attack has elapsed (deploy / draw delay, reload, the delay after a holster + deploy)
	bool primaryReady;	// CanAttack( m_flNextPrimaryAttack ): the shot / burst / bolt / pump cycle and the dry-click delay
	bool secondaryReady;	// CanAttack( m_flNextSecondaryAttack ): the AWP zoom toggle delay, the M3 pump and deploy timers
	bool shootAnimOver;	// ShootAnimOver(): the last shoot animation has played to its last frame
	bool attackHeld;	// IN_ATTACK
	bool attack2Held;	// IN_ATTACK2
};
constexpr SwitchBlock IdleBlock( const IdleIn &in )
{
	if( in.inReload || in.inSpecialReload ) return SwitchBlock::Reload;
	if( in.burstLeft > 0 ) return SwitchBlock::Burst;
	if( !in.playerReady ) return SwitchBlock::Deploy;
	if( in.attackHeld || in.attack2Held ) return SwitchBlock::FireHeld;
	if( !in.primaryReady || !in.secondaryReady ) return SwitchBlock::Cycle;
	if( !in.shootAnimOver ) return SwitchBlock::Animation;
	return SwitchBlock::None;
}

struct SwitchOut { TriggerMode mode; int latch; bool press; bool switched; SwitchBlock block; };
// bitDown = IN_ALT1 in this command; latch = the networked switch latch. press = bitDown && !latch (a held +alt1 switches once).
// press && IdleBlock != None -> block, mode unchanged; press && NextSupported == current -> SingleMode; press otherwise -> switched.
// latch out = bitDown.
constexpr SwitchOut DecideSwitch( const ModeDef &d, TriggerMode current, bool bitDown, int latch, const IdleIn &in )
{
	const bool press = bitDown && !latch;
	const int latchOut = bitDown ? 1 : 0;
	if( !press )
		return { current, latchOut, false, false, SwitchBlock::None };
	const SwitchBlock idle = IdleBlock( in );
	if( idle != SwitchBlock::None )
		return { current, latchOut, true, false, idle };
	const TriggerMode next = NextSupported( d, current );
	if( next == current )
		return { current, latchOut, true, false, SwitchBlock::SingleMode };
	return { next, latchOut, true, true, SwitchBlock::None };
}

// Burst progress, one call per weapon frame while a burst runs.
enum class BurstStep : uint8_t { Wait, Fire, EndEmpty };
constexpr BurstStep NextBurstStep( int burstLeft, bool due, int clip )
{
	return burstLeft <= 0 ? BurstStep::Wait : !due ? BurstStep::Wait : clip <= 0 ? BurstStep::EndEmpty : BurstStep::Fire;
}

// weapon_data_t.m_iWeaponState (delta.lst, 6 bits): bits 0-2 mode flag, bit 3 switch latch, bits 4-5 burst rounds left.
constexpr int PackNetState( int mode, int switchLatch, int burstLeft )
{
	return ( mode & 7 ) | ( ( switchLatch ? 1 : 0 ) << 3 ) | ( ( burstLeft & 3 ) << 4 );
}
inline void UnpackNetState( int raw, int &mode, int &switchLatch, int &burstLeft )
{
	mode = raw & 7;
	switchLatch = ( raw >> 3 ) & 1;
	burstLeft = ( raw >> 4 ) & 3;
}
}
