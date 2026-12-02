/*
weapon_c4.cpp - Tactical Force P15d: the C4 server entity

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapon_c4.h"
#include "weapon_layer.h"
#include "weapons/c4.h"
#include "server_weapon_layer_impl.h"

LINK_ENTITY_TO_CLASS( weapon_c4, CC4 );

CC4::CC4()
{
	auto layerImpl = std::make_unique<CServerWeaponLayerImpl>( this );
	auto contextImpl = std::make_unique<CC4WeaponContext>( std::move( layerImpl ));
	m_pWeaponContext = std::move( contextImpl );
}

void CC4::Spawn()
{
	pev->classname = MAKE_STRING( CLASSNAME_STR( C4_CLASSNAME ));
	Precache();

	// P15d Q-D3 (human 2026-12-03): a map's weapon_c4 with a targetname is a pre-planted bomb (the FGD's detonatedelay / defusetarget keys). Not supported: removed.
	if( !FStringNull( pev->targetname ))
	{
		ALERT( at_console, "TFC4 map weapon_c4 named=%s ignored (pre-planted bombs are not supported)\n", STRING( pev->targetname ));
		UTIL_Remove( this );
		return;
	}

	SET_MODEL( edict(), C4_P_MODEL );	// P13p: the p_ model is the world model (the client lays it on the floor with the weapon ground row)
	FallInit();	// an unnamed C4 is a pickup lying on the floor (the pick-up rules of the slot, and of the mode, apply)
}

void CC4::Precache( void )
{
	// The models and sounds are dev assets (scripts\import-dev-assets.bat). Without them the engine only logs a
	// missing file: the game still runs, the weapon is just invisible and silent.
	PRECACHE_MODEL( C4_V_MODEL );
	PRECACHE_MODEL( C4_P_MODEL );
	PRECACHE_SOUND( C4_CLICK_SOUND );	// the keypad clicks baked into the v_ model's arm sequence
	// no event: the C4 fires no shot. P15e: the bomb's own sounds and glow sprite are precached by the planted bomb (CPlantedC4::Precache), also at W_Precache time through the class below
	UTIL_PrecacheOther( "tf_planted_c4" );
}
