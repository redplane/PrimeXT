/*
tf_bot_flank.cpp - Tactical Force P15cm.7, P15cq.10: the Special Force route plan (engine-free, pure)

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

int TailLinks( const int *nodes, const float ( *points )[3], int n, Link *out, int cap, float *outLen )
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
		const float len = Dist( points[i - 1], points[i] );
		if( outLen )
			outLen[count] = len;
		count++;
		behind += len;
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

float SharedTailShare( const Link *a, int na, const float *lenA, const Link *b, int nb )
{
	if( !a || na <= 0 || !lenA )
		return 1.0f;
	float total = 0.0f, shared = 0.0f;
	for( int i = 0; i < na; i++ )
	{
		total += lenA[i];
		for( int k = 0; b && k < nb; k++ )
			if( SameLink( a[i], b[k] ))
			{
				shared += lenA[i];
				break;
			}
	}
	return total > 0.0f ? shared / total : 1.0f;
}

bool RoutesDistinct( const Link *a, int na, const float *lenA, const Link *b, int nb, const float *lenB, float maxShare )
{
	if( !a || !b || na <= 0 || nb <= 0 || !lenA || !lenB )
		return false;
	return SharedTailShare( a, na, lenA, b, nb ) <= maxShare && SharedTailShare( b, nb, lenB, a, na ) <= maxShare;
}

bool KeepRoute( float mainLen, float len, bool distinctFromAllKept, float maxDetour )
{
	return distinctFromAllKept && len <= maxDetour * mainLen;
}

int MiddleLinks( const int *nodes, const float ( *points )[3], int n, Link *out, int cap, float *outLen )
{
	if( !nodes || !points || !out || n < 2 || cap <= 0 )
		return 0;
	float total = 0.0f;
	for( int i = 1; i < n; i++ )
		total += Dist( points[i - 1], points[i] );
	if( total < 2.0f * kTailLength )
		return 0;
	int count = 0;
	float before = 0.0f;
	for( int i = 1; i < n && count < cap; i++ )
	{
		const float len = Dist( points[i - 1], points[i] );
		if( before >= kTailLength && before + len <= total - kTailLength )
		{
			out[count].from = nodes[i - 1];
			out[count].to = nodes[i];
			if( outLen )
				outLen[count] = len;
			count++;
		}
		before += len;
	}
	return count;
}

bool RoutesDistinctMiddle( const Link *a, int na, const float *lenA, const Link *b, int nb, const float *lenB, float maxShare )
{
	return RoutesDistinct( a, na, lenA, b, nb, lenB, maxShare );
}

Split DecideSplit( int bots, int routes )
{
	Split s = { PlanKind::None, 0, 0, 0 };
	if( bots < 2 )
		return s;
	if( routes >= 2 )
	{
		s.kind = PlanKind::Routes;
		s.routes = routes > kMaxRoutes ? kMaxRoutes : routes;
		return s;
	}
	s.kind = PlanKind::Waves;
	s.wave1 = ( bots + 1 ) / 2;
	s.wave2 = bots - s.wave1;
	return s;
}

void DealRoutes( int bots, int routes, const float *routeLen, int *outCount )
{
	if( !outCount || routes <= 0 )
		return;
	if( routes > kMaxRoutes )
		routes = kMaxRoutes;
	for( int r = 0; r < routes; r++ )
		outCount[r] = 0;
	if( bots <= 0 )
		return;
	// the order of the routes: the shortest first (a tie to the lower index)
	int order[kMaxRoutes];
	for( int r = 0; r < routes; r++ )
		order[r] = r;
	for( int i = 0; i < routes; i++ )
		for( int k = i + 1; k < routes; k++ )
		{
			const float li = routeLen ? routeLen[order[i]] : 0.0f, lk = routeLen ? routeLen[order[k]] : 0.0f;
			if( lk < li )
			{
				const int t = order[i];
				order[i] = order[k];
				order[k] = t;
			}
		}
	const int used = bots < routes ? bots : routes;
	for( int i = 0; i < bots; i++ )
		outCount[order[i % used]]++;
}

void AssignToRoutes( const float ( *toStart )[kMaxRoutes], int bots, int routes, const int *count, unsigned char *outRoute )
{
	if( !outRoute || bots <= 0 )
		return;
	if( bots > 64 )
		bots = 64;
	if( routes > kMaxRoutes )
		routes = kMaxRoutes;
	int left[kMaxRoutes] = {};
	for( int r = 0; r < routes; r++ )
		left[r] = count ? count[r] : 0;
	bool done[64] = {};
	for( int i = 0; i < bots; i++ )
		outRoute[i] = 0;
	for( int step = 0; step < bots; step++ )
	{
		int pickBot = -1, pickRoute = 0;
		float pickRegret = -1.0f;
		for( int b = 0; b < bots; b++ )
		{
			if( done[b] )
				continue;
			int best = -1, second = -1;
			float bd = 0.0f, sd = 0.0f;
			for( int r = 0; r < routes; r++ )
			{
				if( left[r] <= 0 )
					continue;
				const float d = toStart && toStart[b][r] >= 0.0f ? toStart[b][r] : 1e6f;
				if( best < 0 || d < bd )
				{
					second = best;
					sd = bd;
					best = r;
					bd = d;
				}
				else if( second < 0 || d < sd )
				{
					second = r;
					sd = d;
				}
			}
			if( best < 0 )
				continue;
			const float regret = second >= 0 ? sd - bd : 1e9f;
			if( pickBot < 0 || regret > pickRegret )
			{
				pickBot = b;
				pickRoute = best;
				pickRegret = regret;
			}
		}
		if( pickBot < 0 )
			break;		// the counts are used up (the deal had fewer places than bots): the rest stay on route 0
		done[pickBot] = true;
		outRoute[pickBot] = (unsigned char)pickRoute;
		left[pickRoute]--;
	}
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

PushWhy ShouldPushRoutes( const float *holdAge, const bool *groupAlive, int routes, float planAge )
{
	if( routes <= 0 || !holdAge || !groupAlive )
		return PushWhy::None;
	bool allIn = true;
	float firstIn = -1.0f;
	for( int r = 0; r < routes; r++ )
	{
		if( !groupAlive[r] )
			return PushWhy::GroupDown;
		if( holdAge[r] < 0.0f )
			allIn = false;
		else if( holdAge[r] > firstIn )
			firstIn = holdAge[r];
	}
	if( allIn )
		return PushWhy::AllInPlace;
	if( firstIn >= kPushTimeout || planAge >= kHardCap )
		return PushWhy::Timeout;
	return PushWhy::None;
}

bool BotInPlace( float sinceHoldSeen, float flat2D, float dz )
{
	if( sinceHoldSeen >= 0.0f && sinceHoldSeen <= kHoldSeenWindow )
		return true;
	return flat2D >= 0.0f && flat2D <= kInPlaceRadius && fabsf( dz ) <= kInPlaceHeight;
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
	return k == PlanKind::Flank ? "flank" : ( k == PlanKind::Waves ? "waves" : ( k == PlanKind::Routes ? "routes" : "none" ));
}

const char *PushWhyName( PushWhy w )
{
	switch( w )
	{
	case PushWhy::Arrived: return "arrived";
	case PushWhy::Timeout: return "timeout";
	case PushWhy::FlankerDown: return "flanker-down";
	case PushWhy::EnemyAtObjective: return "enemy-at-objective";
	case PushWhy::AllInPlace: return "all-in-place";
	case PushWhy::GroupDown: return "group-down";
	default: break;
	}
	return "";
}
}
