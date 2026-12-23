/*
tf_ghost_rules.cpp - Tactical Force P15cf.2: see tf_ghost_rules.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_ghost_rules.h"
#include "tf_vip_rules.h"
#include "weapons/tf_weapon_registry.h"

namespace tf_ghost_rules
{
namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool PrefixIs( const char *map, const char *prefix )
{
	for( ; *prefix; map++, prefix++ )
		if( Lower( *map ) != *prefix )
			return false;
	return true;
}
}

bool MapAllowsGhost( const char *map )
{
	if( !map || !map[0] )
		return false;
	return PrefixIs( map, "de_" ) || PrefixIs( map, "cs_" ) || PrefixIs( map, "as_" );
}

bool GhostMayCarry( int weaponClass, bool isFragGrenade, bool shieldAllowed )
{
	using WC = tf_weapon_registry::WeaponClass;
	switch( (WC)weaponClass )
	{
	case WC::Melee:
	case WC::Equipment:
		return true;
	case WC::Grenade:
		return !isFragGrenade;
	case WC::Shield:
		return shieldAllowed;
	default:
		return false;	// every gun class and the tools
	}
}

bool ShieldAllowedOn( const char *map )
{
	return !tf_vip_rules::IsVipMapName( map );
}

int FilterLoadout( tf_loadout_choice::Loadout &l, bool shieldAllowed )
{
	using tf_loadout_choice::Slot;
	int cleared = 0;
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
	{
		const tf_loadout_choice::Choice *c = l.slot[s];
		if( !c )
			continue;
		bool keep = false;
		if( s == (int)Slot::Melee || s == (int)Slot::Flash )
			keep = true;
		else if( s == (int)Slot::Primary )
		{
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( c->classname );
			keep = we && we->weaponClass == tf_weapon_registry::WeaponClass::Shield && shieldAllowed;
		}
		if( keep )
			continue;
		l.slot[s] = nullptr;
		l.count[s] = 0;
		cleared++;
	}
	return cleared;
}
}
