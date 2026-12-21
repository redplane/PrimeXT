/*
tf_navmesh_spots.cpp - Tactical Force P15cb.3: tactical spots of the generated navigation mesh (see the header)
Original Tactical Force code; no ReGameDLL_CS, CS SDK or Source SDK code is used.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_navmesh_spots.h"
#include <algorithm>
#include <math.h>

using namespace tf_nav;
using namespace tf_navmesh;

namespace tf_navmesh_spots
{
Vec3 Direction( int i )
{
	static const float k = 0.70710678f;
	static const float dx[kDirs] = { 1, k, 0, -k, -1, -k, 0, k };
	static const float dy[kDirs] = { 0, k, 1, k, 0, -k, -1, -k };
	i &= kDirs - 1;
	return MakeVec3( dx[i], dy[i], 0.0f );
}

int Candidates( const Area &a, Vec3 *out, int max, const SpotParams &p )
{
	const float w = a.hi.x - a.lo.x, h = a.hi.y - a.lo.y;
	const float ix = std::min( p.inset, w * 0.5f ), iy = std::min( p.inset, h * 0.5f );
	const float x0 = a.lo.x + ix, x1 = a.hi.x - ix, y0 = a.lo.y + iy, y1 = a.hi.y - iy;
	const float xm = ( a.lo.x + a.hi.x ) * 0.5f, ym = ( a.lo.y + a.hi.y ) * 0.5f;
	const float px[kMaxCandidates] = { x0, x1, x1, x0, xm, x1, xm, x0, xm };
	const float py[kMaxCandidates] = { y0, y0, y1, y1, y0, ym, y1, ym, ym };
	const int n = std::min( std::min( w, h ) >= p.centreMinSide ? kMaxCandidates : kMaxCandidates - 1, max );
	int count = 0;
	for( int i = 0; i < n; i++ )
	{
		bool dup = false;
		for( int j = 0; j < count && !dup; j++ )
			dup = fabsf( out[j].x - px[i] ) < 4.0f && fabsf( out[j].y - py[i] ) < 4.0f;
		if( dup ) continue;
		out[count++] = MakeVec3( px[i], py[i], AreaFloorZ( a, px[i], py[i] ));
	}
	return count;
}

Look Classify( const float viewLen[kDirs], const SpotParams &p )
{
	Look l = { 0, 0, 0.0f };
	bool blocked[kDirs];
	int open = 0;
	for( int i = 0; i < kDirs; i++ )
	{
		blocked[i] = viewLen[i] < p.coverReach;
		if( blocked[i] ) l.blocked++;
		if( viewLen[i] > l.longest ) l.longest = viewLen[i];
		if( viewLen[i] >= p.sniperMin ) open++;
	}
	bool adjacent = false;
	for( int i = 0; i < kDirs && !adjacent; i++ )
		adjacent = blocked[i] && blocked[( i + 1 ) % kDirs];
	if( l.blocked >= p.minBlocked && adjacent )
	{
		l.flags = kSpotCover;
		if( open >= 1 )
		{
			l.flags |= kSpotSniper;
			if( open >= 2 || l.longest >= p.idealMin ) l.flags |= kSpotIdealSniper;
		}
	}
	else if( l.blocked <= 1 && open >= 1 )
		l.flags = kSpotExposed;
	return l;
}

bool Evaluate( const Vec3 &fp, bool crouch, const tf_navmesh_gen::IWorldQuery &w, const SpotParams &p, Scored &out )
{
	const tf_navmesh_gen::Hull hull = crouch ? tf_navmesh_gen::Hull::Crouch : tf_navmesh_gen::Hull::Stand;
	const Vec3 centre = MakeVec3( fp.x, fp.y, fp.z + ( crouch ? 18.0f : 36.0f ) + 1.0f );
	const tf_navmesh_gen::HullTrace t = w.Trace( centre, centre, hull );
	out.pos = fp;
	out.look = Look();
	out.look.flags = 0; out.look.blocked = 0; out.look.longest = 0.0f;
	if( t.startSolid || t.allSolid )
		return false;
	const Vec3 eye = MakeVec3( fp.x, fp.y, fp.z + ( crouch ? p.eyeCrouch : p.eyeStand ));
	float len[kDirs];
	for( int i = 0; i < kDirs; i++ )
		len[i] = w.LineLength( eye, Direction( i ), p.viewMax );
	out.look = Classify( len, p );
	return true;
}

void Spacing::Add( const Vec3 &p )
{
	m_cells.insert( std::make_pair( Key( (int)floorf( p.x / 64.0f ), (int)floorf( p.y / 64.0f )), p ));
}

bool Spacing::Near( const Vec3 &p, float r ) const
{
	const int cx = (int)floorf( p.x / 64.0f ), cy = (int)floorf( p.y / 64.0f );
	const int span = (int)ceilf( r / 64.0f );
	for( int x = cx - span; x <= cx + span; x++ )
		for( int y = cy - span; y <= cy + span; y++ )
		{
			const auto range = m_cells.equal_range( Key( x, y ));
			for( auto it = range.first; it != range.second; ++it )
			{
				const float dx = it->second.x - p.x, dy = it->second.y - p.y;
				if( dx * dx + dy * dy < r * r && fabsf( it->second.z - p.z ) < 96.0f ) return true;
			}
		}
	return false;
}

void Select( const Scored *c, int n, const SpotParams &p, Spacing &taken, uint32_t area, std::vector<Spot> &out )
{
	int order[kMaxCandidates];
	int m = 0;
	for( int i = 0; i < n && m < kMaxCandidates; i++ )
		if( c[i].look.flags & kSpotCover ) order[m++] = i;
	auto score = [&]( int i ) {
		const uint8_t f = c[i].look.flags;
		return c[i].look.blocked * 16 + ( f & kSpotIdealSniper ? 8 : ( f & kSpotSniper ? 4 : 0 ));
	};
	std::stable_sort( order, order + m, [&]( int a, int b ) { return score( a ) > score( b ); } );
	int kept = 0;
	for( int k = 0; k < m && kept < p.maxCoverPerArea; k++ )
	{
		const Scored &s = c[order[k]];
		if( taken.Near( s.pos, p.minSpacing )) continue;
		Spot sp = { s.pos, s.look.flags, area };
		out.push_back( sp );
		taken.Add( s.pos );
		kept++;
	}
	if( kept == 0 )
	{
		int best = -1;
		for( int i = 0; i < n; i++ )
			if( c[i].look.flags == kSpotExposed && ( best < 0 || c[i].look.longest > c[best].look.longest )) best = i;
		if( best >= 0 )
		{
			Spot sp = { c[best].pos, (uint8_t)kSpotExposed, area };
			out.push_back( sp );
		}
	}
}

int SpotsForArea( Mesh &m, int area, const tf_navmesh_gen::IWorldQuery &w, const SpotParams &p, Spacing *taken )
{
	Area &a = m.areas[area];
	a.firstSpot = (uint32_t)m.spots.size();
	a.spotCount = 0;
	if( a.attrs & kAreaWater ) return 0;
	Spacing local;
	if( !taken )
	{
		for( const Spot &s : m.spots ) if( s.flags & kSpotCover ) local.Add( s.pos );
		taken = &local;
	}
	Vec3 pts[kMaxCandidates];
	Scored sc[kMaxCandidates];
	const int n = Candidates( a, pts, kMaxCandidates, p );
	int ns = 0;
	for( int i = 0; i < n; i++ )
		if( Evaluate( pts[i], ( a.attrs & kAreaCrouch ) != 0, w, p, sc[ns] )) ns++;
	Select( sc, ns, p, *taken, (uint32_t)area, m.spots );
	a.spotCount = (uint32_t)m.spots.size() - a.firstSpot;
	return (int)a.spotCount;
}
}
