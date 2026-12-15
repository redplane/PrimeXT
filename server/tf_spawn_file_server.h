/*
tf_spawn_file_server.h - Tactical Force P15bk.1: the CSDM spawn point files in the team deathmatch and the free-for-all (server side)
maps/<map>.spawns.cfg is read once per map load; each usable point becomes a hidden tf_spawnfile_point entity that the two modes offer as a spawn spot.
Pure rules: game_shared/tf_spawn_file.h. Design: plans/2026-12-14_2026-12-18/p15bk1-csdm-spawn-files/architecture-design.md.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_spawn_file.h"

class CBasePlayer;

namespace tf_spawn_file_server
{
enum class WorldCheck : unsigned char { Ok = 0, Lifted, Solid, NoFloor };
WorldCheck CheckPoint( const Vector &in, Vector &out );	// D7; out = in or in + kLiftUnits z

struct LoadResult { tf_spawn_file::Reason reason; tf_spawn_file::ParseStats stats; int solid, noFloor, lifted, used; };
// D4: removes every tf_spawnfile_point, then (when ModeUsesFile and multiplayer) reads maps/<map>.spawns.cfg and creates one entity per usable point
LoadResult OnLevelStart( tf_game_mode::Mode mode, bool multiplayer );
// the same from a text (test-build commands); sourceName is only for the log
LoadResult LoadText( const char *text, int length, const char *sourceName, tf_game_mode::Mode mode );
void Clear( void );	// removes the entities; Active() false
bool Active( void );	// the last load was Used
int  Count( void );	// live tf_spawnfile_point entities

// D11-D13: a file point for this player, or nullptr (not active, unassigned in a team mode, or every allowed point occupied).
// ignoreEnemies: the self-test (every distance unbounded). fullOut: set true when every allowed point is occupied.
CBaseEntity *Pick( CBasePlayer *pl, bool modeHasTeams, bool ignoreEnemies = false, bool *fullOut = nullptr );

bool IsFilePoint( const CBaseEntity *spot );	// a tf_spawnfile_point
// D9 / D10: called by CGameRules::GetPlayerSpawnSpot instead of its two angle lines when the spot is a file point
void ApplySpawnView( CBasePlayer *pl, CBaseEntity *spot );
int LastSpawnLine( void );	// the file line of the last ApplySpawnView (0 = none)

#ifdef TF_DEV_TESTS
void RegisterCommands( void );	// tf_test_spawnfile, tf_dev_spawnfile_load, tf_dev_spawnfile_list
#endif
}
