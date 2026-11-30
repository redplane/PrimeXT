/*
weapon_tf_devprimary.cpp - Tactical Force P11d: DEV-ONLY dummy primary weapon entity (TF_DEV_TESTS builds only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "weapon_tf_devprimary.h"
#include "weapon_layer.h"
#include "weapons/tf_dev_primary.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_tf_devprimary, CTFDevPrimary );

CTFDevPrimary::CTFDevPrimary()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CTFDevPrimaryWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CTFDevPrimary::Spawn()
{
	pev->classname = MAKE_STRING( "weapon_tf_devprimary" );
	Precache();
	SET_MODEL( edict(), HKUSP_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();
}

void CTFDevPrimary::Precache( void )
{
	PRECACHE_MODEL( TF_WEAPON_MODEL( HKUSP_CODE, "v" ));
	PRECACHE_MODEL( HKUSP_P_MODEL);
	PRECACHE_MODEL( "models/shell.mdl" );
	PRECACHE_SOUND( TF_WEAPON_FIRE_SOUND( HKUSP_CODE ));
	PRECACHE_SOUND( TF_WEAPON_SOUND( HKUSP_CODE, "dryfire" ));
}

#endif // TF_DEV_TESTS
