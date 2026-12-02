/*
tf_bomb_target.h - Tactical Force P15e: the bomb sites of a map (design 3.1)
func_bomb_target (a brush: a Rebel carrying the C4 inside it is in the site), info_bomb_target (a point: within 256 u), info_map_parameters (bombradius).
Outside bomb defuse these never exist (P15b removes them at map start) and the three classes remove themselves on a restore.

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

class CBombTarget : public CBaseTrigger
{
	DECLARE_CLASS( CBombTarget, CBaseTrigger );
	DECLARE_DATADESC();
public:
	void Spawn( void ) override;
	void Activate( void ) override;
	void BombTouch( CBaseEntity *pOther );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value ) override;	// the planted bomb exploded here: fire the target
};

class CBombTargetPoint : public CBaseEntity
{
	DECLARE_CLASS( CBombTargetPoint, CBaseEntity );
public:
	void Spawn( void ) override;
	void Activate( void ) override;
};

class CMapInfo : public CBaseEntity
{
	DECLARE_CLASS( CMapInfo, CBaseEntity );
public:
	void Spawn( void ) override;
	void KeyValue( KeyValueData *pkvd ) override;
};
