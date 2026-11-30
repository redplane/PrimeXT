/*
tf_weapon_data.h - Tactical Force P13l: per-weapon data files (data/weapons/<weapon class>.json). Only the back-weapon placement lives there so far.

Schema version 1: { "version": 1, "class": "weapon_mp7", "backWeapon": { "slots": [ { "slot": 0, "origin": [x, y, z], "angles": [p, y, r] } ] } }
Unknown keys are ignored everywhere; a newer version is read for the known keys with a warning. A missing or invalid file warns and the weapon is not drawn on the back.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include <stddef.h>
#include "weapons/tf_back_weapon.h"

namespace tf_weapon_data
{
constexpr int kVersion = 1;

struct BackSlot { int slot; float origin[3]; float angles[3]; };
struct WeaponData { int version; char className[64]; int slotCount; BackSlot slots[2]; };
struct ParseResult { bool ok; bool newerVersion; char error[160]; };

// Pure: parses `length` bytes of JSON for the weapon class `expectedClass` (case-insensitive). On failure `error` says why and `out` is not meant to be used.
ParseResult Parse( const char *json, size_t length, const char *expectedClass, WeaponData &out );

// Reads data/weapons/<className>.json through the engine filesystem. false + the reason in `error` when the file is missing or invalid (a warning is printed unless `quiet`).
bool LoadOne( const char *className, WeaponData &out, char *error, int errorSize, bool quiet = false );

// Loads every Primary-slot weapon's file (and the dev primary's in dev builds) and fills tf_back_weapon's table. With `keepPrevious` (a reload) the rows of a file that fails are kept.
// Returns the number of files with a problem; the summary line is printed and copied to `summary` (optional).
int LoadAll( bool keepPrevious, char *summary, int summarySize );

// Writes the slot 0 row of a weapon to data/weapons/<className>.json in the game directory, preserving every other key of an existing file (dev tooling). `pathOut` gets the full path.
bool SaveBackRow( const char *className, const tf_back_weapon::Placement &row, char *pathOut, int pathSize );

void Init( void );	// registers tf_weapondata_reload and loads everything (HUD_Init)
}
