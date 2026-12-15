/*
weapon_fiveseven.cpp - Tactical Force P15bl.1: the Five-seveN server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_fiveseven.h"
#include "weapon_layer.h"
#include "weapons/fiveseven.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_fiveseven, CFiveSeven );

CFiveSeven::CFiveSeven()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CFiveSevenWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CFiveSeven::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( FIVESEVEN_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), FIVESEVEN_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CFiveSeven::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent.
	PRECACHE_MODEL( TF_WEAPON_MODEL( FIVESEVEN_CODE, "v" ));
	PRECACHE_MODEL( FIVESEVEN_P_MODEL );
	PRECACHE_MODEL( TF_AMMO_SHELL( FIVESEVEN_AMMO ));	// the 5.7x28 mm shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( FIVESEVEN_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( FIVESEVEN_CODE, "dryfire" ));
	// sounds the model itself plays (the v_ model's events, baked flat paths; installed by scripts\import-dev-assets.bat)
	PRECACHE_SOUND( "weapons/fiveseven/fiveseven_sliderelease.wav" );
	PRECACHE_SOUND( "weapons/fiveseven/fiveseven_magout.wav" );
	PRECACHE_SOUND( "weapons/fiveseven/fiveseven_magin.wav" );
	PRECACHE_SOUND( "weapons/fiveseven/fiveseven_maghit.wav" );
	// the event events/fiveseven.sc is precached by the weapon context constructor (as every TF weapon)
}
