/*
tf_bot_climb.cpp - Tactical Force P15cj: the climb rules of a melee chaser (see tf_bot_climb.h)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_climb.h"
#include <math.h>

namespace tf_bot_climb
{
#ifdef TF_DEV_TESTS
static bool g_legacy = false;
static bool g_p3Legacy = false;
void SetP3Legacy( bool on ) { g_p3Legacy = on; }
bool P3Legacy( void ) { return g_p3Legacy; }
void SetLegacy( bool on ) { g_legacy = on; }
bool Legacy( void ) { return g_legacy; }
#endif
const char *ClimbKindName( ClimbKind k )
{
	switch( k )
	{
	case ClimbKind::None: return "none";
	case ClimbKind::Jump: return "jump";
	case ClimbKind::CrouchJump: return "crouch-jump";
	case ClimbKind::TooHigh: return "too-high";
	}
	return "?";
}

ClimbKind ClimbFor( float flatU, float riseU )
{
	if( flatU != flatU || riseU != riseU || flatU < 0.0f )
		return ClimbKind::None;
	if( riseU < kClimbMinU || flatU > kClimbFlatU )
		return ClimbKind::None;
	if( riseU <= kStandJumpU )
		return ClimbKind::Jump;
	if( riseU <= kClimbTryU )
		return ClimbKind::CrouchJump;
	return ClimbKind::TooHigh;
}

bool ChaseDirectOk( float riseU )
{
	return riseU == riseU && riseU <= kDirectUpU && riseU >= -kDirectDownU;
}

int PickLedge( const LedgeCand *c, int n, float curDistU )
{
	if( !c || n <= 0 || curDistU != curDistU )
		return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !c[i].clear || c[i].riseU != c[i].riseU || c[i].distToTargetU != c[i].distToTargetU )
			continue;
		if( c[i].riseU < kClimbMinU || c[i].riseU > kClimbCrouchMaxU || c[i].distToTargetU > curDistU - kLedgeGainU )
			continue;
		if( best < 0 || c[i].distToTargetU < c[best].distToTargetU )
			best = i;
	}
	return best;
}

int PickApproachNode( const NodeCand *c, int n, float targetZ )
{
	if( !c || n <= 0 || targetZ != targetZ )
		return -1;
	int nearest = -1, nearestHigh = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !c[i].walkable || c[i].distU != c[i].distU || c[i].floorZ != c[i].floorZ )
			continue;
		if( nearest < 0 || c[i].distU < c[nearest].distU )
			nearest = i;
		if( c[i].floorZ >= targetZ - kClimbCrouchMaxU && c[i].floorZ <= targetZ + kDirectUpU && ( nearestHigh < 0 || c[i].distU < c[nearestHigh].distU ))
			nearestHigh = i;
	}
	if( nearest < 0 )
		return -1;
	if( c[nearest].floorZ < targetZ - kClimbCrouchMaxU && nearestHigh >= 0 )
		return nearestHigh;
	return nearest;
}

float ZombieLinkAvoidS( bool jumpLink, int failsInWindow, float todayS )
{
	if( !jumpLink || !( todayS == todayS ) || todayS < 0.0f )
		return todayS;
	return failsInWindow >= kZombieClimbMaxFails ? kZombieClimbLongAvoidS : kZombieClimbRetryS;
}

bool ZombieReportsLink( bool jumpLink )
{
	return !jumpLink;
}

bool TryCounts( float sinceHurtS, float sinceShoveS )
{
	if( sinceHurtS == sinceHurtS && sinceHurtS < kUnderFireS )
		return false;
	if( sinceShoveS == sinceShoveS && sinceShoveS < kUnderFireS )
		return false;
	return true;
}
}
