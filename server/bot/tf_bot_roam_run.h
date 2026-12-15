/*
tf_bot_roam_run.h - Tactical Force P15bc.2: bots roam the map in the respawn modes (server side)
The pure rules are in game_shared/bot/tf_bot_roam.cpp. This reads the world for them: whether the active mode roams, and the roam destinations of the other bots.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "bot/tf_bot_types.h"

class CBasePlayer;

namespace tf_bot_roam_server
{
bool Active( void );		// D1 + D9: the active mode roams (team deathmatch, free-for-all, classic); the test build's tf_dev_bot_roam_legacy 1 turns it off
// D5: the roam destinations (node floors) of the other living bots of the group of `self` (its team in team deathmatch, every bot otherwise); returns the count (at most max)
int TakenFor( const CBasePlayer *self, tf_bot::Vec3 *out, int max );
void RegisterCvars( void );
}

#ifdef TF_DEV_TESTS
// the evidence counters (tf_bot_roam_test.cpp)
void TF_Bot_RoamNotePick( int slot, int goal, bool spread, int pass, float nearestTaken, int nTaken );
void TF_Bot_RoamNoteHunt( int slot, int src );
void TF_Bot_RoamNoteFollow( void );
void TF_Bot_RoamNoteAbandon( void );
void TF_Bot_RoamNoteFight( int slot, float x, float y, float z );
void TF_Bot_RegisterRoamTest( void );
void TF_Bot_RoamTestFrame( float now );
#endif
