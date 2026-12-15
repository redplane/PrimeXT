/*
tf_intermission_join.h - a player who joins during the intermission (Tactical Force P15bi.2)

Pure logic, no engine headers. A player who spawns while the match is over is held until the map change (no loadout, not drawn, not solid, no movement), placed at a spawn
point, and given the intermission view and the HUD start the stock join path skips (the stock PreThink returns before UpdateClientData while g_fGameOver is set).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_intermission_join
{
// a player who spawns while the match is over is held until the map change (D1)
bool HoldOnSpawn( bool gameOver );

// PreThink of an intermission frame: send the deferred HUD start now (D2): gameOver && initHudPending
bool SendHudNow( bool gameOver, bool initHudPending );

// the hold place: (draw mod count), -1 when count <= 0
int PickSpot( int count, unsigned draw );

// the spawn classes tried in order (D3): teamClass, otherClass, "info_player_deathmatch", "info_player_start"; nullptr or "" entries skipped, duplicates (case-insensitive)
// removed; writes at most max entries to out, returns the count (0 when out is nullptr or max <= 0)
int SpotClassOrder( const char *teamClass, const char *otherClass, const char **out, int max );

// a client command refused during the intermission (D7): gameOver and cmd is "jointeam" (case-insensitive); false for nullptr
bool RefuseCommand( bool gameOver, const char *cmd );
}
