/*
tf_bot_gungame.cpp - Tactical Force P15cz.4: bots in a Gun game match (see tf_bot_gungame.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include <math.h>
#include "tf_bot_gungame.h"

namespace tf_bot
{
namespace
{
bool Finite( float v ) { return !isnan( v ) && !isinf( v ); }
}

int PickRushTarget( const RushCand *c, int n )
{
	if( !c || n <= 0 )
		return -1;
	int best = -1;
	for( int pass = 0; pass < 2 && best < 0; pass++ )
	{
		const bool byRoute = pass == 0;
		float bestD = 0.0f;
		for( int i = 0; i < n; i++ )
		{
			if( byRoute && ( !c[i].reachable || !Finite( c[i].routeU )))
				continue;
			const float d = byRoute ? c[i].routeU : c[i].straightU;
			if( !Finite( d ))
				continue;
			if( best < 0 || d < bestD || ( d == bestD && c[i].ent < c[best].ent ))
			{
				best = i;
				bestD = d;
			}
		}
	}
	return best < 0 ? -1 : c[best].ent;
}

float RushStrafe( float distU, float now, int seed )
{
	if( !Finite( distU ) || !Finite( now ) || distU <= kRushStrafeNearU || distU > kRushStrafeFarU )
		return 0.0f;
	const int k = seed < 0 ? -seed : seed;
	const float t = now + kRushStrafePeriodS * (float)( k % 2 );	// a per-bot half-period phase
	const long long step = (long long)floorf( t / kRushStrafePeriodS );
	return ( step & 1 ) ? 1.0f : -1.0f;
}
}
