/*
tf_map_loadout.cpp - Tactical Force P15as.5: see tf_map_loadout.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_map_loadout.h"
#include <string.h>

namespace tf_map_loadout
{
namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool StartsWithNoCase( const char *s, const char *prefix )
{
	for( ; *prefix; s++, prefix++ )
		if( !*s || Lower( *s ) != *prefix )
			return false;
	return true;
}
}

MapRule RuleForMap( const char *mapName )
{
	if( !mapName || !mapName[0] )
		return MapRule::FullLoadout;
	const char *base = mapName;
	for( const char *p = mapName; *p; p++ )
		if( *p == '/' || *p == '\\' )
			base = p + 1;
	// a trailing ".bsp" is not part of the name; the prefixes never reach it ("fy_" and "aim_" are tested on the start only)
	return ( StartsWithNoCase( base, "fy_" ) || StartsWithNoCase( base, "aim_" )) ? MapRule::MeleeOnly : MapRule::FullLoadout;
}

MapRule Override( MapRule fromName, int devValue )
{
	if( devValue == 0 )
		return MapRule::FullLoadout;
	if( devValue == 1 )
		return MapRule::MeleeOnly;
	return fromName;
}

bool SlotGiven( MapRule r, tf_loadout_choice::Slot s )
{
	// P15bv.2 (human): the armour is given on every map prefix, melee-only maps included
	return r != MapRule::MeleeOnly || s == tf_loadout_choice::Slot::Melee || s == tf_loadout_choice::Slot::Armor;
}

void Apply( MapRule r, tf_loadout_choice::Loadout &l )
{
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
		if( !SlotGiven( r, (tf_loadout_choice::Slot)s ))
			l.slot[s] = nullptr;
}

bool BotItemGiven( MapRule r, bool isMeleeWeapon )
{
	return r != MapRule::MeleeOnly || isMeleeWeapon;
}

const char *RuleName( MapRule r )
{
	switch( r )
	{
	case MapRule::FullLoadout: return "full";
	case MapRule::MeleeOnly: return "melee-only";
	}
	return "";
}
}
