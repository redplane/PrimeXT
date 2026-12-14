/*
tf_bot_shield.cpp - Tactical Force P15ba.8: bots and the ballistic shield (see tf_bot_shield.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_shield.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_shield.h"
#include <math.h>

namespace tf_bot
{
bool PartOfHitgroup( int hitgroup, BodyPart &out )
{
	if( hitgroup < tf_ballistics::kHitHead || hitgroup > tf_ballistics::kHitRightLeg )
		return false;
	out = (BodyPart)( hitgroup - tf_ballistics::kHitHead );
	return true;
}

const char *PartName( BodyPart p )
{
	static const char *const n[] = { "head", "chest", "stomach", "left-arm", "right-arm", "left-leg", "right-leg" };
	const int i = (int)p;
	return ( i >= 0 && i < (int)BodyPart::Count ) ? n[i] : "-";
}

int PickExposedPart( unsigned mask, bool headRoll )
{
	const unsigned all = ( 1u << (int)BodyPart::Count ) - 1u;
	mask &= all;
	if( mask == 0 )
		return -1;
	if( headRoll && ( mask & 1u ))
		return (int)BodyPart::Head;
	static const BodyPart order[] = { BodyPart::Chest, BodyPart::Stomach, BodyPart::LeftArm, BodyPart::RightArm, BodyPart::LeftLeg, BodyPart::RightLeg, BodyPart::Head };
	for( BodyPart p : order )
		if( mask & ( 1u << (int)p ))
			return (int)p;
	return -1;
}

int ThroughShieldDamage( int weaponId, float dist, int reduction )
{
	int bullet = 0, pellets = 0;
	if( !( dist == dist ) || !tf_ballistics::BulletForWeapon( weaponId, bullet, pellets ))
		return 0;
	const tf_ballistics::BulletDef *def = tf_ballistics::GetBulletDef( bullet );
	if( !def || dist > def->maxDistance )
		return 0;
	return tf_shield::ReduceDamage( tf_ballistics::DamageAtDistance( *def, dist ), reduction );
}

const char *TacticName( ShieldTactic t )
{
	static const char *const n[] = { "none", "aim-exposed", "shoot-through", "throw-frag", "throw-flash", "close-in", "fallback", "press" };
	const int i = (int)t;
	return ( i >= 0 && i < (int)ShieldTactic::Count ) ? n[i] : "?";
}

ShieldFightOut DecideVsShield( const ShieldFightIn &in )
{
	ShieldFightOut o = { ShieldTactic::None, -1, 0, false, false };
	if( in.carry == ShieldCarry::None )
		return o;
	// 1 AimExposed: a damageable part is visible (or the knife in hand and his side open)
	if( in.exposedMask != 0 )
	{
		o.tactic = ShieldTactic::AimExposed;
		o.part = PickExposedPart( in.exposedMask, in.headRoll );
		return o;
	}
	if( in.meleeOpen && in.meleeInHand )
	{
		o.tactic = ShieldTactic::AimExposed;
		return o;
	}
	// 2 ShootThrough: a carried gun that hurts him through the shield
	if( in.throughWeaponId > 0 )
	{
		o.tactic = ShieldTactic::ShootThrough;
		o.switchToWeaponId = in.throughWeaponId;
		return o;
	}
	// 3 ThrowFrag, 4 ThrowFlash (the flank window of our own flash runs first: no second throw)
	// P15bb.1 D3: with a gun target elsewhere in view no throw is planned (a grenade never takes the place of a gun that can fire)
	if( !in.gunTargetElsewhere )
	{
		if( in.fragReady )
		{
			o.tactic = ShieldTactic::ThrowFrag;
			return o;
		}
		if( in.flankWindow )
		{
			o.tactic = ShieldTactic::ThrowFlash;
			o.flank = true;
			return o;
		}
		if( in.flashReady )
		{
			o.tactic = ShieldTactic::ThrowFlash;
			return o;
		}
	}
	// 5 CloseIn: a grenade fails only on reach and he cannot shoot (his shield is in hand), or he is the VIP
	if( !in.gunTargetElsewhere && in.grenadeTooFar && ( in.carry == ShieldCarry::InHand || in.holderIsVip ))
	{
		o.tactic = ShieldTactic::CloseIn;
		return o;
	}
	// D11: the VIP is never fallen back from
	if( in.holderIsVip )
	{
		o.tactic = ShieldTactic::Press;
		return o;
	}
	o.nothing = true;
	if( in.ticksNothing + 1 >= kFallBackStartTicks )
		o.tactic = ShieldTactic::FallBack;
	return o;
}

Posture DecideShieldPosture( const PostureIn &in )
{
	if( !in.carriesShield || in.inReload )
		return Posture::Keep;
	Posture want = Posture::Keep;
	switch( in.task )
	{
	case TaskId::Normal:
	case TaskId::Pause:
	case TaskId::MoveToPosition:
	case TaskId::PickupItem:
	case TaskId::Camp:
	case TaskId::HuntEnemy:
	case TaskId::SeekCover:
	case TaskId::Retreat:
		want = Posture::Raise;
		break;
	case TaskId::FightEnemy:
		want = in.gunUsable ? Posture::Lower : Posture::Keep;
		break;
	case TaskId::DestroyBreakable:
	case TaskId::ThrowGrenade:
		want = Posture::Lower;
		break;
	default:
		break;
	}
	if( want == Posture::Keep || ( want == Posture::Raise && in.shieldActive ) || ( want == Posture::Lower && !in.shieldActive ))
		return Posture::Keep;
	const bool breaksHold = want == Posture::Lower && in.seenEnemyDist >= 0.0f && in.seenEnemyDist < kShieldLowerNowDist;
	if( in.sinceSwitch < kShieldPostureHold && !breaksHold )
		return Posture::Keep;
	return want;
}

int PickFlankNode( const FlankCand *c, int n, bool allowBehind )
{
	int best = -1;
	float bestScore = 1e9f, bestDist = 1e9f;
	for( int i = 0; c && i < n; i++ )
	{
		if( !c[i].reachable || c[i].ladderOnPath || !( c[i].dist <= kFlankRadius ) || !( c[i].offFacingDeg == c[i].offFacingDeg ))
			continue;
		const float off = c[i].offFacingDeg;
		const float score = allowBehind ? fmaxf( 0.0f, 90.0f - off ) : fabsf( off - 90.0f );
		if( score < bestScore - 0.001f || ( fabsf( score - bestScore ) <= 0.001f && c[i].dist < bestDist ))
		{
			best = i;
			bestScore = score;
			bestDist = c[i].dist;
		}
	}
	return best;
}

Vec3 GrenadeLandingPoint( const Vec3 &holderFeet, const Vec3 &holderOrigin, const Vec3 &boxCentre )
{
	float dx = holderOrigin.x - boxCentre.x, dy = holderOrigin.y - boxCentre.y;
	float len = sqrtf( dx * dx + dy * dy );
	if( len < 1.0f )
	{
		dx = 1.0f;
		dy = 0.0f;
		len = 1.0f;
	}
	Vec3 r = { holderFeet.x + dx / len * kLandBehind, holderFeet.y + dy / len * kLandBehind, holderFeet.z };
	return r;
}
}
