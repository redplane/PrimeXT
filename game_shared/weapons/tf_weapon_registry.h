/*
tf_weapon_registry.h - Tactical Force P11j: the table of TF weapon codes (pure, no engine calls)
Used by the `give <code>` console command. One row per TF weapon; a new weapon adds its row here. The HUD slot is not stored:
it is read from CBaseWeaponContext::ItemInfoArray[ weaponId ].iSlot, the same value the slot rule uses.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_weapon_registry
{

struct WeaponEntry
{
	const char *code;		// "hk-usp"
	const char *classname;		// "weapon_hkusp"
	int weaponId;			// WEAPON_HKUSP
	const char *hudName;		// short name on the HUD ammo panel (P12f); A-Z 0-9 space only
};

const WeaponEntry *FindByCode( const char *code );		// case-insensitive; nullptr or "" -> nullptr
const WeaponEntry *FindByClassname( const char *classname );	// case-insensitive
const WeaponEntry *Resolve( const char *arg );			// FindByCode, then FindByClassname
int Count( void );
const WeaponEntry &At( int index );

}
