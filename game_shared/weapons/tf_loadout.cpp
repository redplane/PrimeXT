/*
tf_loadout.cpp - Tactical Force P11c: the default spawn loadout (see tf_loadout.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_loadout.h"

namespace tf_loadout
{
namespace
{
// P12c (OQ-C2, human 2026-11-29): 12 loaded + 60 reserve = HKUSP_MAX_CLIP 12 x tf_magazines::kDefaultMagazines 5; the
// self-test cross-checks the value (a literal keeps tf_loadout free of weapon headers)
const LoadoutItem kItems[] = {
	{ "weapon_hkusp", "45acp", 60 },
};
}

const LoadoutItem *DefaultLoadout( int &count )
{
	count = (int)( sizeof( kItems ) / sizeof( kItems[0] ));
	return kItems;
}

namespace
{
// Primary 1, Secondary 1, Melee 1 (not droppable), Grenade 4 (one per type, not dropped by G or on death, designed later),
// Equipment 1. OQ-P7: both the primary and the secondary drop on a multiplayer death, primary first.
const SlotRule kRules[] = {
	{ Slot::Primary,   1, true,  true,  0, "Primary" },
	{ Slot::Secondary, 1, true,  true,  1, "Secondary" },
	{ Slot::Melee,     1, false, false, 0, "Melee" },
	{ Slot::Grenade,   4, false, false, 0, "Grenade" },
	{ Slot::Equipment, 1, true,  true,  2, "Equipment" },
};
constexpr int kUnknownSlotOrder = 100;	// legacy items with no rule drop last
}

const SlotRule *GetSlotRule( int itemSlot )
{
	for( const SlotRule &r : kRules )
		if( (int)r.slot == itemSlot )
			return &r;
	return nullptr;
}

PickupDecision CanCarry( int itemSlot, int itemsInSlot )
{
	const SlotRule *r = GetSlotRule( itemSlot );
	if( !r )
		return PickupDecision::Allow;
	return itemsInSlot >= r->maxItems ? PickupDecision::DenySlotFull : PickupDecision::Allow;
}

bool CanDrop( int itemSlot )
{
	const SlotRule *r = GetSlotRule( itemSlot );
	return !r || r->droppable;
}

BoxFate DecideBoxFate( int weaponsWithModel, int ammoTypes, bool placedByMap )
{
	if( placedByMap )
		return BoxFate::RemoveMapBox;
	if( weaponsWithModel > 0 )
		return BoxFate::Show;
	return ammoTypes > 0 ? BoxFate::DiscardAmmo : BoxFate::RemoveEmpty;
}

const char *BoxFateName( BoxFate fate )
{
	switch( fate )
	{
	case BoxFate::Show: return "show";
	case BoxFate::RemoveMapBox: return "remove-map-box";
	case BoxFate::DiscardAmmo: return "discard-ammo";
	case BoxFate::RemoveEmpty: return "remove-empty";
	}
	return "";
}

GiveAction DecideGive( int itemSlot, int itemsInSlot )
{
	const SlotRule *r = GetSlotRule( itemSlot );
	if( !r || itemsInSlot < r->maxItems )
		return GiveAction::Give;
	return r->droppable ? GiveAction::DropThenGive : GiveAction::RemoveThenGive;
}

const char *GiveActionName( GiveAction action )
{
	switch( action )
	{
	case GiveAction::Give: return "Give";
	case GiveAction::DropThenGive: return "DropThenGive";
	case GiveAction::RemoveThenGive: return "RemoveThenGive";
	default: return "Refuse";
	}
}

int ChooseDeathDrops( const int *itemSlots, int count, int *outIndices, int maxOut )
{
	if( !itemSlots || !outIndices || count <= 0 || maxOut <= 0 )
		return 0;

	// insertion sort by order; equal orders keep the input order. The cut to maxOut happens after sorting.
	int orders[64], indices[64];
	int n = 0;
	for( int i = 0; i < count && n < 64; i++ )
	{
		const SlotRule *r = GetSlotRule( itemSlots[i] );
		if( r && !r->dropOnDeath )
			continue;
		const int order = r ? r->deathDropOrder : kUnknownSlotOrder;
		int pos = n;
		while( pos > 0 && orders[pos - 1] > order )
		{
			orders[pos] = orders[pos - 1];
			indices[pos] = indices[pos - 1];
			pos--;
		}
		orders[pos] = order;
		indices[pos] = i;
		n++;
	}

	if( n > maxOut )
		n = maxOut;
	for( int i = 0; i < n; i++ )
		outIndices[i] = indices[i];
	return n;
}

void AssignReserveAmmo( const int *ammoIds, int count, bool *carriesReserve )
{
	if( !ammoIds || !carriesReserve )
		return;
	for( int i = 0; i < count; i++ )
	{
		bool first = ammoIds[i] >= 0;
		for( int j = 0; j < i && first; j++ )
			if( ammoIds[j] == ammoIds[i] )
				first = false;
		carriesReserve[i] = first;
	}
}

float ClampStayTime( float seconds )
{
	if( !( seconds > 0.0f ))	// negative, zero and NaN
		return 0.0f;
	return seconds > 3600.0f ? 3600.0f : seconds;
}

}
