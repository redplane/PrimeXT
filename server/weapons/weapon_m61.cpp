/*
weapon_m61.cpp - Tactical Force P15ac: the M61 grenade server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_m61.h"
#include "weapon_layer.h"
#include "weapons/m61.h"
#include "server_weapon_layer_impl.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_grenade.h"
#endif

LINK_ENTITY_TO_CLASS( weapon_m61, CM61 );

CM61::CM61()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	m_pWeaponContext = std::make_unique<CM61WeaponContext>( std::move( layerImpl ));
}

void CM61::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( M61_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), M61_P_MODEL );	// the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();
}

void CM61::Precache( void )
{
	// dev assets (scripts\import-dev-assets.bat): without them the engine only logs a missing file
	PRECACHE_MODEL( M61_V_MODEL );
	PRECACHE_MODEL( M61_P_MODEL );
	PRECACHE_SOUND( M61_BOUNCE_SOUND );
	PRECACHE_SOUND( M61_EXPLODE_SOUND );
	PRECACHE_SOUND( M61_EXPLODE_SOUND2 );
	PRECACHE_SOUND( "weapons/pinpull.wav" );		// the sounds the v_ model's events ask for
	PRECACHE_SOUND( "weapons/g_pinpull1.wav" );
}

#ifdef TF_DEV_TESTS
// the three dev grenades: M61 models and sounds, one grenade slot each
template<int ID, class Ctx>
class CDevGrenade : public CM61
{
public:
	CDevGrenade()
	{
		auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
		m_pWeaponContext = std::make_unique<Ctx>( std::move( layerImpl ));
	}
	void Spawn() override
	{
		pev->classname = MAKE_STRING( Ctx::ClassnameFor());
		Precache();
		SET_MODEL( edict(), M61_P_MODEL );
		FallInit();
	}
};
using CDevGrenade1 = CDevGrenade<WEAPON_TF_DEVGRENADE1, CDevGrenade1WeaponContext>;
using CDevGrenade2 = CDevGrenade<WEAPON_TF_DEVGRENADE2, CDevGrenade2WeaponContext>;
using CDevGrenade3 = CDevGrenade<WEAPON_TF_DEVGRENADE3, CDevGrenade3WeaponContext>;
LINK_ENTITY_TO_CLASS( weapon_devgrenade1, CDevGrenade1 );
LINK_ENTITY_TO_CLASS( weapon_devgrenade2, CDevGrenade2 );
LINK_ENTITY_TO_CLASS( weapon_devgrenade3, CDevGrenade3 );
#endif
