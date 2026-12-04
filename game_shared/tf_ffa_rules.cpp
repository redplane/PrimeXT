/*
tf_ffa_rules.cpp - Tactical Force P15y: the pure rules of the free-for-all (see tf_ffa_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_ffa_rules.h"

namespace tf_ffa_rules
{
namespace
{
bool IsNan( float v ) { return v != v; }

// true when a is ahead of b: more frags; equal frags: the earlier reach (reach 0 = none, never earlier than a scored one)
bool Ahead( const PlayerScore &a, const PlayerScore &b )
{
	if( a.frags != b.frags )
		return a.frags > b.frags;
	if( a.reach == 0 )
		return false;
	return b.reach == 0 || a.reach < b.reach;
}

// the best of the entries (the earlier one wins an exact tie); -1 when n <= 0
int Best( const PlayerScore *s, int n )
{
	int best = -1;
	for( int i = 0; i < n; i++ )
		if( best < 0 || Ahead( s[i], s[best] ))
			best = i;
	return best;
}
}

float ClampTimeLimit( float minutes )
{
	if( IsNan( minutes ))
		return kDefaultTimeLimitMin;
	if( minutes < kMinTimeLimitMin )
		return kMinTimeLimitMin;
	if( minutes > kMaxTimeLimitMin )
		return kMaxTimeLimitMin;
	return minutes;
}

int ClampFragLimit( float value )
{
	if( IsNan( value ))
		return kDefaultFragLimit;
	if( value < (float)kMinFragLimit )
		return kMinFragLimit;
	if( value > (float)kMaxFragLimit )
		return kMaxFragLimit;
	return (int)value;
}

int FragDelta( bool live, bool killerIsOtherPlayer )
{
	return ( live && killerIsOtherPlayer ) ? 1 : 0;
}

Decision Decide( const PlayerScore *s, int n, int fragLimit, bool clockExpired )
{
	const int best = Best( s, n );
	if( best >= 0 && s[best].frags >= fragLimit )	// the best of everybody is at the limit exactly when somebody is
		return Decision{ tf_round_rules::Winner::Player, s[best].slot, Why::FragLimit };
	if( !clockExpired )
		return Decision{ tf_round_rules::Winner::None, 0, Why::None };
	if( best < 0 || s[best].frags <= 0 )
		return Decision{ tf_round_rules::Winner::Draw, 0, Why::TimeDraw };
	int tied = 0;
	for( int i = 0; i < n; i++ )
		if( s[i].frags == s[best].frags )
			tied++;
	return Decision{ tf_round_rules::Winner::Player, s[best].slot, tied == 1 ? Why::TimeScore : Why::TimeFirstReach };
}

int Leader( const PlayerScore *s, int n )
{
	const int best = Best( s, n );
	return ( best >= 0 && s[best].frags > 0 ) ? s[best].slot : 0;
}

const char *WhyName( Why w )
{
	switch( w )
	{
	case Why::FragLimit: return "frag-limit";
	case Why::TimeScore: return "time-score";
	case Why::TimeFirstReach: return "time-first-reach";
	case Why::TimeDraw: return "time-draw";
	case Why::None: break;
	}
	return "";
}

int PickSpawn( const SpawnCand *c, int n, float roll, bool &telefrag )
{
	telefrag = false;
	if( !c || n <= 0 )
		return -1;
	auto dist = [&]( int i ) { return IsNan( c[i].nearestEnemy ) ? -1.0e30f : c[i].nearestEnemy; };
	int freeCount = 0;
	for( int i = 0; i < n; i++ )
		if( c[i].free )
			freeCount++;
	if( freeCount == 0 )
	{
		int farthest = 0;
		for( int i = 1; i < n; i++ )
			if( dist( i ) > dist( farthest ))
				farthest = i;
		telefrag = true;
		return farthest;
	}
	const int k = ( freeCount + 2 ) / 3;	// ceil( free / 3 )
	int eligible[256];
	int m = 0;
	for( int i = 0; i < n && m < 256; i++ )
	{
		if( !c[i].free )
			continue;
		int farther = 0;	// the free spots strictly farther from an enemy: fewer than k means i is within the top k (ties included)
		for( int j = 0; j < n; j++ )
			if( c[j].free && dist( j ) > dist( i ))
				farther++;
		if( farther < k )
			eligible[m++] = i;
	}
	if( IsNan( roll ) || roll < 0.0f )
		roll = 0.0f;
	int pick = (int)( roll * (float)m );
	if( pick >= m )
		pick = m - 1;
	return eligible[pick];
}

Model PickModel( int terrorCount, int sasCount, bool sasInstalled )
{
	return ( sasInstalled && sasCount < terrorCount ) ? Model::Sas : Model::Terror;
}
}
