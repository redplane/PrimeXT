/*
tf_ffa_mode.h - Tactical Force P15y: the free-for-all game mode (tf_mode ffa), see TACTICAL_FORCE.md "Free for all (P15y)"

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class ITfGameMode;

namespace tf_ffa_mode
{
ITfGameMode *Create( void );
void RegisterCvars( void );	// mp_ffa_timelimit, mp_ffa_fraglimit; test build: tf_dev_ffa_score, tf_dev_ffa_kill, tf_dev_ffa_protect_seconds, tf_test_ffa
}
