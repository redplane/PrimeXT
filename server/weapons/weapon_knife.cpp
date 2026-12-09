/*
weapon_knife.cpp - Tactical Force P15as: the knife server entity (and, in the test build, the droppable dev melee weapon)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_knife.h"
#include "weapon_layer.h"
#include "weapons/knife.h"
#include "server_weapon_layer_impl.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_melee.h"
#endif

LINK_ENTITY_TO_CLASS( weapon_knife, CKnife );

CKnife::CKnife()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	m_pWeaponContext = std::make_unique<CPlayerMeleeKnife>( std::move( layerImpl ));
}

void CKnife::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( KNIFE_CLASSNAME ));
	Precache();
	SET_MODEL( edict(), KNIFE_P_MODEL );	// the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();
}

void CKnife::Precache( void )
{
	// dev assets (scripts\import-dev-assets.bat): without them the engine only logs a missing file
	PRECACHE_MODEL( KNIFE_V_MODEL );
	PRECACHE_MODEL( KNIFE_P_MODEL );
	PRECACHE_SOUND( KNIFE_SLASH_SOUND1 );
	PRECACHE_SOUND( KNIFE_SLASH_SOUND2 );
	PRECACHE_SOUND( KNIFE_HIT_SOUND1 );
	PRECACHE_SOUND( KNIFE_HIT_SOUND2 );
	PRECACHE_SOUND( KNIFE_HIT_SOUND3 );
	PRECACHE_SOUND( KNIFE_HIT_SOUND4 );
	PRECACHE_SOUND( KNIFE_WALL_SOUND );
	PRECACHE_SOUND( KNIFE_STAB_SOUND );
	PRECACHE_SOUND( KNIFE_DEPLOY_SOUND );
}

#ifdef TF_DEV_TESTS
// the droppable dev melee weapon: the knife's models and sounds, the droppable property set
class CDevMelee : public CKnife
{
public:
	CDevMelee()
	{
		auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
		m_pWeaponContext = std::make_unique<CDevMeleeWeaponContext>( std::move( layerImpl ));
	}
	void Spawn() override
	{
		pev->classname = MAKE_STRING( CLASSNAME_STR( TF_DEVMELEE_CLASSNAME ));
		Precache();
		SET_MODEL( edict(), KNIFE_P_MODEL );
		FallInit();
	}
};
LINK_ENTITY_TO_CLASS( weapon_devmelee, CDevMelee );
#endif
