/*
tf_attach_fit.cpp - Tactical Force P15db.4 / P15de.1: see tf_attach_fit.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_attach_fit.h"

namespace tf_attach_fit
{
namespace
{
Row g_rows[kMaxId + 1][kItems];
bool g_has[kMaxId + 1][kItems];

bool Valid( int weaponId, tf_weapon_attach::ItemId item )
{
	const int code = (int)item;
	return weaponId >= 1 && weaponId <= kMaxId && code >= 1 && code < kItems;
}
}

void SetLoadedRows( const Row *rows, int count )
{
	for( int i = 0; i <= kMaxId; i++ )
		for( int k = 0; k < kItems; k++ )
			g_has[i][k] = false;
	for( int i = 0; rows && i < count; i++ )
	{
		if( !Valid( rows[i].weaponId, rows[i].item ))
			continue;
		g_rows[rows[i].weaponId][(int)rows[i].item] = rows[i];
		g_has[rows[i].weaponId][(int)rows[i].item] = true;
	}
}

bool HasRow( int weaponId, tf_weapon_attach::ItemId item ) { return Valid( weaponId, item ) && g_has[weaponId][(int)item]; }
const Row *RowFor( int weaponId, tf_weapon_attach::ItemId item ) { return HasRow( weaponId, item ) ? &g_rows[weaponId][(int)item] : nullptr; }

int RowCount( void )
{
	int n = 0;
	for( int i = 1; i <= kMaxId; i++ )
		for( int k = 1; k < kItems; k++ )
			if( g_has[i][k] ) n++;
	return n;
}
}
