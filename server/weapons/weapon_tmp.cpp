/*
weapon_tmp.cpp - Tactical Force P14w: the MAC-10 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_tmp.h"
#include "weapon_layer.h"
#include "weapons/tmp.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_tmp, CTMP );

CTMP::CTMP()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CTMPWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CTMP::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( TMP_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), TMP_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CTMP::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( TMP_CODE, "v" ));
	PRECACHE_MODEL( TMP_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( TMP_AMMO ));	// the 9 mm shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( TMP_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( TMP_CODE, "dryfire" ));
	// sounds the model itself plays (baked flat paths in the human's v_tmp.mdl events, kept under their names; installed by the TMP block of the import script)
	PRECACHE_SOUND( "weapons/tmp_clipout.wav" );
	PRECACHE_SOUND( "weapons/tmp_clipin.wav" );
	PRECACHE_SOUND( "weapons/tmp_slideback.wav" );
	// the event events/tmp.sc is precached by the weapon context constructor (as every TF weapon)
}
