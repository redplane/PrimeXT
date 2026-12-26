/*
tf_hostage_rules.h - Tactical Force P15cm.1: the pure rules of hostage rescue (zones, the map filter, the killer's team, the hostage characteristic and its model)
Compiled into the client, server and menu DLL. No engine calls, so the client self-test (tf_hostage_selftest) checks every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_round_rules.h"

namespace tf_hostage_rules
{
constexpr float kInchesPerMeter = 39.37f;
constexpr float kHealth = 100.0f;						// H12
constexpr float kInfoRescueHalfWidth = 64.0f, kInfoRescueHalfHeight = 64.0f;	// H29: info_hostage_rescue, a 128 u box
constexpr float kSpawnRescueRadius = 4.0f * kInchesPerMeter;			// H29: the fallback, within 4 m of a Special Force spawn point
constexpr float kSpawnRescueHeight = 72.0f;					// u above and below the spawn point's origin
constexpr const char *kClassname = "hostage_entity";
constexpr const char *kFallbackModel = "models/hostage.mdl";			// until P15cm.2 picks the model of a hostage (the Condition Zero model, installed by import-dev-assets.bat)

// H14 (human addition 2026-12-26): the characteristic stays hidden from players. It is one small enum with ONE mapping function from a characteristic to a model, so a model per characteristic
// can be added later (models/npc/hostage/<trait>.mdl) without touching any other code; today every characteristic maps to the same model.
enum class Trait : unsigned char { Coward = 0, Neutral, Brave, Count };
bool TraitFromName( const char *name, Trait &out );	// "coward" / "neutral" / "brave" (letter case ignored); anything else (nullptr, "", "random") -> false, out untouched
const char *TraitName( Trait t );			// "coward", "neutral", "brave"; "" out of range
const char *ModelFor( Trait t );			// the model of a hostage with this characteristic: kFallbackModel for every one today; never null

enum class ZoneKind : unsigned char { Brush = 0, Point, SpawnFallback };
struct Zone { ZoneKind kind; float mins[3], maxs[3]; };	// Brush / Point: the box; SpawnFallback: the box around the spawn point (the radius is horizontal, see Inside)
Zone BrushZone( const float mins[3], const float maxs[3] );
Zone PointZone( const float origin[3] );	// 128 u box (+/- 64 on every axis)
Zone SpawnZone( const float origin[3] );	// a cylinder of kSpawnRescueRadius, +/- kSpawnRescueHeight, stored as the box around it
bool Inside( const Zone &z, const float point[3] );	// a box test (edges inside); a SpawnFallback is also within the radius horizontally
// the zones of a map: the brush and point zones when there is at least one (no fallback); else one SpawnFallback per Special Force spawn; returns the count written (<= cap)
int BuildZones( const Zone *brushAndPoint, int nBrushAndPoint, const float ( *sfSpawns )[3], int nSpawns, Zone *out, int cap );
bool InsideAny( const Zone *zones, int n, const float point[3] );

// the map filter (H2, H3, H4): true = the entity is refused at spawn
bool IsHostageClass( const char *classname );				// hostage_entity, func_hostage_rescue, info_hostage_rescue (letter case ignored)
bool IsScientistOnCsMap( const char *classname, const char *map );	// monster_scientist on a cs_ map
bool ShouldRemove( const char *classname, const char *map, bool keepsHostages );	// a hostage class outside hostage rescue
bool ReplaceScientist( const char *classname, const char *map, bool keepsHostages );	// a scientist on a cs_ map in hostage rescue: becomes a hostage_entity (H4)
tf_round_rules::HostageKiller KillerOf( int attackerTeam );	// tf_teams numbers: 1 Rebel, 2 Special Force, anything else (world, none, spectator, -1) -> None
}
