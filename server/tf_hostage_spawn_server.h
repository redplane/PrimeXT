/*
tf_hostage_spawn_server.h - Tactical Force P15ct.3: the Rebel spawn points of a hostage round (server side)
Built once per map at the first spawn of a hostage round on a map with hostages: each point becomes a hidden tf_hostage_spawn_point entity that CHostageMode offers as the Rebels' spawn spot.
Pure rules: game_shared/tf_hostage_spawn.h. Design: plans/2026-12-28_2027-01-01/41. P15ct.3 Reversed spawns in a hostage round/architecture-design.md.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_hostage_spawn.h"

class CBasePlayer;

namespace tf_hostage_spawn_server
{
void Clear( void );			// a new map (CHostageMode's constructor): no points, not built
void EnsureBuilt( void );		// builds once per map at the first need; once more when the navigation graph became available after a first build that wanted it
const char *SpawnClass( void );		// "tf_hostage_spawn_point" when built with points, else "info_player_start"
int Count( void );
int GenerationCount( void );		// generations this map (the self-test)
bool IsPoint( const CBaseEntity *spot );	// a tf_hostage_spawn_point
void ApplySpawnView( CBasePlayer *pl, CBaseEntity *spot );	// called by CGameRules::GetPlayerSpawnSpot for such a spot
const char *SpotSourceName( const CBaseEntity *spot );	// the spawn log: zone-file | zone-csdm | zone-gen | ct-spawn | rebel-spawn (a map's info_player_deathmatch) | other
float ZoneDistanceM( const Vector &p );	// flat distance in metres from p to the nearest rescue zone box (0 inside)
tf_hostage_spawn::Source LastBuiltSource( void );
// P15cv.1 (H121, H122): the Special Force decision of this map, the average route that decided it (metres, -1 none), the Rebel band step, the Special Force spawns in use, a point measured against the band
bool SfSwapped( void );
float SfRouteM( void );
int BandStep( void );
int SfSpawnCount( void );
bool Measure( const Vector &o, tf_hostage_spawn::Metrics &out );

#ifdef TF_DEV_TESTS
void RegisterCommands( void );
bool RunGenTest( const char *what );	// tf_test_hostage spawngen		// tf_dev_hostage_spawn_add, _list, _save, _clear, _draw
#endif
}
