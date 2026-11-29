/*
weapon_m3.h - Tactical Force P12d: the M3 server entity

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

class CM3 : public CBasePlayerWeapon
{
	DECLARE_CLASS( CM3, CBasePlayerWeapon );

public:
	CM3();

	void Spawn( void );
	void Precache( void );
};
