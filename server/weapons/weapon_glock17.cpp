/*
weapon_glock17.cpp - Tactical Force P14m: the Glock 17 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_glock17.h"
#include "weapon_layer.h"
#include "weapons/glock17.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_glock17, CGlock17 );

CGlock17::CGlock17()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CGlock17WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CGlock17::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( GLOCK17_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), GLOCK17_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CGlock17::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent.
	PRECACHE_MODEL( TF_WEAPON_MODEL( GLOCK17_CODE, "v" ));
	PRECACHE_MODEL( GLOCK17_P_MODEL );
	PRECACHE_MODEL( TF_AMMO_SHELL( GLOCK17_AMMO ));	// the 9mm shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( GLOCK17_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( GLOCK17_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the pack's v_ model events; the folder keeps its capital G)
	PRECACHE_SOUND( "weapons/Glock17/Magout.wav" );
	PRECACHE_SOUND( "weapons/Glock17/Magin.wav" );
	PRECACHE_SOUND( "weapons/Glock17/Slidepull.wav" );
	PRECACHE_SOUND( "weapons/Glock17/Sliderelease.wav" );
	// the event events/glock17.sc is precached by the weapon context constructor (as every TF weapon)
}
