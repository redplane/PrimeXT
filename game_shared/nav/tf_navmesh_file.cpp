/*
tf_navmesh_file.cpp - Tactical Force P15cb.1: navigation mesh cache file, format v1 (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_navmesh_file.h"
#include <string.h>
#include <math.h>

using namespace tf_navmesh;

namespace tf_navmesh_file
{
namespace
{
const char kMagic[8] = { 'T', 'F', 'N', 'A', 'V', 'M', 'S', 'H' };

void PutU8( std::vector<uint8_t> &o, uint8_t v ) { o.push_back( v ); }
void PutU16( std::vector<uint8_t> &o, uint16_t v ) { o.push_back( (uint8_t)v ); o.push_back( (uint8_t)( v >> 8 )); }
void PutU32( std::vector<uint8_t> &o, uint32_t v ) { for( int i = 0; i < 4; i++ ) o.push_back( (uint8_t)( v >> ( 8 * i ))); }
void PutU64( std::vector<uint8_t> &o, uint64_t v ) { for( int i = 0; i < 8; i++ ) o.push_back( (uint8_t)( v >> ( 8 * i ))); }
void PutF( std::vector<uint8_t> &o, float f ) { uint32_t v; memcpy( &v, &f, 4 ); PutU32( o, v ); }
void PutV( std::vector<uint8_t> &o, const tf_nav::Vec3 &v ) { PutF( o, v.x ); PutF( o, v.y ); PutF( o, v.z ); }

struct Reader
{
	const uint8_t *p;
	uint8_t U8( void ) { return *p++; }
	uint16_t U16( void ) { const uint16_t v = (uint16_t)( p[0] | ( p[1] << 8 )); p += 2; return v; }
	uint32_t U32( void ) { const uint32_t v = (uint32_t)p[0] | ( (uint32_t)p[1] << 8 ) | ( (uint32_t)p[2] << 16 ) | ( (uint32_t)p[3] << 24 ); p += 4; return v; }
	uint64_t U64( void ) { const uint64_t lo = U32(); const uint64_t hi = U32(); return lo | ( hi << 32 ); }
	float F( void ) { const uint32_t v = U32(); float f; memcpy( &f, &v, 4 ); return f; }
	tf_nav::Vec3 V( void ) { tf_nav::Vec3 v; v.x = F(); v.y = F(); v.z = F(); return v; }
};

bool Finite( float f ) { return isfinite( f ) != 0; }
bool Finite( const tf_nav::Vec3 &v ) { return Finite( v.x ) && Finite( v.y ) && Finite( v.z ); }

char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool SameName( const char *a, const char *b )		// both fixed 32-byte fields, case-insensitive, stops at the first NUL
{
	for( int i = 0; i < 32; i++ )
	{
		if( Lower( a[i] ) != Lower( b[i] ))
			return false;
		if( !a[i] )
			return true;
	}
	return true;
}

Check Fail( Why *why, Why w, Check c )
{
	if( why ) *why = w;
	return c;
}
}

uint64_t Fnv1a64( const uint8_t *data, size_t size, uint64_t seed )
{
	uint64_t h = seed;
	for( size_t i = 0; i < size; i++ )
	{
		h ^= data[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

uint64_t ParamsHash( const Params &p )
{
	std::vector<uint8_t> b;
	PutF( b, p.sampleStep ); PutF( b, p.stepHeight ); PutF( b, p.jumpUp ); PutF( b, p.maxDrop );
	PutF( b, p.minNormalZ ); PutF( b, p.standHeight ); PutF( b, p.crouchHeight ); PutF( b, p.halfWidth );
	PutU32( b, (uint32_t)p.maxAreaSamples );
	PutF( b, p.crouchJumpUp );
	return Fnv1a64( b.data(), b.size() );
}

void Serialize( const Mesh &m, const Key &k, std::vector<uint8_t> &out )
{
	out.clear();
	out.reserve( kHeaderBytes + m.areas.size() * kAreaBytes + m.conns.size() * kConnBytes + m.ladders.size() * kLadderBytes
		+ m.spots.size() * kSpotBytes + kChecksumBytes );
	for( int i = 0; i < 8; i++ ) PutU8( out, (uint8_t)kMagic[i] );
	PutU32( out, (uint32_t)kFileVersion );
	PutU32( out, (uint32_t)kGeneratorVersion );
	bool ended = false;
	for( int i = 0; i < 32; i++ )		// the name field: at most 31 characters, zero padded
	{
		const char c = ( ended || i == 31 ) ? 0 : k.mapName[i];
		if( !c ) ended = true;
		PutU8( out, (uint8_t)c );
	}
	PutU32( out, (uint32_t)k.bspSize );
	PutU64( out, k.bspHash );
	PutU64( out, k.paramsHash );
	PutU32( out, (uint32_t)m.areas.size() );
	PutU32( out, (uint32_t)m.conns.size() );
	PutU32( out, (uint32_t)m.ladders.size() );
	PutU32( out, (uint32_t)m.spots.size() );
	for( const Area &a : m.areas )
	{
		PutV( out, a.lo ); PutV( out, a.hi );
		for( int i = 0; i < 4; i++ ) PutF( out, a.z[i] );
		PutU16( out, a.attrs );
		PutU32( out, a.firstConn ); PutU32( out, a.connCount ); PutU32( out, a.firstSpot ); PutU32( out, a.spotCount );
	}
	for( const Connection &c : m.conns )
	{
		PutU32( out, c.from ); PutU32( out, c.to ); PutU8( out, (uint8_t)c.kind ); PutF( out, c.dz );
		PutV( out, c.outPos ); PutV( out, c.inPos ); PutU8( out, c.hasPos );
	}
	for( const Ladder &l : m.ladders )
	{
		PutV( out, l.bottom ); PutV( out, l.top ); PutU32( out, l.bottomArea ); PutU32( out, l.topArea );
	}
	for( const Spot &s : m.spots )
	{
		PutV( out, s.pos ); PutU8( out, s.flags ); PutU32( out, s.area );
	}
	PutU64( out, Fnv1a64( out.data(), out.size()));
}

Check Parse( const uint8_t *data, size_t size, const Key &expected, Mesh &out, Why *why )
{
	if( why ) *why = Why::None;
	if( size > kMaxFileBytes )
		return Fail( why, Why::TooBig, Check::Corrupt );
	if( !data || size < kHeaderBytes + kChecksumBytes )
		return Fail( why, Why::Truncated, Check::Corrupt );
	if( memcmp( data, kMagic, 8 ) != 0 )
		return Fail( why, Why::Magic, Check::Corrupt );

	Reader r = { data + 8 };
	const int32_t fileVersion = (int32_t)r.U32();
	const int32_t genVersion = (int32_t)r.U32();
	char name[32];
	memcpy( name, r.p, 32 ); r.p += 32;
	const int32_t bspSize = (int32_t)r.U32();
	const uint64_t bspHash = r.U64();
	const uint64_t paramsHash = r.U64();
	const int32_t nAreas = (int32_t)r.U32(), nConns = (int32_t)r.U32(), nLadders = (int32_t)r.U32(), nSpots = (int32_t)r.U32();

	if( fileVersion != kFileVersion )
		return Fail( why, Why::FileVersion, Check::Corrupt );
	if( nAreas < 0 || nAreas > kMaxAreas || nConns < 0 || nConns > kMaxConnections
		|| nLadders < 0 || nLadders > kMaxLadders || nSpots < 0 || nSpots > kMaxSpots )
		return Fail( why, Why::Counts, Check::Corrupt );
	const uint64_t want = kHeaderBytes + (uint64_t)nAreas * kAreaBytes + (uint64_t)nConns * kConnBytes
		+ (uint64_t)nLadders * kLadderBytes + (uint64_t)nSpots * kSpotBytes + kChecksumBytes;
	if( want != (uint64_t)size )
		return Fail( why, Why::Truncated, Check::Corrupt );
	Reader c = { data + size - kChecksumBytes };
	if( c.U64() != Fnv1a64( data, size - kChecksumBytes ))
		return Fail( why, Why::Checksum, Check::Corrupt );

	// the file is intact: now is it the file for this map and generator
	if( genVersion != kGeneratorVersion )
		return Fail( why, Why::GeneratorVersion, Check::Stale );
	char want_name[32];
	memcpy( want_name, expected.mapName, 32 );
	want_name[31] = 0;
	name[31] = 0;
	if( !SameName( name, want_name ))
		return Fail( why, Why::MapName, Check::Stale );
	if( bspSize != expected.bspSize )
		return Fail( why, Why::BspSize, Check::Stale );
	if( bspHash != expected.bspHash )
		return Fail( why, Why::BspHash, Check::Stale );
	if( paramsHash != expected.paramsHash )
		return Fail( why, Why::Params, Check::Stale );

	Mesh m;
	m.areas.resize( nAreas ); m.conns.resize( nConns ); m.ladders.resize( nLadders ); m.spots.resize( nSpots );
	bool finite = true;
	for( Area &a : m.areas )
	{
		a.lo = r.V(); a.hi = r.V();
		for( int i = 0; i < 4; i++ ) a.z[i] = r.F();
		a.attrs = r.U16();
		a.firstConn = r.U32(); a.connCount = r.U32(); a.firstSpot = r.U32(); a.spotCount = r.U32();
		finite = finite && Finite( a.lo ) && Finite( a.hi ) && Finite( a.z[0] ) && Finite( a.z[1] ) && Finite( a.z[2] ) && Finite( a.z[3] );
	}
	for( Connection &cn : m.conns )
	{
		cn.from = r.U32(); cn.to = r.U32(); cn.kind = (ConnKind)r.U8(); cn.dz = r.F();
		cn.outPos = r.V(); cn.inPos = r.V(); cn.hasPos = r.U8();
		finite = finite && Finite( cn.dz ) && Finite( cn.outPos ) && Finite( cn.inPos );
	}
	for( Ladder &l : m.ladders )
	{
		l.bottom = r.V(); l.top = r.V(); l.bottomArea = r.U32(); l.topArea = r.U32();
		finite = finite && Finite( l.bottom ) && Finite( l.top );
	}
	for( Spot &s : m.spots )
	{
		s.pos = r.V(); s.flags = r.U8(); s.area = r.U32();
		finite = finite && Finite( s.pos );
	}

	const uint64_t na = (uint64_t)nAreas;
	for( const Area &a : m.areas )
	{
		if( (uint64_t)a.firstConn + a.connCount > (uint64_t)nConns || (uint64_t)a.firstSpot + a.spotCount > (uint64_t)nSpots )
			return Fail( why, Why::Index, Check::Corrupt );
	}
	for( const Connection &cn : m.conns )
	{
		if( cn.from >= na || cn.to >= na || (uint8_t)cn.kind > (uint8_t)ConnKind::CrouchJump )
			return Fail( why, Why::Index, Check::Corrupt );
	}
	for( const Ladder &l : m.ladders )
	{
		if( l.bottomArea >= na || l.topArea >= na )
			return Fail( why, Why::Index, Check::Corrupt );
	}
	for( const Spot &s : m.spots )
	{
		if( s.area >= na )
			return Fail( why, Why::Index, Check::Corrupt );
	}
	if( !finite )
		return Fail( why, Why::NonFinite, Check::Corrupt );

	m.stats.areas = nAreas;
	m.stats.connections = nConns;
	m.stats.ladders = nLadders;
	m.stats.spots = nSpots;
	out = m;
	return Check::Valid;
}

const char *WhyName( Why w )
{
	switch( w )
	{
	case Why::None: return "none";
	case Why::Magic: return "magic";
	case Why::FileVersion: return "file-version";
	case Why::GeneratorVersion: return "generator-version";
	case Why::MapName: return "map-name";
	case Why::BspSize: return "bsp-size";
	case Why::BspHash: return "bsp-hash";
	case Why::Params: return "params";
	case Why::Counts: return "counts";
	case Why::Truncated: return "truncated";
	case Why::Index: return "index";
	case Why::NonFinite: return "non-finite";
	case Why::Checksum: return "checksum";
	case Why::TooBig: return "too-big";
	}
	return "?";
}
}
