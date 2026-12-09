/*
tf_loadout.h - Tactical Force P11c: the default spawn loadout (data). P11d extends it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_loadout
{

struct LoadoutItem
{
	const char *classname;
	const char *ammoName;	// a tf_ammo name; nullptr = the item has no ammo (the knife)
	int reserveAmmo;	// the reserve the player has at least after the loadout (P12c)
};

const LoadoutItem *DefaultLoadout( int &count );

// ---- P11d: slot rules (data) ----
// Slot numbers are ItemInfo::iSlot (the HUD key minus one), NOT the server item-list index iItemSlot().
enum class Slot { Primary = 0, Secondary = 1, Melee = 2, Grenade = 3, Equipment = 4 };

struct SlotRule
{
	Slot slot;
	int maxItems;		// how many items of this slot a player may carry
	bool droppable;		// the G key may drop it
	bool dropOnDeath;	// dropped when a multiplayer player dies
	int deathDropOrder;	// lower is dropped first
	const char *name;
};

const SlotRule *GetSlotRule( int itemSlot );	// nullptr for an unknown slot: no limit, droppable (legacy items)

// P15as: what a weapon says about being dropped, beyond its slot's rule. SlotRule (every gun, grenade and the C4) = the slot rule decides, as before. A melee
// weapon carries a droppable property (CPlayerBaseMelee): Droppable = G drops it and it falls on death like a secondary (order 1); NotDroppable (the knife) = G does
// nothing and it is never dropped, whatever the Melee slot's default rule says.
enum class DropOverride : unsigned char { SlotRule = 0, Droppable, NotDroppable };
constexpr int kDroppableOverrideOrder = 1;	// the death-drop order of a droppable melee weapon: after the primary, with the secondary

enum class PickupDecision { Allow, DenySlotFull };
PickupDecision CanCarry( int itemSlot, int itemsInSlot );	// itemsInSlot = items the player already carries in that slot
bool CanDrop( int itemSlot );
bool CanDropItem( int itemSlot, DropOverride o );	// P15as: Droppable -> true, NotDroppable -> false, SlotRule -> CanDrop( itemSlot )
// P15as: is the item dropped when a multiplayer player dies; order (when not null) gets its deathDropOrder (lower first). Droppable -> true with kDroppableOverrideOrder,
// NotDroppable -> false, SlotRule -> the slot rule (an unknown slot drops last).
bool DropsOnDeath( int itemSlot, DropOverride o, int *order );

// P11j: what give <weapon> does first. itemsInSlot = items the player carries in the weapon's slot.
// Unknown slot or room left -> Give; full and droppable -> DropThenGive (thrown like G); full and not droppable -> RemoveThenGive
// (a future knife is replaced, not thrown). Refuse is reserved for the state guards (dead, observer, intermission); this
// pure function never returns it.
// P11l: what happens to a weapon box. The box has no model of its own: it always shows a weapon's world model, so a box that
// holds no weapon with a model is not shown and its ammo is discarded. placedByMap wins, then weapons, then ammo.
enum class BoxFate { Show = 0, RemoveMapBox = 1, DiscardAmmo = 2, RemoveEmpty = 3 };
BoxFate DecideBoxFate( int weaponsWithModel, int ammoTypes, bool placedByMap );
const char *BoxFateName( BoxFate fate );	// "show", "remove-map-box", "discard-ammo", "remove-empty"; "" if out of range

enum class GiveAction { Give, DropThenGive, RemoveThenGive, Refuse };
GiveAction DecideGive( int itemSlot, int itemsInSlot );
// P15as: a full slot: the occupant's own droppable property decides (DropThenGive / RemoveThenGive); SlotRule = the slot's rule, as the overload above
GiveAction DecideGive( int itemSlot, int itemsInSlot, DropOverride occupant );
const char *GiveActionName( GiveAction action );

// Items to drop on death, in deathDropOrder (ties keep the input order). Writes indices into outIndices; returns how many (<= maxOut).
int ChooseDeathDrops( const int *itemSlots, int count, int *outIndices, int maxOut );
// P15as: the same with each item's DropOverride (overrides == nullptr: every item follows its slot rule, the result above)
int ChooseDeathDrops( const int *itemSlots, const DropOverride *overrides, int count, int *outIndices, int maxOut );

// P12m (human 2026-11-29): a weapon the player picks up is never deployed over the weapon in hand. It is deployed only when
// the player holds nothing (spawn loadout, the first weapon after dropping the last one) and it can deploy.
bool ShouldDeployOnPickup( bool hasActiveItem, bool newCanDeploy );


// tf_weapon_staytime: negative or NaN gives 0 (never expire), above 3600 gives 3600
float ClampStayTime( float seconds );

// P14z2: a player who drops a weapon cannot take that box back for this long (seconds). A box thrown against a wall, or dropped on the spot,
// lands inside the dropper's hull and the touch would hand the weapon straight back. One second covers the throw (about 0.4 s of flight and
// settling) plus a margin; others may take the box at once. Same in single-player and multiplayer.
constexpr float kDropRepickDelay = 1.0f;

// May this player take this box now? The dropper may not before untilTime (gpGlobals->time when the delay ends); everyone else always may.
bool MayTakeDroppedBox( bool isDropper, float now, float untilTime );

// P15t: holding the drop key this long drops the weapon with the whole reserve of its ammo type; a shorter press drops it without the reserve.
constexpr float kDropReserveHoldSeconds = 1.0f;

// P15t: the death drop. ammoType[i] is the ammo index of dropped weapon i (drop order, the primary first; < 0 = no ammo type), reserveOfType[t] the
// reserve of ammo type t (maxTypes entries). Writes packed[i]: the whole reserve of a type goes to the first dropped weapon of that type, every
// later weapon of the type gets 0 (MAC-10 + USP share 45acp: the MAC-10 box takes it).
void DropReserveSplit( const int *ammoType, int count, const int *reserveOfType, int maxTypes, int *packed );

// P15t: the drop key (the server decides tap or hold). OnDown starts the timer (a second down while down is ignored). Think returns true once, when the
// key has been held kDropReserveHoldSeconds (the drop with the reserve). OnUp returns true when it was a tap (released before the mark and the hold did not
// fire): the drop without the reserve; a release after the hold fired, or without a down, does nothing.
struct DropKey
{
	bool down = false;
	bool fired = false;
	float downAt = 0.0f;
	void OnDown( float now );
	bool OnUp( float now );
	bool Think( float now );
	void Reset( void ) { down = false; fired = false; downAt = 0.0f; }
};

}
