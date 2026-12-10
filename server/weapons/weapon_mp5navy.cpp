/*
weapon_mp5.cpp - Tactical Force P15au.2: the MP5 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_mp5navy.h"
#include "weapon_layer.h"
#include "weapons/mp5.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_mp5navy, CMP5Navy );

CMP5Navy::CMP5Navy()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CMP5WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CMP5Navy::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( MP5_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), MP5_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CMP5Navy::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( MP5_CODE, "v" ));
	PRECACHE_MODEL( MP5_P_MODEL );
	PRECACHE_MODEL( TF_AMMO_SHELL( MP5_AMMO ));	// the 9 mm shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( MP5_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( MP5_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the v_ model's events as "weapons/mp5/mp5_<role>.wav"; a missing file only prints a console warning)
	PRECACHE_SOUND( "weapons/mp5/mp5_draw.wav" );
	PRECACHE_SOUND( "weapons/mp5/mp5_retract.wav" );
	PRECACHE_SOUND( "weapons/mp5/mp5_boltpull.wav" );
	PRECACHE_SOUND( "weapons/mp5/mp5_boltrelease.wav" );
	PRECACHE_SOUND( "weapons/mp5/mp5_clipout.wav" );
	PRECACHE_SOUND( "weapons/mp5/mp5_clipin.wav" );
	// the event events/mp5.sc is precached by the weapon context constructor (as every TF weapon)
}
