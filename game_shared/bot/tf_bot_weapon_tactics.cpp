/*
tf_bot_weapon_tactics.cpp - Tactical Force P15cf.4: bots fight by the weapon they hold (see tf_bot_weapon_tactics.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_weapon_tactics.h"
#include "weapons/tf_trigger_mode.h"
#include "tf_bot_combat.h"

namespace tf_bot
{
Band BandFor( float distU, Band previous )
{
	if( !( distU == distU ) || distU < 0.0f )
		return previous == Band::None ? Band::Close : previous;
	const float closeU = kCloseBandM * kUnitsPerMeter, longU = kLongBandM * kUnitsPerMeter;
	const float closeOut = ( kCloseBandM + kBandHysteresisM ) * kUnitsPerMeter, closeIn = ( kCloseBandM - kBandHysteresisM ) * kUnitsPerMeter;		// the sums are taken in meters first: the boundary is the same float a caller computes
	const float longOut = ( kLongBandM + kBandHysteresisM ) * kUnitsPerMeter, longIn = ( kLongBandM - kBandHysteresisM ) * kUnitsPerMeter;
	bool close, isLong;
	switch( previous )
	{
	case Band::Close:
		close = distU < closeOut;
		isLong = !close && distU >= longOut;
		break;
	case Band::Medium:
		close = distU < closeIn;
		isLong = !close && distU >= longOut;
		break;
	case Band::Long:
		close = distU < closeIn;
		isLong = !close && distU >= longIn;
		break;
	default:
		close = distU < closeU;
		isLong = !close && distU > longU;
		break;
	}
	return close ? Band::Close : isLong ? Band::Long : Band::Medium;
}

WeaponKind KindOf( int c )
{
	switch( c )
	{
	case kClassPistol: return WeaponKind::Pistol;
	case kClassShotgun: return WeaponKind::Shotgun;
	case kClassRifle: return WeaponKind::Rifle;
	case kClassMarksman: return WeaponKind::Marksman;
	case kClassSniper: return WeaponKind::Sniper;
	case kClassSmg: return WeaponKind::Smg;
	default: return WeaponKind::Other;
	}
}

const char *BandName( Band b )
{
	return b == Band::Close ? "close" : b == Band::Medium ? "medium" : b == Band::Long ? "long" : "none";
}

const char *KindName( WeaponKind k )
{
	switch( k )
	{
	case WeaponKind::Pistol: return "pistol";
	case WeaponKind::Shotgun: return "shotgun";
	case WeaponKind::Smg: return "smg";
	case WeaponKind::Rifle: return "rifle";
	case WeaponKind::Marksman: return "marksman";
	case WeaponKind::Sniper: return "sniper";
	default: return "other";
	}
}

ModeWant WantedMode( WeaponKind k, Band b, int mask, float roll )
{
	ModeWant w = { 0, 0 };
	if(( k != WeaponKind::Rifle && k != WeaponKind::Marksman ) || b == Band::None )
		return w;
	if( b == Band::Close )
	{
		// close: automatic fire; a rifle that cannot fire automatically uses the mode it has (never an unsupported one)
		w.mode = ( mask & tf_trigger::kFullAuto ) ? tf_trigger::kFullAuto : ( mask & tf_trigger::kSemi ) ? tf_trigger::kSemi : ( mask & tf_trigger::kBurst ) ? tf_trigger::kBurst : 0;
		return w;
	}
	// medium and long: Burst, else Semi, else automatic in short bursts of 2 or 3 rounds
	if( mask & tf_trigger::kBurst )
		w.mode = tf_trigger::kBurst;
	else if( mask & tf_trigger::kSemi )
		w.mode = tf_trigger::kSemi;
	else if( mask & tf_trigger::kFullAuto )
	{
		w.mode = tf_trigger::kFullAuto;
		w.shortBurst = ( roll == roll && roll < 0.5f ) ? kShortBurstMin : kShortBurstMax;
	}
	return w;
}

int ZoomWant( WeaponKind k, Band b )
{
	if(( k != WeaponKind::Sniper && k != WeaponKind::Marksman ) || b == Band::None )
		return -1;
	return b == Band::Close ? 0 : 1;
}

float CloseInTargetU( WeaponKind k )
{
	return k == WeaponKind::Shotgun ? kShotgunCloseM * kUnitsPerMeter : k == WeaponKind::Smg ? kSmgCloseM * kUnitsPerMeter : 0.0f;
}

Approach ApproachFor( WeaponKind k, float distU, bool closing )
{
	const float t = CloseInTargetU( k );
	if( t <= 0.0f || !( distU == distU ))
		return Approach::None;
	if( distU <= t )
		return Approach::Hold;
	if( !closing && distU <= t + kApproachResumeM * kUnitsPerMeter )
		return Approach::Hold;
	return distU <= t + kRushM * kUnitsPerMeter ? Approach::Rush : Approach::Cover;
}

bool FireWhileClosing( WeaponKind k, float distU )
{
	if( k == WeaponKind::Shotgun )
		return distU <= kShotgunUsefulM * kUnitsPerMeter;
	if( k == WeaponKind::Smg )
		return distU <= kSmgUsefulM * kUnitsPerMeter;
	return true;
}

const char *ApproachName( Approach a )
{
	return a == Approach::Hold ? "hold" : a == Approach::Cover ? "cover" : a == Approach::Rush ? "rush" : "none";
}

// P15cf.5 D5.1 / D5.2: hard and expert, a gun in hand, medium or long band, standing still and firing, not reloading, not closing in, the crouched line of sight clear,
// and not within kCrouchRetryAfter of an outmatched stand-up
bool CrouchToFire( const CrouchIn &in )
{
	if( in.d != Difficulty::Hard && in.d != Difficulty::Expert )
		return false;
	if( in.band != Band::Medium && in.band != Band::Long )
		return false;
	if( in.kind == WeaponKind::Other )
		return false;
	if( in.approach == Approach::Cover || in.approach == Approach::Rush )
		return false;
	if( !in.standingStill || !in.firing || in.reloading || !in.crouchLosClear )
		return false;
	return in.sinceOutmatched >= kCrouchRetryAfter;
}

// D5.3: hit by its target, and he is a crate or a stair flight higher, or he is in cover (at most 1 of his 3 points seen) while the bot is exposed (2 or more of its 3 seen)
bool Outmatched( const OutmatchIn &in )
{
	if( !in.hitByTarget )
		return false;
	if( in.targetEyeAboveU >= kHighGroundU )
		return true;
	return in.hisPointsSeenByMe <= 1 && in.myPointsSeenByHim >= 2;
}
}

namespace tf_bot
{
ModeSwitchOut StepModeSwitch( ModeSwitchState &s, const ModeSwitchIn &in )
{
	ModeSwitchOut out = { false, false, ModeEvent::None };
	if( s.active && in.weaponId != s.weaponId )
		s.active = false;		// the weapon changed: that switch is over
	if( in.wanted == 0 )
	{
		s.active = false;
		return out;
	}
	if( in.current == in.wanted )
	{
		if( s.active )
		{
			s.active = false;
			out.event = ModeEvent::Ok;
		}
		return out;
	}
	if( !tf_trigger::IsSingleKnownMode( in.wanted ) || ( in.wanted & in.supportedMask ) != in.wanted )
		return out;		// never ask for a mode the weapon does not have
	if( in.targetInSight )
	{
		if( s.active )
		{
			s.active = false;
			out.event = ModeEvent::Abandoned;
		}
		return out;
	}
	if( in.now < s.cooldownUntil )
		return out;
	if( in.sinceSeen < kModeSwitchQuietS )
		return out;		// an enemy was seen a moment ago: not between contacts yet
	if( !s.active )
	{
		s.active = true;
		s.weaponId = in.weaponId;
		s.from = in.current;
		s.presses = 0;
		s.start = in.now;
		s.lastPress = -100.0f;
		out.event = ModeEvent::Started;
	}
	if( in.now - s.start >= kModeSwitchGiveUp )
	{
		s.active = false;
		s.cooldownUntil = in.now + kModeSwitchCooldown;
		out.event = ModeEvent::GaveUp;
		return out;
	}
	// a deploy or a reload keeps the switch out and does not count against the give-up (the weapon cannot answer yet); any other block only delays the press
	if( in.block == tf_trigger::SwitchBlock::Deploy || in.block == tf_trigger::SwitchBlock::Reload )
	{
		s.start = in.now;
		return out;
	}
	if( in.block == tf_trigger::SwitchBlock::None && in.now - s.lastPress >= kModeSwitchRetry )
	{
		out.press = true;
		s.lastPress = in.now;
		s.presses++;
	}
	return out;
}
}
