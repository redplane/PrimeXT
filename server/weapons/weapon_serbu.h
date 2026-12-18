/*
weapon_serbu.h - Tactical Force P15ca.9: the Serbu Super-Shorty server entity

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

class CSerbu : public CBasePlayerWeapon
{
	DECLARE_CLASS( CSerbu, CBasePlayerWeapon );

public:
	CSerbu();

	void Spawn( void );
	void Precache( void );
};
