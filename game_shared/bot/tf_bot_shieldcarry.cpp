/*
tf_bot_shieldcarry.cpp - Tactical Force P15bb.6: which bots carry the ballistic shield (see tf_bot_shieldcarry.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_shieldcarry.h"

namespace tf_bot
{
bool ShieldBotsAllowed( ShieldMapRule rule, bool vipRound )
{
	return rule != ShieldMapRule::MeleeOnly && !vipRound;
}

int ShieldCountRoll( float roll )
{
	if( !( roll == roll ))
		return 1;
	return roll < 0.5f ? 1 : 2;
}

bool ShieldCountPerRound( bool roundMode ) { return roundMode; }

int PickCarriers( const CarrierCand *c, int n, int count, const float *rolls, int *out )
{
	if( !c || !rolls || !out || n <= 0 || count <= 0 )
		return 0;
	int pool[64];
	int m = 0;
	for( int i = 0; i < n && m < 64; i++ )
		if( c[i].alive && !c[i].kicking && !c[i].isVip && !c[i].carriesC4 )
			pool[m++] = i;
	int written = 0;
	for( int k = 0; k < count && m > 0; k++ )
	{
		float r = rolls[k];
		if( !( r == r ) || r < 0.0f )
			r = 0.0f;
		int idx = (int)( r * (float)m );
		if( idx >= m )
			idx = m - 1;
		out[written++] = c[pool[idx]].ent;
		for( int j = idx; j + 1 < m; j++ )
			pool[j] = pool[j + 1];
		m--;
	}
	return written;
}

bool SpawnTakesShield( int livingCarriers, int count )
{
	return count > 0 && livingCarriers < count;
}

bool MayPickUpShield( const ShieldPickupIn &in )
{
	return in.allowed && in.itemIsShield && in.primaryFree && !in.enemySeen && !in.isVip && !in.banned && in.livingCarriers < in.count;
}
}
