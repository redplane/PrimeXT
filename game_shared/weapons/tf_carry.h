/*
tf_carry.h - Tactical Force P12m: DefaultCarry, the reserve rounds a new weapon brings (pure rules, no engine calls)
Compiled into both DLLs. MaxCarry (the most reserve of an ammo type a player holds) lives in tf_ammo::AmmoType::maxCarry;
DefaultCarry is per weapon (one row in tf_carry.cpp), added on top of the full loaded magazine and capped by MaxCarry.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_carry
{
constexpr int kMaxReserve = 999;	// arithmetic guard (the HUD reserve field has 4 cells); MaxCarry values are far lower

// DefaultCarry of a weapon id (one table row per weapon); unknown id (including -1) -> 0: no row, no reserve.
int DefaultCarryFor( int weaponId );

// How much reserve a grant may add: clamp( wanted, 0, maxCarry - reserveNow ). At or over the limit, or maxCarry < 0 -> 0.
int CappedAdd( int wanted, int reserveNow, int maxCarry );

struct Grant { int loaded; int reserveAdded; };
// A new weapon reaching a player who does not hold it: a full magazine (0 for a no-clip weapon) and the capped DefaultCarry.
Grant ForNewWeapon( int magazineSize, int defaultCarry, int reserveNow, int maxCarry );
// A new weapon whose class the player already holds: the held weapon is untouched, only the capped DefaultCarry.
int ForDuplicate( int defaultCarry, int reserveNow, int maxCarry );

enum class PickupKind { Take = 0, AmmoOnly = 1, Refuse = 2 };
// The P11d slot rule extended for D4/D5. otherClassInSlot = items of OTHER classes in that HUD slot; sameClassHeld = the
// player carries this class; isNewWeapon = m_iDefaultAmmo > 0 (a dropped weapon has 0).
PickupKind DecidePickup( int itemSlot, int otherClassInSlot, bool sameClassHeld, bool isNewWeapon );
const char *PickupKindName( PickupKind kind );	// "take", "ammo-only", "refuse"; "" out of range
}
