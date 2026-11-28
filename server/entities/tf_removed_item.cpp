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
