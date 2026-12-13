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

// CsPower: the CS rule baseDamage * rangeModifier ^ ( distance / 500 ), truncated. Linear (P12d, the M3 pellet): baseDamage up to
// fullDamageDistance, falling linearly to minDamage at minDamageDistance, minDamage to maxDistance, nothing beyond maxDistance.
enum class Falloff { CsPower = 0, Linear = 1 };

struct BulletDef
{
	int bulletType;		// item_info.h Bullet enum
	int baseDamage;
	float rangeModifier;	// CsPower: damage *= rangeModifier ^ ( distance / 500 )
	float maxDistance;
	const char *csName;
	Falloff falloff = Falloff::CsPower;	// P12d: trailing members, so the three existing rows are unchanged
	float fullDamageDistance = 0.0f;	// Linear: baseDamage up to here
	float minDamageDistance = 0.0f;		// Linear: minDamage from here to maxDistance
	int minDamage = 0;
};

const BulletDef *GetBulletDef( int bulletType );	// nullptr = the legacy damage path
int DamageAtDistance( const BulletDef &def, float distance );	// CS truncation; a negative distance counts as 0
float PlayerHitgroupMultiplier( int hitgroup );	// HITGROUP_* from const.h; unknown -> 1
// P15az.13 (human, 2026-12-13: "The explosive will not counted as head hit"): a blast (DMG_BLAST, RadiusDamage goes through TraceAttack with the hit group its trace met) takes no
// hit group at all: generic (0) and a multiplier of 1, never head x4 and never the stomach or leg multipliers. Bullets and everything else keep their hit group.
int EffectiveHitgroup( int hitgroup, bool blast );

// P15ba.8: the bullet type a gun passes to FireBullets and its pellets per shot; false for a weapon that fires no bullet (knife, grenade, C4, shield, tools).
// New gun -> add its row in tf_ballistics.cpp (TestBulletForWeaponCoversGuns fails without it): the bots use it to know which weapons hurt a shield holder.
bool BulletForWeapon( int weaponId, int &bulletType, int &pellets );

// sequence-independent hit group ids (const.h): kept here so the client self-test needs no engine headers
constexpr int kHitGeneric = 0, kHitHead = 1, kHitChest = 2, kHitStomach = 3, kHitLeftArm = 4, kHitRightArm = 5,
	kHitLeftLeg = 6, kHitRightLeg = 7;
constexpr int kHitShield = 8;	// P15az.6: CS HITGROUP_SHIELD: a bullet the shield stopped; no multiplier, no blood

}
