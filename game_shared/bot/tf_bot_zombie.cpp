/*
tf_bot_zombie.cpp - Tactical Force P15ci.5: the human-side bots of a Zombie match (see tf_bot_zombie.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_zombie.h"
#include "weapons/tf_trigger_mode.h"

namespace tf_bot
{
const char *ZombieTraitName( Personality p )
{
	switch( p )
	{
	case Personality::Normal: return "neutral";
	case Personality::Rusher: return "aggressive";
	case Personality::Careful: return "defensive";
	}
	return "?";
}

const char *HumanRoleName( HumanRole r )
{
	return r == HumanRole::Hunter ? "hunter" : r == HumanRole::Holder ? "holder" : "none";
}

float HuntChance( Personality p )
{
	return p == Personality::Rusher ? 0.8f : p == Personality::Careful ? 0.2f : 0.5f;
}

HumanRole RollRole( Personality p, float roll )
{
	if( !( roll == roll ))
		return HumanRole::Holder;
	return roll < HuntChance( p ) ? HumanRole::Hunter : HumanRole::Holder;
}

bool RerollAllowed( HumanRole r, int livingGroupMates, bool rerolled )
{
	return r == HumanRole::Holder && livingGroupMates <= 0 && !rerolled;
}

Personality DriftedTrait( Personality base, int infectedRounds )
{
	return ( base == Personality::Normal && infectedRounds >= kDriftInfectedRounds ) ? Personality::Careful : base;
}

float CampSpotScore( float heightAboveSpawnU, int approaches, float pathU, float countdownLeft, float runSpeed )
{
	if( !( heightAboveSpawnU == heightAboveSpawnU ) || !( pathU == pathU ) || !( countdownLeft == countdownLeft ) || !( runSpeed == runSpeed ) || approaches < 0 || pathU < 0.0f || runSpeed <= 0.0f || countdownLeft <= 0.0f )
		return -1.0f;
	const float travel = pathU / runSpeed;
	if( travel > countdownLeft )
		return -1.0f;
	float h = heightAboveSpawnU < 0.0f ? 0.0f : ( heightAboveSpawnU > kCampHeightCapU ? kCampHeightCapU : heightAboveSpawnU );
	const int a = approaches > kCampApproachCap ? kCampApproachCap : approaches;
	return 0.1f + h / kCampHeightStepU + (float)( kCampApproachCap - a ) + ( 1.0f - travel / countdownLeft ) * 2.0f;
}

bool IsGrouped( int matesWithinRadius )
{
	return matesWithinRadius >= kGroupedMates;
}

bool BackAway( float nearestZombieU, bool floorBehind, bool zombieBehindWithin4m )
{
	if( !( nearestZombieU == nearestZombieU ) || nearestZombieU < 0.0f )
		return false;
	return nearestZombieU < kBackAwayM * kUnitsPerMeter && floorBehind && !zombieBehindWithin4m;
}

ModeWant ZombieModeWant( WeaponKind k, bool grouped, int mask, float roll )
{
	ModeWant w = { 0, 0 };
	if( k != WeaponKind::Rifle && k != WeaponKind::Smg )
		return w;
	if( grouped )
	{
		if( mask & tf_trigger::kFullAuto )
			w.mode = tf_trigger::kFullAuto;
		return w;
	}
	if( mask & tf_trigger::kBurst )
		w.mode = tf_trigger::kBurst;
	else if( mask & tf_trigger::kSemi )
		w.mode = tf_trigger::kSemi;
	else if( mask & tf_trigger::kFullAuto )
	{
		w.mode = tf_trigger::kFullAuto;
		w.shortBurst = ( roll == roll && roll < 0.5f ) ? kShortBurstMin : kShortBurstMax;
	}
	return w;
}

bool GrenadeHumanGuard( const float *humanDistU, int n, float radiusU )
{
	for( int i = 0; humanDistU && i < n; i++ )
		if( !( humanDistU[i] == humanDistU[i] ) || humanDistU[i] <= radiusU )
			return false;
	return true;
}

int MakeGroups( const GroupPos *p, int n, int *group )
{
	if( !p || !group || n <= 0 )
		return 0;
	for( int i = 0; i < n; i++ )
		group[i] = -1;
	int groups = 0;
	for( int i = 0; i < n; i++ )
	{
		if( group[i] >= 0 )
			continue;
		group[i] = groups;
		for( int m = 1; m < kGroupMax; m++ )
		{
			int best = -1;
			float bestD = 0.0f;
			for( int j = 0; j < n; j++ )
			{
				if( group[j] >= 0 )
					continue;
				const float dx = p[j].x - p[i].x, dy = p[j].y - p[i].y, dz = p[j].z - p[i].z;
				const float d = dx * dx + dy * dy + dz * dz;
				if( best < 0 || d < bestD )
				{
					best = j;
					bestD = d;
				}
			}
			if( best < 0 )
				break;
			group[best] = groups;
		}
		groups++;
	}
	return groups;
}
}
