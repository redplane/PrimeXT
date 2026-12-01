/*
tf_npc_loadout.cpp - Tactical Force P14c: which weapon an NPC gets (see tf_npc_loadout.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_loadout.h"
#include "tf_npc_types.h"
#include "tf_npc_weapon.h"

namespace tf_npc_loadout
{
using tf_weapon_registry::WeaponClass;
using tf_weapon_registry::WeaponEntry;

bool NpcCanUse( const WeaponEntry &e )
{
	// P14d: the class and a tf_npc_weapon row (a weapon without a row cannot be fired by an NPC)
	return ( e.weaponClass == WeaponClass::SubmachineGun || e.weaponClass == WeaponClass::SniperRifle ) && tf_npc_weapon::SpecFor( e.weaponId ) != nullptr;
}

int CountClass( bool smg )
{
	int n = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const WeaponEntry &e = tf_weapon_registry::At( i );
		if( NpcCanUse( e ) && ( e.weaponClass == WeaponClass::SubmachineGun ) == smg )
			n++;
	}
	return n;
}

static const WeaponEntry *Nth( bool smg, int n )
{
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const WeaponEntry &e = tf_weapon_registry::At( i );
		if( NpcCanUse( e ) && ( e.weaponClass == WeaponClass::SubmachineGun ) == smg && n-- == 0 )
			return &e;
	}
	return nullptr;
}

static float Clamp01( float v )
{
	if( !( v == v ) || v < 0.0f ) return 0.0f;
	return v >= 1.0f ? 0.99999994f : v;
}

const WeaponEntry *PickWeaponIn( float smgChance, float classRoll, float itemRoll, int allowMask )
{
	const int nSmg = ( allowMask & kAllowSmg ) ? CountClass( true ) : 0;
	const int nSniper = ( allowMask & kAllowSniper ) ? CountClass( false ) : 0;
	if( nSmg == 0 && nSniper == 0 )
		return nullptr;

	bool smg = Clamp01( classRoll ) * 100.0f < tf_npc::ClampChance( smgChance );
	if( smg && nSmg == 0 ) smg = false;
	else if( !smg && nSniper == 0 ) smg = true;

	const int n = smg ? nSmg : nSniper;
	int idx = (int)( Clamp01( itemRoll ) * (float)n );
	if( idx >= n ) idx = n - 1;
	return Nth( smg, idx );
}

const WeaponEntry *PickWeapon( float smgChance, float classRoll, float itemRoll )
{
	return PickWeaponIn( smgChance, classRoll, itemRoll, kAllowSmg | kAllowSniper );
}

const WeaponEntry *ForCode( const char *code )
{
	const WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	return ( e && NpcCanUse( *e )) ? e : nullptr;
}
}
