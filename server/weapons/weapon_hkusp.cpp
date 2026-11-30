/*
weapon_hkusp.cpp - Tactical Force P11c: the HK USP server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_hkusp.h"
#include "weapon_layer.h"
#include "weapons/hk_usp.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_hkusp, CHKUSP );

CHKUSP::CHKUSP()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CHKUSPWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CHKUSP::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( HKUSP_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), HKUSP_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CHKUSP::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P11c criterion 11, checked in E11).
	PRECACHE_MODEL( TF_WEAPON_MODEL( HKUSP_CODE, "v" ));
	PRECACHE_MODEL( HKUSP_P_MODEL);
	PRECACHE_MODEL( "models/shell.mdl" );	// brass shell (Half-Life base)

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( HKUSP_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( HKUSP_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events)
	PRECACHE_SOUND( "weapons/CustomOffensive/usp_compact/clipout.wav" );
	PRECACHE_SOUND( "weapons/CustomOffensive/usp_compact/clipin.wav" );
	PRECACHE_SOUND( "weapons/CustomOffensive/usp_compact/slideback.wav" );
	PRECACHE_SOUND( "weapons/CustomOffensive/usp_compact/sliderelease.wav" );
	PRECACHE_SOUND( "weapons/CustomOffensive/usp_compact/draw.wav" );
}
