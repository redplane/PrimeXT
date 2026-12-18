/*
tf_carry.cpp - Tactical Force P12m: DefaultCarry (see tf_carry.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_carry.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/ump45.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/deagle.h"
#include "weapons/galil.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/tf_loadout.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_primary.h"
#endif

namespace tf_carry
{
namespace
{
struct Row { int weaponId; int carry; };
// one row per weapon
constexpr Row kRows[] = {
	{ WEAPON_HKUSP, HKUSP_DEFAULT_CARRY },
	{ WEAPON_COLTPYTHON, COLTPYTHON_DEFAULT_CARRY },
	{ WEAPON_AWP, AWP_DEFAULT_CARRY },
	{ WEAPON_M3, M3_DEFAULT_CARRY },
	{ WEAPON_XM1014, XM1014_DEFAULT_CARRY },
	{ WEAPON_SERBU, SERBU_DEFAULT_CARRY },	// P15ca.9: the M3's
	{ WEAPON_GLOCK18, GLOCK18_DEFAULT_CARRY },
	{ WEAPON_AK47, AK47_DEFAULT_CARRY },
	{ WEAPON_MAC10, MAC10_DEFAULT_CARRY },
	{ WEAPON_SG552, SG552_DEFAULT_CARRY },	// P15q
	{ WEAPON_M4A1, M4A1_DEFAULT_CARRY },	// P15ao
	{ WEAPON_SCOUT, SCOUT_DEFAULT_CARRY },	// P15ap
	{ WEAPON_FAMASG2, FAMASG2_DEFAULT_CARRY },
	{ WEAPON_AUGA3, AUGA3_DEFAULT_CARRY },
	{ WEAPON_AR10, AR10_DEFAULT_CARRY },
	{ WEAPON_MP7, MP7_DEFAULT_CARRY },
	{ WEAPON_MP5NAVY, MP5_DEFAULT_CARRY },	// P15au.2
	{ WEAPON_TMP, TMP_DEFAULT_CARRY },	// P15aw
	{ WEAPON_DEAGLE, DEAGLE_DEFAULT_CARRY },	// P15ay.1
	{ WEAPON_GALIL, GALIL_DEFAULT_CARRY },	// P15ay.2
	{ WEAPON_UMP45, UMP45_DEFAULT_CARRY },	// P15bf.1
	{ WEAPON_FIVESEVEN, FIVESEVEN_DEFAULT_CARRY },	// P15bl.1
	{ WEAPON_BERETTAM9, BERETTAM9_DEFAULT_CARRY },	// P15ca.8
	{ WEAPON_P228, P228_DEFAULT_CARRY },	// P15ca.13: 3 magazines of 13
	{ WEAPON_P90, P90_DEFAULT_CARRY },
	{ WEAPON_DRAGUNOV, DRAGUNOV_DEFAULT_CARRY },
	{ WEAPON_FLASHBANG, FLASHBANG_DEFAULT_CARRY },	// P15ag
	{ WEAPON_M61, M61_DEFAULT_CARRY },	// P15ac: the one grenade a new M61 brings (a grenade takes it through its own rule, tf_grenade; this row is the data)
#ifdef TF_DEV_TESTS
	{ 61, M61_DEFAULT_CARRY }, { 62, M61_DEFAULT_CARRY }, { 63, M61_DEFAULT_CARRY },	// P15ac: the dev grenades
	{ WEAPON_TF_DEVPRIMARY, HKUSP_DEFAULT_CARRY },	// a USP in the primary slot
	{ 60, 0 },	// P15ae: weapon_meter has no ammo
#endif
};
}

int DefaultCarryFor( int weaponId )
{
	for( const Row &r : kRows )
		if( r.weaponId == weaponId )
			return r.carry;
	return 0;
}

int CappedAdd( int wanted, int reserveNow, int maxCarry )
{
	if( wanted <= 0 || maxCarry < 0 || reserveNow >= maxCarry )
		return 0;
	const int room = maxCarry - reserveNow;
	return wanted < room ? wanted : room;
}

namespace
{
int Wanted( int defaultCarry ) { return defaultCarry > kMaxReserve ? kMaxReserve : defaultCarry; }
}

Grant ForNewWeapon( int magazineSize, int defaultCarry, int reserveNow, int maxCarry )
{
	Grant g;
	g.loaded = magazineSize > 0 ? magazineSize : 0;
	g.reserveAdded = CappedAdd( Wanted( defaultCarry ), reserveNow, maxCarry );
	return g;
}

int ForDuplicate( int defaultCarry, int reserveNow, int maxCarry )
{
	return CappedAdd( Wanted( defaultCarry ), reserveNow, maxCarry );
}

PickupKind DecidePickup( int itemSlot, int otherClassInSlot, bool sameClassHeld, bool isNewWeapon )
{
	if( sameClassHeld )
		return isNewWeapon ? PickupKind::AmmoOnly : PickupKind::Refuse;
	if( tf_loadout::CanCarry( itemSlot, otherClassInSlot ) == tf_loadout::PickupDecision::DenySlotFull )
		return PickupKind::Refuse;
	return PickupKind::Take;
}

const char *PickupKindName( PickupKind kind )
{
	switch( kind )
	{
	case PickupKind::Take: return "take";
	case PickupKind::AmmoOnly: return "ammo-only";
	case PickupKind::Refuse: return "refuse";
	}
	return "";
}
}
