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
	const char *ammo;	// P15cu.7: its tf_ammo name ("556nato"; a self-test checks it against ItemInfo::pszAmmo1): the menu has no weapon registry, and the ammo packs (tf_ammo_packs) are keyed by it
};

int RowCount( void );
const Row &RowAt( int i );
const Row *Find( const char *classname );	// exact match; nullptr for anything not a gun of the table (knife, grenades, shield, C4, unknown, null)

int SpareAtSpawn( Kind k );		// Rifle 2, Marksman 2, Sniper 2, Smg 3, Pistol 5, Shotgun 3, SecondaryShotgun 5, None 0
int SpareRounds( const char *classname );	// SpareAtSpawn( kind ) * magazine; 0 when not in the table

constexpr int kMaxReserve = 999;	// the most a reserve is set to and sent (3 HUD digits)

// P15cw.2 (human 2027-01-01): a Zombie match gives a human a floor of spare rounds per ammo type (the normal sum stays when it is higher)
enum class Context : unsigned char { Normal = 0, Zombie };
constexpr int kZombieRifleAmmoSpare = 90;	// 5.56 NATO, 7.62x39, 7.62 NATO: at least 90 spare rounds
constexpr int kZombie9mmSpare = 120;		// 9x19: at least 120 spare rounds
constexpr int kZombie12GaugeSpare = 56;	// 12-gauge: at least 56 spare shells ("for gauge ... 56")

// The least spare of that ammo type: Zombie + 556nato / 762x39 / 762nato 90, 9mm 120, 12gauge 56; Normal, any other ammo, null 0.
int SpareFloor( Context c, const char *ammo );
// The type's spare from guns after adding this gun: Normal fromGunsSoFar + SpareRounds; Zombie max( that, SpareFloor ); clamped to kMaxReserve;
// a class not in the table returns fromGunsSoFar. Also used by the infection drop pick-up (P15cw.4).
int TypeSpareAfter( Context c, int fromGunsSoFar, const char *classname );

int CapFor( int playerLimit, int typeMax );	// playerLimit >= 0 ? playerLimit : typeMax
}
