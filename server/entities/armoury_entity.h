/*
armoury_entity.h - Tactical Force P12e: the Counter-Strike weapon display (armoury_entity) giving Tactical Force weapons

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons/tf_item_push.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"

class CArmoury : public CBaseEntity
{
	DECLARE_CLASS( CArmoury, CBaseEntity );
public:
	void Spawn( void ) override;
	void Precache( void ) override;
	void KeyValue( KeyValueData *pkvd ) override;	// "item" -> m_iItem, "count" -> m_iMapCount (ignored); others go to the base class
	void ArmouryTouch( CBaseEntity *pOther );
	DECLARE_DATADESC();
	tf_item_push::SlideState *TF_ShotPushState( void ) override { return &m_tfSlide; }	// P13o
	int TF_OcclusionClass( void ) override { return TF_OCCLUSION_ITEM; }	// P13q: a weapon, ammo or item lying in the world is culled by line of sight
	const char *WeaponClassname( void ) const;	// P15o-D: the weapon this armoury gives (nullptr: not a TF item); the bots' low-ammo pickup reads it
	bool HasItem( void ) const { return m_iCount > 0 && !( pev->effects & EF_NODRAW ) && !( pev->flags & FL_KILLME ); }
	int Item( void ) const { return m_iItem; }	// P15bi.1: logs and the tf_dev_armouries list
	int Count( void ) const { return m_iCount; }
	const Vector &Home( void ) const { return m_vecHome; }
	bool ResetForRound( void );	// P15f: back to its spawn place with one item again (also when a shot slid it); true when it had been taken

private:
	tf_item_push::SlideState m_tfSlide = {};	// P13o: not saved
	void Hide( void );
	int m_iItem = 0;
	int m_iCount = 0;
	Vector m_vecHome = g_vecZero;	// P15f: where Spawn found it (a shot push may have slid it); not saved
	int m_iMapCount = 0;	// P12m: the map's count key; logged only, not saved
	float m_flNextRefuseLog = 0.0f;	// touch runs every frame: at most one refusal line per second
};
