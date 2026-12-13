/*
tf_vip_zone.h - Tactical Force P15ba.1: the VIP entities of an as_ map (func_vip_safetyzone, info_vip_start)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "triggers.h"

class CVipSafetyZone : public CBaseTrigger
{
	DECLARE_CLASS( CVipSafetyZone, CBaseTrigger );
	DECLARE_DATADESC();
public:
	void Spawn( void ) override;
	void ZoneTouch( CBaseEntity *pOther );
};

namespace tf_vip_zone
{
int Count( void );				// the live func_vip_safetyzone entities
bool Bounds( int i, Vector &mins, Vector &maxs );	// world-space box of zone i; false out of range
int StartCount( void );				// the live info_vip_start entities
CBaseEntity *Start( void );			// the first info_vip_start, or null
}
