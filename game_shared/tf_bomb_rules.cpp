/*
tf_bomb_rules.cpp - Tactical Force P15e: the pure rules of the bomb (see tf_bomb_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bomb_rules.h"
#include <math.h>

namespace tf_bomb_rules
{
PlantAction PlantDecide( PlantState &s, bool inZone, bool onGround, bool fireHeld, bool isRebel, float now )
{
	if( !s.arming )
	{
		if( !isRebel )
			return PlantAction::RefuseTeam;
		if( !inZone )
			return PlantAction::RefuseZone;
		if( !onGround )
			return PlantAction::RefuseGround;
		s.arming = true;
		s.dropAnimDone = false;
		s.armedAt = now + kArmingTime;
		return PlantAction::Start;
	}

	if( !inZone )
	{
		s.arming = false;
		return PlantAction::CancelLeftZone;
	}
	if( !onGround )
	{
		s.arming = false;
		return PlantAction::CancelAirborne;
	}
	if( !fireHeld )
	{
		s.arming = false;
		return PlantAction::CancelReleased;
	}
	if( now >= s.armedAt )
	{
		s.arming = false;
		return PlantAction::Plant;
	}
	if( !s.dropAnimDone && now >= s.armedAt - kDropAnimLead )
	{
		s.dropAnimDone = true;
		return PlantAction::DropAnim;
	}
	return PlantAction::None;
}

const char *PlantActionName( PlantAction a )
{
	switch( a )
	{
	case PlantAction::None: return "none";
	case PlantAction::RefuseZone: return "refuse-zone";
	case PlantAction::RefuseGround: return "refuse-ground";
	case PlantAction::RefuseTeam: return "refuse-team";
	case PlantAction::Start: return "start";
	case PlantAction::DropAnim: return "drop-anim";
	case PlantAction::Plant: return "plant";
	case PlantAction::CancelLeftZone: return "left-zone";
	case PlantAction::CancelAirborne: return "airborne";
	case PlantAction::CancelReleased: return "released";
	}
	return "?";
}

int ClampTimer( float v )
{
	if( !( v > 0.0f ))	// NaN, zero, negative
		return kDefaultTimer;
	if( v < (float)kMinTimer )
		return kMinTimer;
	if( v > (float)kMaxTimer )
		return kMaxTimer;
	return (int)v;
}

int ClampBombRadius( int key )
{
	if( key <= 0 )
		return kDefaultBombRadius;
	return key > kMaxBombRadius ? kMaxBombRadius : key;
}

static const char *const kBeepSounds[kWaveCount] =
{
	"weapons/c4/beep1_c4.wav", "weapons/c4/beep2_c4.wav", "weapons/c4/beep3_c4.wav", "weapons/c4/beep4_c4.wav", "weapons/c4/beep5_c4.wav"
};
static const float kBeepAttenuation[kWaveCount] = { 1.5f, 1.0f, 0.8f, 0.5f, 0.2f };

float WaveStart( int wave, int timer )
{
	if( wave <= 1 )
		return 0.0f;
	float interval = (float)( timer / 4 );	// [RGD] ggrenade.cpp:1308: float( m_iC4Timer / 4 ), integer division
	float t = 0.0f;
	for( int w = 2; w <= wave && w <= kWaveCount; w++ )
	{
		t += interval;
		interval *= kWaveShrink;
	}
	return t;
}

BeepWave BeepWaveAt( float elapsed, int timer )
{
	int wave = 1;
	while( wave < kWaveCount && elapsed >= WaveStart( wave + 1, timer ))
		wave++;
	BeepWave b = { wave, kBeepSounds[wave - 1], kBeepAttenuation[wave - 1] };
	return b;
}

float FirstBeepAt( void ) { return kFirstBeep; }
float DefuseDuration( void ) { return kDefuseTime; }

DefuseAction DefuseOnUse( DefuseState &s, int user, bool isSpecialForce, bool onGround, bool armed, float now )
{
	if( !armed )
		return DefuseAction::RefuseNotArmed;
	if( s.active )
	{
		if( s.defuser != user )
			return DefuseAction::IgnoreOther;
		s.lastUse = now;
		return DefuseAction::Extend;
	}
	if( !isSpecialForce )
		return DefuseAction::RefuseTeam;
	if( !onGround )
		return DefuseAction::RefuseGround;
	s.active = true;
	s.defuser = user;
	s.startedAt = now;
	s.lastUse = now;
	return DefuseAction::Start;
}

DefuseAction DefuseTick( DefuseState &s, bool defuserAlive, bool defuserOnGround, float now, float blowAt )
{
	if( !s.active )
		return DefuseAction::None;
	if( !defuserAlive )
	{
		s.active = false;
		return DefuseAction::CancelDied;
	}
	if( !defuserOnGround )
	{
		s.active = false;
		return DefuseAction::CancelAirborne;
	}
	if( now - s.lastUse > kDefuseGrace )
	{
		s.active = false;
		return DefuseAction::CancelReleased;
	}
	const float done = s.startedAt + kDefuseTime;
	if( done <= blowAt )
	{
		if( now >= done )
		{
			s.active = false;
			return DefuseAction::Success;
		}
	}
	else if( now >= blowAt )
	{
		s.active = false;
		return DefuseAction::CancelTime;
	}
	return DefuseAction::None;
}

const char *DefuseActionName( DefuseAction a )
{
	switch( a )
	{
	case DefuseAction::None: return "none";
	case DefuseAction::Start: return "start";
	case DefuseAction::Extend: return "extend";
	case DefuseAction::IgnoreOther: return "ignore-other";
	case DefuseAction::RefuseTeam: return "refuse-team";
	case DefuseAction::RefuseGround: return "refuse-ground";
	case DefuseAction::RefuseNotArmed: return "refuse-not-armed";
	case DefuseAction::CancelReleased: return "released";
	case DefuseAction::CancelAirborne: return "airborne";
	case DefuseAction::CancelDied: return "died";
	case DefuseAction::CancelTime: return "time";
	case DefuseAction::Success: return "success";
	}
	return "?";
}

bool KnowsBomb( int team, bool anySpecialForceSees, bool specialForceDefusing )
{
	if( team == 1 )
		return true;
	if( team == 2 )
		return anySpecialForceSees || specialForceDefusing;
	return false;
}

int RadarBombFlags( int clientTeam, bool clientAlive, bool knowsBomb, BombKind kind, bool clientIsCarrier, bool carrierSpotted )
{
	if( !clientAlive || kind == BombKind::None || ( clientTeam != 1 && clientTeam != 2 ))
		return 0;
	const int bits = kRadarFlagBomb | ( (int)kind << kRadarBombKindShift );
	if( clientTeam == 1 )
		return kind == BombKind::Carried ? ( kRadarFlagTeammate | bits ) : bits;
	// Special Force
	if( kind == BombKind::Carried )
		return ( !clientIsCarrier && carrierSpotted ) ? ( kRadarFlagSpotted | bits ) : 0;
	return knowsBomb ? bits : 0;
}

BombKind RadarBombKindOf( int flags )
{
	if( !( flags & kRadarFlagBomb ))
		return BombKind::None;
	const int k = ( flags >> kRadarBombKindShift ) & 3;
	return k == 0 ? BombKind::None : (BombKind)k;
}

float BlastDamageAt( float distance, float damage )
{
	if( !( damage > 0.0f ))
		return 0.0f;
	if( !( distance > 0.0f ))	// NaN or negative: at the centre
		return damage;
	const float radius = damage * kRadiusPerDamage;
	if( distance >= radius )
		return 0.0f;
	return damage - distance * ( damage / radius );
}

bool InInfoTargetZone( float distance )
{
	return distance <= kZoneRadius;
}
}
