/*
tf_nav_danger.cpp - Tactical Force P15cb.5: runtime learning of danger (see the header)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_danger.h"
#include <algorithm>
#include <math.h>
#include <string.h>

namespace tf_nav_danger
{
namespace
{
inline bool Finite( float f ) { return f == f && fabsf( f ) < 1.0e30f; }
inline int16_t Clamp16( float v ) { return (int16_t)( v < -32000.0f ? -32000.0f : ( v > 32000.0f ? 32000.0f : v )); }

void PutU32( std::vector<uint8_t> &b, uint32_t v ) { for( int i = 0; i < 4; i++ ) b.push_back( (uint8_t)( v >> ( 8 * i ))); }
void PutU64( std::vector<uint8_t> &b, uint64_t v ) { for( int i = 0; i < 8; i++ ) b.push_back( (uint8_t)( v >> ( 8 * i ))); }
void PutI16( std::vector<uint8_t> &b, int16_t v ) { b.push_back( (uint8_t)( (uint16_t)v & 0xff )); b.push_back( (uint8_t)( (uint16_t)v >> 8 )); }
void PutF32( std::vector<uint8_t> &b, float f ) { uint32_t u; memcpy( &u, &f, 4 ); PutU32( b, u ); }
uint32_t GetU32( const uint8_t *p ) { return (uint32_t)p[0] | ( (uint32_t)p[1] << 8 ) | ( (uint32_t)p[2] << 16 ) | ( (uint32_t)p[3] << 24 ); }
uint64_t GetU64( const uint8_t *p ) { return (uint64_t)GetU32( p ) | ( (uint64_t)GetU32( p + 4 ) << 32 ); }
int16_t GetI16( const uint8_t *p ) { return (int16_t)( (uint16_t)p[0] | ( (uint16_t)p[1] << 8 )); }
float GetF32( const uint8_t *p ) { uint32_t u = GetU32( p ); float f; memcpy( &f, &u, 4 ); return f; }
const char kMagic[8] = { 'T', 'F', 'D', 'A', 'N', 'G', 'E', 'R' };
}

CellKey KeyOf( const tf_nav::Vec3 &p )
{
	CellKey k = { Clamp16( floorf( p.x / kCellXY )), Clamp16( floorf( p.y / kCellXY )), Clamp16( floorf( p.z / kCellZ )) };
	return k;
}

tf_nav::Vec3 CentreOf( const CellKey &k )
{
	return tf_nav::MakeVec3(( (float)k.x + 0.5f ) * kCellXY, ( (float)k.y + 0.5f ) * kCellXY, ( (float)k.z + 0.5f ) * kCellZ );
}

int TeamIndex( int team ) { return ( team >= 0 && team < kTeams ) ? team : 0; }

Store::Store() : m_p(), m_now( 0.0 ), m_revision( 0 ), m_events( 0 ) {}

void Store::Clear( void )
{
	m_cells.clear();
	m_now = 0.0;
	m_revision++;
	m_events = 0;
}

void Store::Advance( double seconds )
{
	if( !( seconds == seconds ) || seconds <= 0.0 || seconds > 1.0e7 )
		return;
	m_now += seconds;
}

void Store::Decay( Rec &r ) const
{
	const double dt = m_now - r.stamp;
	if( dt <= 0.0 )
		return;
	const float f = m_p.halfLife > 0.0f ? (float)pow( 0.5, dt / (double)m_p.halfLife ) : 0.0f;
	for( int t = 0; t < kTeams; t++ ) { r.c.risk[t] *= f; r.c.win[t] *= f; }
	r.stamp = m_now;
}

void Store::AddDeath( const tf_nav::Vec3 &victim, int victimTeam, bool hasKiller, const tf_nav::Vec3 &killer, int killerTeam )
{
	Rec &r = m_cells[KeyOf( victim )];
	Decay( r );
	float &h = r.c.risk[TeamIndex( victimTeam )];
	h = std::min( m_p.heatCap, h + m_p.deathWeight );
	if( hasKiller )
	{
		Rec &k = m_cells[KeyOf( killer )];
		Decay( k );
		float &w = k.c.win[TeamIndex( killerTeam )];
		w = std::min( m_p.heatCap, w + m_p.winWeight );
	}
	m_revision++;
	m_events++;
	if( (int)m_cells.size() > kMaxCells + kMaxCells / 4 )
		Prune();
}

void Store::AddHurt( const tf_nav::Vec3 &victim, int victimTeam, float damage )
{
	if( !Finite( damage ) || damage <= 0.0f )
		return;
	Rec &r = m_cells[KeyOf( victim )];
	Decay( r );
	float &h = r.c.risk[TeamIndex( victimTeam )];
	h = std::min( m_p.heatCap, h + m_p.hurtWeight * std::min( damage, 100.0f ) / 100.0f );
	m_revision++;
	m_events++;
}

const Cell *Store::Read( const CellKey &k, Cell &tmp ) const
{
	const auto it = m_cells.find( k );
	if( it == m_cells.end())
		return nullptr;
	Rec r = it->second;
	Decay( r );
	tmp = r.c;
	return &tmp;
}

float Store::CellRisk( const CellKey &k, int team ) const
{
	Cell c;
	if( !Read( k, c ))
		return 0.0f;
	if( team < 0 )
		return c.risk[0] + c.risk[1] + c.risk[2];
	return c.risk[TeamIndex( team )];
}

float Store::Risk( const tf_nav::Vec3 &p, int team ) const
{
	const CellKey k = KeyOf( p );
	float h = CellRisk( k, team );
	float n = 0.0f;
	for( int dy = -1; dy <= 1; dy++ )
		for( int dx = -1; dx <= 1; dx++ )
		{
			if( !dx && !dy ) continue;
			CellKey o = k;
			o.x = (int16_t)( o.x + dx );
			o.y = (int16_t)( o.y + dy );
			n += CellRisk( o, team );
		}
	return h + m_p.neighbour * n;
}

float Store::Win( const tf_nav::Vec3 &p, int team ) const
{
	Cell c;
	if( !Read( KeyOf( p ), c ))
		return 0.0f;
	return team < 0 ? c.win[0] + c.win[1] + c.win[2] : c.win[TeamIndex( team )];
}

int Store::Hottest( int team, CellKey *out, float *heat, int max ) const
{
	struct E { CellKey k; float h; };
	std::vector<E> all;
	for( const auto &kv : m_cells )
	{
		const float h = CellRisk( kv.first, team );
		if( h >= m_p.minHeat * 5.0f )
		{
			E e = { kv.first, h };
			all.push_back( e );
		}
	}
	std::sort( all.begin(), all.end(), []( const E &a, const E &b ) { return a.h != b.h ? a.h > b.h : ( a.k.x != b.k.x ? a.k.x < b.k.x : ( a.k.y != b.k.y ? a.k.y < b.k.y : a.k.z < b.k.z )); } );
	const int n = std::min( max, (int)all.size());
	for( int i = 0; i < n; i++ )
	{
		out[i] = all[i].k;
		if( heat ) heat[i] = all[i].h;
	}
	return n;
}

int Store::Snapshot( std::vector<Entry> &out ) const
{
	out.clear();
	for( const auto &kv : m_cells )
	{
		Rec r = kv.second;
		Decay( r );
		float h = 0.0f;
		for( int t = 0; t < kTeams; t++ ) h = std::max( h, std::max( r.c.risk[t], r.c.win[t] ));
		if( h < m_p.minHeat )
			continue;
		Entry e = { kv.first, r.c };
		out.push_back( e );
	}
	return (int)out.size();
}

void Store::Prune( void )
{
	std::vector<std::pair<float, CellKey>> heat;
	for( auto it = m_cells.begin(); it != m_cells.end(); )
	{
		Decay( it->second );
		const Cell &c = it->second.c;
		float h = 0.0f;
		for( int t = 0; t < kTeams; t++ ) h = std::max( h, std::max( c.risk[t], c.win[t] ));
		if( h < m_p.minHeat )
			it = m_cells.erase( it );
		else
		{
			heat.push_back( std::make_pair( h, it->first ));
			++it;
		}
	}
	if( (int)m_cells.size() > kMaxCells )
	{
		std::sort( heat.begin(), heat.end(), []( const std::pair<float, CellKey> &a, const std::pair<float, CellKey> &b ) { return a.first > b.first; } );
		for( size_t i = (size_t)kMaxCells; i < heat.size(); i++ )
			m_cells.erase( heat[i].second );
	}
	m_revision++;
}

float Store::LinkExtra( float length, float risk ) const
{
	if( !Finite( length ) || !Finite( risk ) || length <= 0.0f || risk < m_p.minHeat )
		return 0.0f;
	return length * m_p.costScale * std::min( risk, m_p.costCap );
}

uint64_t Store::Fnv1a64( const uint8_t *data, size_t size, uint64_t seed )
{
	uint64_t h = seed;
	for( size_t i = 0; i < size; i++ ) { h ^= data[i]; h *= 0x100000001b3ull; }
	return h;
}

const char *Store::WhyName( Why w )
{
	static const char *const n[] = { "none", "magic", "file-version", "map-name", "bsp-size", "bsp-hash", "counts", "truncated", "non-finite", "checksum", "too-big" };
	return (int)w >= 0 && (int)w < (int)( sizeof( n ) / sizeof( n[0] )) ? n[(int)w] : "?";
}

void Store::Serialize( const Key &k, std::vector<uint8_t> &out ) const
{
	out.clear();
	struct E { CellKey k; Cell c; };
	std::vector<E> list;
	for( const auto &kv : m_cells )
	{
		Rec r = kv.second;
		Decay( r );
		float h = 0.0f;
		for( int t = 0; t < kTeams; t++ ) h = std::max( h, std::max( r.c.risk[t], r.c.win[t] ));
		if( h >= m_p.minHeat )
		{
			E e = { kv.first, r.c };
			list.push_back( e );
		}
	}
	std::sort( list.begin(), list.end(), []( const E &a, const E &b ) { return a.k.x != b.k.x ? a.k.x < b.k.x : ( a.k.y != b.k.y ? a.k.y < b.k.y : a.k.z < b.k.z ); } );
	if( (int)list.size() > kMaxCells )
		list.resize( kMaxCells );
	for( int i = 0; i < 8; i++ ) out.push_back( (uint8_t)kMagic[i] );
	PutU32( out, (uint32_t)kFileVersion );
	for( int i = 0; i < 32; i++ ) out.push_back( (uint8_t)k.mapName[i] );
	PutU32( out, (uint32_t)k.bspSize );
	PutU64( out, k.bspHash );
	PutU32( out, (uint32_t)list.size());
	PutU32( out, 0 );
	for( const E &e : list )
	{
		PutI16( out, e.k.x ); PutI16( out, e.k.y ); PutI16( out, e.k.z );
		for( int t = 0; t < kTeams; t++ ) PutF32( out, e.c.risk[t] );
		for( int t = 0; t < kTeams; t++ ) PutF32( out, e.c.win[t] );
	}
	PutU64( out, Fnv1a64( out.data(), out.size()));
}

Store::Check Store::Parse( const uint8_t *d, size_t size, const Key &want, Why *why )
{
	auto Fail = [&]( Check c, Why w ) { if( why ) *why = w; return c; };
	if( why ) *why = Why::None;
	if( !d || size > kMaxFileBytes ) return Fail( Check::Corrupt, Why::TooBig );
	if( size < kHeaderBytes + kChecksumBytes ) return Fail( Check::Corrupt, Why::Truncated );
	if( memcmp( d, kMagic, 8 ) != 0 ) return Fail( Check::Corrupt, Why::Magic );
	if( GetU64( d + size - kChecksumBytes ) != Fnv1a64( d, size - kChecksumBytes )) return Fail( Check::Corrupt, Why::Checksum );
	if( GetU32( d + 8 ) != (uint32_t)kFileVersion ) return Fail( Check::Stale, Why::FileVersion );
	char name[32];
	memcpy( name, d + 12, 32 );
	name[31] = 0;
	if( strncmp( name, want.mapName, 31 ) != 0 ) return Fail( Check::Stale, Why::MapName );
	if( (int32_t)GetU32( d + 44 ) != want.bspSize ) return Fail( Check::Stale, Why::BspSize );
	if( GetU64( d + 48 ) != want.bspHash ) return Fail( Check::Stale, Why::BspHash );
	const uint32_t count = GetU32( d + 56 );
	if( count > (uint32_t)kMaxCells ) return Fail( Check::Corrupt, Why::Counts );
	if( size != kHeaderBytes + (size_t)count * kCellBytes + kChecksumBytes ) return Fail( Check::Corrupt, Why::Counts );
	std::unordered_map<CellKey, Rec, CellKeyHash> cells;
	const uint8_t *p = d + kHeaderBytes;
	for( uint32_t i = 0; i < count; i++, p += kCellBytes )
	{
		Rec r = {};
		CellKey k = { GetI16( p ), GetI16( p + 2 ), GetI16( p + 4 ) };
		for( int t = 0; t < kTeams; t++ )
		{
			r.c.risk[t] = GetF32( p + 6 + 4 * t );
			r.c.win[t] = GetF32( p + 6 + 4 * kTeams + 4 * t );
			if( !Finite( r.c.risk[t] ) || !Finite( r.c.win[t] ) || r.c.risk[t] < 0.0f || r.c.win[t] < 0.0f )
				return Fail( Check::Corrupt, Why::NonFinite );
			r.c.risk[t] = std::min( r.c.risk[t], m_p.heatCap );
			r.c.win[t] = std::min( r.c.win[t], m_p.heatCap );
		}
		r.stamp = 0.0;
		cells[k] = r;
	}
	m_cells.swap( cells );
	m_now = 0.0;
	m_revision++;
	m_events = 0;
	return Check::Valid;
}
}
