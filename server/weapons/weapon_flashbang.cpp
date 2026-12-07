/*
weapon_flashbang.cpp - Tactical Force P15ag: the flashbang grenade server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_flashbang.h"
#include "weapon_layer.h"
#include "weapons/flashbang.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_flashbang, CFlashbang );

CFlashbang::CFlashbang()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	m_pWeaponContext = std::make_unique<CFlashbangWeaponContext>( std::move( layerImpl ));
}

void CFlashbang::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( FLASHBANG_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), FLASHBANG_P_MODEL );	// the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();
}

void CFlashbang::Precache( void )
{
	// dev assets (scripts\import-dev-assets.bat): without them the engine only logs a missing file
	PRECACHE_MODEL( FLASHBANG_V_MODEL );
	PRECACHE_MODEL( FLASHBANG_P_MODEL );
	PRECACHE_SOUND( FLASHBANG_BOUNCE_SOUND );
	PRECACHE_SOUND( FLASHBANG_EXPLODE_SOUND );
	PRECACHE_SOUND( FLASHBANG_RING_SOUND );		// played by the client (the tinnitus), so it must be on the precache list
	PRECACHE_SOUND( "weapons/pinpull.wav" );	// the sounds the v_ model's events ask for
	PRECACHE_SOUND( "weapons/g_pinpull1.wav" );
}
