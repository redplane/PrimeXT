/*
weapon_serbu.cpp - Tactical Force P15ca.9: the Serbu Super-Shorty server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_serbu.h"
#include "weapon_layer.h"
#include "weapons/serbu.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_serbu, CSerbu );

CSerbu::CSerbu()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CSerbuWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CSerbu::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( SERBU_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), SERBU_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CSerbu::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( SERBU_V_MODEL );
	PRECACHE_MODEL( SERBU_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "12gauge" ));	// the shotgun shell the client event ejects at the pump

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( SERBU_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( SERBU_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the human's model events, P15ca.9)
	PRECACHE_SOUND( "weapons/serbu-shorty/serbu_pump.wav" );
	PRECACHE_SOUND( "weapons/serbu-shorty/serbu_insertshell.wav" );
	// the event events/serbu.sc is precached by the weapon context constructor (as every TF weapon)
}
