/*
tf_bot_goals.cpp - Tactical Force P15o: roam goal pick (see tf_bot_goals.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_goals.h"
#include "tf_bot_sites.h"

namespace tf_bot
{
namespace
{
float Clamp01( float r )
{
	if( r != r || r < 0.0f ) return 0.0f;
	return r >= 1.0f ? 0.9999f : r;
}

int Weight( const RoamCandidate &c, Personality p )
{
	int goal = 2, camp = 2;
	if( p == Personality::Rusher ) { goal = 3; camp = 1; }
	else if( p == Personality::Careful ) { goal = 1; camp = 3; }
	int w = 1;
	if( c.goalFlag && goal > w ) w = goal;
	if( c.campFlag && camp > w ) w = camp;
	return w;
}
}

int PickRoamNode( const RoamCandidate *c, int n, int current, Personality p, float roll )
{
	if( !c || n <= 0 )
		return -1;
	roll = Clamp01( roll );
	for( int pass = 0; pass < 2; pass++ )
	{
		int total = 0;
		for( int i = 0; i < n; i++ )
			if( c[i].node != current && ( pass == 1 || c[i].dist >= kRoamMinDist ))
				total += Weight( c[i], p );
		if( total == 0 )
			continue;
		int pick = (int)( roll * total );
		if( pick >= total ) pick = total - 1;
		for( int i = 0; i < n; i++ )
		{
			if( c[i].node == current || ( pass == 0 && c[i].dist < kRoamMinDist ))
				continue;
			pick -= Weight( c[i], p );
			if( pick < 0 )
				return c[i].node;
		}
	}
	return -1;
}

float PauseTime( bool camp, Personality p, float roll )
{
	roll = Clamp01( roll );
	float lo, hi;
	if( camp )
	{
		lo = 5.0f; hi = 12.0f;
		if( p == Personality::Careful ) { lo = 8.0f; hi = 16.0f; }
		else if( p == Personality::Rusher ) { lo = 3.0f; hi = 7.0f; }
	}
	else
	{
		lo = 1.0f; hi = 4.0f;
		if( p == Personality::Rusher ) { lo = 0.2f; hi = 1.5f; }
		else if( p == Personality::Careful ) { lo = 2.0f; hi = 5.0f; }
	}
	return lo + ( hi - lo ) * roll;
}

namespace
{
float Frac( float x ) { return x - (float)(int)x; }

bool Eligible( const Candidate &c, Team team, bool scoped, bool wantLine, bool anyLine )
{
	if( c.used || c.node < 0 )
		return false;
	if( team == Team::Rebel && c.teamCt )
		return false;
	if( team == Team::SpecialForce && c.teamT )
		return false;
	if( c.sniperFlag && !c.campFlag && !scoped )
		return false;
	if( wantLine && anyLine && !c.lineToTarget )
		return false;
	return true;
}

int PickFrom( const Candidate *c, int n, Team team, bool scoped, bool wantLine, float roll )
{
	if( !c || n <= 0 )
		return -1;
	bool anyLine = false;
	for( int i = 0; i < n; i++ )
		if( Eligible( c[i], team, scoped, false, false ) && c[i].lineToTarget )
			anyLine = true;
	for( int pass = 0; pass < 2; pass++ )		// camp-flagged first, then any eligible
	{
		int count = 0;
		for( int i = 0; i < n; i++ )
			if( Eligible( c[i], team, scoped, wantLine, anyLine ) && ( pass == 1 || c[i].campFlag ))
				count++;
		if( count == 0 )
			continue;
		if( !( roll == roll ) || roll < 0.0f ) roll = 0.0f;
		float total = 0.0f;
		for( int i = 0; i < n; i++ )
			if( Eligible( c[i], team, scoped, wantLine, anyLine ) && ( pass == 1 || c[i].campFlag ))
				total += 1.0f + ( c[i].favour > 0.0f ? c[i].favour : 0.0f );
		const float x = roll * total;
		float acc = 0.0f;
		int last = -1;
		for( int i = 0; i < n; i++ )
			if( Eligible( c[i], team, scoped, wantLine, anyLine ) && ( pass == 1 || c[i].campFlag ))
			{
				acc += 1.0f + ( c[i].favour > 0.0f ? c[i].favour : 0.0f );
				last = c[i].node;
				if( x < acc )
					return c[i].node;
			}
		return last;
	}
	return -1;
}
}

int PickAttackSite( const float *d, int sites, Personality p, const int *sfNear, const int *recent, float roll, float *weightsOut )
{
	// 1 / pathDist per reachable site, Rusher x2 on the nearest, Careful x2 on the site with fewer Special Force, a site planted at in the last two rounds x0.5,
	// no reachable site below 30 % (Q-B12 revision: C1 showed every plant at the same site), then a seeded roll over the cumulative weights
	if( weightsOut )
		for( int i = 0; i < sites && i < kMaxSites; i++ )
			weightsOut[i] = 0.0f;
	if( !d || sites <= 0 )
		return -1;
	if( sites > kMaxSites ) sites = kMaxSites;
	if( !( roll == roll ) || roll < 0.0f ) roll = 0.0f;
	if( roll >= 1.0f ) roll = 0.9999f;
	float w[kMaxSites];
	int reach = 0, nearest = -1, fewer = -1;
	for( int i = 0; i < sites; i++ )
	{
		w[i] = 0.0f;
		if( d[i] < 0.0f )
			continue;
		reach++;
		w[i] = 1.0f / ( d[i] < 64.0f ? 64.0f : d[i] );
		if( nearest < 0 || d[i] < d[nearest] ) nearest = i;
		if( sfNear && ( fewer < 0 || sfNear[i] < sfNear[fewer] )) fewer = i;
	}
	if( reach == 0 )
		return -1;
	if( p == Personality::Rusher && nearest >= 0 ) w[nearest] *= 2.0f;
	if( p == Personality::Careful && fewer >= 0 && sfNear )
	{
		bool differs = false;
		for( int i = 0; i < sites; i++ )
			if( d[i] >= 0.0f && sfNear[i] != sfNear[fewer] ) differs = true;
		if( differs ) w[fewer] *= 2.0f;
	}
	if( recent )
		for( int r = 0; r < 2; r++ )
			if( recent[r] >= 0 && recent[r] < sites && w[recent[r]] > 0.0f )
				w[recent[r]] *= 0.5f;
	float sum = 0.0f;
	for( int i = 0; i < sites; i++ ) sum += w[i];
	for( int i = 0; i < sites; i++ ) w[i] /= sum;
	if( reach > 1 )
	{
		// floor: every reachable site keeps at least 30 % (the others share the rest in proportion)
		float floored = 0.0f, rest = 0.0f;
		bool lows[kMaxSites];
		for( int i = 0; i < sites; i++ )
		{
			lows[i] = w[i] > 0.0f && w[i] < 0.3f;
			if( lows[i] ) floored += 0.3f; else rest += w[i];
		}
		if( floored > 0.0f && rest > 0.0f )
		{
			const float scale = ( 1.0f - floored ) / rest;
			for( int i = 0; i < sites; i++ )
				w[i] = lows[i] ? 0.3f : w[i] * scale;
		}
	}
	if( weightsOut )
		for( int i = 0; i < sites; i++ )
			weightsOut[i] = w[i];
	float acc = 0.0f;
	int last = -1;
	for( int i = 0; i < sites; i++ )
	{
		if( w[i] <= 0.0f )
			continue;
		last = i;
		acc += w[i];
		if( roll < acc )
			return i;
	}
	return last;
}

int PickDefendNode( const Candidate *c, int n, Team team, bool scoped, float roll ) { return PickFrom( c, n, team, scoped, true, roll ); }
int PickCampNode( const Candidate *c, int n, Team team, bool scoped, float roll ) { return PickFrom( c, n, team, scoped, false, roll ); }

int PickSearchSite( const float *d, int sites, unsigned searchedMask )
{
	if( !d || sites <= 0 )
		return -1;
	for( int pass = 0; pass < 2; pass++ )
	{
		int best = -1;
		for( int i = 0; i < sites; i++ )
		{
			if( d[i] < 0.0f || ( pass == 0 && ( searchedMask & ( 1u << i ))))
				continue;
			if( best < 0 || d[i] < d[best] )
				best = i;
		}
		if( best >= 0 )
			return best;
	}
	return -1;
}

int PickRoamTactic( Personality p, float r0, float r1, float r2, float r3 )
{
	( void )r1; ( void )r2; ( void )r3;
	if( !( r0 == r0 ) || r0 < 0.0f ) r0 = 0.0f;
	// weights back-off, camp, forward, goal
	float w[4] = { 0.25f, 0.25f, 0.25f, 0.25f };
	if( p == Personality::Rusher ) { w[0] = 0.1f; w[1] = 0.1f; w[2] = 0.5f; w[3] = 0.3f; }
	else if( p == Personality::Careful ) { w[0] = 0.3f; w[1] = 0.4f; w[2] = 0.1f; w[3] = 0.2f; }
	float acc = 0.0f;
	for( int i = 0; i < 4; i++ )
	{
		acc += w[i];
		if( r0 < acc )
			return i;
	}
	return 3;
}
}
