/*
tf_weapon_select.h - Tactical Force P14p: what a slot key press selects, and may a switch happen (pure rules, no engine calls)
Compiled into both DLLs. The client HUD (WeaponsResource::SelectSlot) uses DecideSlotPress; the server (CBasePlayer::SelectItem) and
client prediction (HandleWeaponSwitch) use AllowSwitch, so the three agree and nothing flickers.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_weapon_select
{
struct SlotEntry { int id; int pos; };	// a carried weapon in the pressed slot; pos = ItemInfo::iPosition

enum class Action { None = 0, Select = 1 };

// Reasons are stable strings for the TFSLOT log line and the self-test.
enum class Reason { Blocked, BadSlot, Empty, AlreadyActive, Select, Cycle };
const char *ReasonName( Reason r );	// "blocked", "bad-slot", "empty", "already-active", "select", "cycle"; "" if out of range

struct Decision { Action action; int weaponId; Reason reason; };	// weaponId 0 when action == None

// slot: 0-based HUD slot; slotCount: MAX_WEAPON_SLOTS. entries in any order (sorted by pos inside).
// blocked: dead, observing, weapon HUD hidden, or no weapon carried.
// blocked -> None/Blocked; slot < 0 or >= slotCount -> None/BadSlot; no entries -> None/Empty;
// active weapon not in this slot -> Select the lowest pos (Select);
// active in this slot -> the next pos after it, wrapping (Cycle); if that is the active weapon itself -> None/AlreadyActive.
Decision DecideSlotPress( int slot, int slotCount, const SlotEntry *entries, int count, int activeId, bool blocked );

// Q4: may the weapon in hand be swapped for the requested one? No active item -> true; requested == active -> false;
// otherwise activeCanHolster.
bool AllowSwitch( bool hasActive, bool activeCanHolster, bool sameItem );
}
