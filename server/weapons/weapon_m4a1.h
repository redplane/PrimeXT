/*
weapon_m4a1.h - Tactical Force P15ao: the M4A1 server entity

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

class CM4A1 : public CBasePlayerWeapon
{
	DECLARE_CLASS( CM4A1, CBasePlayerWeapon );

public:
	CM4A1();

	void Spawn( void );
	void Precache( void );
};
