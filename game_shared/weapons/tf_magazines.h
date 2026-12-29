/*
tf_magazines.h - Tactical Force P15cr.2: the magazine kind of every gun and the spare magazines a human spawns with (pure rules, no engine calls)
Compiled into the server, the client and the menu DLL (task 29 prices extra magazines with it). Keyed by class name so the menu needs no weapon registry.
A human's reserve of an ammo type at spawn, and his carry limit for it, is the sum over the guns he was given of spare magazines x magazine size.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_magazines
{
enum class Kind : unsigned char { None = 0, Pistol, Smg, Rifle, Marksman, Sniper, Shotgun, SecondaryShotgun, Count };

const char *KindName( Kind k );	// "none", "pistol", "smg", "rifle", "marksman", "sniper", "shotgun", "secondary-shotgun"

struct Row
{
	const char *classname;
	Kind kind;
	int magazine;	// the weapon's <W>_MAX_CLIP (a self-test checks every row against ItemInfo::iMaxClip)
};

int RowCount( void );
const Row &RowAt( int i );
const Row *Find( const char *classname );	// exact match; nullptr for anything not a gun of the table (knife, grenades, shield, C4, unknown, null)

int SpareAtSpawn( Kind k );		// Rifle 2, Marksman 2, Sniper 2, Smg 3, Pistol 5, Shotgun 3, SecondaryShotgun 5, None 0
int SpareRounds( const char *classname );	// SpareAtSpawn( kind ) * magazine; 0 when not in the table

constexpr int kMaxReserve = 999;	// the most a reserve is set to and sent (3 HUD digits)

int CapFor( int playerLimit, int typeMax );	// playerLimit >= 0 ? playerLimit : typeMax

// P15cr.3 (human 2026-12-29): the loadout points one extra magazine costs, by the kind of the slot's gun
int ExtraCost( Kind k );		// Pistol 1, Smg 2, Rifle 3, Marksman 3, Sniper 4, Shotgun 2, SecondaryShotgun 1, None 0
int ExtraCostFor( const char *classname );	// 0 when not in the table
// the slot row of the loadout screen: "AK-47 - 2 + 1 spare magazines" (extra > 0), "AK-47 - 2 spare magazines" (extra 0); returns the length, out always terminated
int SpareText( const char *displayName, int spare, int extra, char *out, int size );
}
