/*
tf_bot_dropped_bomb.cpp - Tactical Force P15cf.1: the rules of a dropped C4 (see tf_bot_dropped_bomb.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_dropped_bomb.h"
#include <math.h>

namespace tf_bot
{
int DropGuardCount( int sfTeamPlayers, int sfLivingBots )
{
	if( sfTeamPlayers <= 0 || sfLivingBots <= 0 )
		return 0;
	const int want = sfTeamPlayers <= kDropGuardsSmallTeam ? kDropGuardsSmall : kDropGuardsLarge;
	return want < sfLivingBots ? want : sfLivingBots;
}

FetchGiveUp ShouldGiveUpFetch( bool noPathAnywhere, float bestDistSince, float sinceDrop )
{
	if( noPathAnywhere )
		return FetchGiveUp::Unreachable;
	if( bestDistSince == bestDistSince && bestDistSince >= kFetchNoProgressSeconds )
		return FetchGiveUp::NoProgress;
	if( sinceDrop == sinceDrop && sinceDrop >= kFetchMaxSeconds )
		return FetchGiveUp::TooLong;
	return FetchGiveUp::None;
}

const char *FetchGiveUpName( FetchGiveUp g )
{
	switch( g )
	{
	case FetchGiveUp::None: return "none";
	case FetchGiveUp::Unreachable: return "unreachable";
	case FetchGiveUp::NoProgress: return "no-progress";
	case FetchGiveUp::TooLong: return "too-long";
	}
	return "?";
}

int PickNearest( const float *dist, const float *straight, int n, int keep, float hysteresis, bool &usedStraight )
{
	usedStraight = false;
	if( !dist || n <= 0 )
		return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
		if( dist[i] == dist[i] && dist[i] >= 0.0f && ( best < 0 || dist[i] < dist[best] ))
			best = i;
	if( best >= 0 )
	{
		if( keep >= 0 && keep < n && dist[keep] == dist[keep] && dist[keep] >= 0.0f && dist[best] >= dist[keep] * hysteresis )
			return keep;
		return best;
	}
	if( !straight )
		return -1;
	for( int i = 0; i < n; i++ )
		if( straight[i] == straight[i] && straight[i] >= 0.0f && ( best < 0 || straight[i] < straight[best] ))
			best = i;
	if( best < 0 )
		return -1;
	usedStraight = true;
	if( keep >= 0 && keep < n && straight[keep] == straight[keep] && straight[keep] >= 0.0f && straight[best] >= straight[keep] * hysteresis )
		return keep;
	return best;
}

float GuardSpotScore( const GuardSpotIn &in )
{
	if( !in.los )
		return kGuardNotCandidate;
	float s = in.cover ? 100.0f : 0.0f;
	if( in.distToBomb == in.distToBomb )
	{
		const float closeness = 1.0f - fabsf( in.distToBomb - kGuardIdealU ) / kGuardIdealU;
		s += 50.0f * ( closeness > 0.0f ? closeness : 0.0f );
	}
	if( in.claimedNear )
		s -= 1000.0f;
	return s;
}
}
