/*
tf_bot_escort_routes.h - Tactical Force P15ct.4: the escort routes of a hostage round (server side)
Once per round, when it goes live: the hostages are grouped (tf_bot::GroupHostages, 6 m single link) and for each group up to three distinct routes are searched on the links a hostage can really
walk (no ladder, kNodeNoHostage respected unless relaxed, H51 / H53) from the group to the nearest reachable rescue zone, with the one finder of tf_bot_routes (the P15cq.10 rules: the last 15 m
share at most 25 %, each route at most 2.5 x the shortest). The Rebel holders and hunters read them here (P15ct.4); the Special Force escort uses the same routes (P15ct.5).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_types.h"
#include "bot/tf_bot_hostage.h"

namespace tf_bot_escort_routes
{
constexpr int kMaxGroups = tf_bot::kMaxHostageGroups;
constexpr int kMaxZones = 8;
constexpr int kMaxRoutePoints = 256;
void Reset( int round );			// a new round (tf_bot_team::ResetBoard) or a new map
void Frame( const tf_bot::MissionFacts &f );	// a Live hostage round: once per round, retried every 0.5 s while the search budget is busy
bool Ready( void );				// the routes of this round are decided (found or not)
int Groups( void );				// the hostage groups (the hostages' positions when the round went live)
bool GroupCentre( int group, float out[3] );
int GroupOf( int hostageEnt );			// the group of a hostage entity, -1 none
int ZoneOf( int group );			// the nearest rescue zone the group's route 1 reaches, -1 none
int RouteCount( int group );			// 0 .. tf_bot_flank::kMaxCandidates (P15cx.2: the candidates; 0 .. 3 with tf_dev_sf_old 1)
int RoutePoints( int group, int route, float ( *out )[3], int cap );	// the route's node floor points, from the hostages to the zone (count written)
float RouteLength( int group, int route );	// u
int ZoneEntrances( int zone, float ( *out )[3], int cap );	// the merged entrances of a zone (the escort routes 15 m before it)
// P15cx.2 (H153): a long hall is a straight stretch of an escort route with a clear line of sight of at least 40 m (measured when the routes are found, cached by the route geometry)
struct Hall { int from, to; float lenU; Vector nearEnd, farEnd; };		// from / to: route point indices (from < to, the direction hostages -> zone); nearEnd = pts[from], farEnd = pts[to]
int Halls( int group, int route, Hall *out, int cap );
int HallCount( void );				// the halls of every route of every group (0 when the routes are not ready)
bool RouteMiddle( int group, int route, float out[3] );	// the point half way along the route
int GroupCell( int group );			// P15cx.2 (H158): the 128 u cell of the group's centre (the route-record key)
int RouteCells( int group, int route, int *out, int cap );	// the middle cells of the route (every 4th node without the first and last 15 m, at most tf_bot_route_learn::kMaxCells)
int RoutesReaching( int zone );			// the routes (all groups) that end in that zone
// zones within kZoneClusterU of each other (single link) are one place to hold (cs_assault has 8 fallback zones, one per spawn point): the holders are counted and dealt per cluster
constexpr float kZoneClusterU = 15.0f * 39.37f;
int ZoneClusters( void );			// the number of zone clusters (0 without a zone)
int ZoneRep( int zone );			// the zone a holder of this zone's cluster holds: the cluster's zone with the most routes (ties: the lower index)
int ClusterRoutes( int rep );			// the routes reaching any zone of the cluster of rep
}
