/*
tf_bot_fire_hold.cpp - Tactical Force P15ct.1: see tf_bot_fire_hold.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_fire_hold.h"

namespace tf_bot
{
const char *HoldWhyName( HoldWhy w )
{
	switch( w )
	{
	case HoldWhy::None: return "none";
	case HoldWhy::Reaction: return "reaction";
	case HoldWhy::Turn: return "turn";
	case HoldWhy::Mode: return "mode";
	case HoldWhy::Burst: return "burst";
	case HoldWhy::Budget: return "budget";
	case HoldWhy::Hostage: return "hostage";
	case HoldWhy::Teammate: return "teammate";
	case HoldWhy::Leash: return "leash";
	case HoldWhy::Zoom: return "zoom";
	case HoldWhy::Tap: return "tap";
	case HoldWhy::Release: return "release";
	case HoldWhy::Frozen: return "frozen";
	case HoldWhy::NoGun: return "nogun";
	case HoldWhy::Ambush: return "ambush";
	default: return "other";
	}
}

void ContactLog::Begin( int targetEnt, float seenAt )
{
	target = targetEnt;
	firstSeen = seenAt;
	firstShot = -1.0f;
	angle = 180.0f;
	for( int i = 0; i < (int)HoldWhy::Count; i++ )
		heldFor[i] = 0.0f;
}

void ContactLog::Note( HoldWhy why, float dt )
{
	const int i = (int)why;
	if( i > 0 && i < (int)HoldWhy::Count && dt > 0.0f )
		heldFor[i] += dt;
}

bool ContactLog::Fire( float now )
{
	if( firstShot >= 0.0f )
		return false;
	firstShot = now;
	return true;
}

HoldWhy ContactLog::Dominant( void ) const
{
	HoldWhy best = HoldWhy::None;
	float bestT = 0.0f;
	for( int i = (int)HoldWhy::Mode; i < (int)HoldWhy::Count; i++ )
		if( heldFor[i] > bestT )
		{
			bestT = heldFor[i];
			best = (HoldWhy)i;
		}
	return best;
}
}
