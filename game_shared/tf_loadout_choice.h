/*
tf_loadout_choice.h - Tactical Force P15aq.1: the loadout catalogue and the wire format (pure, no engine calls)
Compiled into the client DLL (profile file, console commands), the server DLL (validation, equip) and later the menu. One table, the only list
of weapons a player may choose. A new weapon adds a row here (TestLoadoutCatalogueCoversRegistry fails without it).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_loadout_choice
{

enum class Slot : unsigned char { Primary = 0, Secondary, Melee, Explosive, Flash };
constexpr int kSlotCount = 5;
constexpr int kWireVersion = 1;
constexpr int kMaxWireLength = 63;
constexpr int kMaxTokenLength = 16;
constexpr const char *kUserInfoKey = "_tfl";	// a "_" key is never sent to the other clients by the engine

const char *SlotName( Slot s );		// "primary", "secondary", "melee", "explosive", "flash"; "" out of range
const char *SlotLabel( Slot s );	// "Primary", "Secondary", "Melee", "Explosive grenade", "Flashbang"

struct Choice
{
	const char *classname;		// "weapon_ak47"
	const char *token;		// "ak47": the class name without "weapon_"
	Slot slot;
	const char *displayName;	// "AK-47"
};

int Count( void );
const Choice &At( int index );
const Choice *FindByClassname( const char *classname );	// exact match; nullptr if not choosable
const Choice *FindByToken( const char *token );		// exact match

struct Loadout { const Choice *slot[kSlotCount]; };	// nullptr = empty

enum class Reject : unsigned char { None = 0, Unknown, WrongSlot, NotChoosable, MeleeLocked };
enum class Malformed : unsigned char { None = 0, TooLong, Fields, Version };

struct SlotReject { Slot slot; Reject why; char token[kMaxTokenLength + 1]; };	// token sanitised (printable, cut to 16)
struct Parsed
{
	Loadout loadout;
	Malformed malformed;
	int rejectCount;
	SlotReject rejects[kSlotCount];
};

// isKnownWeapon: true for any class name this build knows (the server passes a registry lookup); nullptr = every non-choosable token is Unknown
Parsed ParseWire( const char *wire, bool ( *isKnownWeapon )( const char *classname ));
int BuildWire( const Loadout &loadout, char *out, int size );	// the length written, -1 if size is too small
const char *RejectName( Reject r );		// "", "unknown", "wrong-slot", "not-choosable", "melee-locked"
const char *MalformedName( Malformed m );	// "none", "too-long", "fields", "version"

}
