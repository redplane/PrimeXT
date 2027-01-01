/*
tf_hostage_follow.cpp - Tactical Force P15ct.7: the pure rules of a hostage that follows its rescuer strictly (see tf_hostage_follow.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_follow.h"
#include "weapons/tf_speed.h"
#include <math.h>

namespace tf_hostage_follow
{
namespace
{
float Dist3( const float a[3], const float b[3] )
{
	const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
	return sqrtf( dx * dx + dy * dy + dz * dz );
}
}

void Trail::Clear( void )
{
	m_first = 0;
	m_count = 0;
	m_dropped = 0;
}

const TrailPoint &Trail::At( int i ) const
{
	static const TrailPoint kZero = { { 0, 0, 0 }, 0.0f, 0 };
	if( m_count <= 0 )
		return kZero;
	if( i < 0 )
		i = 0;
	if( i >= m_count )
		i = m_count - 1;
	return Raw( i );
}

int Trail::Sample( const float feet[3], float time, unsigned char flags )
{
	if( m_count > 0 )
	{
		const TrailPoint &n = Raw( m_count - 1 );
		const float d = Dist3( n.pos, feet );
		if( d > kTrailCut )
		{
			const int keep = m_dropped;
			Clear();
			m_dropped = keep;	// the held indexes of the owner restart anyway; the counter keeps counting
			TrailPoint &p = m_p[0];
			p.pos[0] = feet[0];
			p.pos[1] = feet[1];
			p.pos[2] = feet[2];
			p.time = time;
			p.flags = flags;
			m_count = 1;
			return 2;
		}
		if( d < kTrailSpacing && n.flags == flags )
			return 0;
	}
	if( m_count >= kTrailPoints )
	{
		m_first = ( m_first + 1 ) % kTrailPoints;
		m_count--;
		m_dropped++;
	}
	TrailPoint &p = m_p[( m_first + m_count ) % kTrailPoints];
	p.pos[0] = feet[0];
	p.pos[1] = feet[1];
	p.pos[2] = feet[2];
	p.time = time;
	p.flags = flags;
	m_count++;
	return 1;
}

float Trail::LengthFromPoint( int i ) const
{
	if( m_count <= 0 )
		return 0.0f;
	if( i < 0 )
		i = 0;
	float len = 0.0f;
	for( int k = i; k + 1 < m_count; k++ )
		len += Dist3( Raw( k ).pos, Raw( k + 1 ).pos );
	return len;
}

float Trail::LengthFrom( int i, const float from[3] ) const
{
	if( m_count <= 0 )
		return 0.0f;
	if( i < 0 )
		i = 0;
	if( i >= m_count )
		i = m_count - 1;
	return Dist3( from, Raw( i ).pos ) + LengthFromPoint( i );
}

int Trail::Nearest( const float p[3], int hint, float maxDist ) const
{
	if( m_count <= 0 )
		return -1;
	if( hint < 0 )
		hint = 0;
	if( hint > m_count )
		hint = m_count;
	int best = -1;
	float bestD = maxDist;
	for( int k = hint; k < m_count; k++ )
	{
		const float d = Dist3( Raw( k ).pos, p );
		if( d <= bestD )
		{
			bestD = d;
			best = k;
		}
	}
	if( best >= 0 )
		return best;
	for( int k = 0; k < hint; k++ )
	{
		const float d = Dist3( Raw( k ).pos, p );
		if( d <= bestD )
		{
			bestD = d;
			best = k;
		}
	}
	return best;
}

int Trail::PointBehindHead( float along ) const
{
	if( m_count <= 0 )
		return -1;
	int k = m_count - 1;
	float cum = 0.0f;
	while( k > 0 )
	{
		const float step = Dist3( Raw( k ).pos, Raw( k - 1 ).pos );
		if( cum + step > along )
			break;
		cum += step;
		k--;
	}
	return k;
}

void Trail::DropBefore( int i )
{
	if( i <= 0 )
		return;
	if( i > m_count )
		i = m_count;
	m_first = ( m_first + i ) % kTrailPoints;
	m_count -= i;
	m_dropped += i;
}

bool Trail::SegmentFlagged( int from, int to, unsigned char mask ) const
{
	if( m_count <= 0 )
		return false;
	if( from < 0 )
		from = 0;
	if( to >= m_count )
		to = m_count - 1;
	for( int k = from; k <= to; k++ )
		if( Raw( k ).flags & mask )
			return true;
	return false;
}

float SlotDistance( int order )
{
	return kSlotFirst + ( order < 0 ? 0 : order ) * kSlotGap;
}

int FileOrder( const float *followStartTimes, int n, int me )
{
	if( !followStartTimes || me < 0 || me >= n )
		return 0;
	int rank = 0;
	for( int j = 0; j < n; j++ )
	{
		if( j == me )
			continue;
		if( followStartTimes[j] < followStartTimes[me] || ( followStartTimes[j] == followStartTimes[me] && j < me ))
			rank++;
	}
	return rank;
}

Mode DecideMode( const ModeIn &in )
{
	if( in.excess <= kSlotTolerance && !in.leaderMoving )
		return Mode::Stand;
	if( in.directClear )
		return Mode::Direct;
	if( in.onTrail && in.nextSegmentWalkable && !in.trailCut )
		return Mode::Trail;
	return Mode::Graph;
}

float FollowSpeed( float leaderSpeed, float excess, bool ducked )
{
	if( excess < -kSlotTolerance )
		return leaderSpeed * kAheadFactor;
	const float run = ( ducked ? tf_speed::kMinCrouchSpeed : tf_speed::kBaseMaxSpeed ) * kCatchUpFactor;
	const float walk = ducked ? tf_speed::kMinCrouchSpeed : tf_speed::kMinMaxSpeed;
	float s = leaderSpeed + kCatchUpGain * ( excess > 0.0f ? excess : 0.0f );
	if( excess > kSlotTolerance && s < walk )
		s = walk;
	if( s > run )
		s = run;
	return s;
}

bool RunGait( float speed )
{
	return speed > tf_speed::kRunThreshold;
}

bool RejoinEligible( float dist, float flat, float dz, bool air, bool banned, float reach, float maxDrop, float maxRise )
{
	return !air && !banned && flat >= kRejoinMinFlat && dist <= reach && dz >= -maxDrop && dz <= maxRise;
}

float RejoinReach( int round )
{
	return round < 2 ? kRejoinReach : kRejoinWideReach;
}

bool RejoinBanned( int idx, int bannedIdx, float now, float bannedUntil )
{
	return bannedIdx >= 0 && now < bannedUntil && idx >= bannedIdx - 2 && idx <= bannedIdx + 2;
}

Recover RecoverStep( float stalledFor )
{
	if( stalledFor < kStallTime )
		return Recover::None;
	if( stalledFor < kStallTime + kSlideFor )
		return Recover::Slide;
	if( stalledFor < kHopAfter )
		return Recover::GraphAhead;
	return Recover::Hop;
}

bool StrictRescue( bool following, bool ledBySf )
{
	return following && ledBySf;
}

const char *ModeName( Mode m )
{
	switch( m )
	{
	case Mode::Stand: return "stand";
	case Mode::Direct: return "direct";
	case Mode::Trail: return "trail";
	case Mode::Graph: return "graph";
	default: return "";
	}
}

const char *RecoverName( Recover r )
{
	switch( r )
	{
	case Recover::None: return "none";
	case Recover::Slide: return "slide";
	case Recover::GraphAhead: return "graph-ahead";
	case Recover::Hop: return "hop";
	default: return "";
	}
}

int PickHandover( const HandoverCand *c, int n, float reach )
{
	int best = -1;
	float bestD = 0.0f;
	for( int i = 0; c && i < n; i++ )
	{
		if( !c[i].alive || !c[i].specialForce || c[i].isOldLeader || c[i].refusedByHostage || !c[i].lineOfSight || c[i].dist > reach )
			continue;
		if( best < 0 || c[i].dist < bestD )
		{
			best = i;
			bestD = c[i].dist;
		}
	}
	return best;
}

void LagStats::Clear( void )
{
	for( int &b : m_bucket )
		b = 0;
	m_n = 0;
	m_sum = 0.0f;
	m_max = 0.0f;
}

void LagStats::Add( float m )
{
	if( m < 0.0f )
		m = 0.0f;
	int b = (int)( m / kBucketM );
	if( b >= kBuckets )
		b = kBuckets - 1;
	m_bucket[b]++;
	m_n++;
	m_sum += m;
	if( m > m_max )
		m_max = m;
}

float LagStats::P95( void ) const
{
	if( m_n <= 0 )
		return 0.0f;
	const int want = (int)ceilf( 0.95f * (float)m_n );	// the 95th percentile sample (1-based rank)
	int cum = 0;
	for( int b = 0; b < kBuckets; b++ )
	{
		cum += m_bucket[b];
		if( cum >= want )
		{
			const float edge = (float)( b + 1 ) * kBucketM;
			return edge < m_max ? edge : m_max;
		}
	}
	return m_max;
}
}
