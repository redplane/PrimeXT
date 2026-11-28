/*
tf_magazines.h - Tactical Force P12c: DefaultMagazines, the spare magazines a new weapon brings (pure rules, no engine calls)
Compiled into both DLLs. Every weapon brings kDefaultMagazines magazines unless its row in tf_magazines.cpp says otherwise
(the AWP: 3). The reserve is magazine size x magazines, on top of the full loaded magazine, capped by the ammo's carry limit.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_magazines
{
constexpr int kDefaultMagazines = 5;	// D2: every weapon unless its table row says otherwise
constexpr int kMaxReserve = 999;	// arithmetic guard (the HUD shows 3 digits); carry limits are far lower

int DefaultMagazinesFor( int weaponId );		// unknown id (including -1) -> kDefaultMagazines
int ReserveFor( int magazineSize, int magazines );	// magazineSize * magazines; either < 1 -> 0; clamped to kMaxReserve

// How much reserve a grant may add: clamp( wanted, 0, maxCarry - reserveNow ). At or over the limit, or maxCarry < 0 -> 0.
int CappedAdd( int wanted, int reserveNow, int maxCarry );

struct Grant { int loaded; int reserveAdded; };
// A new weapon reaching a player who does not hold it: a full magazine (0 for a no-clip weapon) and the capped reserve.
Grant ForNewWeapon( int magazineSize, int magazines, int reserveNow, int maxCarry );
// A new weapon whose class the player already holds (D4): the held weapon is untouched, only the capped reserve.
int ForDuplicate( int magazineSize, int magazines, int reserveNow, int maxCarry );

enum class PickupKind { Take = 0, AmmoOnly = 1, Refuse = 2 };
// The P11d slot rule extended for D4/D5. otherClassInSlot = items of OTHER classes in that HUD slot; sameClassHeld = the
// player carries this class; isNewWeapon = m_iDefaultAmmo > 0 (a dropped weapon has 0).
PickupKind DecidePickup( int itemSlot, int otherClassInSlot, bool sameClassHeld, bool isNewWeapon );
const char *PickupKindName( PickupKind kind );	// "take", "ammo-only", "refuse"; "" out of range
}
