/*
tf_attach_fit.h - Tactical Force P15db.4: where an attachment sits on each gun's scope_mount bone (pure rule and data, no engine calls)
The rows come from data/weapons/<class>.json ("mounts.scope.<item token>", loaded by the client data loader): for each gun and each optic it takes (P15de.1: the ACOG
and the 8x), one row for the first person view model and one for every third person model of the gun (in hand, on the back, on the floor), in the scope_mount bone's
frame, with a uniform scale (P15de.1: the 8x model is at the v_scout's size, so it is scaled on the smaller guns). A gun without a row draws the optic exactly on the
bone at scale 1. The server never loads them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_attach.h"

namespace tf_attach_fit
{
constexpr int kMaxId = 63;
constexpr int kItems = tf_weapon_attach::kMaxItemCode + 1;	// rows per weapon, indexed by the item code
constexpr float kMinScale = 0.05f, kMaxScale = 4.0f;		// the accepted scale of a row (the data file and the test-build override)

struct Row
{
	int weaponId;
	tf_weapon_attach::ItemId item;
	float viewOrigin[3], viewAngles[3], viewScale;
	float playerOrigin[3], playerAngles[3], playerScale;
};

void SetLoadedRows( const Row *rows, int count );	// replaces the table; ids outside 1..kMaxId and item None / above kMaxItemCode are ignored
bool HasRow( int weaponId, tf_weapon_attach::ItemId item );
const Row *RowFor( int weaponId, tf_weapon_attach::ItemId item );	// nullptr when none
int RowCount( void );
}
