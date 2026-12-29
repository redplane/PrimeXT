/*
tf_hostage_spawn.h - Tactical Force P15ct.3: the reversed spawns of a hostage round (pure rules, no engine calls; compiled into the server and the client self-test)
In a hostage round on a map with hostages, Special Force start at the map's Rebel spawns (info_player_deathmatch, beside the hostages) and the Rebels at random points near a rescue zone.
The Rebel points are built once per map from, in order, until at least kMinPoints exist: our file, the CSDM file's points near a zone, the navigation points near a zone, the info_player_start points.
Design: plans/2026-12-28_2027-01-01/41. P15ct.3 Reversed spawns in a hostage round/architecture-design.md (H81-H86, H94, H95).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"
#include "tf_teams.h"
#include "tf_hostage_rules.h"

namespace tf_hostage_spawn
{
constexpr float kUnitsPerMeter = 39.37f;
constexpr float kZoneRadius = 25.0f * kUnitsPerMeter;	// H85: flat distance to a zone's box
constexpr float kZoneHeight = 3.0f * kUnitsPerMeter;	// H85: at most this above the box's top or below its bottom
constexpr int kMinPoints = 8;				// H85: stop adding sources once this many points exist
constexpr float kNearHostage = 2.0f * kUnitsPerMeter;	// never within 2 m of a hostage
constexpr float kNavGap = 96.0f;			// navigation points at least this far apart
constexpr float kZoneMargin = 16.0f;			// Allowed keeps this far outside a zone (flat)
constexpr float kKeepGap = 64.0f;			// Collect: a point within this of a kept point is skipped (tf_spawn_pick::kTakenRadius)
constexpr int kMaxPoints = 64;
constexpr int kGenTarget = 12;			// Addendum A: the generator fills up to this many points (8 stays the "too few" threshold)
constexpr int kGenSamples = 256;		// random floor samples per zone
constexpr float kGenGap = 96.0f;		// generated points at least this far apart (flat)
constexpr float kGenRingInner = 1.0f * kUnitsPerMeter;	// samples start this far outside the zone box
constexpr int kMaxZonesGen = 16;

enum class Source : unsigned char { None = 0, ZoneFile, ZoneCsdm, ZoneGen, CtSpawn };
const char *SourceName( Source s );	// "none" "zone-file" "zone-csdm" "zone-gen" "ct-spawn"; "?" out of range

struct Point { float origin[3]; float yaw; bool hasView; float view[3]; Source source; };

// within kZoneRadius flat of a zone's box (0 inside the box's footprint) and within [ mins.z - kZoneHeight, maxs.z + kZoneHeight ] of one zone
bool NearZone( const float p[3], const tf_hostage_rules::Zone *zones, int nz );
// flat distance from p to the nearest zone's box (0 inside); 1e9 with no zone
float ZoneDistance( const float p[3], const tf_hostage_rules::Zone *zones, int nz );
// never inside a zone (tf_hostage_rules::Inside) and never within kNearHostage of a hostage
bool Allowed( const float p[3], const tf_hostage_rules::Zone *zones, int nz, const float ( *hostages )[3], int nh );
// appends the allowed points of `in` (NearZone too when requireNear) to out after the `have` points already there, skipping one within kKeepGap (flat) of a kept point; returns the new count (<= cap)
int Collect( const Point *in, int n, bool requireNear, const tf_hostage_rules::Zone *zones, int nz, const float ( *hostages )[3], int nh, Point *out, int have, int cap );
// greedy thinning in order: no two kept points closer than minGap (flat); the kept points are moved to the front; returns the count
int ThinOut( Point *pts, int n, float minGap );
// the source of the last point (None when there is none)
Source LastSource( const Point *pts, int n );
// H84: true while the next source is still wanted (fewer than kMinPoints)
bool WantMore( int have );

// the spawn class a team uses (ITfGameMode::SpawnClassFor of the hostage mode): Special Force at the map's Rebel spawns and the Rebels at the built points (info_player_start when none), only in
// the hostage rescue mode on a map with hostages; every other mode, and Unassigned: tf_teams::SpawnClass
const char *SpawnClassFor( tf_game_mode::Mode mode, bool hostagesOnMap, bool rebelPointsBuilt, tf_teams::Team t );
// ---- Addendum A: the generated points and their file ----
// The first line of maps/<map>.hostage-spawns.cfg: "// tf-hostage-spawns v1 kind=generated map-crc=<8 hex> zones-crc=<8 hex> nav=<waypoints|mesh|none> seed=<n> points=<n>" or "... kind=hand".
// A file with no header (or none of ours) counts as hand.
struct Header { bool present; int version; bool generated; bool crcOk; unsigned mapCrc, zonesCrc; char nav[12]; unsigned seed; int points; };
bool ParseHeader( const char *text, int len, Header &out );	// false = no header (out is a hand file: generated false, present false)
int FormatHeader( const Header &h, char *out, int size );	// the line with a trailing newline; returns the length (0 when the buffer is too small)
unsigned Crc32( const void *data, int len, unsigned crc = 0 );
unsigned ZonesCrc( const tf_hostage_rules::Zone *zones, int nz );
// a generated file is valid when: v1, map-crc and zones-crc match, not (nav=none and a graph exists now) and at least kMinPoints of its points pass the load checks; why = the stale reason
// ("stale-version", "stale-map", "stale-zones", "nav-now", "too-few-valid") or "" when valid. A hand header or no header: never "generated-valid" (the caller treats it as a hand file)
bool GeneratedFileValid( const Header &h, unsigned mapCrc, unsigned zonesCrc, bool navAvailable, int validPoints, const char **why );
// k-th random flat point of the ring round a zone's box: from kGenRingInner outside the box edge to kZoneRadius (rounded at the corners); the same seed, zone and k always give the same point
void SampleRing( unsigned seed, const tf_hostage_rules::Zone &z, int zoneIndex, int k, float out[2] );
struct Cand { Point p; int zone; unsigned char kind; };	// kind 0 = a navigation node, 1 = a floor sample
// the callback checks the heavy things (reachability) of a candidate that passed the spacing; nullptr = accept
typedef bool ( *AcceptFn )( const Cand &c, void *user );
// shuffles with the seed, serves the zones in turn (nodes before samples inside a zone), keeps 96 u from the generated points and 64 u from `kept`, stops at `target` total points
// (nKept counted); returns the number written to out (<= cap). Same seed, same result.
int SelectGenerated( const Cand *c, int n, const Point *kept, int nKept, int nZones, int target, unsigned seed, Point *out, int cap, AcceptFn accept = nullptr, void *user = nullptr );
// what the build does (A1, A3): fileExists / fileHand / generatedValid describe the map's file; filePoints = its valid points (near the zone, allowed); csdmPoints = the CSDM points near a zone
struct Plan { bool useFile, useCsdm, generate, save; const char *why; };
Plan PlanBuild( bool fileExists, bool fileHand, bool generatedValid, const char *staleWhy, int filePoints, int csdmPoints );

constexpr const char *kPointClass = "tf_hostage_spawn_point";
}
