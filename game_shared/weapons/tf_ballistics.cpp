/*
tf_ballistics.cpp - Tactical Force P11c: bullet definitions and hitgroup multipliers (see tf_ballistics.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_ballistics.h"
#include "item_info.h"
#include <math.h>

namespace tf_ballistics
{
namespace
{
// USP .45 ACP: [RGD] weapons.h:513 USP_DAMAGE 34, :515 USP_RANGE_MODIFER 0.79, wpn_usp.cpp USPFire distance 4096
const BulletDef kDefs[] = {
	{ BULLET_PLAYER_45ACP, 34, 0.79f, 4096.0f, "USP .45 ACP" },
	// Colt Python .357 (CS Desert Eagle values): [RGD] weapons.h DEAGLE_DAMAGE 54, DEAGLE_RANGE_MODIFER 0.81, distance 4096
	{ BULLET_PLAYER_357MAG, 54, 0.81f, 4096.0f, "Colt Python .357" },
	// AWP .338 Lapua Magnum: [RGD] weapons.h AWP_DAMAGE 115, AWP_RANGE_MODIFER 0.99, wpn_awp.cpp FireBullets3 distance 8192 (penetration 3 is not modelled)
	{ BULLET_PLAYER_338MAG, 115, 0.99f, 8192.0f, "AWP .338" },
};
}

const BulletDef *GetBulletDef( int bulletType )
{
	for( const BulletDef &d : kDefs )
		if( d.bulletType == bulletType )
			return &d;
	return nullptr;
}

// [RGD] cbase.cpp:1432  iCurrentDamage *= Q_pow( flRangeModifier, flCurrentDistance / 500 )  (int, so truncated)
int DamageAtDistance( const BulletDef &def, float distance )
{
	if( distance < 0.0f )
		distance = 0.0f;
	return (int)( (float)def.baseDamage * powf( def.rangeModifier, distance / 500.0f ));
}

// [RGD] player.cpp:722-790 TraceAttack: head x4, chest x1, stomach x1.25, arms x1, legs x0.75
float PlayerHitgroupMultiplier( int hitgroup )
{
	switch( hitgroup )
	{
	case kHitHead: return 4.0f;
	case kHitChest: return 1.0f;
	case kHitStomach: return 1.25f;
	case kHitLeftArm:
	case kHitRightArm: return 1.0f;
	case kHitLeftLeg:
	case kHitRightLeg: return 0.75f;
	default: return 1.0f;
	}
}

}
