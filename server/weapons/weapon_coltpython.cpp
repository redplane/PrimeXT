/*
weapon_coltpython.cpp - Tactical Force P11i: the Colt Python server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_coltpython.h"
#include "weapon_layer.h"
#include "weapons/colt_python.h"
#include "weapons/tf_ammo.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_coltpython, CColtPython );

CColtPython::CColtPython()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CColtPythonWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CColtPython::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( COLTPYTHON_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), COLTPYTHON_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CColtPython::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P11i criterion 8).
	PRECACHE_MODEL( TF_WEAPON_MODEL( COLTPYTHON_CODE, "v" ));
	PRECACHE_MODEL( COLTPYTHON_P_MODEL);
	// no models/shell.mdl: a revolver ejects no shells (P11h)

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( COLTPYTHON_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( COLTPYTHON_CODE, "fire2" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( COLTPYTHON_CODE, "dryfire" ));
	// sounds the model itself plays (baked into the addon model's events, kept under their original names)
	PRECACHE_SOUND( "weapons/bull_reload.wav" );
	PRECACHE_SOUND( "weapons/bull_draw.wav" );
}
