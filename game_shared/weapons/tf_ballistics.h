/*
tf_ballistics.h - Tactical Force P11c: CS-style bullet damage (range falloff) and player hitgroup multipliers
Pure functions compiled into both DLLs. Values: [RGD] ReGameDLL_CS 1f16a7f2 (see tf_ballistics.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_ballistics
{

struct BulletDef
{
	int bulletType;		// item_info.h Bullet enum
	int baseDamage;
	float rangeModifier;	// damage *= rangeModifier ^ ( distance / 500 )
	float maxDistance;
	const char *csName;
};

const BulletDef *GetBulletDef( int bulletType );	// nullptr = the legacy damage path
int DamageAtDistance( const BulletDef &def, float distance );	// CS truncation; a negative distance counts as 0
float PlayerHitgroupMultiplier( int hitgroup );	// HITGROUP_* from const.h; unknown -> 1

// sequence-independent hit group ids (const.h): kept here so the client self-test needs no engine headers
constexpr int kHitGeneric = 0, kHitHead = 1, kHitChest = 2, kHitStomach = 3, kHitLeftArm = 4, kHitRightArm = 5,
	kHitLeftLeg = 6, kHitRightLeg = 7;

}
