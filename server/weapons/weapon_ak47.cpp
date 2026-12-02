/*
weapon_ak47.cpp - Tactical Force P14v: the AK-47 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_ak47.h"
#include "weapon_layer.h"
#include "weapons/ak47.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_ak47, CAK47 );

CAK47::CAK47()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CAK47WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CAK47::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( AK47_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), AK47_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CAK47::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( AK47_CODE, "v" ));
	PRECACHE_MODEL( AK47_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( AK47_AMMO ));	// the 7.62x39 shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( AK47_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( AK47_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, as the AUG and the AR-10)
	PRECACHE_SOUND( "weapons/ak47_clipout.wav" );
	PRECACHE_SOUND( "weapons/ak47_clipin.wav" );
	PRECACHE_SOUND( "weapons/ak47_boltpull.wav" );
	// the event events/ak47.sc is precached by the weapon context constructor (as every TF weapon)
}
