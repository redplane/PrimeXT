/*
tf_hostage_spawn.h - Tactical Force P15ct.3, P15cv.1: the spawns of a hostage round (pure rules, no engine calls; compiled into the server and the client self-test)
P15cv.1 (H121-H122): Special Force keep the map's own spawns (info_player_start) unless their walking route to the hostages is too long (average over 60 m, or no route): then they start at the map's
Rebel spawns (info_player_deathmatch, beside the hostages) as in P15ct.3. The Rebels start at random points in a band round the rescue zones (15 to 40 m of route, outside the zone, 30 m and out of sight of
the Special Force spawns in use, 20 m from every hostage), the band relaxing step by step when fewer than kMinPoints fit.
The Rebel points are built once per map from, in order, until at least kMinPoints exist: our file, the CSDM file's points in the band, the generated points, the map's other spawns.
Design: plans/2026-12-28_2027-01-01/59. P15cv.1 Spawns by distance/architecture-design.md (H121, H122); P15ct.3 design: 41. P15ct.3 Reversed spawns in a hostage round.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"
#include "tf_teams.h"
#include "tf_hostage_rules.h"
#include "nav/tf_nav_graph.h"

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
constexpr int kGenSamples = 384;		// random floor samples per zone
constexpr float kGenGap = 96.0f;		// generated points at least this far apart (flat)
constexpr float kGenRingInner = 1.0f * kUnitsPerMeter;	// samples start this far outside the zone box
constexpr int kMaxZonesGen = 16;

enum class Source : unsigned char { None = 0, ZoneFile, ZoneCsdm, ZoneGen, CtSpawn, MapSpawn };
const char *SourceName( Source s );	// "none" "zone-file" "zone-csdm" "zone-gen" "ct-spawn" "map-spawn" (P15cv.1: the last resort when Special Force keep info_player_start); "?" out of range

struct Point { float origin[3]; float yaw; bool hasView; float view[3]; Source source; };

// within kZoneRadius flat of a zone's box (0 inside the box's footprint) and within [ mins.z - kZoneHeight, maxs.z + kZoneHeight ] of one zone
bool NearZone( const float p[3], const tf_hostage_rules::Zone *zones, int nz );
// the same with another flat radius (units)
bool NearZoneWithin( const float p[3], const tf_hostage_rules::Zone *zones, int nz, float radius );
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

// the spawn class a team uses (ITfGameMode::SpawnClassFor of the hostage mode), only in the hostage rescue mode on a map with hostages (P15cv.1): Special Force at their own spawns (info_player_start), or at the
// map's Rebel spawns (info_player_deathmatch, beside the hostages) when sfSwapped; the Rebels at the built points, else at the class Special Force do not use; every other mode, and Unassigned: tf_teams::SpawnClass
const char *SpawnClassFor( tf_game_mode::Mode mode, bool hostagesOnMap, bool rebelPointsBuilt, bool sfSwapped, tf_teams::Team t );
// ---- Addendum A: the generated points and their file ----
// The first line of maps/<map>.hostage-spawns.cfg: "// tf-hostage-spawns v1 kind=generated map-crc=<8 hex> zones-crc=<8 hex> nav=<waypoints|mesh|none> seed=<n> points=<n>" or "... kind=hand".
// A file with no header (or none of ours) counts as hand.
// P15cv.1: version 2 adds step (the band step the points fit, 0 to 2) and swap (1 when Special Force were swapped): a v1 file is stale
constexpr int kFileVersion = 2;
struct Header { bool present; int version; bool generated; bool crcOk; unsigned mapCrc, zonesCrc; char nav[12]; unsigned seed; int points; int step; int swap; };
bool ParseHeader( const char *text, int len, Header &out );	// false = no header (out is a hand file: generated false, present false)
int FormatHeader( const Header &h, char *out, int size );	// the line with a trailing newline; returns the length (0 when the buffer is too small)
unsigned Crc32( const void *data, int len, unsigned crc = 0 );
unsigned ZonesCrc( const tf_hostage_rules::Zone *zones, int nz );
// a generated file is valid when: v1, map-crc and zones-crc match, not (nav=none and a graph exists now) and at least kMinPoints of its points pass the load checks; why = the stale reason
// ("stale-version", "stale-map", "stale-zones", "nav-now", "too-few-valid") or "" when valid. A hand header or no header: never "generated-valid" (the caller treats it as a hand file)
// P15cv.1: swapNow >= 0: a file written for the other Special Force decision is "stale-swap"
bool GeneratedFileValid( const Header &h, unsigned mapCrc, unsigned zonesCrc, bool navAvailable, int validPoints, const char **why, int swapNow = -1 );
// k-th random flat point of the ring round a zone's box: from kGenRingInner outside the box edge to kZoneRadius (rounded at the corners); the same seed, zone and k always give the same point
void SampleRing( unsigned seed, const tf_hostage_rules::Zone &z, int zoneIndex, int k, float out[2], float outer = kZoneRadius );	// P15cv.1: outer = the far edge of the ring (units)
struct Cand { Point p; int zone; unsigned char kind; };	// kind 0 = a navigation node, 1 = a floor sample
// the callback checks the heavy things (reachability) of a candidate that passed the spacing; nullptr = accept
typedef bool ( *AcceptFn )( const Cand &c, void *user );
// shuffles with the seed, serves the zones in turn (nodes before samples inside a zone), keeps 96 u from the generated points and 64 u from `kept`, stops at `target` total points
// (nKept counted); returns the number written to out (<= cap). Same seed, same result.
int SelectGenerated( const Cand *c, int n, const Point *kept, int nKept, int nZones, int target, unsigned seed, Point *out, int cap, AcceptFn accept = nullptr, void *user = nullptr );
// what the build does (A1, A3): fileExists / fileHand / generatedValid describe the map's file; filePoints = its valid points (near the zone, allowed); csdmPoints = the CSDM points near a zone
struct Plan { bool useFile, useCsdm, generate, save; const char *why; };
Plan PlanBuild( bool fileExists, bool fileHand, bool generatedValid, const char *staleWhy, int filePoints, int csdmPoints );

// ---- P15cv.1 (H121, H122): Special Force keep their spawns unless too far from the hostages; the Rebel band ----
constexpr float kKeepRouteM = 60.0f;	// H121: Special Force keep their own spawns while the average route to the nearest hostage is at most this (metres)
constexpr int kBandSteps = 3;
struct Band { float zoneMinM, zoneMaxM, sfGapM, hostageGapM; };	// route from the nearest rescue zone, distance (route and straight line, and out of sight) from every Special Force spawn in use, distance from every hostage
// step 0: 15-40 m, 30 m, 20 m; step 1 (Special Force distance relaxed): 15-40 m, 20 m, 20 m; step 2 (the zone band widened): 10-60 m, 20 m, 20 m; out of range: step 2
Band BandFor( int step );
const char *BandName( int step );	// "default" "sf-gap-20" "wide-band"
// H121: true = Special Force start beside the hostages (the map's Rebel spawns): no route to the hostages from the spawns, or an average route over keepM
bool SwapSf( bool haveRoute, float averageRouteM, float keepM = kKeepRouteM );
// what a candidate point measures (metres; the zone route is the straight line when the map has no navigation graph)
struct Metrics { float zoneRouteM, sfRouteM, sfFlatM, hostageM; bool sfSight; };
bool BandOk( const Band &b, const Metrics &m );
// the lowest step a point fits, kBandSteps when none
int StepOf( const Metrics &m );
// the step a build settles on: the first step with at least kMinPoints points, else the last step that has any, else the last step; counts per step
int ChooseStep( const int count[kBandSteps] );
// Dijkstra over a navigation graph from several source nodes (links the mask allows, Link::distance): dist[node] = the route length in units to the nearest source, 1e9 when unreachable. Returns the number of reached nodes.
int RouteDistances( const tf_nav::Graph &g, tf_nav::AbilityMask mask, const int *sources, int nSources, float *dist, int cap );

constexpr const char *kPointClass = "tf_hostage_spawn_point";
}
