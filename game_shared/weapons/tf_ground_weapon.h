/*
tf_ground_weapon.h - Tactical Force P13p: a weapon lying in the world shows its p_ model (pure rule and data, no engine calls)
The server tags an item lying in the world (weaponbox, armoury_entity, a map placed weapon) with the weapon id in entity_state_t::iuser2; the client lays that weapon's p_ model on
the floor with a per-weapon "ground" row (origin and angles in the item's frame) from data/weapons/<class>.json. The item's own origin and angles never change.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weapon_attach.h"

namespace tf_ground_weapon
{
constexpr int kTagBit = 0x2000;		// in entity_state_t::iuser2 of a floor item (16 bits in delta.lst)
constexpr int kMaxId = 63;		// P15d: 6 bits (the C4 is id 32, the 6-bit m_iId of delta.lst); tf_back_weapon::kMaxId is 63 too since P15q (the SG 552, id 33, is a back weapon)
constexpr int kMinIuser2Bits = 14;	// the delta.lst width the tag needs (checked by the self-test)

int MakeTag( int weaponId, tf_weapon_attach::ItemId scope = tf_weapon_attach::ItemId::None );	// 1..kMaxId -> kTagBit | id (P15db.4: | scope item << kScopeShift); anything else -> 0 (no tag)
bool IsTag( int iuser2 );		// ( iuser2 & kTagBit ) and the id in 1..kMaxId
int TagWeaponId( int iuser2 );		// the id, 0 when not a tag
constexpr int kScopeShift = 6;		// P15db.4 (V16): bits 6-7 of the tag = the Scope item the gun on the floor carries (an armoury item and a map weapon send 0)
tf_weapon_attach::ItemId TagScopeItem( int iuser2 );	// None when not a tag

struct Row { int weaponId; float origin[3]; float angles[3]; };

// The loaded rows (filled by the client data loader; the server never loads them). Replaces the table; ids outside 1..kMaxId are ignored.
void SetLoadedRows( const Row *rows, int count );
bool HasOwnRow( int weaponId );
const Row *RowFor( int weaponId );	// nullptr when none

enum class Source { None = 0, File, Auto, Dev };	// what the renderer uses
const char *SourceName( Source s );	// "none", "file", "auto", "dev"; "" out of range
// The draw rule: no tag, or a model that is not a loaded studio model -> None (drawn as the server sent it); a dev override for this id -> Dev; an own row -> File; otherwise -> Auto.
Source Decide( int iuser2, bool isStudioModel, bool hasOwnRow, bool devOverride );
}
