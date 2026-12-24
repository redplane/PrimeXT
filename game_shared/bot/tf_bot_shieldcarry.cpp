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
bool ShieldBotsAllowed( ShieldMapRule rule, bool vipRound, bool ghostMatch, bool zombieMatch )
{
	return rule != ShieldMapRule::MeleeOnly && !vipRound && !ghostMatch && !zombieMatch;
}

int ShieldCapRow( int people )
{
	if( people <= 3 )
		return 0;
	if( people <= 8 )
		return 1;
	if( people <= 16 )
		return 2;
	if( people <= 24 )
		return 3;
	return 4;
}

int ShieldCapOfRow( int row )
{
	static const int cap[kShieldRowCount] = { 1, 1, 2, 3, 4 };
	return cap[row < 0 ? 0 : ( row >= kShieldRowCount ? kShieldRowCount - 1 : row )];
}

const char *ShieldRowName( int row )
{
	static const char *const names[kShieldRowCount] = { "1-3", "4-8", "9-16", "17-24", "25+" };
	return names[row < 0 ? 0 : ( row >= kShieldRowCount ? kShieldRowCount - 1 : row )];
}

int ShieldCountDraw( int people, float roll )
{
	const int row = ShieldCapRow( people );
	if( !( roll == roll ) || roll < 0.0f )
		return 0;
	if( row == 0 )
		return roll >= 1.0f ? 0 : ( roll < kShieldSmallTeamChance ? 1 : 0 );
	const int cap = ShieldCapOfRow( row );
	if( roll >= 1.0f )
		return cap;
	int n = (int)( roll * (float)( cap + 1 ));
	return n > cap ? cap : n;
}

bool ShieldCountRedraw( int drawnRow, int people )
{
	return drawnRow < 0 || ShieldCapRow( people ) != drawnRow;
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
