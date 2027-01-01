/*
tf_attach_fit.h - Tactical Force P15db.4: where the ACOG sits on each gun's scope_mount bone (pure rule and data, no engine calls)
The rows come from data/weapons/<class>.json ("mounts.scope", loaded by the client data loader): one row for the first person view model and one for every third person model of
the gun (in hand, on the back, on the floor), in the scope_mount bone's frame. A gun without a row draws the ACOG exactly on the bone (zero). The server never loads them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_attach_fit
{
constexpr int kMaxId = 63;

struct Row { int weaponId; float viewOrigin[3], viewAngles[3], playerOrigin[3], playerAngles[3]; };

void SetLoadedRows( const Row *rows, int count );	// replaces the table; ids outside 1..kMaxId are ignored
bool HasRow( int weaponId );
const Row *RowFor( int weaponId );			// nullptr when none
int RowCount( void );
}
