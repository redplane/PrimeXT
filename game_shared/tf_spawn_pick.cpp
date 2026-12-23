/*
tf_spawn_pick.cpp - Tactical Force P15cg.5: see tf_spawn_pick.h
*/
#include "tf_spawn_pick.h"

namespace tf_spawn_pick
{
static float Dist( float d )
{
	return d != d ? 0.0f : d;	// NaN ranks as "on the spot"
}

bool Taken( float nearestLiving )
{
	return Dist( nearestLiving ) < kTakenRadius;
}

int Pick( const float *nearestLiving, int n, int start, bool &fallback )
{
	fallback = false;
	if( !nearestLiving || n <= 0 )
		return -1;
	if( start < 0 )
		start = 0;
	start %= n;
	for( int k = 0; k < n; k++ )
	{
		const int i = ( start + k ) % n;
		if( !Taken( nearestLiving[i] ))
			return i;
	}
	fallback = true;
	int best = start;
	for( int k = 1; k < n; k++ )
	{
		const int i = ( start + k ) % n;
		if( Dist( nearestLiving[i] ) > Dist( nearestLiving[best] ))
			best = i;
	}
	return best;
}
}
