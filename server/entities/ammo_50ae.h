/*
ammo_50ae.h - Tactical Force P15ay.1: the .50 AE ammo box (a pickup of the "50ae" tf_ammo type)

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

class CAmmo50AE : public CBasePlayerAmmo
{
	DECLARE_CLASS( CAmmo50AE, CBasePlayerAmmo );

	void Spawn();
	void Precache();
	BOOL AddAmmo( CBaseEntity *pOther );
};
