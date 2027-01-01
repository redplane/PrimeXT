/*
tf_loadout_client.h - Tactical Force P15aq.1: the client sends the selected loadout to the server (userinfo key _tfl)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

void TF_Loadout_Init( void );		// HUD init: registers _tfl, reads the profile file, sends the selected loadout; the test build adds the tf_dev_loadout_* commands
void TF_Loadout_VidInit( void );	// P15aq.3: a new level or connection: the verdict of the in-game change is unknown again ("Waiting for the server")
void TF_Loadout_OnInitHUD( void );	// P15da.2: the first InitHUD of a map sends the selected profile to the server (once per map)
void TF_Loadout_Frame( double time );	// P15da.2: the answer timeouts
void TF_Loadout_Reload( void );		// read the profile file again and send the selected loadout
void TF_Loadout_SendNames( const char *wire, const char *primaryName, const char *secondaryName );	// P15db.1 (V19): tf_loadout_names 1 "<wire>" "<p>" "<s>" just before a wire that has a variant name is sent (task 94 calls it; "" = Default)
