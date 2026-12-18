/*
tf_armoury.h - Tactical Force P12e: armoury_entity item mapping, touch rule and the per-map summary (pure, no engine calls)
Compiled into both DLLs so the client self-test can check it. The server entity (server/entities/armoury_entity.cpp) is thin
glue over these functions.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_armoury
{

// Item numbers are the ReGameDLL ArmouryItemPack numbering: 10 AWP, 11 M3, 25 USP, 29 Desert Eagle (-> Desert Eagle, P15ay.1; the Colt Python until then), 20 FAMAS (-> FAMAS G2, P12o-B), 7 AUG (-> AUG A3, P12r), 21 SG550 (-> AR-10, P12s), 0 MP5 Navy (-> MP5, P15au.2; an entity with no item key is item 0), 1 TMP (-> TMP, P15aw), 22 Galil (-> Galil, P15ay.2), 23 UMP45 (-> UMP-45, P15bf.1), 27 Five-SeveN (-> Five-seveN, P15bl.1), 26 Elites (-> Beretta M9, P15ca.8), 28 P228 (-> P228, P15ca.13), 100 = the first Tactical Force item (HK MP7, P13b; P15au.2), 101 = the Colt Python (P15ay.1), 2 P90 (-> FN P90, P13c), 9 G3SG1 (-> Dragunov, P13d).
// P15au.2: item numbers below kTfItemBase are CS / ReGameDLL numbers (they end at 29); from kTfItemBase on they are Tactical Force items with no CS counterpart.
constexpr int kTfItemBase = 100;

struct ItemMap
{
	int item;
	const char *classname;
	const char *csName;
};

const char *ModelFor( const ItemMap &m );	// P13p: the weapon's p_ model (the registry row's playerModel), the world model of the armoury; nullptr = not in the registry
const ItemMap *Find( int item );	// nullptr = not a TF item (removed at map load)
int Count( void );
const ItemMap &At( int index );

constexpr int kQuantity = 1;	// P12m (human 2026-11-29): one armoury = one item; the map's "count" key is ignored

enum class TouchResult { TakeWeapon = 0, TakeAmmo = 1, RefuseSlotFull = 2, RefuseAtCap = 3, Empty = 4 };
// remaining = items left; sameClassHeld = the player carries this weapon class; otherClassInSlot = other classes in its HUD
// slot; reserveAtCap = the player's reserve of the weapon's ammo type is at its carry limit.
TouchResult Decide( int remaining, int itemSlot, bool sameClassHeld, int otherClassInSlot, bool reserveAtCap );
const char *TouchResultName( TouchResult r );	// "" out of range

// Per-map tally for the one summary line
constexpr int kTrackedItems = 32;	// items 0..31 counted one by one; anything else counts as "other"
struct Tally { int kept; int removed; int perItem[kTrackedItems]; int other; };
void Reset( Tally &t );
void NoteKept( Tally &t );
void NoteRemoved( Tally &t, int item );
// "kept 8 of 64 armoury_entity; removed 56: item 0 x4, 1 x2, ..." (ascending, "other xN" last; "removed 0" when none).
// Returns the length written; the output is always NUL-terminated and never overrun.
int Format( const Tally &t, char *out, int outSize );
Tally &MapTally( void );	// the server's per-map instance

}
