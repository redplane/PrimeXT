/*
tf_bot_hostage.cpp - Tactical Force P15cm.6: see tf_bot_hostage.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_hostage.h"
#include <math.h>
#include <string.h>

namespace tf_bot
{
namespace
{
float Dist3( const float *a, const float *b )
{
	const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	return sqrtf( x * x + y * y + z * z );
}

int Find( int *parent, int i )
{
	while( parent[i] != i )
	{
		parent[i] = parent[parent[i]];
		i = parent[i];
	}
	return i;
}

float Clamp01( float v ) { return v < 0.0f ? 0.0f : ( v > 1.0f ? 1.0f : v ); }

// the closest distance between segment p1-q1 and segment p2-q2 (Ericson, Real-Time Collision Detection 5.1.9); s receives the parameter on the first segment
float SegSegDist( const float *p1, const float *q1, const float *p2, const float *q2, float &sOut )
{
	float d1[3], d2[3], r[3];
	for( int i = 0; i < 3; i++ )
	{
		d1[i] = q1[i] - p1[i];
		d2[i] = q2[i] - p2[i];
		r[i] = p1[i] - p2[i];
	}
	const float a = d1[0] * d1[0] + d1[1] * d1[1] + d1[2] * d1[2];
	const float e = d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2];
	const float f = d2[0] * r[0] + d2[1] * r[1] + d2[2] * r[2];
	float s, t;
	const float eps = 1e-6f;
	if( a <= eps && e <= eps )
	{
		s = t = 0.0f;
	}
	else if( a <= eps )
	{
		s = 0.0f;
		t = Clamp01( f / e );
	}
	else
	{
		const float c = d1[0] * r[0] + d1[1] * r[1] + d1[2] * r[2];
		if( e <= eps )
		{
			t = 0.0f;
			s = Clamp01( -c / a );
		}
		else
		{
			const float b = d1[0] * d2[0] + d1[1] * d2[1] + d1[2] * d2[2];
			const float denom = a * e - b * b;
			s = denom > eps ? Clamp01(( b * f - c * e ) / denom ) : 0.0f;
			t = ( b * s + f ) / e;
			if( t < 0.0f )
			{
				t = 0.0f;
				s = Clamp01( -c / a );
			}
			else if( t > 1.0f )
			{
				t = 1.0f;
				s = Clamp01(( b - c ) / a );
			}
		}
	}
	float c1[3], c2[3];
	for( int i = 0; i < 3; i++ )
	{
		c1[i] = p1[i] + d1[i] * s;
		c2[i] = p2[i] + d2[i] * t;
	}
	sOut = s;
	return Dist3( c1, c2 );
}
}

int GroupHostages( const HostageView *h, int n, int *groupOf, float ( *centres )[3], int maxGroups )
{
	if( !h || n <= 0 || !groupOf || maxGroups <= 0 )
		return 0;
	if( n > 64 )
		n = 64;
	int parent[64];
	for( int i = 0; i < n; i++ )
		parent[i] = i;
	for( int i = 0; i < n; i++ )
		for( int j = i + 1; j < n; j++ )
			if( Dist3( h[i].pos, h[j].pos ) <= kHostageGroupRadius )
			{
				const int a = Find( parent, i ), b = Find( parent, j );
				if( a != b )
					parent[b > a ? b : a] = b > a ? a : b;	// the lowest index is the root: groups are numbered in the order of their first hostage
			}
	int rootGroup[64];
	for( int i = 0; i < n; i++ )
		rootGroup[i] = -1;
	int groups = 0;
	for( int i = 0; i < n; i++ )
	{
		const int r = Find( parent, i );
		if( rootGroup[r] < 0 )
			rootGroup[r] = groups < maxGroups ? groups++ : maxGroups - 1;	// the extra groups join the last one
		groupOf[i] = rootGroup[r];
	}
	if( centres )
	{
		int count[64] = {};
		for( int g = 0; g < groups; g++ )
			centres[g][0] = centres[g][1] = centres[g][2] = 0.0f;
		for( int i = 0; i < n; i++ )
		{
			const int g = groupOf[i];
			for( int k = 0; k < 3; k++ )
				centres[g][k] += h[i].pos[k];
			count[g]++;
		}
		for( int g = 0; g < groups; g++ )
			if( count[g] > 0 )
				for( int k = 0; k < 3; k++ )
					centres[g][k] /= (float)count[g];
	}
	return groups;
}

const char *HostageTaskName( HostageTask t )
{
	switch( t )
	{
	case HostageTask::None: return "none";
	case HostageTask::GoTo: return "goto";
	case HostageTask::Call: return "call";
	case HostageTask::LeadOut: return "lead";
	case HostageTask::Return: return "return";
	case HostageTask::Hunt: return "hunt";
	}
	return "?";
}

HostageOut DecideHostageTask( const HostageSelfIn &s, const HostageView *h, int n, float callRange )
{
	HostageOut o = { HostageTask::None, 0, 0 };
	if( !s.sf )
		return o;
	if( !h )
		n = 0;
	int firstFollower = 0;
	for( int i = 0; i < n; i++ )
		if( h[i].alive && !h[i].rescued && h[i].following && h[i].leader == s.me )
		{
			if( !firstFollower )
				firstFollower = h[i].ent;
			o.followers++;
		}
	if( o.followers > 0 && s.newRules )
	{
		// P15cx.6 (fix 1): collecting ends kCollectCapS after the first follower or when full; else the kept target while it is callable and in the ring; else the nearest callable hostage in the ring (by path, with the hysteresis)
		o.targetEnt = firstFollower;
		if( s.sinceFirstFollowerS >= kCollectCapS )
		{
			o.task = HostageTask::LeadOut;
			o.endWhy = 1;
			return o;
		}
		if( o.followers >= kMaxLeadFollowers )
		{
			o.task = HostageTask::LeadOut;
			o.endWhy = 2;
			return o;
		}
		int pick = -1;
		float pickD = 1e30f;
		for( int pass = 0; pass < 2 && pick < 0; pass++ )
			for( int i = 0; i < n; i++ )
			{
				const HostageView &v = h[i];
				if( !v.alive || v.rescued || v.following || v.refusesMe || v.unreachable || v.skip )
					continue;
				if( pass == 0 && ( s.collectKeepEnt == 0 || v.ent != s.collectKeepEnt ))
					continue;
				const float straight = Dist3( s.pos, v.pos );
				const bool inRing = straight <= callRange || InCollectRing( v.pathToMe, straight, pass == 0 || v.ringBefore );
				if( !inRing )
					continue;
				const float d = v.pathToMe >= 0.0f ? v.pathToMe : straight;
				if( pass == 0 || d < pickD )
				{
					pick = i;
					pickD = d;
				}
			}
		if( pick >= 0 )
		{
			o.task = Dist3( s.pos, h[pick].pos ) <= callRange ? HostageTask::Call : HostageTask::GoTo;
			o.targetEnt = h[pick].ent;
			return o;
		}
		o.task = HostageTask::LeadOut;
		o.endWhy = 3;
		return o;
	}
	if( o.followers > 0 )
	{
		// the rest of the group first: the nearest callable hostage within kCollectRange (a close call ignores the lock)
		int near = -1;
		float nearD = o.followers < kMaxLeadFollowers ? kCollectRange : -1.0f;
		for( int i = 0; i < n; i++ )
		{
			const HostageView &v = h[i];
			if( !v.alive || v.rescued || v.following || v.refusesMe || v.unreachable || v.skip )
				continue;
			const float d = Dist3( s.pos, v.pos );
			if( d <= nearD )
			{
				nearD = d;
				near = i;
			}
		}
		if( near >= 0 )
		{
			o.task = nearD <= callRange ? HostageTask::Call : HostageTask::GoTo;
			o.targetEnt = h[near].ent;
			return o;
		}
		o.task = HostageTask::LeadOut;
		o.targetEnt = firstFollower;
		return o;
	}
	// the candidates: alive, not rescued, not following anybody, not refusing me
	// the path lengths are used only when they are known for every candidate (a path length and a straight distance are not comparable)
	bool allKnown = true;
	for( int i = 0; i < n; i++ )
		if( h[i].alive && !h[i].rescued && !h[i].following && !h[i].refusesMe && !h[i].unreachable && !h[i].skip && h[i].pathToMe < 0.0f )
			allKnown = false;
	int callPick = -1, walkPick = -1, keepPick = -1;
	float callBest = 1e30f, walkBest = 1e30f, keepD = 1e30f;
	bool callMine = false;
	for( int i = 0; i < n; i++ )
	{
		const HostageView &v = h[i];
		if( !v.alive || v.rescued || v.following || v.refusesMe || v.skip )
			continue;
		const float straight = Dist3( s.pos, v.pos );
		if( straight <= callRange )
		{
			// a hostage that was mine and fled is called first; then the nearest
			const bool better = callPick < 0 || ( v.wasMine && !callMine ) || ( v.wasMine == callMine && straight < callBest );
			if( better )
			{
				callPick = i;
				callBest = straight;
				callMine = v.wasMine;
			}
		}
		if( v.unreachable )
			continue;
		const float d = ( allKnown ? v.pathToMe : straight ) * ( v.claimed ? kClaimedPenalty : 1.0f );
		if( d < walkBest )
		{
			walkBest = d;
			walkPick = i;
		}
		if( s.keepEnt != 0 && v.ent == s.keepEnt )
		{
			keepPick = i;
			keepD = d;
		}
	}
	if( callPick >= 0 )
	{
		o.task = HostageTask::Call;
		o.targetEnt = h[callPick].ent;
		return o;
	}
	if( walkPick >= 0 )
	{
		// the walk keeps its hostage unless another one is clearly nearer (a path length and a straight distance flip a close choice back and forth)
		int pick = walkPick;
		if( keepPick >= 0 && ( s.strongKeep || keepD <= walkBest * kKeepTargetFactor + 1.0f ))
			pick = keepPick;
		// a hostage of his that fled is gone back for first, else the nearest
		float best = 1e30f;
		int mine = -1;
		for( int i = 0; i < n; i++ )
		{
			const HostageView &v = h[i];
			if( !v.wasMine || !v.alive || v.rescued || v.following || v.refusesMe || v.unreachable || v.skip )
				continue;
			const float d = allKnown ? v.pathToMe : Dist3( s.pos, v.pos );
			if( d < best )
			{
				best = d;
				mine = i;
			}
		}
		if( mine >= 0 )
			pick = mine;
		o.task = h[pick].wasMine ? HostageTask::Return : HostageTask::GoTo;
		o.targetEnt = h[pick].ent;
		return o;
	}
	o.task = HostageTask::Hunt;
	return o;
}

bool InCollectRing( float pathU, float straightU, bool inRingBefore )
{
	if( !( pathU >= 0.0f ) || !( straightU >= 0.0f ))
		return false;		// an unknown path (< 0) or a NaN
	if( pathU > kCollectPathMaxU || pathU > kCollectPathFactor * straightU + kCollectPathSlackU )
		return false;
	return pathU <= ( inRingBefore ? kCollectLeaveU : kCollectEnterU );
}

bool CallFromStall( float gainedU, float windowS, bool inSight, float straightU )
{
	return inSight && windowS >= kStallWindowS && gainedU < kStallGainU && straightU >= 0.0f && straightU <= kStallCallRangeU;
}

float FileLengthU( int followers )
{
	return followers <= 0 ? 0.0f : kFileFirstU + kFileStepU * (float)( followers - 1 );
}

bool FileFitsZone( float zoneDepthAlongU, float leaderDepthU, int followers )
{
	const float room = leaderDepthU < zoneDepthAlongU ? leaderDepthU : zoneDepthAlongU;
	return FileLengthU( followers ) <= room;
}

float WalkThroughPastEdgeU( int followers )
{
	return FileLengthU( followers ) + kThroughExtraU;
}

LagAction LeaderLagAction( const LagIn &in )
{
	if( !in.stranded && in.lag <= kLeadWaitLag )
		return LagAction::Continue;
	if( !in.stranded && in.waited < kLeadWaitMax )
		return LagAction::Wait;
	if( in.routeBack && in.lag <= kTurnBackMaxDist && in.backTrips < kMaxTurnBacks )
		return LagAction::GoBack;
	return LagAction::Continue;
}

const char *LagActionName( LagAction a )
{
	switch( a )
	{
	case LagAction::Wait: return "wait";
	case LagAction::GoBack: return "back";
	default: return "continue";
	}
}

bool LeaderShouldWalk( float farthestFollowerLag )
{
	return farthestFollowerLag > kLeadLag;
}

bool LeaderWalking( float farthestFollowerLag, bool wasWalking )
{
	return wasWalking ? farthestFollowerLag > kLeadLag - kLeadLagHysteresis : LeaderShouldWalk( farthestFollowerLag );
}

int DealGuards( const int *livingPerGroup, int groups, int bots, int *outPerGroup )
{
	if( !outPerGroup || groups <= 0 )
		return 0;
	for( int g = 0; g < groups; g++ )
		outPerGroup[g] = 0;
	if( !livingPerGroup || bots <= 0 )
		return 0;
	int dealt = 0;
	for( int g = 0; g < groups && dealt < bots; g++ )
		if( livingPerGroup[g] > 0 )
		{
			outPerGroup[g] = 1;
			dealt++;
		}
	while( dealt < bots )
	{
		int best = -1;
		float bestKey = 0.0f;
		for( int g = 0; g < groups; g++ )
		{
			if( livingPerGroup[g] <= 0 )
				continue;
			const float key = (float)livingPerGroup[g] / (float)( outPerGroup[g] + 1 );
			if( best < 0 || key > bestKey )
			{
				best = g;
				bestKey = key;
			}
		}
		if( best < 0 )
			break;		// no group has a living hostage
		outPerGroup[best]++;
		dealt++;
	}
	return dealt;
}

bool LeashAllowsChase( float targetDistFromCentre, float myDistFromCentre )
{
	const float limit = kGuardRadius + kGuardLeash;
	return targetDistFromCentre <= limit && myDistFromCentre <= limit;
}

bool EntranceOfRoute( const float ( *pts )[3], int n, float ahead, float out[3] )
{
	if( !pts || n <= 0 || !out )
		return false;
	float walked = 0.0f;
	int i = n - 1;
	while( i > 0 && walked < ahead )
	{
		walked += Dist3( pts[i], pts[i - 1] );
		i--;
	}
	for( int k = 0; k < 3; k++ )
		out[k] = pts[i][k];
	return true;
}

int AddEntrance( float ( *list )[3], int n, int max, const float p[3], float mergeRadius )
{
	if( !list || !p || n >= max )
		return n;
	for( int i = 0; i < n; i++ )
		if( Dist3( list[i], p ) <= mergeRadius )
			return n;
	for( int k = 0; k < 3; k++ )
		list[n][k] = p[k];
	return n + 1;
}

float AimMargin( float distToTarget )
{
	if( !( distToTarget > 0.0f ))
		return 0.0f;
	const float m = distToTarget * kHostageAimMargin;
	return m > kHostageAimMarginMax ? kHostageAimMarginMax : m;
}

bool HostageInLineOfFire( const float muzzle[3], const float target[3], const float ( *hostageFeet )[3], const float *hostageHeights, int n, int *which, float extraRadius )
{
	if( which )
		*which = -1;
	if( !muzzle || !target || !hostageFeet || !hostageHeights || n <= 0 )
		return false;
	const float radius = kHostageBodyRadius + ( extraRadius > 0.0f ? extraRadius : 0.0f );
	for( int i = 0; i < n; i++ )
	{
		const float top[3] = { hostageFeet[i][0], hostageFeet[i][1], hostageFeet[i][2] + hostageHeights[i] };
		float s = 0.0f;
		const float d = SegSegDist( muzzle, target, hostageFeet[i], top, s );
		if( d > radius )
			continue;
		if( which )
			*which = i;
		return true;
	}
	return false;
}

int ZoneHolderCount( int rebelBots, int zones )
{
	if( rebelBots <= 0 )
		return 0;
	int h = ( rebelBots + 1 ) / 2;
	if( zones > 0 )
	{
		const int perZone = zones < rebelBots ? zones : rebelBots;
		if( perZone > h )
			h = perZone;
	}
	return h;
}

int DealZones( const int *routesPerZone, int zones, int holders, int *outPerZone )
{
	if( !outPerZone || zones <= 0 )
		return 0;
	for( int z = 0; z < zones; z++ )
		outPerZone[z] = 0;
	if( !routesPerZone || holders <= 0 )
		return 0;
	int dealt = 0;
	bool done[16] = {};
	const int cap = zones < 16 ? zones : 16;
	// one holder per zone first, the zone with the most routes first (ties: the lower index)
	for( int k = 0; k < cap && dealt < holders; k++ )
	{
		int best = -1;
		for( int z = 0; z < cap; z++ )
			if( !done[z] && ( best < 0 || routesPerZone[z] > routesPerZone[best] ))
				best = z;
		done[best] = true;
		outPerZone[best] = 1;
		dealt++;
	}
	while( dealt < holders )
	{
		int best = -1;
		float bestKey = 0.0f;
		for( int z = 0; z < cap; z++ )
		{
			const float key = (float)( routesPerZone[z] > 0 ? routesPerZone[z] : 1 ) / (float)( outPerZone[z] + 1 );
			if( best < 0 || key > bestKey )
			{
				best = z;
				bestKey = key;
			}
		}
		outPerZone[best]++;
		dealt++;
	}
	return dealt;
}

RebelGoal RebelHunterGoal( const RebelGoalIn &in )
{
	if( in.sfThreat )
		return RebelGoal::None;
	if( in.hostageSeen )
		return RebelGoal::ShootHostage;
	if( in.leaderSeen )
		return RebelGoal::ShootLeader;
	if( in.ambusher )
		return RebelGoal::None;		// P15cx.3 (H141): an ambusher waits at its spot; no known group is walked to, no Special Force player hunted
	if( in.knownGroups > 0 && in.groupReachable )
		return RebelGoal::KnownGroup;
	return RebelGoal::HuntSf;
}

const char *RebelGoalName( RebelGoal g )
{
	switch( g )
	{
	case RebelGoal::ShootHostage: return "shoot-hostage";
	case RebelGoal::ShootLeader: return "shoot-leader";
	case RebelGoal::KnownGroup: return "known-group";
	case RebelGoal::HuntSf: return "hunt-sf";
	default: return "none";
	}
}

bool RebelShootsHostage( bool holder, float distToHolderZoneCentre, bool hostageSeen, bool sfThreat )
{
	if( !hostageSeen || sfThreat )
		return false;
	if( holder )
		return distToHolderZoneCentre == distToHolderZoneCentre && distToHolderZoneCentre <= kGuardRadius + kGuardLeash;
	return true;
}

bool HoldsFireFor( bool shooterIsRebel, tf_hostage_control::Control c )
{
	using tf_hostage_control::Control;
	if( shooterIsRebel || c == Control::Rescued || c == Control::Dead || c >= Control::Count )
		return false;
	return true;
}

int KnownGroups( const IntelView *in, int n, float ( *centres )[3], int *count, int maxGroups )
{
	if( !in || n <= 0 || maxGroups <= 0 )
		return 0;
	int groupOf[64];
	if( n > 64 )
		n = 64;
	for( int i = 0; i < n; i++ )
		groupOf[i] = -1;
	int groups = 0;
	for( int i = 0; i < n; i++ )
	{
		if( !in[i].valid || in[i].gone || groupOf[i] >= 0 )
			continue;
		const int g = groups < maxGroups ? groups++ : maxGroups - 1;
		groupOf[i] = g;
		int stack[64], sp = 0;
		stack[sp++] = i;
		while( sp > 0 )
		{
			const int a = stack[--sp];
			for( int j = 0; j < n; j++ )
				if( groupOf[j] < 0 && in[j].valid && !in[j].gone && Dist3( in[a].pos, in[j].pos ) <= kHostageGroupRadius )
				{
					groupOf[j] = g;
					stack[sp++] = j;
				}
		}
	}
	for( int g = 0; g < groups; g++ )
	{
		float sum[3] = { 0, 0, 0 };
		int c = 0;
		for( int i = 0; i < n; i++ )
			if( groupOf[i] == g )
			{
				for( int a = 0; a < 3; a++ )
					sum[a] += in[i].pos[a];
				c++;
			}
		if( count )
			count[g] = c;
		if( centres )
			for( int a = 0; a < 3; a++ )
				centres[g][a] = c > 0 ? sum[a] / (float)c : 0.0f;
	}
	return groups;
}

float HostageAimMargin( float distToTarget, float coneDeg )
{
	if( !( distToTarget > 0.0f ) || !( coneDeg > 0.0f ))
		return 0.0f;
	const float m = distToTarget * tanf( coneDeg * 3.14159265f / 180.0f );
	const float cap = kHostageAimMarginMax * 2.0f;
	return m > cap ? cap : m;
}

int PickClearAimPoint( const float muzzle[3], const float ( *points )[3], int nPoints, float coneDeg, const float ( *hostageFeet )[3], const float *hostageHeights, int nh, int *blockingHostage )
{
	if( blockingHostage )
		*blockingHostage = -1;
	if( !muzzle || !points || nPoints <= 0 )
		return -1;
	if( !hostageFeet || !hostageHeights || nh <= 0 )
		return 0;
	for( int p = 0; p < nPoints; p++ )
	{
		const float dist = Dist3( muzzle, points[p] );
		const float radius = kHostageBodyRadius + HostageAimMargin( dist, coneDeg );
		int blocker = -1;
		// the shot itself: muzzle to the point
		for( int i = 0; i < nh && blocker < 0; i++ )
		{
			const float top[3] = { hostageFeet[i][0], hostageFeet[i][1], hostageFeet[i][2] + hostageHeights[i] };
			float s = 0.0f;
			if( SegSegDist( muzzle, points[p], hostageFeet[i], top, s ) <= radius )
				blocker = i;
		}
		// a miss flies on: the stretch past the point only counts inside the aim cone (the capsule radius at the far end)
		if( blocker < 0 && dist > 1.0f )
		{
			float past[3];
			for( int k = 0; k < 3; k++ )
				past[k] = points[p][k] + ( points[p][k] - muzzle[k] ) / dist * kHostageBeyondTarget;
			const float farRadius = kHostageBodyRadius + HostageAimMargin( dist + kHostageBeyondTarget, coneDeg );
			for( int i = 0; i < nh && blocker < 0; i++ )
			{
				const float top[3] = { hostageFeet[i][0], hostageFeet[i][1], hostageFeet[i][2] + hostageHeights[i] };
				float s = 0.0f;
				if( SegSegDist( points[p], past, hostageFeet[i], top, s ) <= farRadius )
					blocker = i;
			}
		}
		if( blocker < 0 )
			return p;
		if( p == 0 && blockingHostage )
			*blockingHostage = blocker;
	}
	return -1;
}

bool HostageNearBlast( const float landing[3], const float ( *hostageFeet )[3], int n, float radius )
{
	if( !landing || !hostageFeet )
		return false;
	for( int i = 0; i < n; i++ )
		if( Dist3( landing, hostageFeet[i] ) <= radius )
			return true;
	return false;
}
}
