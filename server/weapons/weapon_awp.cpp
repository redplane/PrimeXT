/*
weapon_awp.cpp - Tactical Force P11i: the Colt Python server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_awp.h"
#include "weapon_layer.h"
#include "weapons/awp.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_awp, CAWP );

CAWP::CAWP()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CAWPWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CAWP::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( AWP_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), AWP_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CAWP::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P11o criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( AWP_CODE, "v" ));
	PRECACHE_MODEL( AWP_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "338mag" ));	// the big rifle shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( AWP_CODE ));
	if( const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_AWP ))
		PRECACHE_SOUND( scope->zoomSound );	// P12q: the scopezoom click comes from the row
	PRECACHE_SOUND( TF_WEAPON_SOUND( AWP_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names, OQ-W12)
	PRECACHE_SOUND( "weapons/awp/boltback.wav" );
	PRECACHE_SOUND( "weapons/awp/boltforward.wav" );
	PRECACHE_SOUND( "weapons/awp/draw.wav" );
	PRECACHE_SOUND( "weapons/awp/magin.wav" );
	PRECACHE_SOUND( "weapons/awp/magout.wav" );
	// the events events/awp.sc and events/scopezoom.sc are precached by the weapon context constructor (as every TF weapon)

}
