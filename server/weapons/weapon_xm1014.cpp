/*
weapon_xm1014.cpp - Tactical Force P14l: the XM1014 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_xm1014.h"
#include "weapon_layer.h"
#include "weapons/xm1014.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_xm1014, CXM1014 );

CXM1014::CXM1014()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CXM1014WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CXM1014::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( XM1014_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), XM1014_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CXM1014::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P14l criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( XM1014_CODE, "v" ));
	PRECACHE_MODEL( XM1014_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "12gauge" ));	// the shotgun shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( XM1014_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( XM1014_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, OQ-M2)
	PRECACHE_SOUND( "weapons/xm_cock.wav" );
	PRECACHE_SOUND( "weapons/xm1014_insertshell.wav" );
	PRECACHE_SOUND( "weapons/de_deploy.wav" );
	// the event events/xm1014.sc is precached by the weapon context constructor (as every TF weapon)
}
