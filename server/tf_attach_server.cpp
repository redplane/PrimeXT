/*
tf_attach_server.cpp - Tactical Force P15db.1: see tf_attach_server.h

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
#include "tf_attach_server.h"
#include "weapons/tf_weapon_attach_ids.h"
#include "weapons/tf_scope.h"
#include <string.h>

namespace tf_attach_server
{
namespace
{
CBasePlayerGun *GunOf( CBasePlayerItem *item )
{
	CBasePlayerWeapon *w = dynamic_cast<CBasePlayerWeapon *>( item );
	return ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->AsGun() : nullptr;
}
}

tf_weapon_attach::Mounted MountedOn( CBasePlayerItem *item )
{
	CBasePlayerGun *gun = GunOf( item );
	return gun ? gun->Attachments() : tf_weapon_attach::Mounted();
}

tf_weapon_attach::ItemId ScopeOf( CBasePlayerItem *item )
{
	CBasePlayerGun *gun = GunOf( item );
	return gun ? gun->ScopeItem() : tf_weapon_attach::ItemId::None;
}

void PrecacheModels( void )
{
	for( int i = 0; i < tf_weapon_attach::ItemCount(); i++ )
	{
		const tf_weapon_attach::Item &it = tf_weapon_attach::ItemAt( i );
		if( it.viewModel && it.viewModel[0] )
			PRECACHE_MODEL( it.viewModel );
		if( it.playerModel && it.playerModel[0] )
			PRECACHE_MODEL( it.playerModel );
		// P15db.5 (V9): the item zooms like the scope of ScopeLikeWeaponId (the AUG A3): its click sound comes from that row
		if( const tf_scope::ScopeDef *row = tf_scope::GetScope( tf_weapon_attach::ScopeLikeWeaponId( it.id )))
			PRECACHE_SOUND( row->zoomSound );
	}
}

bool Mount( CBasePlayer *pl, CBasePlayerItem *item, const tf_weapon_attach::Mounted &m, const char *why )
{
	if( tf_weapon_attach::IsEmpty( m ))
		return true;
	const int player = pl ? pl->entindex() : 0;
	CBasePlayerWeapon *w = dynamic_cast<CBasePlayerWeapon *>( item );
	const char *cls = item && item->pev ? STRING( item->pev->classname ) : "none";
	CBasePlayerGun *gun = GunOf( item );
	bool all = true;
	for( int k = 0; k < tf_weapon_attach::kSlotKinds; k++ )
	{
		const tf_weapon_attach::ItemId id = m.item[k];
		if( id == tf_weapon_attach::ItemId::None )
			continue;
		if( !gun )
		{
			ALERT( at_console, "TFATTACH refuse player=%d weapon=%s item=%s why=not-a-gun\n", player, cls, tf_weapon_attach::ItemName( id ));
			all = false;
			continue;
		}
		if( !tf_weapon_attach::SupportsById( w->m_pWeaponContext->m_iId, id ))
		{
			ALERT( at_console, "TFATTACH refuse player=%d weapon=%s item=%s why=not-supported\n", player, cls, tf_weapon_attach::ItemName( id ));
			all = false;
			continue;
		}
		tf_weapon_attach::Mounted now = gun->Attachments();
		now.item[k] = id;
		gun->SetAttachments( now );
		ALERT( at_console, "TFATTACH set player=%d weapon=%s item=%s why=%s\n", player, cls, tf_weapon_attach::ItemName( id ), why ? why : "?" );
	}
	return all;
}

void LogPickup( CBasePlayer *pl, CBasePlayerItem *item )
{
	CBasePlayerGun *gun = GunOf( item );
	if( !gun || tf_weapon_attach::IsEmpty( gun->Attachments()))
		return;
	for( int k = 0; k < tf_weapon_attach::kSlotKinds; k++ )
		if( gun->Attachments().item[k] != tf_weapon_attach::ItemId::None )
			ALERT( at_console, "TFATTACH set player=%d weapon=%s item=%s why=pickup\n", pl ? pl->entindex() : 0, STRING( item->pev->classname ), tf_weapon_attach::ItemName( gun->Attachments().item[k] ));
}
}
