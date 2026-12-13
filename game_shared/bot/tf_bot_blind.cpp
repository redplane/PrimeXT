/*
tf_bot_blind.cpp - Tactical Force P15ba.9: see tf_bot_blind.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_blind.h"
#include "tf_bot_steer.h"
#include "weapons/tf_flashbang.h"
#include <math.h>

namespace tf_bot
{
float BlindLevel( float t, float afterimage, float effectTime )
{
	const tf_flashbang::Overlay o = tf_flashbang::OverlayAt( t, afterimage, effectTime );
	return o.white > o.frame ? o.white : o.frame;
}

Sight SightAt( float level )
{
	if( level >= kBotBlindSee ) return Sight::Blind;
	if( level >= kBotDazzle ) return Sight::Dazzled;
	return Sight::Clear;
}

bool DeafAt( float now, float muffleEnd ) { return now < muffleEnd; }

float BlindFireChance( Personality p )
{
	switch( p )
	{
	case Personality::Rusher: return 0.8f;
	case Personality::Careful: return 0.25f;
	default: return 0.5f;
	}
}

bool BlindFireAllowed( const BlindFireIn &in )
{
	return in.gun && in.maxClip >= kBlindFireMinMag && in.clip >= kBlindFireMinClip && in.roll < BlindFireChance( in.p );
}

BlindBurstOut DecideBlindBurst( const BlindBurstIn &in )
{
	BlindBurstOut o = { false, false, false };
	if( !in.blind || in.clip < kBlindFireStopClip )
	{
		o.stop = true;
		return o;
	}
	if( in.frozen || in.friendInLine )
		return o;
	if( in.pause > 0.0f && in.sincePhase < in.pause )
		return o;		// the pause between two bursts
	if( in.roundsInBurst >= in.burstSize )
	{
		o.startPause = true;
		return o;
	}
	o.attack = true;
	return o;
}

float FacedLookYaw( bool faceOn, bool threatKnown, float threatYaw, float moveYaw )
{
	return ( faceOn && threatKnown ) ? threatYaw : moveYaw;
}

bool BackTurned( float viewYaw, float threatYaw )
{
	return fabsf( NormalizeAngle( viewYaw - threatYaw )) > kRetreatMaxBackDeg;
}

int PickRetreatNode( const RetreatCand *c, int n )
{
	int cover = -1, far = -1;
	for( int i = 0; i < n; i++ )
	{
		if( c[i].dist < kRetreatMinDist || !c[i].reachable || c[i].ladderOnPath || c[i].awayDeg > kRetreatMaxAwayDeg )
			continue;
		if( c[i].blockedFromThreat && ( cover < 0 || c[i].dist < c[cover].dist ))
			cover = i;
		if( far < 0 || c[i].threatDist > c[far].threatDist )
			far = i;
	}
	return cover >= 0 ? cover : far;
}
}
