/*
tf_weapon_attach_ids.cpp - Tactical Force P15db.1: see tf_weapon_attach_ids.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_weapon_attach_ids.h"
#include "tf_weapon_registry.h"
#include "weapons/aug_a3.h"

namespace tf_weapon_attach
{
bool SupportsById( int weaponId, ItemId item )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
	return e && Supports( e->classname, item );
}

int ScopeLikeWeaponId( ItemId item )
{
	return item == ItemId::Acog ? WEAPON_AUGA3 : 0;
}

int ScopeItemWeaponIds( int *out, int cap )
{
	int n = 0;
	if( !out )
		return 0;
	for( int i = 0; i < SupportCount() && n < cap; i++ )
	{
		const Item *it = FindItem( SupportAt( i ).item );
		if( !it || it->slot != SlotKind::Scope )
			continue;
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( SupportAt( i ).classname );
		if( !e )
			continue;
		bool dup = false;
		for( int k = 0; k < n; k++ )
			dup = dup || out[k] == e->weaponId;
		if( !dup )
			out[n++] = e->weaponId;
	}
	return n;
}
}
