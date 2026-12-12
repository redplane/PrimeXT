/*
weapon_ballisticshield.cpp - Tactical Force P15az.5: the ballistic shield server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_ballisticshield.h"
#include "weapon_layer.h"
#include "weapons/ballistic_shield.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_ballisticshield, CBallisticShield );

CBallisticShield::CBallisticShield()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	m_pWeaponContext = std::make_unique<CBallisticShieldWeaponContext>( std::move( layerImpl ));
}

void CBallisticShield::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( BALLISTICSHIELD_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), BALLISTICSHIELD_P_MODEL );	// the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// get ready to fall down
}

void CBallisticShield::Precache( void )
{
	// dev assets (scripts\import-dev-assets.bat): without them the engine only logs a missing file; the shield has no sound of its own
	PRECACHE_MODEL( BALLISTICSHIELD_V_MODEL );
	PRECACHE_MODEL( BALLISTICSHIELD_P_MODEL );
	PRECACHE_SOUND( BALLISTICSHIELD_HIT_SOUND );	// P15az.6: the ricochet of a stopped hit
}
