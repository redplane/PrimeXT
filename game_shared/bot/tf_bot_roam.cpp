/*
tf_bot_roam.cpp - Tactical Force P15bc.2: see tf_bot_roam.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_roam.h"

namespace tf_bot
{
namespace
{
float Clamp01( float r )
{
	if( r != r || r < 0.0f ) return 0.0f;
	return r >= 1.0f ? 0.9999f : r;
}

// the same weights as PickRoamNode (tf_bot_goals.cpp)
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

float NearestTaken( const Vec3 &pos, const Vec3 *taken, int nTaken )
{
	float best = 1e9f;
	for( int i = 0; i < nTaken; i++ )
	{
		const float d = tf_nav::Dist3( pos, taken[i] );
		if( d < best ) best = d;
	}
	return best;
}

bool Eligible( const RoamCandidate &c, int current, bool farReq, float spread, const Vec3 *taken, int nTaken )
{
	if( c.node == current )
		return false;
	if( farReq && c.dist < kRoamMinDist )
		return false;
	return spread <= 0.0f || NearestTaken( c.pos, taken, nTaken ) >= spread;
}
}

bool RoamStuckCount::Note( int node )
{
	if( node < 0 )
	{
		Reset();
		return false;
	}
	if( node != goal )
	{
		goal = node;
		count = 0;
	}
	if( ++count >= kRoamStuckLimit )
	{
		Reset();
		return true;
	}
	return false;
}

bool RoamProgress::Note( const Vec3 &pos, float now )
{
	if( !set || tf_nav::Dist3( pos, anchor ) >= kRoamProgressDist )
	{
		anchor = pos;
		since = now;
		set = true;
		return false;
	}
	if( now - since >= kRoamProgressSeconds )
	{
		set = false;
		return true;
	}
	return false;
}

bool RoamsFreely( tf_game_mode::Mode m )
{
	return m == tf_game_mode::Mode::TeamDeathmatch || m == tf_game_mode::Mode::FreeForAll || m == tf_game_mode::Mode::Classic;
}

bool NewsStartsHunt( KnowSource src, bool roleNone, bool roam )
{
	if( src == KnowSource::Seen )
		return false;
	if( src == KnowSource::Server )
		return roleNone && !roam;
	return true;
}

bool HuntFollows( KnowSource src, bool roam )
{
	if( src == KnowSource::Seen )
		return true;
	if( src == KnowSource::Server )
		return !roam;
	return false;
}

int PickRoamNodeSpread( const RoamCandidate *c, int n, int current, Personality p, float roll, const Vec3 *taken, int nTaken, RoamPickInfo *out )
{
	if( out ) { out->pass = 0; out->nearestTaken = 1e9f; }
	if( !c || n <= 0 )
		return -1;
	if( !taken || nTaken < 0 ) nTaken = 0;
	roll = Clamp01( roll );
	static const bool kFar[6] = { true, true, false, false, true, false };
	static const float kSpread[6] = { 1.0f, 0.5f, 1.0f, 0.5f, 0.0f, 0.0f };
	for( int pass = 0; pass < 6; pass++ )
	{
		const float spread = nTaken > 0 ? kSpread[pass] * kRoamSpreadDist : 0.0f;
		int total = 0;
		for( int i = 0; i < n; i++ )
			if( Eligible( c[i], current, kFar[pass], spread, taken, nTaken ))
				total += Weight( c[i], p );
		if( total == 0 )
			continue;
		int pick = (int)( roll * total );
		if( pick >= total ) pick = total - 1;
		for( int i = 0; i < n; i++ )
		{
			if( !Eligible( c[i], current, kFar[pass], spread, taken, nTaken ))
				continue;
			pick -= Weight( c[i], p );
			if( pick < 0 )
			{
				if( out ) { out->pass = pass + 1; out->nearestTaken = NearestTaken( c[i].pos, taken, nTaken ); }
				return c[i].node;
			}
		}
	}
	return -1;
}
}
