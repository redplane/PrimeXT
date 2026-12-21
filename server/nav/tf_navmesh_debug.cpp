/*
tf_navmesh_debug.cpp - Tactical Force P15cb.2: tf_dev_navmesh_show (test build only)
tf_dev_navmesh_show 1 draws the area outlines near the listen-server host (green walk, yellow crouch, blue water, red bomb site, orange VIP zone,
white rescue), 2 adds the connections (jump-up red, drop purple, ladder cyan), 3 the outlines and the spots (cover green, sniper blue, ideal sniper cyan, exposed grey). The compiled graph is still shown by tf_nav_show.
Original Tactical Force code.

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
#include "nav/tf_navmesh_world.h"
#include "nav/tf_navmesh_debug.h"
#include <vector>
#include <algorithm>

extern cvar_t tf_dev_navmesh_show;
extern cvar_t tf_nav_show_radius;

using namespace tf_navmesh;

namespace
{
struct Seg { Vector a, b; int r, g, b2, width; };

const int kBeamsPerTick = 48;
const float kTick = 0.2f;
const float kRebuild = 1.0f;
const int kMaxAreasDrawn = 120;

std::vector<Seg> g_segs;
size_t g_cursor = 0;
float g_nextTick = 0.0f, g_nextRebuild = 0.0f;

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
		WRITE_BYTE( 0 );
		WRITE_BYTE( 10 );
		WRITE_BYTE( 12 );
		WRITE_BYTE( s.width );
		WRITE_BYTE( 0 );
		WRITE_BYTE( s.r ); WRITE_BYTE( s.g ); WRITE_BYTE( s.b2 );
		WRITE_BYTE( 255 );
		WRITE_BYTE( 10 );
	MESSAGE_END();
}

void Colour( const Area &a, int &r, int &g, int &b )
{
	r = 0; g = 255; b = 0;
	if( a.attrs & kAreaCrouch ) { r = 255; g = 255; b = 0; }
	if( a.attrs & kAreaWater ) { r = 0; g = 128; b = 255; }
	if( a.attrs & kAreaRescue ) { r = 255; g = 255; b = 255; }
	if( a.attrs & kAreaVipZone ) { r = 255; g = 128; b = 0; }
	if( a.attrs & kAreaBombSite ) { r = 255; g = 0; b = 0; }
}

void Build( edict_t *host, int level, float radius )
{
	g_segs.clear();
	const Mesh &m = tf_navmesh_world::CurrentMesh();
	std::vector<std::pair<float, int>> nearList;
	for( size_t i = 0; i < m.areas.size(); i++ )
	{
		const Area &a = m.areas[i];
		const tf_nav::Vec3 c = AreaCentre( a );
		const float d = sqrtf(( c.x - host->v.origin.x ) * ( c.x - host->v.origin.x ) + ( c.y - host->v.origin.y ) * ( c.y - host->v.origin.y ));
		if( d <= radius )
			nearList.push_back( { d, (int)i } );
	}
	std::sort( nearList.begin(), nearList.end());
	if( (int)nearList.size() > kMaxAreasDrawn )
		nearList.resize( kMaxAreasDrawn );
	for( const auto &pr : nearList )
	{
		const Area &a = m.areas[pr.second];
		int r, g, b;
		Colour( a, r, g, b );
		const float up = 4.0f;
		const Vector nw( a.lo.x, a.hi.y, a.z[0] + up ), ne( a.hi.x, a.hi.y, a.z[1] + up ), se( a.hi.x, a.lo.y, a.z[2] + up ), sw( a.lo.x, a.lo.y, a.z[3] + up );
		g_segs.push_back( { nw, ne, r, g, b, 8 } );
		g_segs.push_back( { ne, se, r, g, b, 8 } );
		g_segs.push_back( { se, sw, r, g, b, 8 } );
		g_segs.push_back( { sw, nw, r, g, b, 8 } );
		if( level == 3 )
		{
			// P15cb.3: the spots of the area: a post and a cross; cover green, sniper blue, ideal sniper cyan, exposed grey
			for( uint32_t k = 0; k < a.spotCount; k++ )
			{
				const Spot &sp = m.spots[a.firstSpot + k];
				int sr = 0, sg = 255, sb = 0;
				if( sp.flags & kSpotIdealSniper ) { sr = 0; sg = 255; sb = 255; }
				else if( sp.flags & kSpotSniper ) { sr = 0; sg = 64; sb = 255; }
				else if( !( sp.flags & kSpotCover )) { sr = 128; sg = 128; sb = 128; }
				const Vector f( sp.pos.x, sp.pos.y, sp.pos.z + 2.0f );
				g_segs.push_back( { f, f + Vector( 0, 0, 72 ), sr, sg, sb, 12 } );
				g_segs.push_back( { f + Vector( -20, 0, 4 ), f + Vector( 20, 0, 4 ), sr, sg, sb, 12 } );
				g_segs.push_back( { f + Vector( 0, -20, 4 ), f + Vector( 0, 20, 4 ), sr, sg, sb, 12 } );
			}
		}
		if( level != 2 )
			continue;
		const tf_nav::Vec3 ca = AreaCentre( a );
		for( uint32_t k = 0; k < a.connCount; k++ )
		{
			const Connection &c = m.conns[a.firstConn + k];
			const Area &o = m.areas[c.to];
			const tf_nav::Vec3 co = AreaCentre( o );
			if( c.kind == ConnKind::Walk && c.to < (uint32_t)pr.second )
				continue;
			int lr = 0, lg = 200, lb = 0;
			if( c.kind == ConnKind::JumpUp ) { lr = 255; lg = 0; lb = 0; }
			else if( c.kind == ConnKind::Drop ) { lr = 200; lg = 0; lb = 255; }
			else if( c.kind == ConnKind::Ladder ) { lr = 0; lg = 255; lb = 255; }
			else if( c.kind == ConnKind::CrouchJump ) { lr = 255; lg = 128; lb = 0; }
			const Vector from( ca.x, ca.y, ca.z + 10.0f );
			Vector to( co.x, co.y, co.z + 10.0f );
			if( c.kind != ConnKind::Walk )
				to = from + ( to - from ) * 0.5f;		// a one-way link is drawn half length
			g_segs.push_back( { from, to, lr, lg, lb, 5 } );
		}
	}
	g_cursor = 0;
}
}

namespace tf_navmesh_draw
{
void Frame( void )
{
	const int level = (int)tf_dev_navmesh_show.value;
	if( level <= 0 )
		return;
	edict_t *host = Host();
	if( !host || tf_navmesh_world::CurrentMesh().areas.empty())
		return;
	if( gpGlobals->time >= g_nextRebuild )
	{
		g_nextRebuild = gpGlobals->time + kRebuild;
		float radius = tf_nav_show_radius.value;
		radius = radius < 100.0f ? 100.0f : ( radius > 4096.0f ? 4096.0f : radius );
		Build( host, level, radius );
	}
	if( gpGlobals->time < g_nextTick || g_segs.empty())
		return;
	g_nextTick = gpGlobals->time + kTick;
	for( int i = 0; i < kBeamsPerTick; i++ )
	{
		if( g_cursor >= g_segs.size())
			g_cursor = 0;
		Beam( host, g_segs[g_cursor++] );
	}
}
}

#endif
