/*
tf_nav_debug.cpp - Tactical Force P14b: tf_nav_show and path drawing with TE_BEAMPOINTS to the listen-server host (test build only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons.h"
#include "tf_build.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_debug.h"
#include <vector>
#include <algorithm>

extern cvar_t tf_nav_show;
extern cvar_t tf_nav_show_radius;

using namespace tf_nav;

namespace
{
struct Seg { Vector a, b; int r, g, bl, width; };

const int kBeamsPerTick = 32;
const float kTick = 0.2f;			// s between batches
const float kRebuild = 1.0f;		// s between rebuilds of the node list
const float kPathLife = 10.0f;

std::vector<Seg> g_show, g_path;
size_t g_showCursor = 0, g_pathCursor = 0;
float g_nextTick = 0.0f, g_nextRebuild = 0.0f, g_pathUntil = 0.0f;

edict_t *Host( void )
{
	if( IS_DEDICATED_SERVER())
		return nullptr;
	edict_t *e = INDEXENT( 1 );
	return ( !FNullEnt( e ) && ( e->v.flags & FL_CLIENT )) ? e : nullptr;
}

void Beam( edict_t *host, const Seg &s )
{
	MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, nullptr, host );
		WRITE_BYTE( TE_BEAMPOINTS );
		WRITE_COORD( s.a.x ); WRITE_COORD( s.a.y ); WRITE_COORD( s.a.z );
		WRITE_COORD( s.b.x ); WRITE_COORD( s.b.y ); WRITE_COORD( s.b.z );
		WRITE_SHORT( g_sModelIndexLaser );
		WRITE_BYTE( 0 );		// frame start
		WRITE_BYTE( 10 );		// framerate
		WRITE_BYTE( 12 );		// life (0.1 s units)
		WRITE_BYTE( s.width );
		WRITE_BYTE( 0 );		// noise
		WRITE_BYTE( s.r ); WRITE_BYTE( s.g ); WRITE_BYTE( s.bl );
		WRITE_BYTE( 255 );		// brightness
		WRITE_BYTE( 10 );		// speed
	MESSAGE_END();
}

void Send( edict_t *host, const std::vector<Seg> &list, size_t &cursor )
{
	if( list.empty())
		return;
	for( int i = 0; i < kBeamsPerTick; i++ )
	{
		if( cursor >= list.size())
			cursor = 0;
		Beam( host, list[cursor++] );
	}
}

Vector P( const tf_nav::Vec3 &v, float up ) { return Vector( v.x, v.y, v.z + up ); }

void BuildShow( edict_t *host, int level, float radius )
{
	g_show.clear();
	const Graph &g = tf_nav_world::Graph();
	const tf_nav::Vec3 me = tf_nav_world::FromVector( host->v.origin );
	std::vector<std::pair<float, int>> nearList;
	for( int i = 0; i < g.Count(); i++ )
	{
		const float d = Dist3( me, g.At( i ).floor );
		if( d <= radius )
			nearList.push_back( { d, i } );
	}
	std::sort( nearList.begin(), nearList.end());
	if( nearList.size() > 160 )
		nearList.resize( 160 );
	for( const auto &pr : nearList )
	{
		const int i = pr.second;
		const Node &n = g.At( i );
		int r = 0, gr = 255, b = 0;
		if( level >= 2 )
		{
			if( n.flags & kNodeCrouch ) { r = 255; gr = 255; b = 0; }
			else if( n.flags & kNodeCamp ) { r = 0; gr = 0; b = 255; }
			else if( n.flags & kNodeLadder ) { r = 0; gr = 255; b = 255; }
			else if( n.flags & kNodeGoal ) { r = 255; gr = 128; b = 0; }
		}
		g_show.push_back( { P( n.floor, 0 ), P( n.floor, 24 ), r, gr, b, 20 } );
		for( int s = 0; s < n.linkCount; s++ )
		{
			const Link &l = n.links[s];
			const Node &o = g.At( l.to );
			bool twoWay = false;
			for( int k = 0; k < o.linkCount; k++ )
				if( o.links[k].to == i )
					twoWay = true;
			if( twoWay && l.to < i )
				continue;			// a two-way link is drawn once
			int lr = 0, lg = 255, lb = 0;
			tf_nav::Blocker blk;
			if( level >= 2 )
			{
				if( tf_nav_world::LinkBlockedForAny( i, s )) { lr = 255; lg = 255; lb = 255; }
				else if( tf_nav_world::Blockers().Get( i, s, blk )) { lr = 255; lg = 128; lb = 0; }		// P14g: orange = only a breakable blocks it
				else if( l.flags & ( kLinkJump | kLinkDouble )) { lr = 255; lg = 0; lb = 0; }
				else if(( n.flags | o.flags ) & kNodeCrouch ) { lr = 255; lg = 255; lb = 0; }
			}
			const Vector a = P( n.floor, 12 ), bb = P( o.floor, 12 );
			Vector end = bb;
			if( !twoWay )
				end = a + ( bb - a ) * 0.5f;		// one-way links are drawn half length
			g_show.push_back( { a, end, lr, lg, lb, 6 } );
		}
	}
}
}

namespace tf_nav_draw
{
void SetPath( const tf_nav::Path &p, float now )
{
	g_path.clear();
	g_pathCursor = 0;
	const Graph &g = tf_nav_world::Graph();
	for( int i = 0; i + 1 < p.count; i++ )
		g_path.push_back( { P( g.At( p.nodes[i] ).floor, 8 ), P( g.At( p.nodes[i + 1] ).floor, 8 ), 255, 0, 255, 14 } );
	g_pathUntil = now + kPathLife;
}

void Frame( void )
{
	const float now = gpGlobals->time;
	if( now < g_nextTick )
		return;
	g_nextTick = now + kTick;
	edict_t *host = Host();
	if( !host || !tf_nav_world::Loaded())
		return;
	if( now < g_pathUntil )
		Send( host, g_path, g_pathCursor );
	const int level = tf_build::DebugLevel( &tf_nav_show );
	if( level <= 0 )
	{
		g_show.clear();
		return;
	}
	if( now >= g_nextRebuild )
	{
		g_nextRebuild = now + kRebuild;
		float radius = tf_nav_show_radius.value;
		radius = radius < 100.0f ? 100.0f : ( radius > 4096.0f ? 4096.0f : radius );
		BuildShow( host, level, radius );
	}
	Send( host, g_show, g_showCursor );
}
}

#endif // TF_DEV_TESTS
