/*
tf_vip_mode.h - Tactical Force P15ba.1: the VIP assassination game mode (as_ maps, tf_mode vip), see TACTICAL_FORCE.md "VIP assassination on as_ maps (P15ba)"

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class ITfGameMode;

namespace tf_vip_mode
{
ITfGameMode *Create( void );
void RegisterCvars( void );	// test build: tf_test_vip, tf_dev_vip_draw
bool RunTestStage( const char *what );	// test build: the scripted stages of tf_test_vip (false when the running mode is not a VIP round)
}
