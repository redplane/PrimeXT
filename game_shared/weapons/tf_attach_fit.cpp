/*
tf_attach_fit.cpp - Tactical Force P15db.4: see tf_attach_fit.h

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
Row g_rows[kMaxId + 1];
bool g_has[kMaxId + 1];
}

void SetLoadedRows( const Row *rows, int count )
{
	for( int i = 0; i <= kMaxId; i++ )
		g_has[i] = false;
	for( int i = 0; rows && i < count; i++ )
	{
		const int id = rows[i].weaponId;
		if( id < 1 || id > kMaxId )
			continue;
		g_rows[id] = rows[i];
		g_has[id] = true;
	}
}

bool HasRow( int weaponId ) { return weaponId >= 1 && weaponId <= kMaxId && g_has[weaponId]; }
const Row *RowFor( int weaponId ) { return HasRow( weaponId ) ? &g_rows[weaponId] : nullptr; }

int RowCount( void )
{
	int n = 0;
	for( int i = 1; i <= kMaxId; i++ )
		if( g_has[i] ) n++;
	return n;
}
}
