/*
tf_navmesh_gen.cpp - Tactical Force P15cb.2: the navigation mesh generator (engine-free)
Original Tactical Force code (see tf_navmesh_gen.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_navmesh_gen.h"
#include "tf_navmesh_spots.h"
#include <algorithm>
#include <map>
#include <math.h>

using namespace tf_nav;
using namespace tf_navmesh;

namespace tf_navmesh_gen
{
namespace
{
const float kSameFloor = 9.0f;				// two floors closer than this at one grid cell are one sample
const float kSlopeMidTolerance = 4.5f;		// a walkable slope: the floor half way is within this of the straight line
const float kLadderReach = 48.0f;			// u from a ladder box to the area at its foot or top
const float kLadderBottomSlack = 30.0f, kLadderTopSlack = 40.0f;
const float kSeedSearchDrop = 256.0f;
const int kDx[4] = { 1, 0, -1, 0 }, kDy[4] = { 0, 1, 0, -1 };

uint64_t CellKey( int ix, int iy )
{
	return ( (uint64_t)(uint32_t)( ix + 0x40000 ) << 32 ) | (uint32_t)( iy + 0x40000 );
}

float Centre( bool crouch ) { return crouch ? kCrouchOffset : kStandOffset; }

bool InBox( const Box &b, float x, float y, float z )
{
	return x >= b.mins.x && x <= b.maxs.x && y >= b.mins.y && y <= b.maxs.y && z >= b.mins.z && z <= b.maxs.z;
}
}

Params ParamsFromMovevars( float stepsize, float gravity )
{
	const float g = gravity > 1.0f ? gravity : 800.0f;
	Params p = {};
	p.sampleStep = 24.0f;
	p.stepHeight = stepsize > 1.0f ? stepsize : 18.0f;
	p.jumpUp = floorf( 45.0f * 800.0f / g - 4.0f );
	p.maxDrop = floorf( 580.0f * 580.0f / ( 2.0f * g ) - 10.0f );
	p.minNormalZ = 0.7f;
	p.standHeight = 72.0f;
	p.crouchHeight = 36.0f;
	p.halfWidth = 16.0f;
	p.maxAreaSamples = 16;
	p.crouchJumpUp = p.jumpUp + ( p.standHeight - p.crouchHeight ) * 0.5f;		// a duck in the air lifts the feet by the difference of the two hull centres: 18 u
	return p;
}

const char *PhaseName( Phase p )
{
	switch( p )
	{
	case Phase::Seed: return "seed";
	case Phase::Sample: return "sample";
	case Phase::Merge: return "merge";
	case Phase::Connect: return "connect";
	case Phase::Ladders: return "ladders";
	case Phase::Zones: return "zones";
	case Phase::Spots: return "spots";
	case Phase::Done: return "done";
	case Phase::Failed: return "failed";
	}
	return "?";
}

Job::Job() : m_p(), m_w( nullptr ), m_clock( nullptr ), m_phase( Phase::Failed ), m_why( FailWhy::None ), m_progress( 0.0f ), m_cursor( 0 ),
	m_entered( false ), m_ox( 0.0f ), m_oy( 0.0f ), m_head( 0 ), m_seedsUsed( 0 ), m_truncated( 0 ), m_spotSeconds( 0.0 )
{
}

void Job::SetPhase( Phase p )
{
	m_phase = p;
	m_cursor = 0;
	m_entered = false;
}

void Job::SetProgress( float start, float weight, float frac )
{
	if( frac < 0.0f ) frac = 0.0f;
	if( frac > 1.0f ) frac = 1.0f;
	const float v = start + weight * frac;
	if( v > m_progress ) m_progress = v;
}

void Job::Begin( const Params &p, const IWorldQuery &w, const IClock &c )
{
	m_p = p;
	m_w = &w;
	m_clock = &c;
	m_why = FailWhy::None;
	m_progress = 0.0f;
	m_samples.clear();
	m_cells.clear();
	m_order.clear();
	m_areaCells.clear();
	m_areaFirst.clear();
	m_areaCount.clear();
	m_head = 0;
	m_seedsUsed = m_truncated = 0;
	m_spot.reset();
	m_spotSeconds = 0.0;
	m_mesh.Clear();

	m_seeds.resize( kMaxSeeds );
	m_seeds.resize( (size_t)std::max( 0, w.Seeds( m_seeds.data(), kMaxSeeds )));
	m_hazards.resize( kMaxHazards );
	m_hazards.resize( (size_t)std::max( 0, w.Hazards( m_hazards.data(), kMaxHazards )));
	m_ladderBoxes.resize( kMaxLadderBoxes );
	m_ladderBoxes.resize( (size_t)std::max( 0, w.Ladders( m_ladderBoxes.data(), kMaxLadderBoxes )));
	m_zones.resize( kMaxZones );
	m_zones.resize( (size_t)std::max( 0, w.Zones( m_zones.data(), kMaxZones )));
	m_ox = m_seeds.empty() ? 0.0f : floorf( m_seeds[0].x );
	m_oy = m_seeds.empty() ? 0.0f : floorf( m_seeds[0].y );
	if( m_seeds.empty())
	{
		m_why = FailWhy::NoSeed;
		SetPhase( Phase::Failed );
		return;
	}
	SetPhase( Phase::Seed );
}

void Job::Abort( void )
{
	m_samples.clear();
	m_cells.clear();
	m_order.clear();
	m_areaCells.clear();
	m_areaFirst.clear();
	m_areaCount.clear();
	m_spot.reset();
	m_mesh.Clear();
	m_why = FailWhy::None;
	SetPhase( Phase::Failed );
}

Status Job::Step( double budget )
{
	if( m_phase == Phase::Done ) return Status::Done;
	if( m_phase == Phase::Failed || !m_w || !m_clock ) return Status::Failed;
	const double start = m_clock->Seconds();
	do
	{
		Unit();
		if( m_phase == Phase::Done ) return Status::Done;
		if( m_phase == Phase::Failed ) return Status::Failed;
	} while( m_clock->Seconds() - start < budget );
	return Status::Running;
}

void Job::Unit( void )
{
	switch( m_phase )
	{
	case Phase::Seed: UnitSeed(); break;
	case Phase::Sample: UnitSample(); break;
	case Phase::Merge: UnitMerge(); break;
	case Phase::Connect: UnitConnect(); break;
	case Phase::Ladders: UnitLadders(); break;
	case Phase::Zones: UnitZones(); break;
	case Phase::Spots: UnitSpots(); break;
	default: break;
	}
}

int Job::FindSample( int ix, int iy, float z ) const
{
	int best = -1;
	float bestD = kSameFloor;
	const auto r = m_cells.equal_range( CellKey( ix, iy ));
	for( auto it = r.first; it != r.second; ++it )
	{
		const float d = fabsf( m_samples[it->second].z - z );
		if( d < bestD || ( d == bestD && best >= 0 && it->second < best ))
		{
			bestD = d;
			best = it->second;
		}
	}
	return best;
}

int Job::AddSample( int ix, int iy, float z, uint8_t flags )
{
	if( (int)m_samples.size() >= kMaxSamples )
	{
		m_truncated++;
		return -1;
	}
	Sample s = {};
	s.ix = ix; s.iy = iy; s.z = z; s.flags = flags; s.area = -1;
	for( int d = 0; d < 4; d++ ) s.to[d] = -1;
	m_samples.push_back( s );
	m_cells.insert( std::make_pair( CellKey( ix, iy ), (int)m_samples.size() - 1 ));
	return (int)m_samples.size() - 1;
}

// The floor under (x, y): the crouched hull is dropped from fromZ + lift (the first lift that does not start in a wall) down to lowZ.
// Rejects floors steeper than minNormalZ, lava, slime and damaging trigger_hurt boxes; reports whether the standing hull fits and water.
bool Job::FindFloor( float x, float y, float fromZ, float lowZ, const float *lifts, int nLifts, Floor &out ) const
{
	const float cc = Centre( true );
	HullTrace tr = {};
	bool found = false;
	for( int i = 0; i < nLifts && !found; i++ )
	{
		const float top = fromZ + lifts[i];
		if( top <= lowZ )
			continue;
		tr = m_w->Trace( MakeVec3( x, y, top + cc ), MakeVec3( x, y, lowZ + cc ), Hull::Crouch );
		if( tr.startSolid || tr.allSolid )
			continue;
		if( tr.fraction >= 1.0f )
			return false;			// nothing to stand on within the drop
		found = true;
	}
	if( !found || tr.normal.z < m_p.minNormalZ )
		return false;
	const float z = tr.end.z - cc;
	const Contents c = m_w->PointContents( MakeVec3( x, y, z + 1.0f ));
	if( c == Contents::Lava || c == Contents::Slime )
		return false;
	for( const Box &b : m_hazards )
		if( InBox( b, x, y, z + 1.0f ) || InBox( b, x, y, z + 36.0f ))
			return false;
	out.z = z;
	out.normal = tr.normal;
	out.flags = 0;
	const Vec3 centre = MakeVec3( x, y, z + Centre( false ));
	const HullTrace fit = m_w->Trace( centre, centre, Hull::Stand );
	if( fit.startSolid || fit.allSolid )
		out.flags |= kSCrouch;
	if( m_w->PointContents( MakeVec3( x, y, z + 8.0f )) == Contents::Water )
		out.flags |= kSWater;
	return true;
}

// the hull moves from (x0, y0) to (x1, y1) with its feet at bottomZ
bool Job::MoveClear( float x0, float y0, float x1, float y1, float bottomZ, bool crouch ) const
{
	const float c = Centre( crouch );
	const HullTrace tr = m_w->Trace( MakeVec3( x0, y0, bottomZ + c ), MakeVec3( x1, y1, bottomZ + c ), crouch ? Hull::Crouch : Hull::Stand );
	return !tr.startSolid && !tr.allSolid && tr.fraction >= 1.0f;
}

void Job::UnitSeed( void )
{
	if( m_cursor >= m_seeds.size())
	{
		if( m_samples.empty())
		{
			m_why = FailWhy::NoSeed;
			SetPhase( Phase::Failed );
			return;
		}
		SetPhase( Phase::Sample );
		return;
	}
	const Vec3 sd = m_seeds[m_cursor++];
	SetProgress( 0.0f, 0.02f, (float)m_cursor / (float)m_seeds.size());
	const float lifts[1] = { 0.0f };
	Floor ref;
	if( !FindFloor( sd.x, sd.y, sd.z, sd.z - kSeedSearchDrop, lifts, 1, ref ))
		return;
	const int cx = (int)floorf(( sd.x - m_ox ) / m_p.sampleStep + 0.5f), cy = (int)floorf(( sd.y - m_oy ) / m_p.sampleStep + 0.5f);
	const float low[3] = { m_p.jumpUp + 2.0f, m_p.stepHeight + 2.0f, 1.0f };
	static const int kOffX[9] = { 0, 1, -1, 0, 0, 1, -1, 1, -1 }, kOffY[9] = { 0, 0, 0, 1, -1, 1, 1, -1, -1 };
	for( int k = 0; k < 9; k++ )
	{
		const int ix = cx + kOffX[k], iy = cy + kOffY[k];
		Floor f;
		if( !FindFloor( CellX( ix ), CellY( iy ), ref.z, ref.z - 8.0f, low, 3, f ) || fabsf( f.z - ref.z ) > m_p.stepHeight )
			continue;
		if( FindSample( ix, iy, f.z ) >= 0 || AddSample( ix, iy, f.z, f.flags ) >= 0 )
			m_seedsUsed++;			// a seed already sampled by another seed counts as used
		return;
	}
}

int Job::Walk2( int a, int dir ) const
{
	if( a < 0 ) return -1;
	const Sample &s = m_samples[a];
	const int t = s.to[dir];
	if( t < 0 || s.kind[dir] != (uint8_t)ConnKind::Walk ) return -1;
	const Sample &o = m_samples[t];
	return ( o.to[( dir + 2 ) & 3] == a && o.kind[( dir + 2 ) & 3] == (uint8_t)ConnKind::Walk ) ? t : -1;
}

void Job::UnitSample( void )
{
	if( m_head >= m_samples.size())
	{
		SetPhase( Phase::Merge );
		return;
	}
	const int si = (int)m_head++;
	SetProgress( 0.02f, 0.58f, (float)m_head / (float)m_samples.size());
	const float maxUp = m_p.crouchJumpUp > m_p.jumpUp ? m_p.crouchJumpUp : m_p.jumpUp;
	const float lifts[4] = { maxUp + 2.0f, m_p.jumpUp + 2.0f, m_p.stepHeight + 2.0f, 1.0f };
	const float slopeMax = m_p.sampleStep * sqrtf( std::max( 0.0f, 1.0f - m_p.minNormalZ * m_p.minNormalZ )) / m_p.minNormalZ * 1.05f;
	for( int d = 0; d < 4; d++ )
	{
		const Sample s = m_samples[si];				// a copy: AddSample may reallocate
		const int nix = s.ix + kDx[d], niy = s.iy + kDy[d];
		const float sx = CellX( s.ix ), sy = CellY( s.iy ), nx = CellX( nix ), ny = CellY( niy );
		Floor f;
		if( !FindFloor( nx, ny, s.z, s.z - m_p.maxDrop, lifts, 4, f ))
			continue;
		const float dz = f.z - s.z;
		if( dz > maxUp + 0.01f )
			continue;
		const bool crouch = ( s.flags & kSCrouch ) || ( f.flags & kSCrouch );
		const float zHi = std::max( s.z, f.z ) + 2.0f;
		ConnKind kind;
		bool ok = false;
		if( fabsf( dz ) <= m_p.stepHeight )
		{
			kind = ConnKind::Walk;
			ok = MoveClear( sx, sy, nx, ny, zHi, crouch );
		}
		else
		{
			kind = dz > 0.0f ? ConnKind::JumpUp : ConnKind::Drop;
			if( fabsf( dz ) <= slopeMax )
			{
				// a slope the player walks: the floor half way lies on the line between the two samples
				const float lifts1[1] = { std::max( 0.0f, std::max( 0.0f, dz )) + 2.0f };
				Floor mid;
				const float mx = ( sx + nx ) * 0.5f, my = ( sy + ny ) * 0.5f;
				if( FindFloor( mx, my, s.z, std::min( s.z, f.z ) - 6.0f, lifts1, 1, mid ) && fabsf( mid.z - ( s.z + f.z ) * 0.5f ) <= kSlopeMidTolerance )
				{
					kind = ConnKind::Walk;
					ok = MoveClear( sx, sy, nx, ny, zHi, crouch );
				}
			}
			if( !ok )
			{
				if( dz > m_p.jumpUp + 0.01f )
				{
					// P15cb.6: a crouch-jump: the stand hull rises (dz - 18) clear, the duck then lifts the feet 18 u, and the crouched hull crosses at the ledge height
					if( !crouch )
					{
						const float c = Centre( false );
						const float rise = dz - ( m_p.standHeight - m_p.crouchHeight ) * 0.5f;
						const HullTrace up = m_w->Trace( MakeVec3( sx, sy, s.z + 2.0f + c ), MakeVec3( sx, sy, s.z + 2.0f + rise + c ), Hull::Stand );
						ok = !up.startSolid && !up.allSolid && up.fraction >= 1.0f && MoveClear( sx, sy, nx, ny, f.z + 2.0f, true );
						kind = ConnKind::CrouchJump;
					}
				}
				else if( dz > 0.0f )
				{
					// jump up: the stand hull rises clear from the sample to the new floor, then crosses
					if( !crouch )
					{
						const float c = Centre( false );
						const HullTrace up = m_w->Trace( MakeVec3( sx, sy, s.z + 2.0f + c ), MakeVec3( sx, sy, f.z + 2.0f + c ), Hull::Stand );
						ok = !up.startSolid && !up.allSolid && up.fraction >= 1.0f && MoveClear( sx, sy, nx, ny, f.z + 2.0f, false );
					}
				}
				else
					ok = MoveClear( sx, sy, nx, ny, s.z + 2.0f, crouch );
			}
		}
		if( !ok )
			continue;
		int t = FindSample( nix, niy, f.z );
		if( t < 0 )
			t = AddSample( nix, niy, f.z, f.flags );
		if( t < 0 )
			continue;
		m_samples[si].to[d] = t;
		m_samples[si].kind[d] = (uint8_t)kind;
	}
}

void Job::UnitMerge( void )
{
	if( !m_entered )
	{
		m_entered = true;
		m_order.resize( m_samples.size());
		for( size_t i = 0; i < m_order.size(); i++ ) m_order[i] = (int)i;
		std::sort( m_order.begin(), m_order.end(), [this]( int a, int b ) {
			const Sample &x = m_samples[a], &y = m_samples[b];
			if( x.iy != y.iy ) return x.iy < y.iy;
			if( x.ix != y.ix ) return x.ix < y.ix;
			if( x.z != y.z ) return x.z < y.z;
			return a < b;
		} );
		return;
	}
	while( m_cursor < m_order.size() && m_samples[m_order[m_cursor]].area >= 0 )
		m_cursor++;
	SetProgress( 0.60f, 0.12f, m_order.empty() ? 1.0f : (float)m_cursor / (float)m_order.size());
	if( m_cursor >= m_order.size())
	{
		SetPhase( Phase::Connect );
		return;
	}
	if( (int)m_mesh.areas.size() >= kMaxAreas )
	{
		m_truncated++;
		SetPhase( Phase::Connect );
		return;
	}
	const int s0 = m_order[m_cursor];
	const uint8_t flags = m_samples[s0].flags & ( kSCrouch | kSWater );
	const int maxSide = std::max( 1, m_p.maxAreaSamples );
	const float tol = m_p.stepHeight * 0.5f;
	std::vector<int> cells( 1, s0 );
	int w = 1, h = 1;
	auto usable = [&]( int t ) { return t >= 0 && m_samples[t].area < 0 && ( m_samples[t].flags & ( kSCrouch | kSWater )) == flags; };
	auto fits = [&]( const std::vector<int> &c, int cw, int ch ) {
		const float z00 = m_samples[c[0]].z, z10 = m_samples[c[cw - 1]].z, z01 = m_samples[c[( ch - 1 ) * cw]].z, z11 = m_samples[c[( ch - 1 ) * cw + cw - 1]].z;
		for( int r = 0; r < ch; r++ )
			for( int k = 0; k < cw; k++ )
			{
				const float u = cw > 1 ? (float)k / (float)( cw - 1 ) : 0.5f, v = ch > 1 ? (float)r / (float)( ch - 1 ) : 0.5f;
				const float e = ( z00 + ( z10 - z00 ) * u ) * ( 1.0f - v ) + ( z01 + ( z11 - z01 ) * u ) * v;
				if( fabsf( m_samples[c[r * cw + k]].z - e ) > tol )
					return false;
			}
		return true;
	};
	while( w < maxSide )
	{
		const int t = Walk2( cells[w - 1], 0 );
		if( !usable( t )) break;
		std::vector<int> c2 = cells;
		c2.push_back( t );
		if( !fits( c2, w + 1, 1 )) break;
		cells.swap( c2 );
		w++;
	}
	while( h < maxSide )
	{
		std::vector<int> row( w );
		bool ok = true;
		for( int k = 0; k < w && ok; k++ )
		{
			row[k] = Walk2( cells[( h - 1 ) * w + k], 1 );
			ok = usable( row[k] ) && ( k == 0 || Walk2( row[k - 1], 0 ) == row[k] );
		}
		if( !ok ) break;
		std::vector<int> c2 = cells;
		c2.insert( c2.end(), row.begin(), row.end());
		if( !fits( c2, w, h + 1 )) break;
		cells.swap( c2 );
		h++;
	}
	const float half = m_p.sampleStep * 0.5f;
	const Sample &c00 = m_samples[cells[0]];
	Area a = {};
	a.lo = MakeVec3( CellX( c00.ix ) - half, CellY( c00.iy ) - half, 0.0f );
	a.hi = MakeVec3( CellX( c00.ix + w - 1 ) + half, CellY( c00.iy + h - 1 ) + half, 0.0f );
	a.z[0] = m_samples[cells[( h - 1 ) * w]].z;				// nw
	a.z[1] = m_samples[cells[( h - 1 ) * w + w - 1]].z;		// ne
	a.z[2] = m_samples[cells[w - 1]].z;						// se
	a.z[3] = m_samples[cells[0]].z;							// sw
	a.lo.z = std::min( std::min( a.z[0], a.z[1] ), std::min( a.z[2], a.z[3] ));
	a.hi.z = std::max( std::max( a.z[0], a.z[1] ), std::max( a.z[2], a.z[3] ));
	if( flags & kSCrouch ) a.attrs |= kAreaCrouch;
	if( flags & kSWater ) a.attrs |= kAreaWater;
	const int id = (int)m_mesh.areas.size();
	m_areaFirst.push_back( (uint32_t)m_areaCells.size());
	m_areaCount.push_back( (uint32_t)cells.size());
	for( int c : cells )
	{
		m_samples[c].area = id;
		m_areaCells.push_back( c );
	}
	m_mesh.areas.push_back( a );
}

void Job::UnitConnect( void )
{
	if( m_cursor >= m_mesh.areas.size())
	{
		SetPhase( Phase::Ladders );
		return;
	}
	const int a = (int)m_cursor++;
	SetProgress( 0.72f, 0.12f, (float)m_cursor / (float)m_mesh.areas.size());
	struct Best { uint8_t kind; Vec3 out, in; };
	std::map<int, Best> best;
	for( uint32_t k = 0; k < m_areaCount[a]; k++ )
	{
		const Sample &s = m_samples[m_areaCells[m_areaFirst[a] + k]];
		for( int d = 0; d < 4; d++ )
		{
			if( s.to[d] < 0 ) continue;
			const int b = m_samples[s.to[d]].area;
			if( b < 0 || b == a ) continue;
			std::map<int, Best>::iterator it = best.find( b );
			if( it == best.end() || s.kind[d] < it->second.kind )
			{
				const Sample &t = m_samples[s.to[d]];
				// a jump needs a run-up: the take-off point is two samples (48 u) back along the walk, on the same floor, when the floor continues
				const Sample *from = &s;
				if( s.kind[d] == (uint8_t)ConnKind::JumpUp || s.kind[d] == (uint8_t)ConnKind::CrouchJump )
				{
					const int back = ( d + 2 ) & 3;
					for( int step = 0; step < 2; step++ )
					{
						const int bi = from->to[back];
						if( bi < 0 || from->kind[back] != (uint8_t)ConnKind::Walk )
							break;
						from = &m_samples[bi];
					}
				}
				Best nb = { s.kind[d], MakeVec3( CellX( from->ix ), CellY( from->iy ), from->z ), MakeVec3( CellX( t.ix ), CellY( t.iy ), t.z ) };
				best[b] = nb;
			}
		}
	}
	Area &ar = m_mesh.areas[a];
	ar.firstConn = (uint32_t)m_mesh.conns.size();
	const tf_nav::Vec3 ca = AreaCentre( ar );
	for( const std::pair<const int, Best> &e : best )
	{
		if( (int)m_mesh.conns.size() >= kMaxConnections ) { m_truncated++; break; }
		Connection c = { (uint32_t)a, (uint32_t)e.first, (ConnKind)e.second.kind, AreaCentre( m_mesh.areas[e.first] ).z - ca.z, e.second.out, e.second.in, 1 };
		m_mesh.conns.push_back( c );
	}
	ar.connCount = (uint32_t)m_mesh.conns.size() - ar.firstConn;
}

void Job::UnitLadders( void )
{
	if( m_cursor >= m_ladderBoxes.size())
	{
		SetPhase( Phase::Zones );
		return;
	}
	const Box &b = m_ladderBoxes[m_cursor++];
	SetProgress( 0.84f, 0.02f, (float)m_cursor / (float)m_ladderBoxes.size());
	if( (int)m_mesh.ladders.size() >= kMaxLadders )
		return;
	const float bx = ( b.mins.x + b.maxs.x ) * 0.5f, by = ( b.mins.y + b.maxs.y ) * 0.5f;
	int bottom = -1, top = -1;
	float bd = 1e9f, td = 1e9f;
	Vec3 bp = {}, tp = {};
	for( size_t i = 0; i < m_mesh.areas.size(); i++ )
	{
		const Area &a = m_mesh.areas[i];
		const float dx = std::max( 0.0f, std::max( a.lo.x - b.maxs.x, b.mins.x - a.hi.x ));
		const float dy = std::max( 0.0f, std::max( a.lo.y - b.maxs.y, b.mins.y - a.hi.y ));
		const float dist = sqrtf( dx * dx + dy * dy );
		if( dist > kLadderReach ) continue;
		const float px = std::min( std::max( bx, a.lo.x ), a.hi.x ), py = std::min( std::max( by, a.lo.y ), a.hi.y );
		const float fz = AreaFloorZ( a, px, py );
		if( fabsf( fz - b.mins.z ) <= kLadderBottomSlack && dist < bd ) { bd = dist; bottom = (int)i; bp = MakeVec3( px, py, fz ); }
		if( fabsf( fz - b.maxs.z ) <= kLadderTopSlack && dist < td ) { td = dist; top = (int)i; tp = MakeVec3( px, py, fz ); }
	}
	if( bottom < 0 || top < 0 || bottom == top || tp.z - bp.z <= m_p.stepHeight )
		return;
	Ladder l = { bp, tp, (uint32_t)bottom, (uint32_t)top };
	m_mesh.ladders.push_back( l );
	Connection up = { (uint32_t)bottom, (uint32_t)top, ConnKind::Ladder, tp.z - bp.z };
	Connection down = { (uint32_t)top, (uint32_t)bottom, ConnKind::Ladder, bp.z - tp.z };
	m_mesh.conns.push_back( up );
	m_mesh.conns.push_back( down );
}

void Job::UnitZones( void )
{
	if( m_cursor >= m_mesh.areas.size())
	{
		SetPhase( Phase::Spots );
		return;
	}
	Area &a = m_mesh.areas[m_cursor++];
	SetProgress( 0.86f, 0.04f, (float)m_cursor / (float)m_mesh.areas.size());
	const float zLo = a.lo.z, zHi = a.hi.z + m_p.standHeight;
	for( const Zone &z : m_zones )
	{
		if( a.lo.x >= z.box.maxs.x || a.hi.x <= z.box.mins.x || a.lo.y >= z.box.maxs.y || a.hi.y <= z.box.mins.y || zHi < z.box.mins.z || zLo > z.box.maxs.z )
			continue;
		switch( z.kind )
		{
		case ZoneKind::BombSite: a.attrs |= kAreaBombSite; break;
		case ZoneKind::VipZone: a.attrs |= kAreaVipZone; break;
		case ZoneKind::Rescue: a.attrs |= kAreaRescue; break;
		case ZoneKind::SpawnT: a.attrs |= kAreaSpawnT; break;
		case ZoneKind::SpawnCT: a.attrs |= kAreaSpawnCT; break;
		}
	}
}

// P15cb.3: one candidate (one hull test and 8 line traces) per unit, so the clock is read between them; an area's spots are chosen after its last candidate
struct Job::SpotState
{
	tf_navmesh_spots::SpotParams params;
	tf_navmesh_spots::Spacing taken;
	double start;
	tf_nav::Vec3 pts[tf_navmesh_spots::kMaxCandidates];
	tf_navmesh_spots::Scored scored[tf_navmesh_spots::kMaxCandidates];
	int nPts, nScored, next;
	bool open;				// the cursor's area has its candidates
	SpotState() : params(), start( 0.0 ), nPts( 0 ), nScored( 0 ), next( 0 ), open( false ) {}
};

void Job::UnitSpots( void )
{
	if( !m_spot )
	{
		m_spot = std::make_shared<SpotState>();
		m_spot->start = m_clock->Seconds();
	}
	SpotState &st = *m_spot;
	if( m_cursor >= m_mesh.areas.size())
	{
		m_spotSeconds = m_clock->Seconds() - st.start;
		SetPhase( Phase::Done );
		m_spot.reset();
		Finish();
		return;
	}
	Area &a = m_mesh.areas[m_cursor];
	if( !st.open )
	{
		a.firstSpot = (uint32_t)m_mesh.spots.size();
		a.spotCount = 0;
		st.nPts = ( a.attrs & kAreaWater ) ? 0 : tf_navmesh_spots::Candidates( a, st.pts, tf_navmesh_spots::kMaxCandidates, st.params );
		st.nScored = 0;
		st.next = 0;
		st.open = true;
	}
	if( st.next < st.nPts )
	{
		if( tf_navmesh_spots::Evaluate( st.pts[st.next], ( a.attrs & kAreaCrouch ) != 0, *m_w, st.params, st.scored[st.nScored] )) st.nScored++;
		st.next++;
		SetProgress( 0.90f, 0.10f, ( (float)m_cursor + (float)st.next / (float)( st.nPts + 1 )) / (float)m_mesh.areas.size());
		if( st.next < st.nPts )
			return;
	}
	if( m_mesh.spots.size() + tf_navmesh_spots::kMaxCandidates < (size_t)kMaxSpots )		// the file format holds kMaxSpots; the last areas of a huge map get none
		tf_navmesh_spots::Select( st.scored, st.nScored, st.params, st.taken, (uint32_t)m_cursor, m_mesh.spots );
	a.spotCount = (uint32_t)m_mesh.spots.size() - a.firstSpot;
	st.open = false;
	m_cursor++;
	SetProgress( 0.90f, 0.10f, (float)m_cursor / (float)m_mesh.areas.size());
}

void Job::Finish( void )
{
	// ladders added connections out of order: group every area's connections again
	std::stable_sort( m_mesh.conns.begin(), m_mesh.conns.end(), []( const Connection &a, const Connection &b ) { return a.from < b.from; } );
	for( Area &a : m_mesh.areas ) { a.firstConn = 0; a.connCount = 0; }
	for( size_t i = 0; i < m_mesh.conns.size(); i++ )
	{
		Area &a = m_mesh.areas[m_mesh.conns[i].from];
		if( a.connCount == 0 ) a.firstConn = (uint32_t)i;
		a.connCount++;
	}
	GenStats &st = m_mesh.stats;
	st = GenStats();
	st.samples = (int)m_samples.size();
	st.areas = (int)m_mesh.areas.size();
	st.connections = (int)m_mesh.conns.size();
	for( const Connection &c : m_mesh.conns )
	{
		if( c.kind == ConnKind::JumpUp ) st.jumpUp++;
		else if( c.kind == ConnKind::CrouchJump ) st.crouchJumps++;
		else if( c.kind == ConnKind::Drop ) st.drops++;
	}
	st.ladders = (int)m_mesh.ladders.size();
	for( const Area &a : m_mesh.areas )
	{
		if( a.attrs & kAreaCrouch ) st.crouch++;
		if( a.attrs & kAreaWater ) st.water++;
	}
	st.spots = (int)m_mesh.spots.size();
	st.spotSeconds = (float)m_spotSeconds;
	st.seeds = m_seedsUsed;
	st.truncated = m_truncated;
	m_progress = 1.0f;
	// the working memory is not needed any more
	std::vector<Sample>().swap( m_samples );
	m_cells.clear();
	std::vector<int>().swap( m_order );
	std::vector<int>().swap( m_areaCells );
	if( m_mesh.areas.empty())
	{
		m_why = FailWhy::Empty;
		m_phase = Phase::Failed;
	}
}
}
