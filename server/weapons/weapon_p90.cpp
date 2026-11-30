/*
weapon_p90.cpp - Tactical Force P13c: the HK P90 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_p90.h"
#include "weapon_layer.h"
#include "weapons/p90.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_p90, CP90 );

CP90::CP90()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CP90WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CP90::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( P90_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), P90_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CP90::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( P90_CODE, "v" ));
	PRECACHE_MODEL( P90_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( P90_AMMO ));	// the 5.7x28 shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( P90_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( P90_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, as the AUG)
	PRECACHE_SOUND( "weapons/p90_clipout.wav" );
	PRECACHE_SOUND( "weapons/p90_clipin.wav" );
	PRECACHE_SOUND( "weapons/p90_cliprelease.wav" );
	PRECACHE_SOUND( "weapons/p90_boltpull.wav" );
	// the event events/p90.sc is precached by the weapon context constructor (as every TF weapon)
}
