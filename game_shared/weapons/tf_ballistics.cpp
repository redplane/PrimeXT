/*
tf_ballistics.cpp - Tactical Force P11c: bullet definitions and hitgroup multipliers (see tf_ballistics.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_ballistics.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/deagle.h"
#include "weapons/galil.h"
#include "weapons/ump45.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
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
	// M3 12-gauge pellet (P12d; also the Serbu Super-Shorty's, P15ca.9; human 2026-11-29): 15 HP up to 15 m (590 u = 15 x 39.37), linear to 1 HP at 50 m (1969 u), 1 HP to the
	// trace length 3000 u ([RGD] wpn_m3.cpp:132), nothing beyond. Head and limb multipliers apply on top (PlayerHitgroupMultiplier).
	// FAMAS 5.56 NATO (P12o-B): [RGD] weapons.h:2084 FAMAS_DAMAGE 30, :2086 FAMAS_RANGE_MODIFER 0.96, wpn_famas.cpp:165-166 distance 8192
	// (penetration 2 is not modelled). Burst: [RGD] weapons.h:2085 FAMAS_DAMAGE_BURST 34; [human] OQ-2: every burst round does 34
	// (CS fires the 2nd and 3rd round with 30, weapons.cpp:836-840).
	{ BULLET_PLAYER_556NATO, 30, 0.96f, 8192.0f, "FAMAS 5.56" },
	{ BULLET_PLAYER_556NATO_BURST, 34, 0.96f, 8192.0f, "FAMAS 5.56 burst" },
	// AUG A3 5.56 NATO (P12r): [RGD] weapons.h:755-756 AUG_DAMAGE 32, AUG_RANGE_MODIFER 0.96, wpn_aug.cpp:152-153 distance 8192 (penetration 2 is not modelled)
	{ BULLET_PLAYER_556NATO_AUG, 32, 0.96f, 8192.0f, "AUG 5.56" },
	// AR-10 (P12s): [RGD] weapons.h:1984-1985 SG550_DAMAGE 70, SG550_RANGE_MODIFER 0.98, wpn_sg550.cpp distance 8192 (penetration 2 is not modelled)
	{ BULLET_PLAYER_556NATO_AR10, 70, 0.98f, 8192.0f, "AR-10" },
	// HK MP7 (P13b, [human] OQ-M2: "the same as Counter-Strike" = the CS MP5 Navy): [RGD] weapons.h:596-597 MP5N_DAMAGE 26, MP5N_RANGE_MODIFER 0.84, wpn_mp5navy.cpp:123 distance 8192 (penetration 1 is not modelled)
	{ BULLET_PLAYER_46X30_MP7, 26, 0.84f, 8192.0f, "MP7 4.6x30" },
	// FN P90 (P13c, [human] OQ-P2: the CS P90): [RGD] weapons.h:1564-1565 P90_DAMAGE 21, P90_RANGE_MODIFIER 0.885, wpn_p90.cpp:133 distance 8192 (penetration 1 is not modelled)
	{ BULLET_PLAYER_57MM, 21, 0.885f, 8192.0f, "P90 5.7x28" },
	// Dragunov (P13d, [human] "damage should be the same as g3sg1"): [RGD] weapons.h:1015-1016 G3SG1_DAMAGE 80, G3SG1_RANGE_MODIFER 0.98, wpn_g3sg1.cpp:168 distance 8192 (penetration 3 is not modelled)
	{ BULLET_PLAYER_762NATO_DRAGUNOV, 80, 0.98f, 8192.0f, "Dragunov 7.62" },
	// M3 / Serbu 12-gauge pellet (P15dg.5, human 2027-01-03): 38 up to 8 m, linear to 1 HP at 50 m, 1 HP to 3000 u, nothing beyond
	{ BULLET_PLAYER_12GAUGE, M3_PELLET_DAMAGE, 1.0f, M3_DISTANCE, "M3 12-gauge pellet", Falloff::Linear, M3_FULL_DAMAGE_DISTANCE, M3_MIN_DAMAGE_DISTANCE, M3_MIN_PELLET_DAMAGE },
	// XM1014 12-gauge pellet (P14l, human Q6): 12 x 2.5 = 30 since P15dg.5, the M3 curve (30 up to 8 m, linear to 1 HP at 50 m, 1 HP to 3000 u, nothing beyond)
	{ BULLET_PLAYER_12GAUGE_XM1014, XM1014_PELLET_DAMAGE, 1.0f, XM1014_DISTANCE, "XM1014 12-gauge pellet", Falloff::Linear, XM1014_FULL_DAMAGE_DISTANCE, XM1014_MIN_DAMAGE_DISTANCE, XM1014_MIN_PELLET_DAMAGE },
	// Glock 18 9x19mm (P15bw.1, [human] 2026-12-16: 28 like the Glock 17; CS 25 + 10 % = 27.5 set to the whole number 28; [RGD] weapons.h:1062 range modifier 0.75, wpn_glock18.cpp distance 8192 (penetration 1 is not modelled)
	{ BULLET_PLAYER_9MM_GLOCK18, GLOCK18_DAMAGE, GLOCK18_RANGE_MODIFIER, GLOCK18_DISTANCE, "Glock 18 9x19mm" },
	// AK-47 7.62x39mm (P14v): [RGD] weapons.h:702-703 damage 36, range modifier 0.98, wpn_ak47.cpp:132 distance 8192 (penetration 2 is not modelled)
	{ BULLET_PLAYER_762X39_AK47, AK47_DAMAGE, AK47_RANGE_MODIFIER, AK47_DISTANCE, "AK-47 7.62x39" },
	// MAC-10 .45 ACP (P14w): [RGD] weapons.h:1447-1448 damage 29, range modifier 0.82, wpn_mac10.cpp:125 distance 8192 (penetration 1 is not modelled)
	{ BULLET_PLAYER_45ACP_MAC10, MAC10_DAMAGE, MAC10_RANGE_MODIFIER, MAC10_DISTANCE, "MAC-10 .45 ACP" },
	// SG 552 5.56 NATO (P15q): [RGD] weapons.h damage 33, range modifier 0.955, wpn_sg552.cpp distance 8192 (penetration 2 is not modelled)
	{ BULLET_PLAYER_556_SG552, SG552_DAMAGE, SG552_RANGE_MODIFIER, SG552_DISTANCE, "SG 552 5.56 NATO" },
	// M4A1 5.56 NATO (P15ao): [RGD] weapons.h damage 32 (unsilenced), range modifier 0.97, wpn_m4a1.cpp distance 8192 (penetration 2 is not modelled)
	{ BULLET_PLAYER_556_M4A1, M4A1_DAMAGE, M4A1_RANGE_MODIFIER, M4A1_DISTANCE, "M4A1 5.56 NATO" },
	// Scout 7.62 NATO (P15ap): [RGD] weapons.h:1617-1618 damage 75, range modifier 0.98, wpn_scout.cpp:165 distance 8192 (penetration 3 is not modelled)
	{ BULLET_PLAYER_762NATO_SCOUT, SCOUT_DAMAGE, SCOUT_RANGE_MODIFIER, SCOUT_DISTANCE, "Scout 7.62 NATO" },
	// MP5 9 mm (P15au.2, [human] "the same as Counter-Strike"): [RGD] weapons.h:596-597 MP5N_DAMAGE 26, MP5N_RANGE_MODIFER 0.84, wpn_mp5navy.cpp:123 distance 8192 (penetration is not modelled)
	{ BULLET_PLAYER_9MM_MP5, MP5_DAMAGE, MP5_RANGE_MODIFIER, MP5_DISTANCE, "MP5 9mm" },
	// TMP 9 mm (P15aw): [RGD] weapons.h TMP_DAMAGE 20, TMP_RANGE_MODIFER 0.85, wpn_tmp.cpp FireBullets3 distance 8192 (penetration is not modelled)
	{ BULLET_PLAYER_9MM_TMP, TMP_DAMAGE, TMP_RANGE_MODIFIER, TMP_DISTANCE, "TMP 9mm" },
	// Desert Eagle .50 AE (P15ay.1): [RGD] weapons.h DEAGLE_DAMAGE 54, DEAGLE_RANGE_MODIFER 0.81, wpn_deagle.cpp FireBullets3 distance 4096 (penetration 2 is not modelled)
	{ BULLET_PLAYER_50AE_DEAGLE, DEAGLE_DAMAGE, DEAGLE_RANGE_MODIFIER, DEAGLE_DISTANCE, "Desert Eagle .50 AE" },
	// Galil 5.56 NATO (P15ay.2): [RGD] weapons.h GALIL_DAMAGE 30, GALIL_RANGE_MODIFER 0.98, wpn_galil.cpp FireBullets3 distance 8192 (penetration 2 is not modelled)
	{ BULLET_PLAYER_556_GALIL, GALIL_DAMAGE, GALIL_RANGE_MODIFIER, GALIL_DISTANCE, "Galil 5.56 NATO" },
	// UMP-45 .45 ACP (P15bf.1): [RGD] weapons.h:1931-1932 UMP45_DAMAGE 30, UMP45_RANGE_MODIFER 0.82, wpn_ump45.cpp:126 FireBullets3 distance 8192 (penetration 1 is not modelled)
	{ BULLET_PLAYER_45ACP_UMP45, UMP45_DAMAGE, UMP45_RANGE_MODIFIER, UMP45_DISTANCE, "UMP-45 .45 ACP" },
	// Five-seveN 5.7x28 mm (P15bl.1): [RGD] weapons.h:1867-1868 FIVESEVEN_DAMAGE 20, FIVESEVEN_RANGE_MODIFER 0.885, wpn_fiveseven.cpp:160 FireBullets3 distance 4096 (penetration 1 is not modelled)
	{ BULLET_PLAYER_57MM_FIVESEVEN, FIVESEVEN_DAMAGE, FIVESEVEN_RANGE_MODIFIER, FIVESEVEN_DISTANCE, "Five-seveN 5.7x28" },
	// Beretta M9 9x19 mm (P15ca.8): [human] CS ELITE_DAMAGE 36 ([RGD] weapons.h:1810) x 1.1 = 40, ELITE_RANGE_MODIFER 0.75 ([RGD] weapons.h:1811), wpn_elite.cpp:179 distance 8192
	{ BULLET_PLAYER_9MM_BERETTAM9, BERETTAM9_DAMAGE, BERETTAM9_RANGE_MODIFIER, BERETTAM9_DISTANCE, "Beretta M9 9x19mm" },
	// SIG P228 .357 SIG (P15ca.13): [RGD] weapons.h:1499-1500 P228_DAMAGE 32, P228_RANGE_MODIFIER 0.8, wpn_p228.cpp:160 distance 4096 (penetration 1 is not modelled)
	{ BULLET_PLAYER_357SIG_P228, P228_DAMAGE, P228_RANGE_MODIFIER, P228_DISTANCE, "SIG P228 .357 SIG" },
};
}

const BulletDef *GetBulletDef( int bulletType )
{
	for( const BulletDef &d : kDefs )
		if( d.bulletType == bulletType )
			return &d;
	return nullptr;
}

// P15ba.8: one row per gun: the weapon id, the bullet type its .cpp passes to FireBullets and the pellets of one trigger pull (the FAMAS burst rounds use BULLET_PLAYER_556NATO_BURST, 34, never above the shield)
bool BulletForWeapon( int weaponId, int &bulletType, int &pellets )
{
	struct Row { int weaponId, bulletType, pellets; };
	static const Row rows[] =
	{
		{ WEAPON_HKUSP, BULLET_PLAYER_45ACP, 1 },
		{ WEAPON_COLTPYTHON, BULLET_PLAYER_357MAG, 1 },
		{ WEAPON_AWP, BULLET_PLAYER_338MAG, 1 },
		{ WEAPON_M3, BULLET_PLAYER_12GAUGE, M3_PELLETS },
		{ WEAPON_FAMASG2, BULLET_PLAYER_556NATO, 1 },
		{ WEAPON_AUGA3, BULLET_PLAYER_556NATO_AUG, 1 },
		{ WEAPON_AR10, BULLET_PLAYER_556NATO_AR10, 1 },
		{ WEAPON_MP7, BULLET_PLAYER_46X30_MP7, 1 },
		{ WEAPON_MP5NAVY, BULLET_PLAYER_9MM_MP5, 1 },
		{ WEAPON_TMP, BULLET_PLAYER_9MM_TMP, 1 },
		{ WEAPON_UMP45, BULLET_PLAYER_45ACP_UMP45, 1 },	// P15bf.1
		{ WEAPON_FIVESEVEN, BULLET_PLAYER_57MM_FIVESEVEN, 1 },	// P15bl.1
		{ WEAPON_BERETTAM9, BULLET_PLAYER_9MM_BERETTAM9, 1 },	// P15ca.8
		{ WEAPON_P228, BULLET_PLAYER_357SIG_P228, 1 },	// P15ca.13
		{ WEAPON_P90, BULLET_PLAYER_57MM, 1 },
		{ WEAPON_DRAGUNOV, BULLET_PLAYER_762NATO_DRAGUNOV, 1 },
		{ WEAPON_XM1014, BULLET_PLAYER_12GAUGE_XM1014, XM1014_PELLETS },
		{ WEAPON_SERBU, BULLET_PLAYER_12GAUGE, SERBU_PELLETS },	// P15ca.9: the M3 bullet type (same damage)
		{ WEAPON_GLOCK18, BULLET_PLAYER_9MM_GLOCK18, 1 },
		{ WEAPON_GALIL, BULLET_PLAYER_556_GALIL, 1 },
		{ WEAPON_DEAGLE, BULLET_PLAYER_50AE_DEAGLE, 1 },
		{ WEAPON_AK47, BULLET_PLAYER_762X39_AK47, 1 },
		{ WEAPON_MAC10, BULLET_PLAYER_45ACP_MAC10, 1 },
		{ WEAPON_SG552, BULLET_PLAYER_556_SG552, 1 },
		{ WEAPON_M4A1, BULLET_PLAYER_556_M4A1, 1 },
		{ WEAPON_SCOUT, BULLET_PLAYER_762NATO_SCOUT, 1 },
	};
	for( const Row &r : rows )
		if( r.weaponId == weaponId )
		{
			bulletType = r.bulletType;
			pellets = r.pellets;
			return true;
		}
	bulletType = 0;
	pellets = 0;
	return false;
}

// [RGD] cbase.cpp:1432  iCurrentDamage *= Q_pow( flRangeModifier, flCurrentDistance / 500 )  (int, so truncated)
int DamageAtDistance( const BulletDef &def, float distance )
{
	if( distance < 0.0f )
		distance = 0.0f;
	if( def.falloff == Falloff::Linear )
	{
		if( distance > def.maxDistance )
			return 0;
		if( distance <= def.fullDamageDistance )
			return def.baseDamage;
		if( distance >= def.minDamageDistance )
			return def.minDamage;
		const float t = ( distance - def.fullDamageDistance ) / ( def.minDamageDistance - def.fullDamageDistance );
		return (int)floorf( (float)def.baseDamage - (float)( def.baseDamage - def.minDamage ) * t + 0.5f );
	}
	return (int)( (float)def.baseDamage * powf( def.rangeModifier, distance / 500.0f ));
}

int EffectiveHitgroup( int hitgroup, bool blast )
{
	return blast ? kHitGeneric : hitgroup;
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
