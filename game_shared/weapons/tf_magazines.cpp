/*
tf_magazines.cpp - Tactical Force P12c: DefaultMagazines (see tf_magazines.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_magazines.h"
#include "weapons/awp.h"
#include "weapons/tf_loadout.h"

namespace tf_magazines
{
namespace
{
struct Row { int weaponId; int magazines; };
// one row per exception to kDefaultMagazines
constexpr Row kRows[] = {
	{ WEAPON_AWP, AWP_DEFAULT_MAGAZINES },
};
}

int DefaultMagazinesFor( int weaponId )
{
	for( const Row &r : kRows )
		if( r.weaponId == weaponId )
			return r.magazines;
	return kDefaultMagazines;
}

int ReserveFor( int magazineSize, int magazines )
{
	if( magazineSize < 1 || magazines < 1 )
		return 0;
	// 64-bit product: no overflow for absurd inputs
	const long long total = (long long)magazineSize * (long long)magazines;
	return total > kMaxReserve ? kMaxReserve : (int)total;
}

int CappedAdd( int wanted, int reserveNow, int maxCarry )
{
	if( wanted <= 0 || maxCarry < 0 || reserveNow >= maxCarry )
		return 0;
	const int room = maxCarry - reserveNow;
	return wanted < room ? wanted : room;
}

Grant ForNewWeapon( int magazineSize, int magazines, int reserveNow, int maxCarry )
{
	Grant g;
	g.loaded = magazineSize > 0 ? magazineSize : 0;
	g.reserveAdded = CappedAdd( ReserveFor( magazineSize, magazines ), reserveNow, maxCarry );
	return g;
}

int ForDuplicate( int magazineSize, int magazines, int reserveNow, int maxCarry )
{
	return CappedAdd( ReserveFor( magazineSize, magazines ), reserveNow, maxCarry );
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
