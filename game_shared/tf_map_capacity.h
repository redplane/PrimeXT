/*
tf_map_capacity.h - Tactical Force P15ce.9: how many players a map holds (pure, no engine calls; built into the menu and the client self-test)
The Create server form offers up to 32 players but never more than the chosen map can hold. A map holds what its spawn points hold: a team game plays Rebels on
info_player_deathmatch and Special Force on info_player_start (game_shared/tf_teams.cpp), teams are balanced, so it holds 2 x min( Rebel spots, Special Force spots ) players
without a telefrag at the round start; free for all uses every spot; Team Deathmatch and Free For All use the CSDM spawn file (maps/<map>.spawns.cfg, P15bk.1) when it has
at least tf_spawn_file::kMinPoints usable points. The spawn classes are counted from the entity lump of the BSP (lump 0 of version 29, 30 and BSP2), no engine needed.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_create_server.h"

namespace tf_map_capacity
{
struct SpawnCounts { int rebel, sf, vip; bool read; };	// read false: not a BSP we understand (the counts are 0)
constexpr int kMaxPlayers = 32, kMinPlayers = 2;

// info_player_deathmatch (rebel), info_player_start (sf) and info_vip_start (vip) whose `origin` is not 0 0 0 (a spot at the origin is skipped by the spawn code too).
// false (out.read false): nullptr, a header shorter than 12 bytes, a version other than 29 / 30 / BSP2, the entity lump with a negative offset or length, length 0 or past the end.
bool CountSpawns( const unsigned char *bsp, int length, SpawnCounts &out );

// the players the map holds for this game play, always in [kMinPlayers, kMaxPlayers]: Default 2 x min( rebel, sf ); Team Deathmatch spawnFilePoints when it is at least
// tf_spawn_file::kMinPoints, else as Default; Free For All spawnFilePoints when it is at least kMinPoints, else rebel + sf. An unread map gives kMaxPlayers (no limit known).
int Capacity( tf_create_server::GamePlay play, const SpawnCounts &c, int spawnFilePoints );
}
