/*
tf_attach_net.h - Tactical Force P15db.4: what the server sends the clients about the attachment (the ACOG) on the gun in a hand, on a back or on the floor (pure, no engine calls)
One item code (tf_weapon_attach::ItemId, 2 bits) per place: the in-hand gun and the back gun share entity_state_t::iuser4 of a player (4 bits, a new field of delta.lst), a floor item
carries it in bits 6-7 of its iuser2 tag (tf_ground_weapon::MakeTag), the kill cam in bits 6-7 of the sample's weapon-id byte, the owner's own view model and prediction in
weapon_data_t::m_fAimedDamage (unused since Half-Life). Nothing here changes a value an older field already holds.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weapon_attach.h"

namespace tf_attach_net
{
constexpr int kPlayerBits = 4;		// entity_state_t::iuser4 of a player in delta.lst (checked by the self-test)
constexpr int kItemBits = 2;		// the item code of one place

int PackPlayer( tf_weapon_attach::ItemId hand, tf_weapon_attach::ItemId back );	// 0..15: hand in bits 0-1, back in bits 2-3; a code above kMaxItemCode counts as none
tf_weapon_attach::ItemId HandOf( int packed );
tf_weapon_attach::ItemId BackOf( int packed );

int PackWeaponByte( int weaponId, tf_weapon_attach::ItemId hand );	// kill cam sample: the id (0..63) in bits 0-5, the item in bits 6-7; an id out of range gives 0 for it
void UnpackWeaponByte( int byte, int &weaponId, tf_weapon_attach::ItemId &hand );

float WeaponDataValue( tf_weapon_attach::ItemId scope );	// weapon_data_t::m_fAimedDamage of a gun (the delta line is x1.0, 6 bits)
tf_weapon_attach::ItemId FromWeaponData( float v );		// rounded; NaN, negative or above kMaxItemCode gives None
}
