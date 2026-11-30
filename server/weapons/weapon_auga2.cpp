/*
weapon_auga2.cpp - Tactical Force P12r: the AUG A2 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_auga2.h"
#include "weapon_layer.h"
#include "weapons/aug_a2.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_auga2, CAugA2 );

CAugA2::CAugA2()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CAugA2WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CAugA2::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( AUGA2_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), AUGA2_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CAugA2::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( AUGA2_CODE, "v" ));
	PRECACHE_MODEL( AUGA2_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "556nato" ));	// the rifle shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( AUGA2_CODE ));
	if( const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_AUGA2 ))
		PRECACHE_SOUND( scope->zoomSound );	// P12q: the scopezoom click comes from the row
	PRECACHE_SOUND( TF_WEAPON_SOUND( AUGA2_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, as the AWP)
	PRECACHE_SOUND( "weapons/aug_clipout.wav" );
	PRECACHE_SOUND( "weapons/aug_clipin.wav" );
	PRECACHE_SOUND( "weapons/aug_boltslap.wav" );
	PRECACHE_SOUND( "weapons/aug_boltpull.wav" );
	PRECACHE_SOUND( "weapons/mac10_boltpull.wav" );	// the model's own MAC-10 name, baked by the model author
	// the event events/auga2.sc is precached by the weapon context constructor (as every TF weapon)
}
