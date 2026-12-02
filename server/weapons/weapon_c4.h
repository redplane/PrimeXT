/*
weapon_c4.h - Tactical Force P15d: the C4 server entity (weapon_c4)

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
#include "weapons.h"
#include "nodes.h"
#include "player.h"

class CC4 : public CBasePlayerWeapon
{
	DECLARE_CLASS( CC4, CBasePlayerWeapon );

public:
	CC4();

	void Spawn( void );
	void Precache( void );
	bool TF_IsBomb( void ) const override { return true; }
	int TF_BombKind( void ) override { return m_pPlayer ? 0 : 1; }	// P15e: a map C4 lying in the world is a dropped bomb (3.9); one in an inventory has no presence of its own
};
