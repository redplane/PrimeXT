/*
tf_bot_combat.cpp - Tactical Force P15o phase B: combat decisions (see tf_bot_combat.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_combat.h"
#include "npc/tf_npc_aim.h"
#include <math.h>

namespace tf_bot
{
float BurstMaxPause( Difficulty d, bool moving )
{
	if( !moving )
		return kBurstMaxPause;
	const int i = (int)d;
	return kBurstPauseMoving[i >= 0 && i < 4 ? i : (int)Difficulty::Normal];
}

bool TargetDemoted( const TargetInfo &t )
{
	if( t.isVip || t.carriesC4 || t.defusing )
		return false;		// the objective outweighs the shield (Q16): never skipped
	if( t.demoted )
		return true;
	return t.shieldBlocked && !t.shieldException;
}

int PickTarget( const TargetInfo *t, int n )
{
	if( !t || n <= 0 )
		return -1;
	bool anyKept = false;
	for( int i = 0; i < n; i++ )
		if( !TargetDemoted( t[i] ))
			anyKept = true;
	int best = -1;
	float bestScore = -1.0f;
	for( int i = 0; i < n; i++ )
	{
		if( anyKept && TargetDemoted( t[i] ))
			continue;
		float d = t[i].dist == t[i].dist ? t[i].dist : 99999.0f;
		float score = 2000.0f - d;
		if( score < 0.0f ) score = 0.0f;
		if( t[i].facingMe ) score += 300.0f;
		if( t[i].shooting ) score += 300.0f;
		if( t[i].carriesC4 || t[i].defusing || t[i].isVip ) score *= 2.0f;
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
	const bool wantZoom = in.zoomWant < 0 ? ( in.scoped && in.dist > kZoomDist ) : ( in.scoped && in.zoomWant == 1 );		// P15cf.4: the band rule when the caller gives one
	if( in.scoped && in.canAim && wantZoom != in.zoomed )
		o.attack2 = true;
	if( !in.canAim || !in.inCone || in.friendInLine || in.frozen )
		return o;
	if( in.scoped && wantZoom && !in.zoomed )
		return o;		// zoom first, stand still, then shoot
	if( !in.semi && !in.burst && !in.scoped && in.burstLimit > 0 )
	{
		// P15bb.3a: a full-auto gun fires burstLimit rounds, then the trigger stays released until the weapon's own sustained accuracy is back at resumeAccuracy
		// (never longer than kBurstMaxPause). The weapon's accuracy loss and recovery are not touched: the bot only waits for them.
		if( in.waiting )
		{
			if( in.weaponAccuracy < in.resumeAccuracy && in.waited < in.maxPause )
			{
				o.wait = true;
				return o;
			}
		}
		else if( in.roundsInBurst >= in.burstLimit )
		{
			o.startWait = true;
			o.wait = true;
			return o;
		}
	}
	if( !in.scoped && in.dist > kTapDist && in.weaponAccuracy < in.tapAccuracy )
		return o;		// a tap: wait until the weapon's accuracy is back (the sustained-fire loss is respected)
	if(( in.semi || in.burst ) && in.triggerWasDown )
		return o;		// release between rounds (Semi) / one press per burst
	o.attack = true;
	return o;
}

bool MagazineLow( int clip, int maxClip )
{
	if( maxClip <= 0 )
		return false;
	int lim = (int)floorf( kLowAmmoFraction * (float)maxClip + 0.0001f );
	if( lim < 1 )
		lim = 1;
	return clip <= lim;
}

bool LowAmmoPickupWon( float roll )
{
	return roll == roll && roll < kLowAmmoPickupChance;
}

AmmoAction DecideAmmo( const AmmoInput &in )
{
	if( !in.low )
		return AmmoAction::None;
	const bool nothingToSwitch = !in.otherLoaded;
	if( in.enemySeenRecently && in.otherLoaded && in.enemyDist <= kSwitchDist )
		return AmmoAction::Switch;
	if( in.enemySeenRecently && nothingToSwitch && in.enemyDist <= kLastStandDist && ( !in.pickupAvailable || !in.pickupWon ))
		return AmmoAction::LastStand;
	if( in.enemySeenRecently && nothingToSwitch && in.pickupWon && in.pickupAvailable )
		return AmmoAction::Pickup;
	if( in.enemyKnownNear || in.enemySeenRecently )
		return AmmoAction::Cover;
	return AmmoAction::Reload;
}

bool DecideLastSeenFire( const LastSeenInput &in, LastSeenStop &why )
{
	why = LastSeenStop::None;
	if( !in.ownSighting || in.window <= 0.0f )
		return false;
	if( in.seenAgain ) { why = LastSeenStop::Seen; return false; }
	if( in.magazineLow ) { why = LastSeenStop::Ammo; return false; }
	if( in.sinceLost > in.window ) { why = LastSeenStop::Window; return false; }
	if( in.roundsFired >= in.roundBudget ) { why = LastSeenStop::Budget; return false; }
	if( !in.tracePasses ) { why = LastSeenStop::Blocked; return false; }
	if( in.dist > kLastSeenMaxDist || in.friendInLine || !in.phaseAllowsFire )
		return false;
	return true;
}

int LastSeenRounds( bool automatic, bool semiOrBurst, bool sniperOrShotgun )
{
	if( sniperOrShotgun ) return 1;
	if( semiOrBurst ) return 3;
	return automatic ? 5 : 3;
}

int BotSpawnReserve( int reserve, int maxClip, int maxCarry, bool enabled, int magazines )
{
	if( !enabled || maxClip <= 0 )
		return reserve;
	const int m = magazines < 1 ? 1 : ( magazines > 2 ? 2 : magazines );
	const int amount = m * maxClip;
	return amount < maxCarry ? amount : maxCarry;
}

int BotReserveRefill( int reserve, int maxClip, int maxCarry, bool enabled, int magazines )
{
	return reserve > 0 ? reserve : BotSpawnReserve( reserve, maxClip, maxCarry, enabled, magazines );
}

MeleeFireOutput DecideMeleeFire( const MeleeFireInput &in )
{
	MeleeFireOutput o = { false, false };
	if( in.frozen || !( in.reachDist == in.reachDist ))
		return o;
	if( !in.canAim )
	{
		o.approach = in.approachUnaimed && in.reachDist > in.reach;		// P15cp.2 D2.6: close in at once, the reaction time gates only the swing
		return o;
	}
	if( in.reachDist <= in.reach )
		o.attack = in.inCone && !in.friendInLine;
	else
		o.approach = true;
	return o;
}

bool WeaponUsable( int weaponClass, int clip, int maxClip, int reserve, bool carriesMelee )
{
	if( weaponClass == kClassShield )
		return false;		// P15ba.6 (OQ-3.2): the bot VIP carries the shield and never selects it
	if( weaponClass == kClassMelee )
		return true;
	if( carriesMelee && maxClip > 0 && clip <= 0 && reserve <= 0 )
		return false;
	return true;
}

bool ShouldSwitchWeapon( int activeClass, float activeScore, int bestClass, float bestScore )
{
	if( bestClass == kClassMelee )
		return false;		// a gun in hand never goes to the knife by rating (the knife is chosen only when no gun is usable)
	if( activeClass == kClassMelee )
		return bestClass >= 0;
	return bestScore >= activeScore + 15.0f;
}

float RateWeapon( int weaponClass, float dist, Difficulty d, Personality p )
{
	// near < 300, mid < 1000, far
	static const float table[10][3] =
	{
		{ 20.0f, 10.0f, 5.0f },		// pistol
		{ 80.0f, 30.0f, 5.0f },		// shotgun
		{ 60.0f, 80.0f, 60.0f },	// rifle
		{ 40.0f, 70.0f, 90.0f },	// marksman rifle
		{ 10.0f, 50.0f, 100.0f },	// sniper rifle
		{ 70.0f, 50.0f, 20.0f },	// submachine gun
		{ 0.0f, 0.0f, 0.0f },		// equipment
		{ 0.0f, 0.0f, 0.0f },		// grenade (never rated as a gun: P15ba.10 bots throw it through the ThrowGrenade task, a throw selects it by name)
		{ 0.0f, 0.0f, 0.0f },		// tool (P15ae: the dev meter is never rated)
		{ 0.0f, 0.0f, 0.0f },		// melee (P15as.3: a bot never prefers the knife over a gun; P15as.4 keeps 0: it is the weapon only when no gun is usable)
	};
	if( weaponClass < 0 || weaponClass > 9 || !( dist == dist ))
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
	return PickUpRank( groundClass, d, p ) > ( carriedClass < 0 ? 0 : PickUpRank( carriedClass, d, p ));
}

int PickUpRank( int weaponClass, Difficulty d, Personality p )
{
	// rank per design 6.6: Rifle > Marksman > SMG > Shotgun > Sniper; a Careful bot of difficulty 2-3 ranks the sniper rifle first
	switch( weaponClass )
	{
	case kClassRifle: return 5;
	case kClassMarksman: return 4;
	case kClassSmg: return 3;
	case kClassShotgun: return 2;
	case kClassSniper: return ( p == Personality::Careful && (int)d >= 2 ) ? 6 : 1;
	default: return 0;
	}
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
