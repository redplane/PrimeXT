/*
weapon_fiveseven.h - Tactical Force P15bl.1: the Five-seveN server entity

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

class CFiveSeven : public CBasePlayerWeapon
{
	DECLARE_CLASS( CFiveSeven, CBasePlayerWeapon );

public:
	CFiveSeven();

	void Spawn( void );
	void Precache( void );
};
