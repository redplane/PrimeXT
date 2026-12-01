/*
weapon_xm1014.h - Tactical Force P14l: the XM1014 server entity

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

class CXM1014 : public CBasePlayerWeapon
{
	DECLARE_CLASS( CXM1014, CBasePlayerWeapon );

public:
	CXM1014();

	void Spawn( void );
	void Precache( void );
};
