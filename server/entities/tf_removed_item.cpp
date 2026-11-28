/*
tf_removed_item.cpp - Tactical Force P11a: the tombstone class for removed Half-Life classnames
Every classname on tf_map_filter's list is exported from this one class, so the engine finds a spawn
function for it and calls DispatchSpawn, where the filter refuses it (returns -1 and removes the entity).
Spawn() removes the entity too, as a safety net in case anything spawns one without going through DispatchSpawn.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons/tf_map_filter.h"
#include "tf_removed_item.h"
#include "game.h"
#include <string.h>
class CTFRemovedItem : public CBaseEntity
{
	DECLARE_CLASS( CTFRemovedItem, CBaseEntity );
public:
	void Spawn( void ) override { UTIL_Remove( this ); }
};

// one export per row of TF_REMOVED_HL_CLASSNAMES: the exports and the filter cannot drift apart
#define TF_EXPORT_REMOVED( name, kind ) LINK_ENTITY_TO_CLASS( name, CTFRemovedItem );
TF_REMOVED_HL_CLASSNAMES( TF_EXPORT_REMOVED )
#undef TF_EXPORT_REMOVED

// P11l: tf_hl_allow is read live. The parsed mask is cached per value; unknown group names are reported once per value.
const tf_map_filter::RemovedClass *TF_FilterBlocks( const char *classname )
{
	static char s_szLast[ 128 ] = "";
	static unsigned s_uMask = 0;
	static bool s_fParsed = false;

	const char *value = tf_hl_allow.string ? tf_hl_allow.string : "";
	if( !s_fParsed || strncmp( value, s_szLast, sizeof( s_szLast ) - 1 ))
	{
		int unknown = 0;
		s_uMask = tf_map_filter::ParseAllowList( value, &unknown );
		strncpy( s_szLast, value, sizeof( s_szLast ) - 1 );
		s_szLast[ sizeof( s_szLast ) - 1 ] = 0;
		s_fParsed = true;
		if( unknown )
			ALERT( at_console, "TF map filter: tf_hl_allow: %d unknown group name(s) ignored\n", unknown );
	}
	return tf_map_filter::Blocks( classname, s_uMask );
}
