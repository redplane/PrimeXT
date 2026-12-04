/*
tf_npc_loadout.h - Tactical Force P14c: which weapon an NPC gets (pure; reads the weapon registry)
An NPC carries one submachine gun (with the NPC's SMG chance) or otherwise one sniper rifle, then a uniformly random weapon of that class.
The AUG A1 (a marksman rifle) is excluded; a future SMG or sniper joins automatically through its registry WeaponClass.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_registry.h"

namespace tf_npc_loadout
{
constexpr int kAllowSmg = 1, kAllowSniper = 2;

bool NpcCanUse( const tf_weapon_registry::WeaponEntry &e );	// SubmachineGun or SniperRifle
// SMG when classRoll * 100 < smgChance; an empty class falls back to the other; nullptr when no weapon is usable. Rolls are in [0, 1).
const tf_weapon_registry::WeaponEntry *PickWeapon( float smgChance, float classRoll, float itemRoll );
// the same with the classes available to the NPC restricted (kAllowSmg | kAllowSniper bits): used by the self-test for the empty-class fallback
const tf_weapon_registry::WeaponEntry *PickWeaponIn( float smgChance, float classRoll, float itemRoll, int allowMask );
const tf_weapon_registry::WeaponEntry *ForCode( const char *code );	// nullptr when unknown or not NPC-usable
int CountClass( bool smg );						// eligible weapons of the class
}
