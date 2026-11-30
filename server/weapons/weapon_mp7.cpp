/*
weapon_mp7.cpp - Tactical Force P13b: the HK MP7 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_mp7.h"
#include "weapon_layer.h"
#include "weapons/mp7.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_mp7, CMP7 );

CMP7::CMP7()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CMP7WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CMP7::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( MP7_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), MP7_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CMP7::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( MP7_CODE, "v" ));
	PRECACHE_MODEL( MP7_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( MP7_AMMO ));	// the pistol-calibre shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( MP7_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( MP7_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, as the AWP and the AR-10)
	PRECACHE_SOUND( "weapons/mp5_clipout.wav" );
	PRECACHE_SOUND( "weapons/mp5_clipin.wav" );
	PRECACHE_SOUND( "weapons/mp5_slideback.wav" );
	// the event events/mp7.sc is precached by the weapon context constructor (as every TF weapon)
}
