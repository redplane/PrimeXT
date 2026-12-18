/*
tf_ammo.h - Tactical Force P11c: ammo types as data
Compiled into both DLLs. One row per ammo type; weapons refer to a type by name (ItemInfo::pszAmmo1). IDs are fixed
(never the old Half-Life ones 1-12) so client and server agree without a registration order.
A future weapon that uses an existing type needs no new ammo code: it shares the carry limit, icon and pickup.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_ammo
{

constexpr int kFirstTFAmmoId = 13;	// HL's dynamic ammo IDs 1-12 are never reused; 13-15 were never HL ids (P15ca.13: .357 SIG is id 13, 14 and 15 are free)

struct AmmoType
{
	int id;			// fixed index into AmmoInfoArray / m_rgAmmo (< MAX_AMMO_SLOTS = 32)
	const char *name;	// "45acp": the key used by ItemInfo::pszAmmo1, GiveAmmo and weaponbox packing
	const char *displayName;	// ".45 ACP": console and log messages
	// MaxCarry (P12m): the most reserve rounds of this type a player holds; the clip is not counted. iMaxAmmo1, the HUD and every GiveAmmo cap read it
	int maxCarry;
	const char *pickupClass;	// "ammo_45acp"
	int pickupAmount;
	const char *pickupModel;
	const char *pickupSound;
	const char *hudIcon;
	const char *csName;
	bool isGrenade = false;	// P15ac: the count of a carried grenade type (its own pick-up is the weapon, no ammo_ entity)
};

const AmmoType *ByName( const char *name );	// case-insensitive; nullptr if unknown
const AmmoType *ById( int id );			// nullptr if not a TF ammo ID
int Count( void );
const AmmoType &At( int index );

}
