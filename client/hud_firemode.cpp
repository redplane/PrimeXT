/*
hud_firemode.cpp - Tactical Force P12o: the firing mode the HUD indicator shows

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "hud_firemode.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"

static struct { bool valid; int weaponId; int mode; int mask; } g_msgMode;
#ifdef TF_DEV_TESTS
static cvar_t *tf_dev_firemode = NULL;	// dev builds: force the indicator to show this mode flag (1, 2 or 4); 0 = off. For screenshots of 2 and 3 bullets before a weapon has the modes.
#endif

static int HUD_MsgFunc_TFTrigger( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int id = READ_BYTE();
	const int mode = READ_BYTE();
	const int mask = READ_BYTE();
	END_READ();
	HUD_FireModeSet( id, mode, mask );
	return 1;
}

void HUD_FireModeInit( void )
{
	g_msgMode.valid = false;
#ifdef TF_DEV_TESTS
	tf_dev_firemode = CVAR_REGISTER( "tf_dev_firemode", "0", FCVAR_CLIENTDLL );
#endif
	gEngfuncs.pfnHookUserMsg( "TFTrigger", HUD_MsgFunc_TFTrigger );
}

void HUD_FireModeSet( int weaponId, int mode, int mask )
{
	g_msgMode.valid = weaponId != 0;
	g_msgMode.weaponId = weaponId;
	g_msgMode.mode = mode;
	g_msgMode.mask = mask;
}

int HUD_FireModeFor( int weaponId )
{
#ifdef TF_DEV_TESTS
	if( tf_dev_firemode && tf_dev_firemode->value > 0.0f && tf_trigger::IsSingleKnownMode( (int)tf_dev_firemode->value ))
		return (int)tf_dev_firemode->value;
#endif
	if( weaponId <= 0 )
		return 0;

	int mode = 0, mask = 0;
	if( CVAR_GET_FLOAT( "cl_lw" ) > 0.0f && TF_GetPredictedTriggerMode( weaponId, mode, mask ) && tf_trigger::IsSingleKnownMode( mode ))
		return mode;
	if( g_msgMode.valid && g_msgMode.weaponId == weaponId && tf_trigger::IsSingleKnownMode( g_msgMode.mode ))
		return g_msgMode.mode;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
	return e ? (int)e->triggerModes.defaultMode : 0;
}
