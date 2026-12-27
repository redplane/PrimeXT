/*
tf_bot_flank.cpp - Tactical Force P15cm.7: the Special Force flank / distract plan (engine-free, pure)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_flank.h"
#include "tf_bot_mission.h"
#include <math.h>

namespace tf_bot_flank
{
namespace
{
float Dist( const float a[3], const float b[3] )
{
	const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
	return sqrtf( dx * dx + dy * dy + dz * dz );
}
}

bool SameLink( const Link &a, const Link &b )
{
	return ( a.from == b.from && a.to == b.to ) || ( a.from == b.to && a.to == b.from );
}

int TailLinks( const int *nodes, const float ( *points )[3], int n, Link *out, int cap )
{
	if( !nodes || !points || !out || n < 2 || cap <= 0 )
		return 0;
	int count = 0;
	float behind = 0.0f;		// the route length between this link's far end and the objective
	for( int i = n - 1; i > 0 && count < cap; i-- )
	{
		if( behind + 0.01f >= kTailLength )
			break;
		out[count].from = nodes[i - 1];
		out[count].to = nodes[i];
		count++;
		behind += Dist( points[i - 1], points[i] );
	}
	return count;
}

bool TailsDistinct( const Link *a, int na, const Link *b, int nb )
{
	if( !a || !b || na <= 0 || nb <= 0 )
		return false;
	for( int i = 0; i < na; i++ )
		for( int k = 0; k < nb; k++ )
			if( SameLink( a[i], b[k] ))
				return false;
	return true;
}

bool IsFlank( bool found, float mainLen, float secondLen, bool tailsDistinct )
{
	return found && tailsDistinct && secondLen <= kMaxDetour * mainLen;
}

Split DecideSplit( int bots, bool flank, float roll )
{
	Split s = { PlanKind::None, 0, 0, 0, 0 };
	if( bots < 2 )
		return s;
	if( flank )
	{
		const float r = roll < 0.0f ? 0.0f : ( roll > 1.0f ? 1.0f : roll );
		int f = (int)floorf( bots * ( kFlankShareMin + r * ( kFlankShareMax - kFlankShareMin )) + 0.5f );
		if( f < 1 ) f = 1;
		if( f > bots - 1 ) f = bots - 1;
		s.kind = PlanKind::Flank;
		s.flankers = f;
		s.distractors = bots - f;
		return s;
	}
	s.kind = PlanKind::Waves;
	s.wave1 = ( bots + 1 ) / 2;
	s.wave2 = bots - s.wave1;
	return s;
}

void AssignRoles( const float *toSecond, const float *toMain, int bots, int flankers, unsigned char *outFlanker )
{
	if( !outFlanker || bots <= 0 )
		return;
	float key[64];
	if( bots > 64 )
		bots = 64;
	for( int i = 0; i < bots; i++ )
	{
		outFlanker[i] = 0;
		const float s = toSecond && toSecond[i] >= 0.0f ? toSecond[i] : 1e6f;
		const float m = toMain && toMain[i] >= 0.0f ? toMain[i] : 1e6f;
		key[i] = s - m;
	}
	for( int k = 0; k < flankers && k < bots; k++ )
	{
		int best = -1;
		for( int i = 0; i < bots; i++ )
			if( !outFlanker[i] && ( best < 0 || key[i] < key[best] ))
				best = i;
		if( best >= 0 )
			outFlanker[best] = 1;
	}
}

PushWhy ShouldPush( float holdAge, float planAge, int flankersPlanned, int flankersAlive, float nearestFlankerToObjective, bool flankerFightingAtObjective )
{
	if( flankersPlanned <= 0 )
		return PushWhy::None;
	if( flankersAlive < flankersPlanned )
		return PushWhy::FlankerDown;
	if( flankerFightingAtObjective )
		return PushWhy::EnemyAtObjective;
	if( flankersAlive > 0 && nearestFlankerToObjective >= 0.0f && nearestFlankerToObjective <= kArriveDist )
		return PushWhy::Arrived;
	if(( holdAge >= 0.0f && holdAge >= kPushTimeout ) || planAge >= kHardCap )
		return PushWhy::Timeout;
	return PushWhy::None;
}

bool FlankFitsBomb( float bombLeft, float flankTravel, float defuseTime )
{
	return tf_bot::DefuseFeasible( bombLeft, flankTravel + kFlankExtraTimeBomb, defuseTime );
}

bool FlankArrivesInTime( float bombLeft, float flankTravel, float holdTravel, float defuseTime )
{
	return tf_bot::DefuseFeasible( bombLeft, flankTravel * kFlankTravelSlack + holdTravel + kFlankExtraTimeBomb, defuseTime );
}

int HopIndices( const float ( *points )[3], int n, int *out, int cap )
{
	if( !points || !out || n <= 0 || cap <= 0 )
		return 0;
	int count = 0;
	float since = 0.0f;
	for( int i = 1; i < n; i++ )
	{
		since += Dist( points[i - 1], points[i] );
		if( since >= kHopLength && i < n - 1 && count < cap - 1 )
		{
			out[count++] = i;
			since = 0.0f;
		}
	}
	out[count++] = n - 1;
	return count;
}

int HoldIndex( const float ( *points )[3], const unsigned char *isCover, int n )
{
	if( !points || n <= 0 )
		return -1;
	int last = 0;		// the last node at least kHoldBefore from the objective (the route end)
	bool any = false;
	for( int i = n - 1; i >= 0; i-- )
		if( Dist( points[i], points[n - 1] ) >= kHoldBefore )
		{
			last = i;
			any = true;
			break;
		}
	if( !any )
		return 0;		// the whole route is nearer than that: hold at its start
	if( !isCover )
		return last;
	int best = last;
	float bestD = 1e30f;
	for( int i = 0; i < n; i++ )
	{
		if( !isCover[i] || Dist( points[i], points[n - 1] ) < kHoldBefore )
			continue;
		const float d = Dist( points[i], points[last] );
		if( d <= 6.0f * kUnitsPerMeter && d < bestD )
		{
			bestD = d;
			best = i;
		}
	}
	return best;
}

const char *PlanKindName( PlanKind k )
{
	return k == PlanKind::Flank ? "flank" : ( k == PlanKind::Waves ? "waves" : "none" );
}

const char *PushWhyName( PushWhy w )
{
	switch( w )
	{
	case PushWhy::Arrived: return "arrived";
	case PushWhy::Timeout: return "timeout";
	case PushWhy::FlankerDown: return "flanker-down";
	case PushWhy::EnemyAtObjective: return "enemy-at-objective";
	default: break;
	}
	return "";
}
}
