/*
tf_magazines.h - Tactical Force P15cr.2: the magazine kind of every gun and the spare magazines a human spawns with (pure rules, no engine calls)
Compiled into the server, the client and the menu DLL (task 29 prices extra magazines with it). Keyed by class name so the menu needs no weapon registry.
A human's reserve of an ammo type at spawn, and his carry limit for it, is the sum over the guns he was given of spare magazines x magazine size, raised to the type's floor (P15cz.7).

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
	const char *ammo;	// P15cu.7: its tf_ammo name ("556nato"; a self-test checks it against ItemInfo::pszAmmo1): the menu has no weapon registry, and the ammo packs (tf_ammo_packs) are keyed by it
};

int RowCount( void );
const Row &RowAt( int i );
const Row *Find( const char *classname );	// exact match; nullptr for anything not a gun of the table (knife, grenades, shield, C4, unknown, null)

int SpareAtSpawn( Kind k );		// Rifle 2, Marksman 2, Sniper 2, Smg 3, Pistol 5, Shotgun 3, SecondaryShotgun 5, None 0
int SpareRounds( const char *classname );	// SpareAtSpawn( kind ) * magazine; 0 when not in the table

constexpr int kMaxReserve = 999;	// the most a reserve is set to and sent (3 HUD digits)

// P15cz.7 (human 2027-01-01, G23: "I want that to be applied in every game play"; the P15cw.2 amounts): a human's spare rounds of an ammo type
// are at least the floor of that type, in every game play and in single-player (the normal sum stays when it is higher)
constexpr int kRifleAmmoSpareFloor = 90;	// 5.56 NATO, 7.62x39, 7.62 NATO (the Scout and the Dragunov too): at least 90 spare rounds
constexpr int k9mmSpareFloor = 120;		// 9x19: at least 120 spare rounds
constexpr int k12GaugeSpareFloor = 56;	// 12-gauge: at least 56 spare shells

// The least spare of that ammo type: 556nato / 762x39 / 762nato 90, 9mm 120, 12gauge 56; any other ammo, "" and null 0.
int SpareFloor( const char *ammo );
// The type's spare from guns after adding this gun: max( fromGunsSoFar + SpareRounds( classname ), SpareFloor( its ammo )), clamped to kMaxReserve;
// a class not in the table returns fromGunsSoFar. Used at spawn, by a pick-up, by a Gun game roll and by the loadout screen.
int TypeSpareAfter( int fromGunsSoFar, const char *classname );

int CapFor( int playerLimit, int typeMax );	// playerLimit >= 0 ? playerLimit : typeMax
}
