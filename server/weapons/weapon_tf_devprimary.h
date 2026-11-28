/*
weapon_tf_devprimary.h - Tactical Force P11d: DEV-ONLY dummy primary weapon entity (TF_DEV_TESTS builds only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"

class CTFDevPrimary : public CBasePlayerWeapon
{
	DECLARE_CLASS( CTFDevPrimary, CBasePlayerWeapon );

public:
	CTFDevPrimary();

	void Spawn( void );
	void Precache( void );
};

#endif // TF_DEV_TESTS
