/*
tf_magazines_server.cpp - Tactical Force P15cr.2: the server side of the spare magazines (see tf_magazines_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "tf_magazines_server.h"
#include "weapons/tf_magazines.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include <string.h>
#include <stdio.h>

namespace tf_magazines_server
{
namespace
{
bool IsBot( const CBasePlayer *pl ) { return FBitSet( pl->pev->flags, FL_FAKECLIENT ) != 0; }

// the ammo type and index of a gun class of the table (nullptr / -1 when it has none)
const tf_ammo::AmmoType *TypeOf( const char *classname, int *indexOut, int *weaponIdOut )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	if( !e )
		return nullptr;
	const char *ammoName = CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1;
	const tf_ammo::AmmoType *ammo = ammoName ? tf_ammo::ByName( ammoName ) : nullptr;
	if( !ammo )
		return nullptr;
	const int idx = CBasePlayer::GetAmmoIndex( ammo->name );
	if( idx < 0 || idx >= MAX_AMMO_SLOTS )
		return nullptr;
	if( indexOut )
		*indexOut = idx;
	if( weaponIdOut )
		*weaponIdOut = e->weaponId;
	return ammo;
}

unsigned long long Bit( int i ) { return 1ULL << ( i & 63 ); }
}

bool Limited( const CBasePlayer *pl ) { return pl && pl->m_tfMagLimited; }

void ResetLimits( CBasePlayer *pl )
{
	for( int i = 0; i < MAX_AMMO_SLOTS; i++ )
		pl->m_tfAmmoLimit[i] = -1;
	pl->m_tfMagCounted = 0;
	pl->m_tfMagLoadoutTypes = 0;
	pl->m_tfMagEquipping = false;
	pl->m_tfMagLimited = false;
	pl->m_tfMagNextCapLog = 0.0f;
}

void BeginEquip( CBasePlayer *pl )
{
	ResetLimits( pl );
	if( IsBot( pl ))
		return;
	for( int i = 0; i < tf_ammo::Count(); i++ )
	{
		const tf_ammo::AmmoType &a = tf_ammo::At( i );
		const int idx = CBasePlayer::GetAmmoIndex( a.name );
		if( !a.isGrenade && idx >= 0 && idx < MAX_AMMO_SLOTS )
			pl->m_tfAmmoLimit[idx] = 0;
	}
	pl->m_tfMagLimited = true;
}

EquipScope::EquipScope( CBasePlayer *pl ) : m_pl( pl ), m_was( pl ? pl->m_tfMagEquipping : false )
{
	if( m_pl )
		m_pl->m_tfMagEquipping = true;
}

EquipScope::~EquipScope()
{
	if( m_pl )
		m_pl->m_tfMagEquipping = m_was;
}

int GiveSpare( CBasePlayer *pl, const char *classname, int extraMags )
{
	if( !Limited( pl ))
		return 0;
	const tf_magazines::Row *row = tf_magazines::Find( classname );
	int idx = -1, wid = -1;
	if( !row || !TypeOf( classname, &idx, &wid ))
		return 0;
	const int mags = tf_magazines::SpareAtSpawn( row->kind ) + ( extraMags > 0 ? extraMags : 0 );
	int limit = pl->m_tfAmmoLimit[idx] + mags * row->magazine;
	if( limit > tf_magazines::kMaxReserve )
		limit = tf_magazines::kMaxReserve;
	const int added = limit - pl->m_tfAmmoLimit[idx];
	pl->m_tfAmmoLimit[idx] = limit;
	int reserve = pl->m_rgAmmo[idx] + added;
	pl->m_rgAmmo[idx] = reserve > limit ? limit : reserve;
	if( wid >= 0 && wid < 64 )
		pl->m_tfMagCounted |= Bit( wid );
	pl->m_tfMagLoadoutTypes |= Bit( idx );
	return added;
}

void BeforeNewGun( CBasePlayer *pl, int weaponId )
{
	if( !Limited( pl ) || pl->m_tfMagEquipping || weaponId < 0 || weaponId >= 64 )
		return;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
	if( !e )
		return;
	const tf_magazines::Row *row = tf_magazines::Find( e->classname );
	int idx = -1;
	if( !row || !TypeOf( e->classname, &idx, nullptr ))
		return;
	if( pl->m_tfMagCounted & Bit( weaponId ))
		return;			// a dropped and re-picked gun adds nothing
	pl->m_tfMagCounted |= Bit( weaponId );
	if( pl->m_tfMagLoadoutTypes & Bit( idx ))
		return;			// his loadout gave this ammo type
	const int old = pl->m_tfAmmoLimit[idx];
	int limit = old + tf_magazines::SpareRounds( e->classname );
	if( limit > tf_magazines::kMaxReserve )
		limit = tf_magazines::kMaxReserve;
	pl->m_tfAmmoLimit[idx] = limit;
	ALERT( at_console, "TFMAG raise player=%d weapon=%s type=%s limit=%d->%d\n", pl->entindex(), e->classname, CBaseWeaponContext::AmmoInfoArray[idx].pszName, old, limit );
}

void OnGunRemoved( CBasePlayer *pl, const char *classname, int extraMags )
{
	if( !Limited( pl ))
		return;
	const tf_magazines::Row *row = tf_magazines::Find( classname );
	int idx = -1, wid = -1;
	if( !row || !TypeOf( classname, &idx, &wid ) || !( pl->m_tfMagCounted & Bit( wid )))
		return;
	pl->m_tfMagCounted &= ~Bit( wid );
	int limit = pl->m_tfAmmoLimit[idx] - tf_magazines::SpareRounds( classname ) - ( extraMags > 0 ? extraMags : 0 ) * row->magazine;
	if( limit < 0 )
		limit = 0;
	pl->m_tfAmmoLimit[idx] = limit;
	if( limit == 0 )
		pl->m_tfMagLoadoutTypes &= ~Bit( idx );
	if( pl->m_rgAmmo[idx] > limit )
		pl->m_rgAmmo[idx] = limit;
}

int CapFor( const CBasePlayer *pl, int ammoIndex, int typeMax )
{
	if( !Limited( pl ) || ammoIndex < 0 || ammoIndex >= MAX_AMMO_SLOTS )
		return typeMax;
	return tf_magazines::CapFor( pl->m_tfAmmoLimit[ammoIndex], typeMax );
}

void NoteCapRefusal( CBasePlayer *pl, int ammoIndex, int have )
{
	if( !Limited( pl ) || pl->m_tfMagEquipping || ammoIndex < 0 || ammoIndex >= MAX_AMMO_SLOTS || gpGlobals->time < pl->m_tfMagNextCapLog )
		return;
	pl->m_tfMagNextCapLog = gpGlobals->time + 1.0f;
	ALERT( at_console, "TFMAG cap player=%d type=%s have=%d limit=%d\n", pl->entindex(), CBaseWeaponContext::AmmoInfoArray[ammoIndex].pszName, have, pl->m_tfAmmoLimit[ammoIndex] );
}

void LogSpawn( CBasePlayer *pl )
{
	if( !Limited( pl ))
		return;
	int lines = 0;
	for( int idx = 0; idx < MAX_AMMO_SLOTS; idx++ )
	{
		if( !( pl->m_tfMagLoadoutTypes & Bit( idx )))
			continue;
		char guns[256] = "";
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			{
				const char *a = CBaseWeaponContext::ItemInfoArray[it->iWeaponID()].pszAmmo1;
				const char *cn = STRING( it->pev->classname );
				if( a && tf_magazines::Find( cn ) && !strcmp( a, CBaseWeaponContext::AmmoInfoArray[idx].pszName ))
				{
					if( guns[0] )
						strncat( guns, ",", sizeof( guns ) - strlen( guns ) - 1 );
					strncat( guns, cn, sizeof( guns ) - strlen( guns ) - 1 );
				}
			}
		ALERT( at_console, "TFMAG spawn player=%d type=%s reserve=%d limit=%d guns=%s\n", pl->entindex(), CBaseWeaponContext::AmmoInfoArray[idx].pszName, pl->m_rgAmmo[idx], pl->m_tfAmmoLimit[idx], guns );
		lines++;
	}
	if( !lines )
		ALERT( at_console, "TFMAG spawn player=%d none\n", pl->entindex() );
}
}
