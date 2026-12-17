/*
weapon_aug.cpp - Tactical Force P12r: the AUG A3 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_aug.h"
#include "weapon_layer.h"
#include "weapons/aug_a3.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_aug, CAug );

CAug::CAug()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CAugA3WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CAug::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( AUGA3_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), AUGA3_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CAug::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( AUGA3_CODE, "v" ));
	PRECACHE_MODEL( AUGA3_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "556nato" ));	// the rifle shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( AUGA3_CODE ));
	if( const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_AUGA3 ))
		PRECACHE_SOUND( scope->zoomSound );	// P12q: the scopezoom click comes from the row
	PRECACHE_SOUND( TF_WEAPON_SOUND( AUGA3_CODE, "dryfire" ));
	// P15ca.1: sounds the AUG A3 v_ model plays from its baked paths (draw, draw_initial, reload, reload_empty), installed under the download's names
	PRECACHE_SOUND( "weapons/aug-a3/aug_draw.wav" );
	PRECACHE_SOUND( "weapons/aug-a3/aug_boltpull.wav" );
	PRECACHE_SOUND( "weapons/aug-a3/aug_boltslap.wav" );
	PRECACHE_SOUND( "weapons/aug-a3/aug_clipout.wav" );
	PRECACHE_SOUND( "weapons/aug-a3/aug_clipin.wav" );
	PRECACHE_SOUND( "weapons/aug-a3/aug_cliptap.wav" );
	// the event events/aug.sc is precached by the weapon context constructor (as every TF weapon)
}
