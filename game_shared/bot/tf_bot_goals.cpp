/*
tf_bot_goals.cpp - Tactical Force P15o: roam goal pick (see tf_bot_goals.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_goals.h"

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
}
