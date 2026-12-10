/*
weapon_galil.cpp - Tactical Force P15ay.2: the Galil server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_galil.h"
#include "weapon_layer.h"
#include "weapons/galil.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_galil, CGalil );

CGalil::CGalil()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CGalilWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CGalil::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( GALIL_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), GALIL_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CGalil::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( GALIL_CODE, "v" ));
	PRECACHE_MODEL( GALIL_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( GALIL_AMMO ));	// the 5.56 shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( GALIL_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( GALIL_CODE, "dryfire" ));
	// sounds the model itself plays (baked flat paths in the human's v_galil.mdl events, kept under their names; installed by the Galil block of the import script)
	PRECACHE_SOUND( "weapons/galil_boltpull.wav" );
	PRECACHE_SOUND( "weapons/galil_clipout.wav" );
	PRECACHE_SOUND( "weapons/galil_clipin.wav" );
	// the event events/galil.sc is precached by the weapon context constructor (as every TF weapon)
}
