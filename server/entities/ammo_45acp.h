/*
ammo_45acp.h - Tactical Force P11c: the .45 ACP ammo box (a pickup of the "45acp" tf_ammo type)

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

class CAmmo45ACP : public CBasePlayerAmmo
{
	DECLARE_CLASS( CAmmo45ACP, CBasePlayerAmmo );

	void Spawn();
	void Precache();
	BOOL AddAmmo( CBaseEntity *pOther );
};
