/*
weapon_m4a1.cpp - Tactical Force P15ao: the M4A1 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_m4a1.h"
#include "weapon_layer.h"
#include "weapons/m4a1.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_m4a1, CM4A1 );

CM4A1::CM4A1()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CM4A1WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CM4A1::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( M4A1_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), M4A1_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CM4A1::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( M4A1_CODE, "v" ));
	PRECACHE_MODEL( M4A1_P_MODEL );
	PRECACHE_MODEL( TF_AMMO_SHELL( M4A1_AMMO ));	// the 5.56 shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( M4A1_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( M4A1_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the v_ model's events as "weapons/m4a1/m4a1_*.wav", kept under the model's names; Magtap and Boltforward are substitutes, import script)
	PRECACHE_SOUND( "weapons/m4a1/m4a1_Deploy.wav" );
	PRECACHE_SOUND( "weapons/m4a1/m4a1_Boltpull.wav" );
	PRECACHE_SOUND( "weapons/m4a1/m4a1_Clipout.wav" );
	PRECACHE_SOUND( "weapons/m4a1/m4a1_Magtap.wav" );
	PRECACHE_SOUND( "weapons/m4a1/m4a1_Clipin.wav" );
	PRECACHE_SOUND( "weapons/m4a1/m4a1_Boltforward.wav" );
	// the event events/m4a1.sc is precached by the weapon context constructor (as every TF weapon)
}
