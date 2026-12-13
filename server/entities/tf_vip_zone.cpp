/*
tf_vip_zone.cpp - Tactical Force P15ba.1: func_vip_safetyzone (the escape zone) and info_vip_start (the VIP start), see tf_vip_zone.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_vip_zone.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"

LINK_ENTITY_TO_CLASS( func_vip_safetyzone, CVipSafetyZone );
LINK_ENTITY_TO_CLASS( info_vip_start, CPointEntity );

BEGIN_DATADESC( CVipSafetyZone )
	DEFINE_FUNCTION( ZoneTouch ),
END_DATADESC()

void CVipSafetyZone::Spawn( void )
{
	InitTrigger();	// a solid trigger brush, no movement
	SetBits( pev->effects, EF_NODRAW );
	SetTouch( &CVipSafetyZone::ZoneTouch );
}

void CVipSafetyZone::ZoneTouch( CBaseEntity *pOther )
{
	if( !pOther || !pOther->IsPlayer() || !pOther->IsAlive())
		return;
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->OnVipZoneTouch( (CBasePlayer *)pOther );
}

namespace tf_vip_zone
{
static CBaseEntity *Nth( const char *classname, int n )
{
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, classname )) != nullptr )
		if( !( e->pev->flags & FL_KILLME ) && n-- == 0 )
			return e;
	return nullptr;
}

static int CountOf( const char *classname )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, classname )) != nullptr )
		if( !( e->pev->flags & FL_KILLME ))
			n++;
	return n;
}

int Count( void ) { return CountOf( "func_vip_safetyzone" ); }

bool Bounds( int i, Vector &mins, Vector &maxs )
{
	CBaseEntity *e = i >= 0 ? Nth( "func_vip_safetyzone", i ) : nullptr;
	if( !e )
		return false;
	mins = e->pev->absmin;
	maxs = e->pev->absmax;
	return true;
}

int StartCount( void ) { return CountOf( "info_vip_start" ); }

CBaseEntity *Start( void ) { return Nth( "info_vip_start", 0 ); }
}
