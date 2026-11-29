/*
hud_firemode.h - Tactical Force P12o: the firing mode the HUD indicator shows (bullet icons above the ammo panel)
The mode comes from the predicting context (cl_lw 1), else from the TFTrigger user message, else from the weapon registry default.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

void HUD_FireModeInit( void );				// hooks the TFTrigger message (CHud::Init)
void HUD_FireModeSet( int weaponId, int mode, int mask );	// the message hook; a refused press changes nothing
int HUD_FireModeFor( int weaponId );			// a tf_trigger mode flag, or 0 = no indicator
