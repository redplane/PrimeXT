/*
weapon_mac10.cpp - Tactical Force P14w: the MAC-10 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_mac10.h"
#include "weapon_layer.h"
#include "weapons/mac10.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_mac10, CMac10 );

CMac10::CMac10()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CMac10WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CMac10::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( MAC10_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), MAC10_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CMac10::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( MAC10_CODE, "v" ));
	PRECACHE_MODEL( MAC10_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( MAC10_AMMO ));	// the .45 ACP shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( MAC10_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( MAC10_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, as the AUG and the AR-10)
	PRECACHE_SOUND( "weapons/mac10_clipout.wav" );
	PRECACHE_SOUND( "weapons/mac10_clipin.wav" );
	PRECACHE_SOUND( "weapons/mac10_boltpull.wav" );	// the same file name as the AUG A2 plays: installed by the AUG A2 block of the import script (P14w Q-W1 A)
	PRECACHE_SOUND( "weapons/holster-1.wav" );
	PRECACHE_SOUND( "weapons/dryfire_pistol.wav" );
	// the event events/mac10.sc is precached by the weapon context constructor (as every TF weapon)
}
