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
		KNIFE_STAB_MAX_DAMAGE, KNIFE_STAB_REACH, KNIFE_STAB_MIN_REACH, KNIFE_STAB_MIN_PROGRESS, KNIFE_THRUST_START_FRAME, KNIFE_FULL_EXTENSION_FRAME, KNIFE_THRUST_END_FRAME, KNIFE_STAB_FPS,
		{ KNIFE_SLASH_SOUND1, KNIFE_SLASH_SOUND2 }, { KNIFE_HIT_SOUND1, KNIFE_HIT_SOUND2, KNIFE_HIT_SOUND3, KNIFE_HIT_SOUND4 }, KNIFE_WALL_SOUND, KNIFE_STAB_SOUND, KNIFE_DEPLOY_SOUND },
#ifdef TF_DEV_TESTS
	// the dev melee weapon has the knife's numbers and sounds (only its droppable property differs)
	{ WEAPON_TF_DEVMELEE, TF_DEVMELEE_CODE, KNIFE_SLASH_DAMAGE, KNIFE_SLASH_REACH, KNIFE_SLASH_HIT_CYCLE, KNIFE_SLASH_MISS_CYCLE,
		KNIFE_STAB_MAX_DAMAGE, KNIFE_STAB_REACH, KNIFE_STAB_MIN_REACH, KNIFE_STAB_MIN_PROGRESS, KNIFE_THRUST_START_FRAME, KNIFE_FULL_EXTENSION_FRAME, KNIFE_THRUST_END_FRAME, KNIFE_STAB_FPS,
		{ KNIFE_SLASH_SOUND1, KNIFE_SLASH_SOUND2 }, { KNIFE_HIT_SOUND1, KNIFE_HIT_SOUND2, KNIFE_HIT_SOUND3, KNIFE_HIT_SOUND4 }, KNIFE_WALL_SOUND, KNIFE_STAB_SOUND, KNIFE_DEPLOY_SOUND },
#endif
};
constexpr int kStateBits = 7;		// iuser3 bits 0-2: the state
constexpr int kDeferredBit = 8;		// bit 3: the player's switch is queued behind this weapon
constexpr int kLatchBit = 16;		// bit 4: P15as.2, attack2 must be released before a new stab
constexpr int kMaxSoundPath = 64;
float Clamp( float v, float lo, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }	// the engine's precache name limit (including the terminator)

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
	// the stab: the reach grows from min to full, the progress from min to 1, the frames are in order, the model's fps fallback is real
	if( !( d.stabMaxDamage >= 1.0f ) || !( d.stabReach > 0.0f ) || !( d.stabMinReach >= 0.0f ) || !( d.stabMinReach <= d.stabReach ) || !( d.stabMinProgress > 0.0f ) || !( d.stabMinProgress <= 1.0f )
		|| !( d.thrustStartFrame >= 0 ) || !( d.fullExtensionFrame > d.thrustStartFrame ) || !( d.thrustEndFrame >= d.fullExtensionFrame ) || !( d.stabFps > 0.0f ))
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
	const bool due = in.phaseLeft <= 0.0f;	// the stage is over (a countdown floored at -0.001)

	switch( out.state )
	{
	case State::Idle:
		if( !in.attack2 )
			out.attack2Latched = false;	// the release re-arms the stab
		if( in.switchDeferred )
			break;			// no new attack while a switch waits
		if( in.attack2 && !out.attack2Latched && in.cycleReady )
		{
			out.action = Action::StartWindup;	// attack2 first: a slash and a stab share the cycle
			out.state = State::Windup;
		}
		else if( in.attack && in.cycleReady )
			out.action = Action::Slash;
		break;
	case State::Windup:
		if( in.attack2 )
		{
			if( due )
			{
				out.action = Action::EnterHold;
				out.state = State::Hold;
			}
		}
		else if( due )
		{
			out.action = Action::StartThrust;	// a release on the last frame is a full wind-up
			out.state = State::Thrust;
		}
		else
		{
			out.action = Action::StartReverse;	// released early: back out
			out.state = State::Reverse;
			out.attack2Latched = true;
		}
		break;
	case State::Hold:
		if( !in.attack2 )
		{
			out.action = Action::StartThrust;
			out.state = State::Thrust;
		}
		break;
	case State::Reverse:
	case State::Thrust:
		if( due )
		{
			out.action = Action::BackToIdle;
			out.state = State::Idle;
		}
		break;
	case State::Count:
		break;
	}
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

int BotBonusDamage( int damage, bool attackerIsBot, bool victimIsHumanPlayer )
{
	if( !attackerIsBot || !victimIsHumanPlayer )
		return damage;
	const int n = (int)( (float)damage * kBotVsHumanMultiplier + 0.5f );
	return n >= damage ? n : damage;
}

float FrameTime( int frame, float fps )
{
	return fps > 0.0f ? (float)frame / fps : 0.0f;
}

float ReverseLength( float windupLen, float phaseLeftAtRelease )
{
	if( !( windupLen > 0.0f ))
		return 0.0f;
	return Clamp( windupLen - phaseLeftAtRelease, 0.0f, windupLen );
}

float ReverseFrame( float phaseLeft, float fps, int numFrames )
{
	if( numFrames < 1 || !( fps > 0.0f ))
		return 0.0f;
	return Clamp( phaseLeft * fps, 0.0f, (float)( numFrames - 1 ));
}

bool InThrustWindow( const Def &d, float elapsed, float fps )
{
	return elapsed >= FrameTime( d.thrustStartFrame, fps ) && elapsed <= FrameTime( d.thrustEndFrame, fps );
}

float StabReachAt( const Def &d, float elapsed, float fps )
{
	const float t0 = FrameTime( d.thrustStartFrame, fps ), t1 = FrameTime( d.fullExtensionFrame, fps );
	if( !( t1 > t0 ))
		return d.stabReach;
	const float k = Clamp(( elapsed - t0 ) / ( t1 - t0 ), 0.0f, 1.0f );
	return d.stabMinReach + ( d.stabReach - d.stabMinReach ) * k;
}

float StabProgressAt( const Def &d, float elapsed, float fps )
{
	const float t0 = FrameTime( d.thrustStartFrame, fps ), t1 = FrameTime( d.fullExtensionFrame, fps );
	if( !( t1 > t0 ))
		return 1.0f;
	const float k = Clamp(( elapsed - t0 ) / ( t1 - t0 ), 0.0f, 1.0f );
	return d.stabMinProgress + ( 1.0f - d.stabMinProgress ) * k;
}

float BladeTimeFor( const Def &d, float dist, float fps )
{
	const float t0 = FrameTime( d.thrustStartFrame, fps ), t1 = FrameTime( d.fullExtensionFrame, fps );
	if( !( dist > d.stabMinReach ) || !( d.stabReach > d.stabMinReach ))
		return t0;
	if( dist >= d.stabReach )
		return t1;
	return t0 + ( t1 - t0 ) * ( dist - d.stabMinReach ) / ( d.stabReach - d.stabMinReach );
}

int StabDamage( const Def &d, float dist, float progress )
{
	if( !( dist <= d.stabReach ))	// beyond the reach, or NaN
		return 0;
	const float p = progress != progress ? 0.0f : Clamp( progress, 0.0f, 1.0f );
	const int n = (int)( d.stabMaxDamage * p + 0.5f );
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
