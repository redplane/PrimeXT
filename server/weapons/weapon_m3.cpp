/*
weapon_m3.cpp - Tactical Force P12d: the M3 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_m3.h"
#include "weapon_layer.h"
#include "weapons/m3.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_m3, CM3 );

CM3::CM3()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CM3WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CM3::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( M3_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), M3_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CM3::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( M3_CODE, "v" ));
	PRECACHE_MODEL( M3_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "12gauge" ));	// the shotgun shell the client event ejects at the pump

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( M3_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( M3_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, OQ-M2)
	PRECACHE_SOUND( "weapons/m3_pump.wav" );
	PRECACHE_SOUND( "weapons/m3_insertshell.wav" );
	// the event events/m3.sc is precached by the weapon context constructor (as every TF weapon)
}
