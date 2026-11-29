/*
ammo_57mm.cpp - Tactical Force P13c: the 5.7x28mm ammo box
All values come from the tf_ammo table (model, sound, amount, carry limit), so a weapon that shares the ammo type
shares the pickup. The box stays on the ground when the player is full.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "ammo_57mm.h"
#include "weapons/tf_ammo.h"

LINK_ENTITY_TO_CLASS( ammo_57mm, CAmmo57mm );

void CAmmo57mm::Spawn()
{
	Precache();
	SET_MODEL( ENT( pev ), tf_ammo::ByName( "57mm" )->pickupModel );
	CBasePlayerAmmo::Spawn();
}

void CAmmo57mm::Precache()
{
	const tf_ammo::AmmoType *type = tf_ammo::ByName( "57mm" );
	PRECACHE_MODEL( type->pickupModel );
	PRECACHE_SOUND( type->pickupSound );
}

BOOL CAmmo57mm::AddAmmo( CBaseEntity *pOther )
{
	const tf_ammo::AmmoType *type = tf_ammo::ByName( "57mm" );

	if( !pOther->IsPlayer() )
		return FALSE;

	// CBasePlayer::GiveAmmo returns the ammo index even when nothing fits, so compare the counts: a full player
	// leaves the box on the ground (criterion 15)
	CBasePlayer *pPlayer = (CBasePlayer *)pOther;
	const int index = pPlayer->GetAmmoIndex( type->name );
	const int before = pPlayer->AmmoInventory( index );

	if( pPlayer->GiveAmmo( type->pickupAmount, (char *)type->name, type->maxCarry ) != -1 && pPlayer->AmmoInventory( index ) > before )
	{
		ALERT( at_aiconsole, "TF ammo pickup: %s %d -> %d\n", type->displayName, before, pPlayer->AmmoInventory( index ));
		EMIT_SOUND( ENT( pev ), CHAN_ITEM, type->pickupSound, 1, ATTN_NORM );
		return TRUE;
	}

	ALERT( at_aiconsole, "TF ammo pickup: %s full (%d), the box stays\n", type->displayName, before );
	return FALSE;
}
