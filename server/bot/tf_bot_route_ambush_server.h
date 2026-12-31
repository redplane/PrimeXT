/*
tf_bot_route_ambush_server.h - Tactical Force P15cx.3 (H141, H155, H158): the ambush spots of the Rebel bots on the routes Special Force take (server side; the pure rules are game_shared/bot/tf_bot_route_ambush.h)
The routes watched: every candidate escort route (tf_bot_escort_routes, up to 5 per hostage group) and, on a map where Special Force keep their own spawns, the routes from their spawn to each hostage group.
Per route the spots are built once per round: graph nodes 3-12 m from the route, scored by the pure rule (sight down the route toward where Special Force come from, distance to the hostages, the zones).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"

namespace tf_bot_route_ambush_server
{
constexpr int kMaxRoutes = 48;
struct Spot { int node; Vector pos; Vector look; float sightU; float distU; float score; bool preferred; bool cover; };
void Reset( int round );
// called every 0.5 s by the team until true: gathers the routes, searches the approach routes, builds a few routes' spots per call. true = every route is done (found or not)
bool Build( void );
bool Ready( void );
int RouteCount( void );
bool RouteInfo( int route, bool &approach, int &group, int &cand, float &weight, float &lenU );
int RoutePoints( int route, float ( *out )[3], int cap );
int UsableSpots( int route );
int PreferredSpots( int route );
// the best free spot of the route (one of the best three at random), not within kSpreadU of a spot a mate holds; false none
bool TakeSpot( int slot, int route, Spot &out );
bool SpotOfSlot( int slot, Spot &out );		// the spot the slot holds
int SpotOf( int slot );				// the route the slot holds a spot on, -1 none
void Release( int slot );
int AmbushersOn( int route );
int TotalSpots( void );				// usable spots of every route
}
