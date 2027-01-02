/*
weapon_ar10.cpp - Tactical Force P12s: the AR-10 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_ar10.h"
#include "weapon_layer.h"
#include "weapons/ar10.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_ar10, CAR10 );

CAR10::CAR10()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CAR10WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CAR10::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( AR10_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), AR10_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CAR10::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( AR10_CODE, "v" ));
	PRECACHE_MODEL( AR10_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( "556nato" ));	// the rifle shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( AR10_CODE ));
	// P15df.2: no built-in scope: the zoom click is the 16x's (zoom_ar-10.wav), precached with the optics by tf_attach_server::PrecacheModels
	PRECACHE_SOUND( TF_WEAPON_SOUND( AR10_CODE, "dryfire" ));
	// P15df.2: the sounds the new v_ model plays from its sequence events (installed by import-dev-assets.bat)
	PRECACHE_SOUND( TF_WEAPON_SOUND( AR10_CODE, "cloth" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( AR10_CODE, "clipout" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( AR10_CODE, "cliptap" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( AR10_CODE, "clipin" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( AR10_CODE, "boltpull" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( AR10_CODE, "boltrelease" ));
	// the event events/ar10.sc is precached by the weapon context constructor (as every TF weapon)
}
