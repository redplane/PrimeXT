/*
weapon_ballisticshield.h - Tactical Force P15az.5: the ballistic shield server entity (weapon_ballisticshield)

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

class CBallisticShield : public CBasePlayerWeapon
{
	DECLARE_CLASS( CBallisticShield, CBasePlayerWeapon );

public:
	CBallisticShield();

	void Spawn( void );
	void Precache( void );
};
