/*
tf_weapon_select.cpp - Tactical Force P14p: slot key press rule (see tf_weapon_select.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_weapon_select.h"

namespace tf_weapon_select
{
const char *ReasonName( Reason r )
{
	switch( r )
	{
	case Reason::Blocked:		return "blocked";
	case Reason::BadSlot:		return "bad-slot";
	case Reason::Empty:		return "empty";
	case Reason::AlreadyActive:	return "already-active";
	case Reason::Select:		return "select";
	case Reason::Cycle:		return "cycle";
	}
	return "";
}

Decision DecideSlotPress( int slot, int slotCount, const SlotEntry *entries, int count, int activeId, bool blocked )
{
	if( blocked )
		return { Action::None, 0, Reason::Blocked };
	if( slot < 0 || slot >= slotCount )
		return { Action::None, 0, Reason::BadSlot };
	if( !entries || count <= 0 )
		return { Action::None, 0, Reason::Empty };

	// the lowest position, the position of the weapon in hand, and the next one up after it
	const SlotEntry *lowest = nullptr;
	const SlotEntry *active = nullptr;
	for( int i = 0; i < count; i++ )
	{
		if( !lowest || entries[i].pos < lowest->pos )
			lowest = &entries[i];
		if( activeId != 0 && entries[i].id == activeId )
			active = &entries[i];
	}

	if( !active )
		return { Action::Select, lowest->id, Reason::Select };

	const SlotEntry *next = nullptr;
	for( int i = 0; i < count; i++ )
		if( entries[i].pos > active->pos && ( !next || entries[i].pos < next->pos ))
			next = &entries[i];
	if( !next )
		next = lowest;	// wrap

	if( next->id == active->id )
		return { Action::None, 0, Reason::AlreadyActive };
	return { Action::Select, next->id, Reason::Cycle };
}

bool AllowSwitch( bool hasActive, bool activeCanHolster, bool sameItem )
{
	if( !hasActive )
		return true;
	if( sameItem )
		return false;
	return activeCanHolster;
}
}
