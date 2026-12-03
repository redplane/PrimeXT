/*
tf_bot_combat.cpp - Tactical Force P15o phase B: combat decisions (see tf_bot_combat.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_combat.h"
#include "npc/tf_npc_aim.h"

namespace tf_bot
{
int PickTarget( const TargetInfo *t, int n )
{
	if( !t || n <= 0 )
		return -1;
	int best = -1;
	float bestScore = -1.0f;
	for( int i = 0; i < n; i++ )
	{
		float d = t[i].dist == t[i].dist ? t[i].dist : 99999.0f;
		float score = 2000.0f - d;
		if( score < 0.0f ) score = 0.0f;
		if( t[i].facingMe ) score += 300.0f;
		if( t[i].shooting ) score += 300.0f;
		if( t[i].carriesC4 || t[i].defusing ) score *= 2.0f;
		if( score > bestScore )
		{
			bestScore = score;
			best = t[i].ent;
		}
	}
	return best;
}

FireOutput DecideFire( const FireInput &in )
{
	FireOutput o = { false, false };
	const bool wantZoom = in.scoped && in.dist > kZoomDist;
	if( in.scoped && in.canAim && wantZoom != in.zoomed )
		o.attack2 = true;
	if( !in.canAim || !in.inCone || in.friendInLine || in.frozen )
		return o;
	if( in.scoped && wantZoom && !in.zoomed )
		return o;		// zoom first, stand still, then shoot
	if( !in.scoped && in.dist > kTapDist && in.weaponAccuracy < in.tapAccuracy )
		return o;		// a tap: wait until the weapon's accuracy is back (the sustained-fire loss is respected)
	if(( in.semi || in.burst ) && in.triggerWasDown )
		return o;		// release between rounds (Semi) / one press per burst
	o.attack = true;
	return o;
}

float RateWeapon( int weaponClass, float dist, Difficulty d, Personality p )
{
	// near < 300, mid < 1000, far
	static const float table[7][3] =
	{
		{ 20.0f, 10.0f, 5.0f },		// pistol
		{ 80.0f, 30.0f, 5.0f },		// shotgun
		{ 60.0f, 80.0f, 60.0f },	// rifle
		{ 40.0f, 70.0f, 90.0f },	// marksman rifle
		{ 10.0f, 50.0f, 100.0f },	// sniper rifle
		{ 70.0f, 50.0f, 20.0f },	// submachine gun
		{ 0.0f, 0.0f, 0.0f },		// equipment
	};
	if( weaponClass < 0 || weaponClass > 6 || !( dist == dist ))
		return 0.0f;
	const int band = dist < 300.0f ? 0 : ( dist < 1000.0f ? 1 : 2 );
	float r = table[weaponClass][band];
	if( p == Personality::Careful && (int)d >= 2 && weaponClass == kClassSniper )
		r += 10.0f;
	if( p == Personality::Rusher && ( weaponClass == kClassSmg || weaponClass == kClassShotgun ))
		r += 10.0f;
	return r > 100.0f ? 100.0f : r;
}

bool ShouldPickUp( int carriedClass, int groundClass, Difficulty d, Personality p, bool enemyKnown )
{
	if( enemyKnown || groundClass < 0 || groundClass > 5 || groundClass == kClassPistol )
		return false;
	// rank per design 6.6: Rifle > Marksman > SMG > Shotgun > Sniper; a Careful bot of difficulty 2-3 ranks the sniper rifle first
	auto rank = [d, p]( int c ) -> int
	{
		switch( c )
		{
		case kClassRifle: return 5;
		case kClassMarksman: return 4;
		case kClassSmg: return 3;
		case kClassShotgun: return 2;
		case kClassSniper: return ( p == Personality::Careful && (int)d >= 2 ) ? 6 : 1;
		default: return 0;
		}
	};
	return rank( groundClass ) > ( carriedClass < 0 ? 0 : rank( carriedClass ));
}

float AimAccuracy( const DifficultyRow &row, float timeOnTarget )
{
	return tf_npc_aim::CurrentAccuracy( row.aimMin, row.aimMax, timeOnTarget, row.aimIn );
}

Vec3 AimDirection( const Vec3 &axis, const DifficultyRow &row, float timeOnTarget, float rollA, float rollB )
{
	return tf_npc_aim::Deviate( axis, AimAccuracy( row, timeOnTarget ), rollA, rollB );
}
}
