/*
weapon_sg552.cpp - Tactical Force P15q: the SG 552 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_sg552.h"
#include "weapon_layer.h"
#include "weapons/sg552.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_sg552, CSG552 );

CSG552::CSG552()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CSG552WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CSG552::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( SG552_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), SG552_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CSG552::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( SG552_CODE, "v" ));
	PRECACHE_MODEL( SG552_P_MODEL );
	PRECACHE_MODEL( TF_AMMO_SHELL( SG552_AMMO ));	// the 5.56 shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( SG552_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( SG552_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the v_ model's events as "Weapons/sg552_*.wav", kept under their Counter-Strike names)
	PRECACHE_SOUND( "weapons/sg552_clipout.wav" );
	PRECACHE_SOUND( "weapons/sg552_clipin.wav" );
	PRECACHE_SOUND( "weapons/sg552_boltpull.wav" );
	// the event events/sg552.sc is precached by the weapon context constructor (as every TF weapon)
}
