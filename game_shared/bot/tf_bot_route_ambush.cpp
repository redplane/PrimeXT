/*
tf_bot_route_ambush.cpp - Tactical Force P15cx.3: see tf_bot_route_ambush.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "bot/tf_bot_route_ambush.h"
#include <math.h>

namespace tf_bot_route_ambush
{
namespace
{
bool Finite( float v ) { return v == v; }
}

float SpotScore( const SpotCand &c )
{
	if( !Finite( c.distToRouteU ) || !Finite( c.sightDownRouteU ) || !Finite( c.toHostageStartU ) || c.nearestMateU != c.nearestMateU )
		return -1.0f;
	if( c.distToRouteU < kSpotMinU || c.distToRouteU > kSpotMaxU )
		return -1.0f;
	if( c.sightDownRouteU >= kSightRefuseU || c.toHostageStartU < kHostageKeepAwayU || c.insideZone || c.nearestMateU < kSpreadU )
		return -1.0f;
	const float sight = c.sightDownRouteU < 0.0f ? 0.0f : c.sightDownRouteU;
	float s = sight <= kSightPreferU ? 2.0f : 1.0f;
	if( c.coverNode )
		s += 0.5f;
	s += 0.5f * ( 1.0f - sight / kSightRefuseU );
	// nearness to the route inside the band: 1 at the near edge, 0 at the far edge
	s += 0.25f * ( 1.0f - ( c.distToRouteU - kSpotMinU ) / ( kSpotMaxU - kSpotMinU ));
	return s;
}

bool SpotPreferred( const SpotCand &c )
{
	return SpotScore( c ) >= 0.0f && c.sightDownRouteU <= kSightPreferU;
}

int DealAmbushers( const float *weight, const bool *routeHasSpot, int routes, int bots, int *outPerRoute )
{
	if( !outPerRoute || routes <= 0 )
		return 0;
	for( int r = 0; r < routes; r++ )
		outPerRoute[r] = 0;
	if( bots <= 0 || !weight || !routeHasSpot )
		return 0;
	float w[64];
	int usable = 0;
	if( routes > 64 )
		routes = 64;
	for( int r = 0; r < routes; r++ )
	{
		w[r] = ( Finite( weight[r] ) && weight[r] > kMinWeight ) ? weight[r] : kMinWeight;
		if( routeHasSpot[r] )
			usable++;
	}
	if( usable == 0 )
		return 0;
	int dealt = 0;
	// every route one first, the heaviest first
	bool done[64] = {};
	for( int round = 0; round < usable && dealt < bots; round++ )
	{
		int best = -1;
		for( int r = 0; r < routes; r++ )
			if( routeHasSpot[r] && !done[r] && ( best < 0 || w[r] > w[best] ))
				best = r;
		if( best < 0 )
			break;
		done[best] = true;
		outPerRoute[best]++;
		dealt++;
	}
	// then the route with the fewest ambushers per weight
	while( dealt < bots )
	{
		int best = -1;
		float bk = 1e30f;
		for( int r = 0; r < routes; r++ )
		{
			if( !routeHasSpot[r] )
				continue;
			const float key = (float)( outPerRoute[r] + 1 ) / w[r];
			if( key < bk - 1e-6f )
			{
				bk = key;
				best = r;
			}
		}
		if( best < 0 )
			break;
		outPerRoute[best]++;
		dealt++;
	}
	return dealt;
}

float UsefulRangeU( tf_bot::WeaponKind k )
{
	switch( k )
	{
	case tf_bot::WeaponKind::Shotgun: return tf_bot::kShotgunUsefulM * kUnitsPerMeter;
	case tf_bot::WeaponKind::Smg: return tf_bot::kSmgUsefulM * kUnitsPerMeter;
	case tf_bot::WeaponKind::Pistol: return kPistolUsefulM * kUnitsPerMeter;
	default: return 1e30f;
	}
}

bool AmbushHoldsFire( tf_bot::WeaponKind k, float targetDistU, bool selfDefence, bool fightStarted, bool targetIsHostage )
{
	if( selfDefence || fightStarted || targetIsHostage )
		return false;
	if( targetDistU != targetDistU )
		return false;
	return targetDistU > UsefulRangeU( k );
}

bool AlarmRaised( bool seenByOwnSight, bool leadsHostage, float toZoneU, float sinceLastAlarmS )
{
	if( !seenByOwnSight || !leadsHostage || toZoneU != toZoneU || sinceLastAlarmS != sinceLastAlarmS )
		return false;
	return toZoneU <= kAlarmZoneU && sinceLastAlarmS >= kAlarmGapS;
}

int AlarmAnswerers( int rebelBotsAlive )
{
	if( rebelBotsAlive <= 0 )
		return 0;
	return rebelBotsAlive <= 3 ? 1 : 2;
}

int PickAnswerers( const AnswerCand *c, int n, int want, int *out )
{
	if( !c || !out || n <= 0 || want <= 0 )
		return 0;
	bool taken[64] = {};
	if( n > 64 )
		n = 64;
	int got = 0;
	while( got < want )
	{
		int best = -1;
		float bd = 1e30f;
		for( int i = 0; i < n; i++ )
		{
			if( taken[i] || !c[i].alive || c[i].inFight || c[i].answering )
				continue;
			const float d = ( c[i].routeToZoneU == c[i].routeToZoneU && c[i].routeToZoneU >= 0.0f ) ? c[i].routeToZoneU : 1e29f;
			if( best < 0 || d < bd )
			{
				best = i;
				bd = d;
			}
		}
		if( best < 0 )
			break;
		taken[best] = true;
		out[got++] = best;
	}
	return got;
}

bool AlarmStillOn( float sinceEscortNearS )
{
	return sinceEscortNearS == sinceEscortNearS && sinceEscortNearS < kAlarmLingerS;
}

int KeeperCount( int rebelBots, int zoneClusters )
{
	if( rebelBots < 2 || zoneClusters < 1 )
		return 0;
	int k = rebelBots / 2;
	if( k > zoneClusters )
		k = zoneClusters;
	return k > 2 ? 2 : k;
}
}
