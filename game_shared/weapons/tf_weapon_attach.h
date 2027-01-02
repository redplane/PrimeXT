/*
tf_weapon_attach.h - Tactical Force P15db.1: the attachment table (pure, no engine calls, no weapon ids)
One table for the whole game (menu, loadout check, server, drawing, tests): the attachment slots (Scope), the attachments (the ACOG and the 8x, in the Scope slot) and which
weapon classes take which attachment. Compiled into the server, the client and the menu DLL. The menu works by class name only.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <string>

namespace tf_weapon_attach
{
enum class SlotKind : unsigned char { Scope = 0 };	// V6: appended later (Muzzle, Grip ...), never reordered
constexpr int kSlotKinds = 1;
const char *SlotLabel( SlotKind s );			// "Scope"; "" out of range
const char *SlotToken( SlotKind s );			// "scope" (profile file key, logs); "" out of range

enum class ItemId : unsigned char { None = 0, Acog = 1, Scope8x = 2, Scope16x = 3 };	// P15de.1: the 8x (the Scout's old scope); P15df.1: the 16x	// the value is the network code (hand / back / floor / weapon data, task 96)
constexpr int kMaxItemCode = 3;				// 2 bits per slot on the network today: the 16x fills the last code (P15df.1); a fourth optic needs a wider network field (the iuser4 width in delta.lst, the ground tag, the kill cam byte)
struct Item
{
	ItemId id;
	SlotKind slot;
	char wireCode;			// 'a'; '0' is never an item (it means none)
	const char *token;		// "acog" (profile file, logs, tf_test_give)
	const char *displayName;	// "ACOG" (the pool variant name, menus)
	int cost;			// V11: 0 (attachments cost no loadout points for now)
	float weightKg;			// V10: 0.45
	const char *viewModel;		// "models/weapons/acog/v_acog.mdl" (V13)
	const char *playerModel;	// "models/weapons/acog/p_acog.mdl"
	const char *mountBone;		// "scope_mount"
};
int ItemCount( void );
const Item &ItemAt( int index );
const Item *FindItem( ItemId id );			// nullptr for None / unknown
const Item *FindItemByCode( char code );		// '0' and unknown -> nullptr
const Item *FindItemByToken( const char *token );	// exact, lower case; nullptr for null / unknown

// which weapon class takes which item: P15de.1 (human 2027-01-02): exactly 9 guns (weapon_mp5navy, weapon_mp7, weapon_tmp, weapon_galil, weapon_m4a1, weapon_sg552,
// weapon_awp, weapon_aug, weapon_scout) x the optics (the ACOG, the 8x and, P15df.1, the 16x): 27 rows (P15df.2 adds the AR-10: 30 rows)
struct Support { const char *classname; ItemId item; };
int SupportCount( void );
const Support &SupportAt( int index );
bool Supports( const char *classname, ItemId item );	// None is "supported" by every class (nothing mounted)
bool TakesAny( const char *classname );			// at least one item
int SlotsFor( const char *classname, SlotKind out[kSlotKinds] );	// the Create page's slot column; 0 = "This weapon takes no attachments yet"
int ItemsFor( const char *classname, SlotKind slot, ItemId *out, int cap );	// the scope list (without None)

// the set of attachments on one gun (one item per slot)
struct Mounted { ItemId item[kSlotKinds] = {}; };
bool IsEmpty( const Mounted &m );
bool Same( const Mounted &a, const Mounted &b );
float WeightKg( const Mounted &m );			// the sum of the items' weights
int Cost( const Mounted &m );				// the sum of the items' costs (0 today)
std::string NameFor( const Mounted &m );		// the display names joined with " + " ("ACOG"); "" for none
const char *ItemName( ItemId id );			// "none", "acog" (logs)
char WireCodeOf( ItemId id );				// '0' for None / unknown
}
