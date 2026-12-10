/*
weapon_deagle.cpp - Tactical Force P15ay.1: the Desert Eagle server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_deagle.h"
#include "weapon_layer.h"
#include "weapons/deagle.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_deagle, CDeagle );

CDeagle::CDeagle()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CDeagleWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CDeagle::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( DEAGLE_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), DEAGLE_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CDeagle::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent.
	PRECACHE_MODEL( TF_WEAPON_MODEL( DEAGLE_CODE, "v" ));
	PRECACHE_MODEL( DEAGLE_P_MODEL );
	PRECACHE_MODEL( TF_AMMO_SHELL( DEAGLE_AMMO ));	// the .50 AE shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( DEAGLE_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( DEAGLE_CODE, "dryfire" ));
	// sounds the model itself plays (the v_ model's events, baked flat paths; installed by scripts\import-dev-assets.bat)
	PRECACHE_SOUND( "weapons/deagle_draw.wav" );
	PRECACHE_SOUND( "weapons/deagle_slideforward.wav" );
	PRECACHE_SOUND( "weapons/deagle_clipout.wav" );
	PRECACHE_SOUND( "weapons/deagle_clipthrow.wav" );
	PRECACHE_SOUND( "weapons/deagle_clipin.wav" );
	// the event events/deagle.sc is precached by the weapon context constructor (as every TF weapon)
}
