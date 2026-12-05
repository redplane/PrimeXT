/*
weapon_meter.cpp - Tactical Force P15ae: the server entity of weapon_meter (DEV-ONLY, TF_DEV_TESTS builds only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "weapon_meter.h"
#include "weapon_layer.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/tf_scope.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_meter, CMeter );

CMeter::CMeter()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CMeterWeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CMeter::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( METER_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), METER_P_MODEL );	// the p_ model is the world model
	FallInit();
}

void CMeter::Precache( void )
{
	PRECACHE_MODEL( METER_V_MODEL );
	PRECACHE_MODEL( METER_P_MODEL );
	if( const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_TF_METER ))
		PRECACHE_SOUND( scope->zoomSound );	// the scope click (the AR-10's)
}

#endif // TF_DEV_TESTS
