/*
tf_tdm_mode.h - Tactical Force P15s: the team deathmatch game mode (tf_mode tdm), see TACTICAL_FORCE.md "Team deathmatch (P15s)"

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class ITfGameMode;

namespace tf_tdm_mode
{
ITfGameMode *Create( void );
void RegisterCvars( void );	// mp_tdm_timelimit, mp_tdm_killlimit; test build: tf_dev_tdm_score, tf_dev_tdm_kill, tf_dev_tdm_protect_seconds, tf_test_tdm
}
