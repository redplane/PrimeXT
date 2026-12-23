/*
tf_bot_nav.cpp - Tactical Force P15o: the bot's view of the waypoint graph (see tf_bot_nav.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_steer.h"
#include <vector>

namespace
{
std::vector<int> g_comp;
bool g_compValid = false;

void Build( void )
{
	g_comp.clear();
	if( !tf_nav_world::Loaded())
		return;			// P15cb.4: not an empty answer cached as valid: the parts are built when a graph exists
	tf_nav_world::Graph().Components( tf_bot_nav::kMask, g_comp );
	g_compValid = true;
}
}

int tf_bot_nav::NodeNearPoint( const Vector &at, float slack, edict_t *agent )
{
	const int n = tf_nav_world::NearestReachableNode( at, kMask, agent );
	if( n >= 0 )
		return n;
	int cand[1];
	return tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( at ), kMask, slack, cand, 1 ) > 0 ? cand[0] : -1;
}

void tf_bot_nav::LevelInit( void )
{
	g_comp.clear();
	g_compValid = false;
	switch( tf_bot::NavStatusFor( Available(), tf_nav_world::Building()))
	{
	case tf_bot::NavStatus::Ready:
		ALERT( at_console, "TFBOT nav=ready map=%s source=%s nodes=%d\n", STRING( gpGlobals->mapname ), tf_nav_source::Name( tf_nav_world::Source()), tf_nav_world::Graph().Count());
		break;
	case tf_bot::NavStatus::Building:
		ALERT( at_console, "TFBOT nav=building map=%s (bots hold until the mesh is ready)\n", STRING( gpGlobals->mapname ));
		break;
	case tf_bot::NavStatus::None:
		ALERT( at_console, "TFBOT nav=none map=%s (bots hold position)\n", STRING( gpGlobals->mapname ));
		break;
	}
}

bool tf_bot_nav::Available( void )
{
	return tf_nav_world::Loaded() && tf_nav_world::Graph().Count() > 0;
}

int tf_bot_nav::Component( int node )
{
	if( !g_compValid )
		Build();
	return node >= 0 && node < (int)g_comp.size() ? g_comp[node] : -1;
}

int tf_bot_nav::Gather( int from, const Vector &feet, tf_bot::RoamCandidate *out, int max )
{
	const int c = Component( from );
	if( c < 0 )
		return 0;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const tf_nav::Vec3 f = tf_nav_world::FromVector( feet );
	int n = 0;
	for( int i = 0; i < g.Count() && n < max; i++ )
	{
		if( Component( i ) != c )
			continue;
		const tf_nav::Node &nd = g.At( i );
		out[n].node = i;
		out[n].dist = tf_nav::Dist3( nd.floor, f );
		out[n].goalFlag = ( nd.flags & tf_nav::kNodeGoal ) != 0;
		out[n].campFlag = ( nd.flags & tf_nav::kNodeCamp ) != 0;
		out[n].pos = nd.floor;
		n++;
	}
	return n;
}
