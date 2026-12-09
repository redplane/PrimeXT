/*
tf_melee.cpp - Tactical Force P15as: melee weapons, the pure rules (see tf_melee.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_melee.h"
#include "weapons/knife.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_melee.h"
#endif
#include <string.h>

namespace tf_melee
{
namespace
{
const Def kDefs[] = {
	{ WEAPON_KNIFE, KNIFE_CODE, KNIFE_SLASH_DAMAGE, KNIFE_SLASH_REACH, KNIFE_SLASH_HIT_CYCLE, KNIFE_SLASH_MISS_CYCLE,
		0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0,	// the stab: P15as.2
		{ KNIFE_SLASH_SOUND1, KNIFE_SLASH_SOUND2 }, { KNIFE_HIT_SOUND1, KNIFE_HIT_SOUND2, KNIFE_HIT_SOUND3, KNIFE_HIT_SOUND4 }, KNIFE_WALL_SOUND, KNIFE_STAB_SOUND, KNIFE_DEPLOY_SOUND },
#ifdef TF_DEV_TESTS
	// the dev melee weapon has the knife's numbers and sounds (only its droppable property differs)
	{ WEAPON_TF_DEVMELEE, TF_DEVMELEE_CODE, KNIFE_SLASH_DAMAGE, KNIFE_SLASH_REACH, KNIFE_SLASH_HIT_CYCLE, KNIFE_SLASH_MISS_CYCLE,
		0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0,
		{ KNIFE_SLASH_SOUND1, KNIFE_SLASH_SOUND2 }, { KNIFE_HIT_SOUND1, KNIFE_HIT_SOUND2, KNIFE_HIT_SOUND3, KNIFE_HIT_SOUND4 }, KNIFE_WALL_SOUND, KNIFE_STAB_SOUND, KNIFE_DEPLOY_SOUND },
#endif
};
constexpr int kStateBits = 7;		// iuser3 bits 0-2: the state
constexpr int kDeferredBit = 8;		// bit 3: the player's switch is queued behind this weapon
constexpr int kLatchBit = 16;		// bit 4: P15as.2, attack2 must be released before a new stab
constexpr int kMaxSoundPath = 64;	// the engine's precache name limit (including the terminator)

bool GoodSound( const char *s ) { return s && *s && strlen( s ) < kMaxSoundPath; }
}

int Count() { return (int)( sizeof( kDefs ) / sizeof( kDefs[0] )); }
const Def &At( int i ) { return kDefs[i]; }

const Def *DefFor( int weaponId )
{
	for( const Def &d : kDefs )
		if( d.weaponId == weaponId )
			return &d;
	return nullptr;
}

bool IsValid( const Def &d )
{
	if( !( d.slashDamage >= 1.0f ) || !( d.slashReach > 0.0f ) || !( d.slashHitCycle > 0.0f ) || !( d.slashMissCycle > 0.0f ))
		return false;
	for( const char *s : d.slashSound )
		if( !GoodSound( s ))
			return false;
	for( const char *s : d.hitSound )
		if( !GoodSound( s ))
			return false;
	return GoodSound( d.wallSound ) && GoodSound( d.stabSound ) && GoodSound( d.deploySound );
}

StepOut Step( const StepIn &in )
{
	StepOut out;
	out.state = ( (int)in.state >= (int)State::Idle && (int)in.state < (int)State::Count ) ? in.state : State::Idle;
	out.action = Action::None;
	out.attack2Latched = in.attack2Latched;
	// P15as.1: only the slash. The stab states (P15as.2) are declared but never entered.
	if( out.state == State::Idle && in.attack && in.cycleReady && !in.switchDeferred )
		out.action = Action::Slash;
	return out;
}

float SlashCycle( const Def &d, SlashResult r )
{
	switch( r )
	{
	case SlashResult::Wall:
	case SlashResult::Flesh: return d.slashHitCycle;
	case SlashResult::Miss: break;
	}
	return d.slashMissCycle;
}

int SlashDamage( const Def &d )
{
	const int n = (int)( d.slashDamage + 0.5f );
	return n >= 1 ? n : 1;
}

float BusyLeft( State s, float phaseLeft, float slashAnimLeft, float slashCycleLeft, SwitchLock lock )
{
	const float phase = phaseLeft > 0.0f ? phaseLeft : 0.0f;
	const float anim = slashAnimLeft > 0.0f ? slashAnimLeft : 0.0f;
	const float cycle = slashCycleLeft > 0.0f ? slashCycleLeft : 0.0f;
	switch( s )
	{
	case State::Idle: return lock == SwitchLock::WholeAnimation ? anim : cycle;
	case State::Hold: return 0.0f;
	case State::Windup:
	case State::Reverse:
	case State::Thrust: return phase;
	case State::Count: break;
	}
	return 0.0f;
}

int PackNet( State s, bool deferred, bool attack2Latched )
{
	const int st = ( (int)s >= (int)State::Idle && (int)s < (int)State::Count ) ? (int)s : 0;
	return st | ( deferred ? kDeferredBit : 0 ) | ( attack2Latched ? kLatchBit : 0 );
}

State NetState( int raw )
{
	const int st = raw & kStateBits;
	return ( st >= (int)State::Idle && st < (int)State::Count ) ? (State)st : State::Idle;
}

bool NetDeferred( int raw ) { return ( raw & kDeferredBit ) != 0; }
bool NetLatched( int raw ) { return ( raw & kLatchBit ) != 0; }

const char *StateName( State s )
{
	switch( s )
	{
	case State::Idle: return "idle";
	case State::Windup: return "windup";
	case State::Hold: return "hold";
	case State::Reverse: return "reverse";
	case State::Thrust: return "thrust";
	case State::Count: break;
	}
	return "";
}

const char *ActionName( Action a )
{
	switch( a )
	{
	case Action::None: return "none";
	case Action::Slash: return "slash";
	case Action::StartWindup: return "start-windup";
	case Action::EnterHold: return "enter-hold";
	case Action::StartReverse: return "start-reverse";
	case Action::StartThrust: return "start-thrust";
	case Action::BackToIdle: return "back-to-idle";
	}
	return "";
}

const char *SlashResultName( SlashResult r )
{
	switch( r )
	{
	case SlashResult::Miss: return "miss";
	case SlashResult::Wall: return "wall";
	case SlashResult::Flesh: return "flesh";
	}
	return "";
}
}
