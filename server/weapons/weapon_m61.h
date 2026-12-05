/*
weapon_m61.h - Tactical Force P15ac: the M61 grenade server entity (weapon_m61)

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

class CM61 : public CBasePlayerWeapon
{
	DECLARE_CLASS( CM61, CBasePlayerWeapon );

public:
	CM61();

	void Spawn( void );
	void Precache( void );
};
