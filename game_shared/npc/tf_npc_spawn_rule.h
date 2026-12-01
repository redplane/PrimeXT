/*
tf_npc_spawn_rule.h - Tactical Force P14c: where test NPCs spawn (pure)
The player spawn class the rules do not use: single-player players start on info_player_start, so NPCs use info_player_deathmatch;
multiplayer players use info_player_deathmatch, so NPCs use info_player_start.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_npc_spawn_rule
{
const char *TestSpawnClass( bool deathmatch );	// true -> "info_player_start", false -> "info_player_deathmatch"
// min( want, available ) distinct indices in [0, available), deterministic per seed; returns the count (outIndices holds at least want entries)
int PickDistinct( int want, int available, unsigned seed, int *outIndices );
}
