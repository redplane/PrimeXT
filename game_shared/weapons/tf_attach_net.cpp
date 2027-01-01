/*
tf_attach_net.cpp - Tactical Force P15db.4: see tf_attach_net.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_attach_net.h"
#include <math.h>

namespace tf_attach_net
{
namespace
{
int Code( tf_weapon_attach::ItemId id )
{
	const int c = (int)id;
	return ( c >= 0 && c <= tf_weapon_attach::kMaxItemCode ) ? c : 0;
}
tf_weapon_attach::ItemId Item( int c )
{
	return (tf_weapon_attach::ItemId)( ( c >= 0 && c <= tf_weapon_attach::kMaxItemCode ) ? c : 0 );
}
}

int PackPlayer( tf_weapon_attach::ItemId hand, tf_weapon_attach::ItemId back )
{
	return Code( hand ) | ( Code( back ) << kItemBits );
}

tf_weapon_attach::ItemId HandOf( int packed ) { return Item( packed & 3 ); }
tf_weapon_attach::ItemId BackOf( int packed ) { return Item(( packed >> kItemBits ) & 3 ); }

int PackWeaponByte( int weaponId, tf_weapon_attach::ItemId hand )
{
	if( weaponId < 0 || weaponId > 63 )
		weaponId = 0;
	return weaponId | ( Code( hand ) << 6 );
}

void UnpackWeaponByte( int byte, int &weaponId, tf_weapon_attach::ItemId &hand )
{
	weaponId = byte & 63;
	hand = Item(( byte >> 6 ) & 3 );
}

float WeaponDataValue( tf_weapon_attach::ItemId scope ) { return (float)Code( scope ); }

tf_weapon_attach::ItemId FromWeaponData( float v )
{
	if( !( v == v ) || v < -0.5f || v > (float)tf_weapon_attach::kMaxItemCode + 0.5f )
		return tf_weapon_attach::ItemId::None;
	return Item( (int)floorf( v + 0.5f ));
}
}
