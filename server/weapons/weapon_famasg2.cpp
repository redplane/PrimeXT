/*
weapon_famasg2.cpp - Tactical Force P12o-B: the FAMAS G2 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_famasg2.h"
#include "weapon_layer.h"
#include "weapons/famas_g2.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_famasg2, CFamasG2 );

CFamasG2::CFamasG2()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CFamasG2WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CFamasG2::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( FAMASG2_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), FAMASG2_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CFamasG2::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( FAMASG2_CODE, "v" ));
	PRECACHE_MODEL( FAMASG2_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "556nato" ));	// the rifle shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( FAMASG2_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( FAMASG2_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, as the M3)
	PRECACHE_SOUND( "weapons/famas_magout.wav" );
	PRECACHE_SOUND( "weapons/famas_magin.wav" );
	PRECACHE_SOUND( "weapons/famas_boltpull.wav" );
	// the event events/famasg2.sc is precached by the weapon context constructor (as every TF weapon)
}
