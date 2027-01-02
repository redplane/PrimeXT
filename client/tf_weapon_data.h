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
#include "tf_weapon_data_parse.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_attach_fit.h"

namespace tf_weapon_data
{
// Reads data/weapons/<className>.json through the engine filesystem. false + the reason in `error` when the file is missing or invalid (a warning is printed unless `quiet`).
bool LoadOne( const char *className, WeaponData &out, char *error, int errorSize, bool quiet = false );

// Loads every Primary-slot weapon's file (and the dev primary's in dev builds) and fills tf_back_weapon's table. With `keepPrevious` (a reload) the rows of a file that fails are kept.
// Returns the number of files with a problem; the summary line is printed and copied to `summary` (optional).
int LoadAll( bool keepPrevious, char *summary, int summarySize );

// Writes the slot 0 row of a weapon to data/weapons/<className>.json in the game directory, preserving every other key of an existing file (dev tooling). `pathOut` gets the full path.
bool SaveBackRow( const char *className, const tf_back_weapon::Placement &row, char *pathOut, int pathSize );

// Loads data/weapons/<class>.json of every registry weapon (and the dev primary in dev builds) and fills tf_ground_weapon's table. A missing file or row warns once
// ("lies on the ground with the automatic row"); with `keepPrevious` (a reload) the row of a file that fails is kept. Returns the number of problems.
int LoadAllGround( bool keepPrevious, char *summary, int summarySize );
// Writes the ground row of a weapon to data/weapons/<className>.json in the game directory, preserving every other key (dev tooling).
bool SaveGroundRow( const char *className, const tf_ground_weapon::Row &row, char *pathOut, int pathSize );

// P15db.4 / P15de.1: loads the "mounts.scope.<optic>" rows of every (gun, optic) of the tf_weapon_attach support table into tf_attach_fit. A missing file or row = zero at
// scale 1 (the optic exactly on the bone); with `keepPrevious` (a reload) the row of a file that fails is kept. Returns the number of problems.
int LoadAllMounts( bool keepPrevious, char *summary, int summarySize );
// Writes one of the two mount rows ( which = "view" or "player" ) of one optic ( itemToken "acog" / "8x" ) of a gun to data/weapons/<className>.json in the game directory,
// keeping every other key (dev tooling). A P15db-form file (view / player directly under mounts.scope) is converted: those rows move under "acog".
bool SaveMountRow( const char *className, const char *itemToken, const char *which, const float origin[3], const float angles[3], float scale, char *pathOut, int pathSize );

// Reads data/players/<modelKey>.json; false when it is missing or invalid (invalid warns once). A model without a file has no correction (identity).
bool LoadPlayerCorrection( const char *modelKey, PlayerCorrection &out );

void Init( void );	// registers tf_weapondata_reload and loads everything (HUD_Init)
}
