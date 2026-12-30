/*
tf_bot_escort.cpp - Tactical Force P15ct.5: the Special Force escort of a hostage round (engine-free, pure)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_escort.h"
#include <math.h>

namespace tf_bot_escort
{
namespace
{
float Seg( const float a[3], const float b[3], const float p[3], float &t )
{
	const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
	const float len2 = dx * dx + dy * dy + dz * dz;
	t = len2 > 0.0001f ? ( ( p[0] - a[0] ) * dx + ( p[1] - a[1] ) * dy + ( p[2] - a[2] ) * dz ) / len2 : 0.0f;
	if( t < 0.0f )
		t = 0.0f;
	if( t > 1.0f )
		t = 1.0f;
	const float qx = a[0] + dx * t - p[0], qy = a[1] + dy * t - p[1], qz = a[2] + dz * t - p[2];
	return qx * qx + qy * qy + qz * qz;
}
float Len( const float a[3], const float b[3] )
{
	const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
	return sqrtf( dx * dx + dy * dy + dz * dz );
}
float NanZero( float v ) { return v != v ? 0.0f : v; }
}

Split EscortRoles( int bots, int groups, int routes )
{
	(void)routes;
	Split s = { 0, 0, 0 };
	if( bots <= 0 )
		return s;
	if( groups <= 0 )
		groups = 1;
	s.leaders = bots < groups ? bots : groups;
	const int rest = bots - s.leaders;
	s.flankers = rest / 3;
	s.escorts = rest - s.flankers;
	return s;
}

int DealEscorts( const int *hostagesPerLeader, int leaders, int escorts, int *outPerLeader )
{
	if( !outPerLeader || leaders <= 0 )
		return 0;
	for( int i = 0; i < leaders; i++ )
		outPerLeader[i] = 0;
	if( !hostagesPerLeader || escorts <= 0 )
		return 0;
	int dealt = 0;
	for( int i = 0; i < leaders && dealt < escorts; i++ )
	{
		outPerLeader[i] = 1;
		dealt++;
	}
	while( dealt < escorts )
	{
		int best = 0;
		float bestKey = -1.0f;
		for( int i = 0; i < leaders; i++ )
		{
			const float key = (float)( hostagesPerLeader[i] > 0 ? hostagesPerLeader[i] : 1 ) / (float)( outPerLeader[i] + 1 );
			if( key > bestKey + 0.0001f )
			{
				best = i;
				bestKey = key;
			}
		}
		outPerLeader[best]++;
		dealt++;
	}
	return dealt;
}

EscortMove EscortAction( float along, bool leaderStopped )
{
	if( along != along )
		return EscortMove::Advance;
	if( along > kAheadMaxU )
		return EscortMove::Hold;
	if( leaderStopped && along >= kAheadMinU )
		return EscortMove::Hold;
	return EscortMove::Advance;
}

FlankMove FlankerPace( float myProgress, float leaderProgress, float leaderToZoneU, int routes, float waited, PushWhy *why )
{
	PushWhy w = PushWhy::None;
	if( routes <= 1 )
		w = PushWhy::OneRoute;
	else if( leaderToZoneU >= 0.0f && leaderToZoneU <= kFlankPushU )
		w = PushWhy::LeaderNear;
	else if( waited >= kFlankWaitMaxS )
		w = PushWhy::Waited;
	if( why )
		*why = w;
	if( w != PushWhy::None )
		return FlankMove::Push;
	if( NanZero( myProgress ) > NanZero( leaderProgress ) + kFlankLead )
		return FlankMove::Wait;
	return FlankMove::Advance;
}

const char *PushWhyName( PushWhy w )
{
	switch( w )
	{
	case PushWhy::OneRoute: return "one-route";
	case PushWhy::LeaderNear: return "leader-near";
	case PushWhy::Waited: return "waited";
	default: break;
	}
	return "";
}

float AlongPolyline( const float ( *pts )[3], int n, const float p[3] )
{
	if( !pts || !p || n < 2 )
		return 0.0f;
	float best = 1e30f, bestAlong = 0.0f, run = 0.0f;
	for( int i = 0; i + 1 < n; i++ )
	{
		float t;
		const float d2 = Seg( pts[i], pts[i + 1], p, t );
		const float segLen = Len( pts[i], pts[i + 1] );
		if( d2 < best )
		{
			best = d2;
			bestAlong = run + segLen * t;
		}
		run += segLen;
	}
	return bestAlong;
}

float PolylineLength( const float ( *pts )[3], int n )
{
	if( !pts || n < 2 )
		return 0.0f;
	float run = 0.0f;
	for( int i = 0; i + 1 < n; i++ )
		run += Len( pts[i], pts[i + 1] );
	return run;
}

bool PointAlongPolyline( const float ( *pts )[3], int n, float d, float out[3] )
{
	if( !pts || !out || n < 1 )
		return false;
	if( d < 0.0f || d != d )
		d = 0.0f;
	for( int i = 0; i + 1 < n; i++ )
	{
		const float segLen = Len( pts[i], pts[i + 1] );
		if( d <= segLen && segLen > 0.0001f )
		{
			const float t = d / segLen;
			for( int k = 0; k < 3; k++ )
				out[k] = pts[i][k] + ( pts[i + 1][k] - pts[i][k] ) * t;
			return true;
		}
		d -= segLen;
	}
	for( int k = 0; k < 3; k++ )
		out[k] = pts[n - 1][k];
	return true;
}

bool NeedsRescue( tf_hostage_control::Control c )
{
	using tf_hostage_control::Control;
	switch( c )
	{
	case Control::Held:
	case Control::GoingHome:
	case Control::LedByRebel:
	case Control::Lost:
	case Control::EscapingAlone:
		return true;
	default: break;
	}
	return false;
}

int PickFetcher( const FetchCand *c, int n )
{
	if( !c || n <= 0 )
		return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !c[i].alive || c[i].hasFollowers )
			continue;
		if( best < 0 )
		{
			best = i;
			continue;
		}
		const bool iPref = c[i].sameGroup && c[i].isEscortOrFlanker, bPref = c[best].sameGroup && c[best].isEscortOrFlanker;
		if( iPref != bPref )
		{
			if( iPref )
				best = i;
			continue;
		}
		if( c[i].routeLen < c[best].routeLen )
			best = i;
	}
	return best;
}

const char *EscortMoveName( EscortMove m ) { return m == EscortMove::Hold ? "hold" : "advance"; }
const char *FlankMoveName( FlankMove m )
{
	switch( m )
	{
	case FlankMove::Wait: return "wait";
	case FlankMove::Push: return "push";
	default: break;
	}
	return "advance";
}
}
