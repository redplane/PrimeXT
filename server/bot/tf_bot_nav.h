/*
tf_bot_nav.h - Tactical Force P15o: what a bot needs from the waypoint graph (the P14b navigation core, kAbilityPlayerLike)
Phase A: the connected parts of the graph and the roam candidates. The site table (bomb sites from waypoints) is phase C.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "nav/tf_nav_graph.h"
#include "bot/tf_bot_goals.h"

namespace tf_bot_nav
{
constexpr tf_nav::AbilityMask kMask = tf_nav::kAbilityPlayerLike;
void LevelInit( void );				// after tf_nav_world::LevelInit: forget the cached parts; one "TFBOT nav=none" line when the map has no waypoint file
bool Available( void );				// the map has a loaded graph with at least one node
// P15cf.1: the graph node a bot walks to for a spot the straight hull probe does not reach (a dropped C4 on a crate or a ledge edge): the nearest one the probe reaches,
// else the nearest allowed node within `slack` u of the point (no probe); -1 = off the graph
int NodeNearPoint( const Vector &at, float slack, edict_t *agent );
int Component( int node );			// the strongly connected part of the node for kMask, -1 = none
// the nodes in the same part as `from`, with their distance from `feet` (at most max); returns the count
int Gather( int from, const Vector &feet, tf_bot::RoamCandidate *out, int max );
}
