/*
tf_ground_weapon.cpp - Tactical Force P13p: see tf_ground_weapon.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_ground_weapon.h"

namespace tf_ground_weapon
{
namespace
{
Row g_rows[kMaxId + 1];
bool g_has[kMaxId + 1];
}

int MakeTag( int weaponId, tf_weapon_attach::ItemId scope )
{
	if( !( weaponId >= 1 && weaponId <= kMaxId )) return 0;
	const int item = (int)scope;
	return kTagBit | weaponId | (( item >= 0 && item <= tf_weapon_attach::kMaxItemCode ? item : 0 ) << kScopeShift );
}

tf_weapon_attach::ItemId TagScopeItem( int iuser2 )
{
	return TagWeaponId( iuser2 ) ? (tf_weapon_attach::ItemId)(( iuser2 >> kScopeShift ) & 3 ) : tf_weapon_attach::ItemId::None;
}

int TagWeaponId( int iuser2 )
{
	if( !( iuser2 & kTagBit )) return 0;
	const int id = iuser2 & kMaxId;
	return ( id >= 1 && id <= kMaxId ) ? id : 0;
}

bool IsTag( int iuser2 )
{
	return TagWeaponId( iuser2 ) != 0;
}

void SetLoadedRows( const Row *rows, int count )
{
	for( int i = 0; i <= kMaxId; i++ ) g_has[i] = false;
	for( int i = 0; rows && i < count; i++ )
	{
		const int id = rows[i].weaponId;
		if( id < 1 || id > kMaxId ) continue;
		g_rows[id] = rows[i];
		g_has[id] = true;
	}
}

bool HasOwnRow( int weaponId )
{
	return weaponId >= 1 && weaponId <= kMaxId && g_has[weaponId];
}

const Row *RowFor( int weaponId )
{
	return HasOwnRow( weaponId ) ? &g_rows[weaponId] : nullptr;
}

const char *SourceName( Source s )
{
	switch( s )
	{
	case Source::None: return "none";
	case Source::File: return "file";
	case Source::Auto: return "auto";
	case Source::Dev: return "dev";
	}
	return "";
}

Source Decide( int iuser2, bool isStudioModel, bool hasOwnRow, bool devOverride )
{
	if( !IsTag( iuser2 ) || !isStudioModel ) return Source::None;
	if( devOverride ) return Source::Dev;
	if( hasOwnRow ) return Source::File;
	return Source::Auto;
}
}
