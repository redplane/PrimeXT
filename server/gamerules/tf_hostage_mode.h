/*
tf_hostage_mode.h - Tactical Force P15cm.1: the hostage rescue game mode (cs_ maps and tf_mode hostage), see TACTICAL_FORCE.md "Hostage rescue on cs_ maps (P15cm)"

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class ITfGameMode;

namespace tf_hostage_mode
{
ITfGameMode *Create( void );
void RegisterCvars( void );		// test build: tf_test_hostage (the real call of P15cm.3 replaced tf_dev_hostage_follow)
bool RunTestStage( const char *what );	// test build: the scripted stages of tf_test_hostage (false when the running mode is not hostage rescue)
}
