/*
tf_weapon_attach.cpp - Tactical Force P15db.1: see tf_weapon_attach.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_weapon_attach.h"
#include <string.h>

namespace tf_weapon_attach
{
namespace
{
const Item kItems[] = {
	{ ItemId::Acog, SlotKind::Scope, 'a', "acog", "ACOG", 0, 0.45f, "models/weapons/acog/v_acog.mdl", "models/weapons/acog/p_acog.mdl", "scope_mount" },
	// P15de.1 (human 2027-01-02): the 8x, the Scout's old scope taken off its model (the designer's build_8x_scope); 0 points, 0.3 kg (Q4)
	{ ItemId::Scope8x, SlotKind::Scope, 'b', "8x", "8x", 0, 0.30f, "models/weapons/8x_scope/v_8x_scope.mdl", "models/weapons/8x_scope/p_8x_scope.mdl", "scope_mount" },
	// P15df.1 (human 2027-01-02): the 16x, made from the old AR-10 scope; 0 points, 0.6 kg; two zoom levels (tf_scope::kItemScopes)
	{ ItemId::Scope16x, SlotKind::Scope, 'c', "16x", "16x", 0, 0.60f, "models/weapons/16x_scope/v_16x_scope.mdl", "models/weapons/16x_scope/p_16x_scope.mdl", "scope_mount" },
};

// P15de.1 (Q1, Q2): the 9 scope-capable guns take both optics
const Support kSupport[] = {
	{ "weapon_mp5navy", ItemId::Acog },
	{ "weapon_mp7",     ItemId::Acog },
	{ "weapon_tmp",     ItemId::Acog },
	{ "weapon_galil",   ItemId::Acog },
	{ "weapon_m4a1",    ItemId::Acog },
	{ "weapon_sg552",   ItemId::Acog },
	{ "weapon_awp",     ItemId::Acog },	// P15dd.3
	{ "weapon_aug",     ItemId::Acog },	// P15de.1: the AUG A3 has no built-in scope
	{ "weapon_scout",   ItemId::Acog },	// P15de.1: the Scout has no built-in scope
	{ "weapon_mp5navy", ItemId::Scope8x },
	{ "weapon_mp7",     ItemId::Scope8x },
	{ "weapon_tmp",     ItemId::Scope8x },
	{ "weapon_galil",   ItemId::Scope8x },
	{ "weapon_m4a1",    ItemId::Scope8x },
	{ "weapon_sg552",   ItemId::Scope8x },
	{ "weapon_awp",     ItemId::Scope8x },
	{ "weapon_aug",     ItemId::Scope8x },
	{ "weapon_scout",   ItemId::Scope8x },
	{ "weapon_mp5navy",  ItemId::Scope16x },
	{ "weapon_mp7",      ItemId::Scope16x },
	{ "weapon_tmp",      ItemId::Scope16x },
	{ "weapon_galil",    ItemId::Scope16x },
	{ "weapon_m4a1",     ItemId::Scope16x },
	{ "weapon_sg552",    ItemId::Scope16x },
	{ "weapon_awp",      ItemId::Scope16x },
	{ "weapon_aug",      ItemId::Scope16x },
	{ "weapon_scout",    ItemId::Scope16x },
	// P15df.2: the AR-10 is the tenth scope gun (no built-in scope any more): 30 rows
	{ "weapon_ar10",     ItemId::Acog },
	{ "weapon_ar10",     ItemId::Scope8x },
	{ "weapon_ar10",     ItemId::Scope16x },
	// P15df.3: the Dragunov (SVD) is the eleventh scope gun (no built-in scope any more): 33 rows
	{ "weapon_dragunov",  ItemId::Acog },
	{ "weapon_dragunov",  ItemId::Scope8x },
	{ "weapon_dragunov",  ItemId::Scope16x },
};
}

const char *SlotLabel( SlotKind s )
{
	return s == SlotKind::Scope ? "Scope" : "";
}

const char *SlotToken( SlotKind s )
{
	return s == SlotKind::Scope ? "scope" : "";
}

int ItemCount( void ) { return (int)( sizeof( kItems ) / sizeof( kItems[0] )); }
const Item &ItemAt( int index ) { return kItems[index]; }

const Item *FindItem( ItemId id )
{
	for( const Item &i : kItems )
		if( i.id == id && id != ItemId::None )
			return &i;
	return nullptr;
}

const Item *FindItemByCode( char code )
{
	if( code == '0' )
		return nullptr;
	for( const Item &i : kItems )
		if( i.wireCode == code )
			return &i;
	return nullptr;
}

const Item *FindItemByToken( const char *token )
{
	if( !token )
		return nullptr;
	for( const Item &i : kItems )
		if( !strcmp( i.token, token ))
			return &i;
	return nullptr;
}

int SupportCount( void ) { return (int)( sizeof( kSupport ) / sizeof( kSupport[0] )); }
const Support &SupportAt( int index ) { return kSupport[index]; }

bool Supports( const char *classname, ItemId item )
{
	if( item == ItemId::None )
		return true;
	if( !classname )
		return false;
	for( const Support &s : kSupport )
		if( s.item == item && !strcmp( s.classname, classname ))
			return true;
	return false;
}

bool TakesAny( const char *classname )
{
	if( !classname )
		return false;
	for( const Support &s : kSupport )
		if( !strcmp( s.classname, classname ))
			return true;
	return false;
}

int ItemsFor( const char *classname, SlotKind slot, ItemId *out, int cap )
{
	int n = 0;
	if( !classname || !out )
		return 0;
	for( const Support &s : kSupport )
	{
		if( strcmp( s.classname, classname ))
			continue;
		const Item *it = FindItem( s.item );
		if( it && it->slot == slot && n < cap )
			out[n++] = s.item;
	}
	return n;
}

int SlotsFor( const char *classname, SlotKind out[kSlotKinds] )
{
	int n = 0;
	for( int k = 0; k < kSlotKinds; k++ )
	{
		const SlotKind slot = (SlotKind)k;
		ItemId tmp[4];
		if( ItemsFor( classname, slot, tmp, 4 ) > 0 )
			out[n++] = slot;
	}
	return n;
}

bool IsEmpty( const Mounted &m )
{
	for( int i = 0; i < kSlotKinds; i++ )
		if( m.item[i] != ItemId::None )
			return false;
	return true;
}

bool Same( const Mounted &a, const Mounted &b )
{
	for( int i = 0; i < kSlotKinds; i++ )
		if( a.item[i] != b.item[i] )
			return false;
	return true;
}

float WeightKg( const Mounted &m )
{
	float w = 0.0f;
	for( int i = 0; i < kSlotKinds; i++ )
		if( const Item *it = FindItem( m.item[i] ))
			w += it->weightKg;
	return w;
}

int Cost( const Mounted &m )
{
	int c = 0;
	for( int i = 0; i < kSlotKinds; i++ )
		if( const Item *it = FindItem( m.item[i] ))
			c += it->cost;
	return c;
}

std::string NameFor( const Mounted &m )
{
	std::string s;
	for( int i = 0; i < kSlotKinds; i++ )
		if( const Item *it = FindItem( m.item[i] ))
		{
			if( !s.empty())
				s += " + ";
			s += it->displayName;
		}
	return s;
}

const char *ItemName( ItemId id )
{
	const Item *it = FindItem( id );
	return it ? it->token : "none";
}

char WireCodeOf( ItemId id )
{
	const Item *it = FindItem( id );
	return it ? it->wireCode : '0';
}
}
