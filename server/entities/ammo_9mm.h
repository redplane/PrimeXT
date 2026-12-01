/*
ammo_9mm.h - Tactical Force P14m: the 9x19mm ammo box (a pickup of the "9mm" tf_ammo type)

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

class CAmmo9mm : public CBasePlayerAmmo
{
	DECLARE_CLASS( CAmmo9mm, CBasePlayerAmmo );

	void Spawn();
	void Precache();
	BOOL AddAmmo( CBaseEntity *pOther );
};
