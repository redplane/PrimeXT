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
// P12m (human 2026-11-29): 12 loaded + HKUSP_DEFAULT_CARRY 100 reserve; the self-test cross-checks the value
// (a literal keeps tf_loadout free of weapon headers)
const LoadoutItem kItems[] = {
	{ "weapon_hkusp", "45acp", 100 },
	{ "weapon_knife", nullptr, 0 },	// P15as.3: a bot carries the knife too (Q14); no ammo
};
}

const LoadoutItem *DefaultLoadout( int &count )
{
	count = (int)( sizeof( kItems ) / sizeof( kItems[0] ));
	return kItems;
}

namespace
{
// Primary 1, Secondary 1, Melee 1 (not droppable), Grenade 3 (P15ac: one per grenade slot 1-3; G drops the whole stack, not dropped on death:
// only a pin-out grenade is released live), Equipment 1. OQ-P7: both the primary and the secondary drop on a multiplayer death, primary first.
const SlotRule kRules[] = {
	{ Slot::Primary,   1, true,  true,  0, "Primary" },
	{ Slot::Secondary, 1, true,  true,  1, "Secondary" },
	{ Slot::Melee,     1, false, false, 0, "Melee" },
	{ Slot::Grenade,   3, true,  false, 0, "Grenade" },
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

bool CanDropItem( int itemSlot, DropOverride o )
{
	switch( o )
	{
	case DropOverride::Droppable: return true;
	case DropOverride::NotDroppable: return false;
	case DropOverride::SlotRule: break;
	}
	return CanDrop( itemSlot );
}

bool DropsOnDeath( int itemSlot, DropOverride o, int *order )
{
	switch( o )
	{
	case DropOverride::Droppable:
		if( order )
			*order = kDroppableOverrideOrder;
		return true;
	case DropOverride::NotDroppable:
		return false;
	case DropOverride::SlotRule: break;
	}
	const SlotRule *r = GetSlotRule( itemSlot );
	if( r && !r->dropOnDeath )
		return false;
	if( order )
		*order = r ? r->deathDropOrder : kUnknownSlotOrder;
	return true;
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
	return DecideGive( itemSlot, itemsInSlot, DropOverride::SlotRule );
}

GiveAction DecideGive( int itemSlot, int itemsInSlot, DropOverride occupant )
{
	const SlotRule *r = GetSlotRule( itemSlot );
	if( !r || itemsInSlot < r->maxItems )
		return GiveAction::Give;
	return CanDropItem( itemSlot, occupant ) ? GiveAction::DropThenGive : GiveAction::RemoveThenGive;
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
	return ChooseDeathDrops( itemSlots, nullptr, count, outIndices, maxOut );
}

int ChooseDeathDrops( const int *itemSlots, const DropOverride *overrides, int count, int *outIndices, int maxOut )
{
	if( !itemSlots || !outIndices || count <= 0 || maxOut <= 0 )
		return 0;

	// insertion sort by order; equal orders keep the input order. The cut to maxOut happens after sorting.
	int orders[64], indices[64];
	int n = 0;
	for( int i = 0; i < count && n < 64; i++ )
	{
		int order = 0;
		if( !DropsOnDeath( itemSlots[i], overrides ? overrides[i] : DropOverride::SlotRule, &order ))
			continue;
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


bool ShouldDeployOnPickup( bool hasActiveItem, bool newCanDeploy )
{
	return !hasActiveItem && newCanDeploy;
}

float ClampStayTime( float seconds )
{
	if( !( seconds > 0.0f ))	// negative, zero and NaN
		return 0.0f;
	return seconds > 3600.0f ? 3600.0f : seconds;
}

bool MayTakeDroppedBox( bool isDropper, float now, float untilTime )
{
	return !isDropper || now >= untilTime;
}

void DropReserveSplit( const int *ammoType, int count, const int *reserveOfType, int maxTypes, int *packed )
{
	for( int i = 0; i < count; i++ )
	{
		packed[i] = 0;
		const int t = ammoType[i];
		if( t < 0 || t >= maxTypes )
			continue;
		bool taken = false;
		for( int j = 0; j < i; j++ )
			taken = taken || ammoType[j] == t;
		if( !taken && reserveOfType[t] > 0 )
			packed[i] = reserveOfType[t];
	}
}

void DropKey::OnDown( float now )
{
	if( down )
		return;
	down = true;
	fired = false;
	downAt = now;
}

bool DropKey::OnUp( float now )
{
	( void )now;
	if( !down )
		return false;
	const bool tap = !fired;
	Reset();
	return tap;
}

bool DropKey::Think( float now )
{
	if( !down || fired || now - downAt < kDropReserveHoldSeconds )
		return false;
	fired = true;
	return true;
}

}
