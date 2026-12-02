/*
tf_bomb_target.cpp - Tactical Force P15e: the bomb sites of a map (see tf_bomb_target.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bomb_target.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_map_filter.h"
#include "tf_bomb.h"
#include "tf_bomb_rules.h"

LINK_ENTITY_TO_CLASS( func_bomb_target, CBombTarget );
LINK_ENTITY_TO_CLASS( info_bomb_target, CBombTargetPoint );
LINK_ENTITY_TO_CLASS( info_map_parameters, CMapInfo );

// a site of an old single-player save, outside bomb defuse: the entity removes itself (P15b 3.5 refuses them at map start; a restore has no spawn)
static bool RemoveOutsideBombDefuse( CBaseEntity *e )
{
	if( g_pGameRules && tf_map_filter::ShouldRemove( STRING( e->pev->classname ), g_pGameRules->Mode()->KeepsBombSites(), false ))
	{
		ALERT( at_aiconsole, "TF map filter: removed bomb site %s on activate\n", STRING( e->pev->classname ));
		UTIL_Remove( e );
		return true;
	}
	return false;
}

BEGIN_DATADESC( CBombTarget )
	DEFINE_FUNCTION( BombTouch ),
END_DATADESC()

void CBombTarget::Spawn( void )
{
	InitTrigger();	// a solid trigger brush, not drawn
	SetTouch( &CBombTarget::BombTouch );
}

void CBombTarget::Activate( void )
{
	BaseClass::Activate();
	RemoveOutsideBombDefuse( this );
}

// [RGD] triggers.cpp:1949-1975: the touch signals the zone to the player; the bomb check itself is the plant step's (it reads these fields)
void CBombTarget::BombTouch( CBaseEntity *pOther )
{
	if( !pOther || !pOther->IsPlayer())
		return;
	CBasePlayer *pl = (CBasePlayer *)pOther;
	pl->m_tfBombZoneUntil = gpGlobals->time + 0.25f;	// the design says 0.1 s; usercmds arrive in batches (and a screenshot stalls them), so the window is 0.25 s
	pl->m_hTfBombSite = this;
}

void CBombTarget::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	SUB_UseTargets( pActivator, USE_TOGGLE, 0 );
}

void CBombTargetPoint::Spawn( void )
{
	pev->solid = SOLID_NOT;
	pev->movetype = MOVETYPE_NONE;
	SetBits( pev->effects, EF_NODRAW );
}

void CBombTargetPoint::Activate( void )
{
	BaseClass::Activate();
	RemoveOutsideBombDefuse( this );
}

void CMapInfo::Spawn( void )
{
	pev->solid = SOLID_NOT;
	pev->movetype = MOVETYPE_NONE;
	SetBits( pev->effects, EF_NODRAW );
}

void CMapInfo::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "bombradius" ))
	{
		tf_bomb::SetBombRadius( atoi( pkvd->szValue ));	// clamped (0 -> 500, above 2048 -> 2048)
		if( g_pGameRules && g_pGameRules->Mode()->KeepsBombSites())
			ALERT( at_console, "TFBOMB map bombradius=%d\n", tf_bomb::BombRadius());
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "buying" ))
	{
		static bool s_logged = false;
		if( !s_logged && g_pGameRules && g_pGameRules->Mode()->KeepsBombSites())
		{
			s_logged = true;
			ALERT( at_console, "TFBOMB map key buying=%s ignored (there is no buy menu)\n", pkvd->szValue );
		}
		pkvd->fHandled = TRUE;
	}
	else
		CBaseEntity::KeyValue( pkvd );
}
