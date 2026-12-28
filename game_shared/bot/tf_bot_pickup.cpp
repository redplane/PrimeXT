/*
tf_bot_pickup.cpp - Tactical Force P15cq.1 (D1.7): PickBestItem (pure, engine-free)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_pickup.h"

namespace tf_bot
{
int PickBestItem( const ItemSeen *items, int n, int carriedClass, Difficulty d, Personality p, float maxRoute )
{
	int best = -1, bestRank = 0;
	for( int i = 0; items && i < n; i++ )
	{
		const ItemSeen &it = items[i];
		if( it.routeLen < 0.0f || it.routeLen > maxRoute || !( it.routeLen == it.routeLen ))
			continue;
		if( !ShouldPickUp( carriedClass, it.weaponClass, d, p, false ))
			continue;
		const int rank = PickUpRank( it.weaponClass, d, p );
		if( best < 0 || rank > bestRank || ( rank == bestRank && it.routeLen < items[best].routeLen ))
		{
			best = i;
			bestRank = rank;
		}
	}
	return best;
}
}
