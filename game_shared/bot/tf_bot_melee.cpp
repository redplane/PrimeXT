/*
tf_bot_melee.cpp - Tactical Force P15cz.8: a bot slashes and stabs (see tf_bot_melee.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include <math.h>
#include "tf_bot_melee.h"
#include "tf_armour.h"

namespace tf_bot_melee
{
const char *StabWhyName( StabWhy w )
{
	switch( w )
	{
	case StabWhy::Kills: return "kills";
	case StabWhy::TooHealthy: return "too-healthy";
	case StabWhy::Infects: return "infects";
	case StabWhy::Shield: return "shield";
	case StabWhy::NoDamage: return "no-damage";
	}
	return "";
}

const char *StepName( Step s )
{
	switch( s )
	{
	case Step::None: return "none";
	case Step::Slash: return "slash";
	case Step::Windup: return "windup";
	case Step::Hold: return "hold";
	case Step::Release: return "release";
	case Step::HoldTimeout: return "hold-timeout";
	case Step::GiveUp: return "give-up";
	case Step::FriendWait: return "friend-wait";
	case Step::Busy: return "busy";
	}
	return "";
}

float StrikeDistance( float reachDist, const tf_melee::Def &d )
{
	if( !( reachDist == reachDist ))
		return d.stabReach;
	if( reachDist < d.stabMinReach )
		return d.stabMinReach;
	if( reachDist > d.stabReach )
		return d.stabReach;
	return reachDist;
}

int PredictStabDamage( const tf_melee::Def &d, float strikeDist, float fps )
{
	return tf_melee::StabDamage( d, strikeDist, tf_melee::StabProgressAt( d, tf_melee::BladeTimeFor( d, strikeDist, fps ), fps ));
}

OneHitOut JudgeStab( const OneHitIn &in )
{
	OneHitOut o = { false, 0.0f, StabWhy::TooHealthy };
	if( !( in.health == in.health ) || !( in.armour == in.armour ) || !( in.rearMult == in.rearMult ) || !( in.shieldReduction == in.shieldReduction ))
		return o;
	if( in.infects )		// a Classic zombie's hand on a living human infects instead of hurting him (whatever the damage rules say): the slash as today
	{
		o.why = StabWhy::Infects;
		return o;
	}
	if( !in.takesDamage || in.health <= 0.0f )
	{
		o.why = StabWhy::NoDamage;
		return o;
	}
	const int base = tf_melee::BotBonusDamage( in.stabDamage, in.botVsHuman, in.botVsHuman );
	float dmg = (float)base * in.rearMult;
	if( in.shieldCrossed )
		dmg = dmg <= in.shieldReduction ? 0.0f : dmg - in.shieldReduction;
	if( in.shieldCrossed && dmg < 1.0f )
	{
		o.why = StabWhy::Shield;
		return o;
	}
	float hd = dmg;
	if( in.armour > 0.0f )
	{
		using tf_loadout_choice::ArmorKind;
		hd = tf_armour::Absorb( dmg, in.armour, 0, in.armourKind == ArmorKind::None ? ArmorKind::Kevlar : in.armourKind, false, 1.0f, tf_damage_kind::Kind::Melee ).healthDamage;
	}
	o.healthDamage = hd;
	if( floorf( hd ) >= ceilf( in.health ))
	{
		o.stab = true;
		o.why = StabWhy::Kills;
	}
	else
		o.why = in.shieldCrossed ? StabWhy::Shield : StabWhy::TooHealthy;
	return o;
}

ButtonsOut DecideMeleeButtons( const ButtonsIn &in )
{
	ButtonsOut o = { false, false, Step::None };
	switch( in.state )
	{
	case tf_melee::State::Reverse:
	case tf_melee::State::Thrust:
		o.step = Step::Busy;
		return o;
	case tf_melee::State::Windup:
		o.attack2 = true;		// a started stab is finished, never cancelled (a cancel costs a Reverse and the latch)
		o.step = Step::Windup;
		return o;
	case tf_melee::State::Hold:
	{
		const bool nan = !( in.reachDist == in.reachDist );
		if( in.targetGone )
		{
			o.step = Step::GiveUp;
			return o;
		}
		if( !nan && in.reachDist > kStabGiveUpU )
		{
			o.step = Step::GiveUp;
			return o;
		}
		if( !nan && in.reachDist <= in.stabReach && in.inCone && !in.friendInLine && in.releaseKills )
		{
			o.step = Step::Release;
			return o;
		}
		if( in.friendInLine )
		{
			if( in.holdFor >= kStabHoldMaxS * kStabFriendWaitMul )
			{
				o.step = Step::HoldTimeout;
				return o;
			}
			o.attack2 = true;
			o.step = Step::FriendWait;
			return o;
		}
		if( in.holdFor >= kStabHoldMaxS )
		{
			o.step = Step::HoldTimeout;
			return o;
		}
		o.attack2 = true;
		o.step = Step::Hold;
		return o;
	}
	default:
		break;
	}
	// Idle
	if( in.frozen )
		return o;
	const bool near = in.reachDist == in.reachDist && in.reachDist <= in.stabReach + kStabStartMarginU;
	if( in.stabAllowed && in.stabKills && in.canAim && in.inCone && !in.friendInLine && !in.attack2Latched && near )
	{
		o.attack2 = true;
		o.step = Step::Windup;
		return o;
	}
	if( in.fire.attack )
	{
		o.attack = true;
		o.step = Step::Slash;
	}
	return o;
}

float StabSpacing( bool stabbing, float reachDist, float stabReach, float speed, float fwd )
{
	if( !stabbing || !( reachDist == reachDist ) || reachDist > stabReach )
		return fwd;
	return reachDist < kStabBackU ? -0.6f * speed : 0.0f;
}
}
