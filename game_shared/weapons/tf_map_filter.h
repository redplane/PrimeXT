/*
tf_map_filter.h - Tactical Force P11a: the list of removed Half-Life classnames
Compiled into both the client and the server DLL (game_shared/weapons/*.cpp). Pure data and functions, no
engine calls, so the client self-test can check it. The server uses it in DispatchSpawn to refuse these
entities at map load and at run time, and exports every name from one tombstone class
(server/entities/tf_removed_item.cpp) so the engine finds a spawn function for each of them.

To remove another entity class: add one X( classname, Kind ) row to TF_REMOVED_HL_CLASSNAMES below.
The exports and the filter are both generated from that list, so they cannot drift apart.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_map_filter {

enum class RemovedKind { HLWeapon = 0, HLAmmo = 1, HEVItem = 2 };	// HEVItem rows are added by P11b

struct RemovedClass
{
	const char *classname;
	RemovedKind kind;
};

#define TF_REMOVED_HL_CLASSNAMES( X ) \
	X( weapon_crowbar, HLWeapon )     X( weapon_9mmhandgun, HLWeapon ) X( weapon_glock, HLWeapon ) \
	X( weapon_357, HLWeapon )         X( weapon_python, HLWeapon )     X( weapon_9mmAR, HLWeapon ) \
	X( weapon_mp5, HLWeapon )         X( weapon_shotgun, HLWeapon )    X( weapon_crossbow, HLWeapon ) \
	X( weapon_rpg, HLWeapon )         X( weapon_gauss, HLWeapon )      X( weapon_egon, HLWeapon ) \
	X( weapon_hornetgun, HLWeapon )   X( weapon_handgrenade, HLWeapon ) X( weapon_satchel, HLWeapon ) \
	X( weapon_tripmine, HLWeapon )    X( weapon_snark, HLWeapon ) \
	X( ammo_9mmclip, HLAmmo )   X( ammo_glockclip, HLAmmo )  X( ammo_9mmAR, HLAmmo )    X( ammo_mp5clip, HLAmmo ) \
	X( ammo_9mmbox, HLAmmo )    X( ammo_ARgrenades, HLAmmo ) X( ammo_mp5grenades, HLAmmo ) X( ammo_357, HLAmmo ) \
	X( ammo_buckshot, HLAmmo )  X( ammo_crossbow, HLAmmo )   X( ammo_rpgclip, HLAmmo )  X( ammo_gaussclip, HLAmmo ) \
	X( ammo_egonclip, HLAmmo ) \
	X( item_suit, HEVItem )     X( item_battery, HEVItem )

// nullptr = keep the entity. The match is case-insensitive, as the engine matches classnames.
const RemovedClass *Find( const char *classname );
int Count( void );				// rows in the list
const RemovedClass *At( int index );		// row by index (nullptr when out of range), for the self-test

// per-map counters (reset in ServerActivate and at world spawn)
void NoteRemoved( RemovedKind kind );		// an out-of-range kind is ignored
void ResetCounters( void );
int RemovedCount( RemovedKind kind );		// 0 for an out-of-range kind
int RemovedTotal( void );

}
