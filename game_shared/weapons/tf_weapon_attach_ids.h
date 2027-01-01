/*
tf_weapon_attach_ids.h - Tactical Force P15db.1: the attachment table by weapon id (server and client; the menu works by class name and uses tf_weapon_attach.h only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weapon_attach.h"

namespace tf_weapon_attach
{
bool SupportsById( int weaponId, ItemId item );		// through tf_weapon_registry::FindById( id )->classname; None is supported by every known weapon
int ScopeLikeWeaponId( ItemId item );			// P15db.5 (V9): the weapon whose scope an item zooms like: the ACOG -> WEAPON_AUGA3; None / an item without a zoom -> 0
int ScopeItemWeaponIds( int *out, int cap );		// the ids of the classes that take a Scope item (tasks 96 and 97 precache and pool with it)
}
