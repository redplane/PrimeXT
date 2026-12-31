/*
tf_bot_route_learn.cpp - Tactical Force P15cx.2 (H158): see tf_bot_route_learn.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_route_learn.h"
#include <math.h>
#include <string.h>

namespace tf_bot_route_learn
{
float Value( const Record &r )
{
	const float arrive = ( r.rescued + 1.0f ) / ( r.rescued + r.lost + 2.0f );
	float pen = kDeathPenalty * r.sfDeaths / ( r.used > 1.0f ? r.used : 1.0f );
	if( pen > kDeathPenaltyCap )
		pen = kDeathPenaltyCap;
	return arrive - pen;
}

float Score( const Record &r, float totalUsed )
{
	if( totalUsed < 0.0f )
		totalUsed = 0.0f;
	return Value( r ) + kExplore * sqrtf( logf( totalUsed + 1.0f ) / ( r.used + 1.0f ));
}

int PickActive( const float *score, const float *lenU, int n, int maxUse, int *outIdx )
{
	if( !score || !outIdx || n <= 0 )
		return 0;
	if( maxUse < 1 )
		maxUse = 1;
	int order[64];
	if( n > 64 )
		n = 64;
	for( int i = 0; i < n; i++ )
		order[i] = i;
	for( int a = 0; a < n; a++ )		// best score first, a tie to the shorter route (then the lower index)
		for( int b = a + 1; b < n; b++ )
		{
			const float sa = score[order[a]], sb = score[order[b]];
			const float la = lenU ? lenU[order[a]] : 0.0f, lb = lenU ? lenU[order[b]] : 0.0f;
			if( sb > sa + 1e-6f || ( fabsf( sb - sa ) <= 1e-6f && lb < la ))
			{
				const int t = order[a];
				order[a] = order[b];
				order[b] = t;
			}
		}
	int k = 0;
	const float best = score[order[0]];
	for( int i = 0; i < n && k < maxUse; i++ )
		if( i == 0 || score[order[i]] >= best - kKeepWithin )
			outIdx[k++] = order[i];
	return k;
}

float CellOverlap( const int *a, int na, const int *b, int nb )
{
	if( !a || na <= 0 )
		return 0.0f;
	int hit = 0;
	for( int i = 0; i < na; i++ )
		for( int k = 0; b && k < nb; k++ )
			if( a[i] == b[k] )
			{
				hit++;
				break;
			}
	return (float)hit / (float)na;
}

void Fade( Record &r, float elapsed )
{
	if( elapsed > 0.0f )
	{
		const float f = powf( 0.5f, elapsed / kHalfLifeS );
		r.used *= f; r.led *= f; r.rescued *= f; r.lost *= f; r.sfDeaths *= f; r.rebelContacts *= f;
	}
	if( r.used > kWeightCap )
	{
		const float f = kWeightCap / r.used;
		r.used = kWeightCap;
		r.led *= f; r.rescued *= f; r.lost *= f; r.sfDeaths *= f; r.rebelContacts *= f;
	}
}

int CellKey( float x, float y, float z )
{
	auto axis = []( float v ) { int c = (int)floorf( v / kCellU ) + 512; return c < 0 ? 0 : ( c > 1023 ? 1023 : c ); };
	return axis( x ) | ( axis( y ) << 10 ) | ( axis( z ) << 20 );
}

const char *WhyName( Why w )
{
	static const char *const n[] = { "none", "magic", "file-version", "map-name", "bsp-size", "bsp-hash", "nav-source", "nav-hash", "counts", "truncated", "non-finite", "checksum", "too-big" };
	return (int)w >= 0 && (int)w < (int)( sizeof( n ) / sizeof( n[0] )) ? n[(int)w] : "?";
}

int Store::Find( int groupCell, int zone, const int *cells, int n ) const
{
	int best = -1;
	float bestOv = 0.0f;
	for( int i = 0; i < (int)m_e.size(); i++ )
	{
		const Entry &e = m_e[i];
		if( e.groupCell != groupCell || e.zone != zone )
			continue;
		const float ov = CellOverlap( cells, n, e.cells, e.nCells );
		if( ov >= kMatchOverlap && ov > bestOv )
		{
			bestOv = ov;
			best = i;
		}
	}
	return best;
}

int Store::Add( int groupCell, int zone, const int *cells, int n )
{
	Entry e;
	e.groupCell = groupCell;
	e.zone = zone;
	e.nCells = n < 0 ? 0 : ( n > kMaxCells ? kMaxCells : n );
	for( int i = 0; i < e.nCells; i++ )
		e.cells[i] = cells[i];
	if( (int)m_e.size() >= kMaxEntries )
	{
		int low = 0;
		for( int i = 1; i < (int)m_e.size(); i++ )
			if( m_e[i].rec.used < m_e[low].rec.used )
				low = i;
		m_e[low] = e;
		return low;
	}
	m_e.push_back( e );
	return (int)m_e.size() - 1;
}

void Store::FadeAll( float elapsed )
{
	for( Entry &e : m_e )
		Fade( e.rec, elapsed );
}

uint64_t Store::Fnv1a64( const uint8_t *d, size_t n )
{
	uint64_t h = 0xcbf29ce484222325ull;
	for( size_t i = 0; i < n; i++ )
	{
		h ^= d[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

namespace
{
void Put( std::vector<uint8_t> &o, const void *p, size_t n ) { const uint8_t *b = (const uint8_t *)p; o.insert( o.end(), b, b + n ); }
template<typename T> void PutT( std::vector<uint8_t> &o, T v ) { Put( o, &v, sizeof( v )); }
template<typename T> bool GetT( const uint8_t *d, size_t size, size_t &at, T &v )
{
	if( at + sizeof( T ) > size )
		return false;
	memcpy( &v, d + at, sizeof( T ));
	at += sizeof( T );
	return true;
}
}

void Store::Serialize( const Key &k, std::vector<uint8_t> &out ) const
{
	out.clear();
	PutT<uint32_t>( out, 0x54525446u );		// "FTRT"
	PutT<uint32_t>( out, (uint32_t)kFileVersion );
	char name[32] = {};
	memcpy( name, k.mapName, sizeof( name ));
	name[31] = 0;
	Put( out, name, 32 );
	PutT<int32_t>( out, k.bspSize );
	PutT<uint64_t>( out, k.bspHash );
	PutT<uint32_t>( out, k.navSource );
	PutT<uint64_t>( out, k.navHash );
	PutT<uint32_t>( out, (uint32_t)m_e.size());
	while( out.size() < kHeaderBytes )
		out.push_back( 0 );
	for( const Entry &e : m_e )
	{
		PutT<int32_t>( out, e.groupCell );
		PutT<int32_t>( out, e.zone );
		PutT<int32_t>( out, e.nCells );
		for( int i = 0; i < kMaxCells; i++ )
			PutT<int32_t>( out, i < e.nCells ? e.cells[i] : 0 );
		PutT<float>( out, e.rec.used ); PutT<float>( out, e.rec.led ); PutT<float>( out, e.rec.rescued );
		PutT<float>( out, e.rec.lost ); PutT<float>( out, e.rec.sfDeaths ); PutT<float>( out, e.rec.rebelContacts );
	}
	PutT<uint64_t>( out, Fnv1a64( out.data(), out.size()));
}

Check Store::Parse( const uint8_t *d, size_t size, const Key &x, Why *why )
{
	auto fail = [&]( Check c, Why w ) { if( why ) *why = w; return c; };
	if( why )
		*why = Why::None;
	if( !d || size < kHeaderBytes + kChecksumBytes )
		return fail( Check::Corrupt, Why::Truncated );
	if( size > kMaxFileBytes )
		return fail( Check::Corrupt, Why::TooBig );
	size_t at = 0;
	uint32_t magic = 0, ver = 0, navSource = 0, count = 0;
	GetT( d, size, at, magic );
	GetT( d, size, at, ver );
	if( magic != 0x54525446u )
		return fail( Check::Corrupt, Why::Magic );
	if( ver != (uint32_t)kFileVersion )
		return fail( Check::Stale, Why::FileVersion );
	char name[32];
	memcpy( name, d + at, 32 );
	at += 32;
	int32_t bspSize = 0;
	uint64_t bspHash = 0, navHash = 0;
	GetT( d, size, at, bspSize );
	GetT( d, size, at, bspHash );
	GetT( d, size, at, navSource );
	GetT( d, size, at, navHash );
	GetT( d, size, at, count );
	at = kHeaderBytes;
	if( count > (uint32_t)kMaxEntries || size != kHeaderBytes + (size_t)count * kEntryBytes + kChecksumBytes )
		return fail( Check::Corrupt, Why::Counts );
	uint64_t sum = 0;
	memcpy( &sum, d + size - kChecksumBytes, 8 );
	if( sum != Fnv1a64( d, size - kChecksumBytes ))
		return fail( Check::Corrupt, Why::Checksum );
	name[31] = 0;
	if( strncmp( name, x.mapName, 31 ) != 0 )
		return fail( Check::Stale, Why::MapName );
	if( bspSize != x.bspSize )
		return fail( Check::Stale, Why::BspSize );
	if( bspHash != x.bspHash )
		return fail( Check::Stale, Why::BspHash );
	if( navSource != x.navSource )
		return fail( Check::Stale, Why::NavSource );
	if( navHash != x.navHash )
		return fail( Check::Stale, Why::NavHash );
	std::vector<Entry> got;
	for( uint32_t i = 0; i < count; i++ )
	{
		Entry e;
		int32_t v;
		GetT( d, size, at, v ); e.groupCell = v;
		GetT( d, size, at, v ); e.zone = v;
		GetT( d, size, at, v ); e.nCells = v;
		if( e.nCells < 0 || e.nCells > kMaxCells )
			return fail( Check::Corrupt, Why::Counts );
		for( int k = 0; k < kMaxCells; k++ )
		{
			GetT( d, size, at, v );
			e.cells[k] = v;
		}
		float *f[6] = { &e.rec.used, &e.rec.led, &e.rec.rescued, &e.rec.lost, &e.rec.sfDeaths, &e.rec.rebelContacts };
		for( int k = 0; k < 6; k++ )
		{
			GetT( d, size, at, *f[k] );
			if( !( *f[k] == *f[k] ) || *f[k] < 0.0f || *f[k] > 1e6f )
				return fail( Check::Corrupt, Why::NonFinite );
		}
		got.push_back( e );
	}
	m_e = got;
	return Check::Valid;
}
}
