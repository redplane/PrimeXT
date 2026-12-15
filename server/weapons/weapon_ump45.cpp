/*
weapon_ump45.cpp - Tactical Force P15bf.1: the UMP-45 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_ump45.h"
#include "weapon_layer.h"
#include "weapons/ump45.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_ump45, CUMP45 );

CUMP45::CUMP45()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CUMP45WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CUMP45::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( UMP45_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), UMP45_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CUMP45::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( UMP45_CODE, "v" ));
	PRECACHE_MODEL( UMP45_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( UMP45_AMMO ));	// the .45 ACP shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( UMP45_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( UMP45_CODE, "dryfire" ));
	// sounds the model itself plays (baked flat paths in the human's v_ump45.mdl events, kept under their names; installed by the UMP-45 block of the import script)
	PRECACHE_SOUND( "weapons/ump45_clipout.wav" );
	PRECACHE_SOUND( "weapons/ump45_clipin.wav" );
	PRECACHE_SOUND( "weapons/ump45_boltpull.wav" );
	PRECACHE_SOUND( "weapons/ump45_boltslap.wav" );
	// the event events/ump45.sc is precached by the weapon context constructor (as every TF weapon)
}
