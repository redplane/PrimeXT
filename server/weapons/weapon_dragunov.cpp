/*
weapon_dragunov.cpp - Tactical Force P13d: the Dragunov server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_dragunov.h"
#include "weapon_layer.h"
#include "weapons/dragunov.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_dragunov, CDragunov );

CDragunov::CDragunov()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CDragunovWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CDragunov::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( DRAGUNOV_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), DRAGUNOV_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CDragunov::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent (P12d criterion 14).
	PRECACHE_MODEL( TF_WEAPON_MODEL( DRAGUNOV_CODE, "v" ));
	PRECACHE_MODEL( DRAGUNOV_P_MODEL);
	PRECACHE_MODEL( TF_AMMO_SHELL( DRAGUNOV_AMMO ));	// the rifle shell the client event ejects

	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( DRAGUNOV_CODE ));
	// P15df.3: no built-in scope: the zoom click is the optic's (precached with the optics by tf_attach_server::PrecacheModels)
	PRECACHE_SOUND( TF_WEAPON_SOUND( DRAGUNOV_CODE, "dryfire" ));
	// P15df.3: the sounds the new v_ model plays from its sequence events (installed by import-dev-assets.bat)
	PRECACHE_SOUND( TF_WEAPON_SOUND( DRAGUNOV_CODE, "cloth" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( DRAGUNOV_CODE, "clipout" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( DRAGUNOV_CODE, "cliptap" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( DRAGUNOV_CODE, "clipin" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( DRAGUNOV_CODE, "boltpull" ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( DRAGUNOV_CODE, "boltrelease" ));
	// the event events/dragunov.sc is precached by the weapon context constructor (as every TF weapon)
}
