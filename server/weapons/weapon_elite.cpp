/*
weapon_elite.cpp - Tactical Force P15ca.8: the Beretta M9 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_elite.h"
#include "weapon_layer.h"
#include "weapons/beretta_m9.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_elite, CBerettaM9 );

CBerettaM9::CBerettaM9()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CBerettaM9WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CBerettaM9::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( BERETTAM9_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), BERETTAM9_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CBerettaM9::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent.
	PRECACHE_MODEL( TF_WEAPON_MODEL( BERETTAM9_CODE, "v" ));
	PRECACHE_MODEL( BERETTAM9_P_MODEL );
	PRECACHE_MODEL( TF_AMMO_SHELL( BERETTAM9_AMMO ));	// the 9 mm shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( BERETTAM9_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( BERETTAM9_CODE, "dryfire" ));
	// sounds the model itself plays (the v_ model's events, baked flat paths; installed by scripts\import-dev-assets.bat)
	PRECACHE_SOUND( "weapons/beretta-m9/beretta-m9_slideback.wav" );
	PRECACHE_SOUND( "weapons/beretta-m9/beretta-m9_slideforward.wav" );
	PRECACHE_SOUND( "weapons/beretta-m9/beretta-m9_magout.wav" );
	PRECACHE_SOUND( "weapons/beretta-m9/beretta-m9_magin.wav" );
	PRECACHE_SOUND( "weapons/beretta-m9/beretta-m9_sliderelease.wav" );
	// the event events/berettam9.sc is precached by the weapon context constructor (as every TF weapon)
}
