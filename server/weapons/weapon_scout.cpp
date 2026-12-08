/*
weapon_scout.cpp - Tactical Force P15ap: the Scout server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_scout.h"
#include "weapon_layer.h"
#include "weapons/scout.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_scout, CScout );

CScout::CScout()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CScoutWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CScout::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( SCOUT_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), SCOUT_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CScout::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P15ap criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( SCOUT_CODE, "v" ));
	PRECACHE_MODEL( SCOUT_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( SCOUT_AMMO ));	// the big rifle shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( SCOUT_CODE ));
	if( const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_SCOUT ))
		PRECACHE_SOUND( scope->zoomSound );	// P12q: the scopezoom click comes from the row
	PRECACHE_SOUND( TF_WEAPON_SOUND( SCOUT_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the human's model events, kept under their baked names)
	PRECACHE_SOUND( "weapons/scout_boltopen.wav" );
	PRECACHE_SOUND( "weapons/scout_boltpull.wav" );
	PRECACHE_SOUND( "weapons/scout_boltpush.wav" );
	PRECACHE_SOUND( "weapons/scout_boltclose.wav" );
	PRECACHE_SOUND( "weapons/scout_clipout.wav" );
	PRECACHE_SOUND( "weapons/scout_clipin.wav" );
	PRECACHE_SOUND( "weapons/holster-1.wav" );	// the draw sounds baked into the model (installed by the MAC-10 import block)
	PRECACHE_SOUND( "weapons/dryfire_pistol.wav" );
	// the events events/scout.sc and events/scopezoom.sc are precached by the weapon context constructor (as every TF weapon)

}
