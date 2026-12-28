/*
tf_navmesh_selftest.cpp - tf_navmesh_selftest console command (Tactical Force P15cb.1)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure navigation mesh module in game_shared/nav
(source choice R1, cache file, key, mesh -> graph compiler) on synthetic data.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "nav/tf_nav_source.h"
#include "nav/tf_navmesh_file.h"
#include "nav/tf_navmesh_compile.h"
#include "nav/tf_navmesh_gen.h"
#include "nav/tf_navmesh_spots.h"
#include "nav/tf_nav_search.h"
#include <string.h>
#include <math.h>
#include <algorithm>
#include <limits>
#include <vector>

using namespace tf_navmesh;
using namespace tf_nav_source;
using tf_navmesh_file::Check;
using tf_navmesh_file::Why;

namespace
{
int g_passed, g_failed;

void CheckT( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

// ---- mesh helpers ----
int AddArea( Mesh &m, float x0, float y0, float x1, float y1, float z, uint16_t attrs = 0 )
{
	Area a = {};
	a.lo = tf_nav::MakeVec3( x0, y0, z );
	a.hi = tf_nav::MakeVec3( x1, y1, z );
	for( int i = 0; i < 4; i++ ) a.z[i] = z;
	a.attrs = attrs;
	m.areas.push_back( a );
	return (int)m.areas.size() - 1;
}

void Conn( Mesh &m, int a, int b, ConnKind k = ConnKind::Walk, float dz = 0.0f )
{
	Connection c = { (uint32_t)a, (uint32_t)b, k, dz };
	m.conns.push_back( c );
}

void Bi( Mesh &m, int a, int b ) { Conn( m, a, b ); Conn( m, b, a ); }

void AddSpot( Mesh &m, int area, uint8_t flags )
{
	Spot s = { m.areas[area].lo, flags, (uint32_t)area };
	m.spots.push_back( s );
}

// grid of n x n areas of 32 x 32, walk-linked to the 4 neighbours; id = j * n + i
void MakeGrid( Mesh &m, int n, int crouchColumns = 0 )
{
	m.Clear();
	for( int j = 0; j < n; j++ )
		for( int i = 0; i < n; i++ )
			AddArea( m, i * 32.0f, j * 32.0f, i * 32.0f + 32.0f, j * 32.0f + 32.0f, 0.0f, i < crouchColumns ? kAreaCrouch : 0 );
	for( int j = 0; j < n; j++ )
		for( int i = 0; i < n; i++ )
		{
			if( i + 1 < n ) Bi( m, j * n + i, j * n + i + 1 );
			if( j + 1 < n ) Bi( m, j * n + i, ( j + 1 ) * n + i );
		}
}

Params TestParams( void )
{
	Params p = { 24.0f, 18.0f, 41.0f, 200.0f, 0.7f, 72.0f, 36.0f, 16.0f, 16 };
	return p;
}

tf_navmesh_file::Key MakeKey( const char *name, int bspSize = 12345, uint64_t hash = 0x1122334455667788ull )
{
	tf_navmesh_file::Key k;
	memset( &k, 0, sizeof( k ));
	strncpy( k.mapName, name, 31 );
	k.bspSize = bspSize;
	k.bspHash = hash;
	k.paramsHash = tf_navmesh_file::ParamsHash( TestParams());
	return k;
}

// every attribute, connection kind, a ladder and spots; the ranges are consistent
Mesh MakeFullMesh( void )
{
	Mesh m;
	AddArea( m, 0, 0, 64, 64, 0, 0x7F );
	AddArea( m, 64, 0, 128, 64, 10, kAreaCrouch );
	AddArea( m, 0, 64, 64, 128, 40, 0 );
	m.areas[0].z[1] = 3.5f; m.areas[0].z[2] = -2.0f;
	Conn( m, 0, 1, ConnKind::Walk, 10 );
	m.conns.back().outPos = tf_nav::MakeVec3( 60, 30, 0 ); m.conns.back().inPos = tf_nav::MakeVec3( 84, 30, 10 ); m.conns.back().hasPos = 1;
	Conn( m, 1, 0, ConnKind::Walk, -10 );
	Conn( m, 1, 2, ConnKind::JumpUp, 30 );
	Conn( m, 2, 1, ConnKind::Drop, -30 );
	Conn( m, 2, 0, ConnKind::Ladder, -40 );
	m.areas[0].firstConn = 0; m.areas[0].connCount = 1;
	m.areas[1].firstConn = 1; m.areas[1].connCount = 2;
	m.areas[2].firstConn = 3; m.areas[2].connCount = 2;
	AddSpot( m, 0, kSpotCover );
	AddSpot( m, 1, kSpotSniper | kSpotExposed );
	AddSpot( m, 1, kSpotIdealSniper );
	m.areas[0].firstSpot = 0; m.areas[0].spotCount = 1;
	m.areas[1].firstSpot = 1; m.areas[1].spotCount = 2;
	m.areas[2].firstSpot = 3; m.areas[2].spotCount = 0;
	Ladder l = { tf_nav::MakeVec3( 30, 60, 0 ), tf_nav::MakeVec3( 30, 66, 40 ), 0, 2 };
	m.ladders.push_back( l );
	return m;
}

bool VecEq( const tf_nav::Vec3 &a, const tf_nav::Vec3 &b ) { return a.x == b.x && a.y == b.y && a.z == b.z; }

bool MeshEq( const Mesh &a, const Mesh &b )
{
	if( a.areas.size() != b.areas.size() || a.conns.size() != b.conns.size() || a.ladders.size() != b.ladders.size() || a.spots.size() != b.spots.size())
		return false;
	for( size_t i = 0; i < a.areas.size(); i++ )
	{
		const Area &x = a.areas[i], &y = b.areas[i];
		if( !VecEq( x.lo, y.lo ) || !VecEq( x.hi, y.hi ) || x.attrs != y.attrs || x.firstConn != y.firstConn || x.connCount != y.connCount
			|| x.firstSpot != y.firstSpot || x.spotCount != y.spotCount )
			return false;
		for( int k = 0; k < 4; k++ ) if( x.z[k] != y.z[k] ) return false;
	}
	for( size_t i = 0; i < a.conns.size(); i++ )
		if( a.conns[i].from != b.conns[i].from || a.conns[i].to != b.conns[i].to || a.conns[i].kind != b.conns[i].kind || a.conns[i].dz != b.conns[i].dz
			|| a.conns[i].hasPos != b.conns[i].hasPos || !VecEq( a.conns[i].outPos, b.conns[i].outPos ) || !VecEq( a.conns[i].inPos, b.conns[i].inPos ))
			return false;
	for( size_t i = 0; i < a.ladders.size(); i++ )
		if( !VecEq( a.ladders[i].bottom, b.ladders[i].bottom ) || !VecEq( a.ladders[i].top, b.ladders[i].top )
			|| a.ladders[i].bottomArea != b.ladders[i].bottomArea || a.ladders[i].topArea != b.ladders[i].topArea )
			return false;
	for( size_t i = 0; i < a.spots.size(); i++ )
		if( !VecEq( a.spots[i].pos, b.spots[i].pos ) || a.spots[i].flags != b.spots[i].flags || a.spots[i].area != b.spots[i].area )
			return false;
	return true;
}

void Refix( std::vector<uint8_t> &b )		// recompute the trailing checksum after a patch
{
	const uint64_t h = tf_navmesh_file::Fnv1a64( b.data(), b.size() - 8 );
	for( int i = 0; i < 8; i++ ) b[b.size() - 8 + i] = (uint8_t)( h >> ( 8 * i ));
}

void PutU32At( std::vector<uint8_t> &b, size_t off, uint32_t v )
{
	for( int i = 0; i < 4; i++ ) b[off + i] = (uint8_t)( v >> ( 8 * i ));
}

// parses and checks the result, the reason and that `out` was not touched on a failure
void Expect( const std::vector<uint8_t> &bytes, const tf_navmesh_file::Key &k, Check want, Why wantWhy, const char *name )
{
	Mesh out;
	AddArea( out, 1, 2, 3, 4, 5 );
	const Mesh before = out;
	Why why = Why::Magic;
	const Check got = tf_navmesh_file::Parse( bytes.empty() ? NULL : bytes.data(), bytes.size(), k, out, &why );
	bool ok = got == want && why == wantWhy;
	if( want != Check::Valid ) ok = ok && MeshEq( out, before );
	CheckT( ok, name );
}

// ---- R1 ----
void TestNavSourcePriority( void )
{
	// rows: mesh allowed, ignore pwf; then per pwf (Valid, Missing, Invalid) the cache states NotRead, Valid, Missing, Stale, Corrupt
	// W waypoints, C mesh cache, G mesh generate, N none
	struct Row { bool mesh, ign; const char *valid, *missing, *invalid; };
	const Row rows[] = {
		{ true, false, "WWWWW", "GCGGG", "GCGGG" },
		{ true, true, "GCGGG", "GCGGG", "GCGGG" },
		{ false, false, "WWWWW", "NNNNN", "NNNNN" },
		{ false, true, "NNNNN", "NNNNN", "NNNNN" },
	};
	int bad = 0, cases = 0;
	for( const Row &r : rows )
		for( int p = 0; p < 3; p++ )
			for( int c = 0; c < 5; c++ )
			{
				const char *s = p == 0 ? r.valid : ( p == 1 ? r.missing : r.invalid );
				const Source want = s[c] == 'W' ? Source::Waypoints : ( s[c] == 'C' ? Source::MeshCache : ( s[c] == 'G' ? Source::MeshGenerate : Source::None ));
				Inputs in = { (PwfState)p, (CacheState)c, r.mesh, r.ign };
				cases++;
				if( Choose( in ) != want ) bad++;
			}
	CheckT( cases == 60 && bad == 0, "NavSource: all 60 combinations" );

	Inputs in = { PwfState::Valid, CacheState::Valid, true, false };
	CheckT( Choose( in ) == Source::Waypoints, "NavSource: valid pwf + valid cache -> waypoints (a waypoint file that appears for a cached map wins)" );
	in.cache = CacheState::Stale;
	CheckT( Choose( in ) == Source::Waypoints, "NavSource: valid pwf + stale cache -> waypoints" );
	in.cache = CacheState::Corrupt;
	CheckT( Choose( in ) == Source::Waypoints, "NavSource: valid pwf + corrupt cache -> waypoints" );
	in.cache = CacheState::Missing;
	CheckT( Choose( in ) == Source::Waypoints, "NavSource: valid pwf + missing cache -> waypoints" );
	in.cache = CacheState::Valid; in.ignorePwf = true;
	CheckT( Choose( in ) == Source::MeshCache, "NavSource: valid pwf ignored + valid cache -> mesh cache" );
	in.pwf = PwfState::Missing; in.ignorePwf = false;
	CheckT( Choose( in ) == Source::MeshCache, "NavSource: missing pwf + valid cache -> mesh cache" );
	in.cache = CacheState::Stale;
	CheckT( Choose( in ) == Source::MeshGenerate, "NavSource: missing pwf + stale cache -> generate" );
	in.cache = CacheState::NotRead;
	CheckT( Choose( in ) == Source::MeshGenerate, "NavSource: missing pwf + not-read cache -> generate (a mesh is needed)" );
	in.pwf = PwfState::Invalid; in.cache = CacheState::Missing;
	CheckT( Choose( in ) == Source::MeshGenerate, "NavSource: invalid pwf + missing cache -> generate" );
	in.pwf = PwfState::Missing; in.meshAllowed = false;
	CheckT( Choose( in ) == Source::None, "NavSource: mesh off + missing pwf -> none" );

	bool needsOk = true;
	for( int p = 0; p < 3; p++ )
		for( int mesh = 0; mesh < 2; mesh++ )
			for( int ign = 0; ign < 2; ign++ )
			{
				const bool want = mesh && !( p == 0 && !ign );
				if( NeedsCache( (PwfState)p, mesh != 0, ign != 0 ) != want ) needsOk = false;
			}
	CheckT( needsOk, "NavSource: NeedsCache over all 12 rows" );
	CheckT( !NeedsCache( PwfState::Valid, true, false ) && !NeedsCache( PwfState::Missing, false, false ) && NeedsCache( PwfState::Valid, true, true ),
		"NavSource: NeedsCache false for valid pwf and for mesh off" );

	CheckT( !strcmp( Name( Source::Waypoints ), "waypoints" ) && !strcmp( Name( Source::MeshCache ), "mesh-cache" )
		&& !strcmp( Name( Source::MeshGenerate ), "mesh-generate" ) && !strcmp( Name( Source::None ), "none" ) && !strcmp( Name( (Source)9 ), "?" ), "NavSource: Name" );
	CheckT( !strcmp( PwfName( PwfState::Valid ), "valid" ) && !strcmp( PwfName( PwfState::Missing ), "missing" )
		&& !strcmp( PwfName( PwfState::Invalid ), "invalid" ) && !strcmp( PwfName( (PwfState)9 ), "?" ), "NavSource: PwfName" );
	CheckT( !strcmp( CacheName( CacheState::NotRead ), "not-read" ) && !strcmp( CacheName( CacheState::Valid ), "valid" )
		&& !strcmp( CacheName( CacheState::Missing ), "missing" ) && !strcmp( CacheName( CacheState::Stale ), "stale" )
		&& !strcmp( CacheName( CacheState::Corrupt ), "corrupt" ) && !strcmp( CacheName( (CacheState)9 ), "?" ), "NavSource: CacheName" );
}

void TestNavMeshFileRoundTrip( void )
{
	const Mesh m = MakeFullMesh();
	const tf_navmesh_file::Key k = MakeKey( "fy_test" );
	std::vector<uint8_t> bytes;
	tf_navmesh_file::Serialize( m, k, bytes );
	CheckT( bytes.size() == tf_navmesh_file::kHeaderBytes + 3 * tf_navmesh_file::kAreaBytes + 5 * tf_navmesh_file::kConnBytes
		+ tf_navmesh_file::kLadderBytes + 3 * tf_navmesh_file::kSpotBytes + tf_navmesh_file::kChecksumBytes, "NavMeshFile: size = header + records + checksum" );
	Mesh out;
	Why why = Why::Magic;
	CheckT( tf_navmesh_file::Parse( bytes.data(), bytes.size(), k, out, &why ) == Check::Valid && why == Why::None, "NavMeshFile: round trip is Valid" );
	CheckT( MeshEq( m, out ), "NavMeshFile: round trip mesh equals field by field" );
	std::vector<uint8_t> again;
	tf_navmesh_file::Serialize( out, k, again );
	CheckT( again == bytes, "NavMeshFile: serialising the parsed mesh gives the same bytes" );
	CheckT( out.areas[0].attrs == 0x7F && out.conns[2].kind == ConnKind::JumpUp && out.conns[3].kind == ConnKind::Drop && out.conns[4].kind == ConnKind::Ladder,
		"NavMeshFile: attributes and all connection kinds kept" );

	const Mesh empty;
	tf_navmesh_file::Serialize( empty, k, bytes );
	Mesh out2;
	AddArea( out2, 0, 0, 1, 1, 0 );
	CheckT( bytes.size() == tf_navmesh_file::kHeaderBytes + tf_navmesh_file::kChecksumBytes
		&& tf_navmesh_file::Parse( bytes.data(), bytes.size(), k, out2, &why ) == Check::Valid && out2.areas.empty(), "NavMeshFile: an empty mesh round-trips" );
	CheckT( tf_navmesh_file::Parse( bytes.data(), bytes.size(), k, out2, NULL ) == Check::Valid, "NavMeshFile: Parse accepts a null why" );
}

void TestNavMeshFileRejects( void )
{
	const Mesh m = MakeFullMesh();
	const tf_navmesh_file::Key k = MakeKey( "fy_test" );
	std::vector<uint8_t> good;
	tf_navmesh_file::Serialize( m, k, good );
	const size_t aEnd = tf_navmesh_file::kHeaderBytes + 3 * tf_navmesh_file::kAreaBytes;
	const size_t cEnd = aEnd + 5 * tf_navmesh_file::kConnBytes;
	const size_t lEnd = cEnd + tf_navmesh_file::kLadderBytes;

	Expect( good, k, Check::Valid, Why::None, "NavMeshFile reject: the good file is Valid" );

	std::vector<uint8_t> b = good;
	b[0] = 'X';
	Expect( b, k, Check::Corrupt, Why::Magic, "NavMeshFile reject: wrong magic" );
	b = good; PutU32At( b, 8, 3 ); Refix( b );
	Expect( b, k, Check::Corrupt, Why::FileVersion, "NavMeshFile reject: file version 3" );
	b = good; PutU32At( b, 8, 1 ); Refix( b );
	Expect( b, k, Check::Corrupt, Why::FileVersion, "NavMeshFile reject: the old file version 1" );
	b = good; PutU32At( b, 12, kGeneratorVersion + 1 ); Refix( b );
	Expect( b, k, Check::Stale, Why::GeneratorVersion, "NavMeshFile reject: generator version + 1 is stale" );

	Expect( good, MakeKey( "fy_other" ), Check::Stale, Why::MapName, "NavMeshFile reject: other map name is stale" );
	Expect( good, MakeKey( "FY_TEST" ), Check::Valid, Why::None, "NavMeshFile reject: the same name in other case is Valid" );
	Expect( good, MakeKey( "fy_test", 12346 ), Check::Stale, Why::BspSize, "NavMeshFile reject: other BSP size is stale" );
	Expect( good, MakeKey( "fy_test", 12345, 0x99ull ), Check::Stale, Why::BspHash, "NavMeshFile reject: other BSP hash is stale" );
	tf_navmesh_file::Key kp = k;
	kp.paramsHash ^= 1;
	Expect( good, kp, Check::Stale, Why::Params, "NavMeshFile reject: other params hash is stale" );

	const uint32_t limits[4] = { (uint32_t)kMaxAreas + 1, (uint32_t)kMaxConnections + 1, (uint32_t)kMaxLadders + 1, (uint32_t)kMaxSpots + 1 };
	const char *limitNames[4] = { "areas", "connections", "ladders", "spots" };
	for( int i = 0; i < 4; i++ )
	{
		b = good; PutU32At( b, 68 + 4 * i, limits[i] ); Refix( b );
		char name[96];
		snprintf( name, sizeof( name ), "NavMeshFile reject: too many %s", limitNames[i] );
		Expect( b, k, Check::Corrupt, Why::Counts, name );
	}
	b = good; PutU32At( b, 68, 0xFFFFFFFFu ); Refix( b );
	Expect( b, k, Check::Corrupt, Why::Counts, "NavMeshFile reject: a negative count" );

	b.assign( good.begin(), good.begin() + 50 );
	Expect( b, k, Check::Corrupt, Why::Truncated, "NavMeshFile reject: truncated inside the header" );
	const size_t cuts[4] = { tf_navmesh_file::kHeaderBytes + 20, aEnd + 6, cEnd + 5, lEnd + 4 };
	const char *cutNames[4] = { "areas", "connections", "ladders", "spots" };
	for( int i = 0; i < 4; i++ )
	{
		b.assign( good.begin(), good.begin() + cuts[i] );
		char name[96];
		snprintf( name, sizeof( name ), "NavMeshFile reject: truncated inside the %s", cutNames[i] );
		Expect( b, k, Check::Corrupt, Why::Truncated, name );
	}
	b.assign( good.begin(), good.end() - 1 );
	Expect( b, k, Check::Corrupt, Why::Truncated, "NavMeshFile reject: the checksum cut short" );
	Expect( std::vector<uint8_t>(), k, Check::Corrupt, Why::Truncated, "NavMeshFile reject: empty input" );

	Mesh bad = m;
	bad.conns[1].to = 99;
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::Index, "NavMeshFile reject: connection to out of range" );
	bad = m; bad.conns[0].from = 99;
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::Index, "NavMeshFile reject: connection from out of range" );
	bad = m; bad.conns[0].kind = (ConnKind)9;
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::Index, "NavMeshFile reject: connection kind out of range" );
	bad = m; bad.ladders[0].topArea = 3;
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::Index, "NavMeshFile reject: ladder area out of range" );
	bad = m; bad.spots[0].area = 77;
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::Index, "NavMeshFile reject: spot area out of range" );
	bad = m; bad.areas[1].connCount = 5;
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::Index, "NavMeshFile reject: area connection range out of range" );
	bad = m; bad.areas[1].firstSpot = 2; bad.areas[1].spotCount = 4;
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::Index, "NavMeshFile reject: area spot range out of range" );
	bad = m; bad.areas[0].lo.x = std::numeric_limits<float>::quiet_NaN();
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::NonFinite, "NavMeshFile reject: a NaN" );
	bad = m; bad.conns[0].dz = std::numeric_limits<float>::infinity();
	tf_navmesh_file::Serialize( bad, k, b );
	Expect( b, k, Check::Corrupt, Why::NonFinite, "NavMeshFile reject: an infinity" );

	b = good; b[tf_navmesh_file::kHeaderBytes + 10] ^= 0x40;
	Expect( b, k, Check::Corrupt, Why::Checksum, "NavMeshFile reject: one flipped byte in an area" );
	b = good; b[60] ^= 1;
	Expect( b, k, Check::Corrupt, Why::Checksum, "NavMeshFile reject: a flipped header byte is corrupt, not stale" );
	b.assign( kMaxFileBytes + 1, 0 );
	Expect( b, k, Check::Corrupt, Why::TooBig, "NavMeshFile reject: file above the size limit" );

	CheckT( !strcmp( tf_navmesh_file::WhyName( Why::None ), "none" ) && !strcmp( tf_navmesh_file::WhyName( Why::Magic ), "magic" )
		&& !strcmp( tf_navmesh_file::WhyName( Why::FileVersion ), "file-version" ) && !strcmp( tf_navmesh_file::WhyName( Why::GeneratorVersion ), "generator-version" )
		&& !strcmp( tf_navmesh_file::WhyName( Why::MapName ), "map-name" ) && !strcmp( tf_navmesh_file::WhyName( Why::BspSize ), "bsp-size" )
		&& !strcmp( tf_navmesh_file::WhyName( Why::BspHash ), "bsp-hash" ) && !strcmp( tf_navmesh_file::WhyName( Why::Params ), "params" )
		&& !strcmp( tf_navmesh_file::WhyName( Why::Counts ), "counts" ) && !strcmp( tf_navmesh_file::WhyName( Why::Truncated ), "truncated" )
		&& !strcmp( tf_navmesh_file::WhyName( Why::Index ), "index" ) && !strcmp( tf_navmesh_file::WhyName( Why::NonFinite ), "non-finite" )
		&& !strcmp( tf_navmesh_file::WhyName( Why::Checksum ), "checksum" ) && !strcmp( tf_navmesh_file::WhyName( Why::TooBig ), "too-big" )
		&& !strcmp( tf_navmesh_file::WhyName( (Why)99 ), "?" ), "NavMeshFile: WhyName" );
}

void TestNavMeshKey( void )
{
	CheckT( tf_navmesh_file::Fnv1a64( NULL, 0 ) == 0xcbf29ce484222325ull, "NavMeshKey: FNV-1a 64 of empty" );
	const uint8_t a = 'a';
	CheckT( tf_navmesh_file::Fnv1a64( &a, 1 ) == 0xaf63dc4c8601ec8cull, "NavMeshKey: FNV-1a 64 of \"a\"" );
	const uint8_t foobar[6] = { 'f', 'o', 'o', 'b', 'a', 'r' };
	CheckT( tf_navmesh_file::Fnv1a64( foobar, 6 ) == 0x85944171f73967e8ull, "NavMeshKey: FNV-1a 64 of \"foobar\"" );
	CheckT( tf_navmesh_file::Fnv1a64( foobar + 3, 3, tf_navmesh_file::Fnv1a64( foobar, 3 )) == 0x85944171f73967e8ull, "NavMeshKey: a seeded chain equals the one-shot hash" );

	const Params p = TestParams();
	Params q = p;
	CheckT( tf_navmesh_file::ParamsHash( p ) == tf_navmesh_file::ParamsHash( q ), "NavMeshKey: equal params, equal hash" );
	int changed = 0;
	for( int f = 0; f < 10; f++ )
	{
		q = p;
		float *fl = &q.sampleStep;
		if( f < 8 ) fl[f] += 1.0f; else if( f == 8 ) q.maxAreaSamples += 1; else q.crouchJumpUp += 1.0f;
		if( tf_navmesh_file::ParamsHash( q ) != tf_navmesh_file::ParamsHash( p )) changed++;
	}
	CheckT( changed == 10, "NavMeshKey: each of the 10 params fields changes the hash" );
}

// ---- compiler ----
class FakeProbe : public tf_nav::IReachProbe
{
public:
	bool reject;
	FakeProbe( bool r ) : reject( r ) {}
	bool Direct( const tf_nav::Vec3 &, const tf_nav::Vec3 & ) const { return !reject; }
};

bool HasLink( const tf_nav::Graph &g, int from, int to )
{
	for( int i = 0; i < g.At( from ).linkCount; i++ )
		if( g.At( from ).links[i].to == to ) return true;
	return false;
}

const tf_nav::Link *FindLink( const tf_nav::Graph &g, int from, int to )
{
	for( int i = 0; i < g.At( from ).linkCount; i++ )
		if( g.At( from ).links[i].to == to ) return &g.At( from ).links[i];
	return NULL;
}

bool GraphEq( const tf_nav::Graph &a, const tf_nav::Graph &b )
{
	if( a.Count() != b.Count()) return false;
	for( int i = 0; i < a.Count(); i++ )
	{
		const tf_nav::Node &x = a.At( i ), &y = b.At( i );
		if( !VecEq( x.origin, y.origin ) || !VecEq( x.floor, y.floor ) || x.flags != y.flags || x.radius != y.radius || x.linkCount != y.linkCount )
			return false;
		for( int l = 0; l < x.linkCount; l++ )
			if( x.links[l].to != y.links[l].to || x.links[l].flags != y.links[l].flags || x.links[l].derived != y.links[l].derived
				|| x.links[l].distance != y.links[l].distance )
				return false;
	}
	return true;
}

using tf_navmesh_compile::CompileParams;
using tf_navmesh_compile::CompileReport;

bool Build( const Mesh &m, tf_nav::Graph &g, CompileReport &r, const tf_nav::IReachProbe *probe = NULL, const CompileParams &cp = CompileParams())
{
	return tf_navmesh_compile::Compile( m, cp, probe, g, r );
}

void TestNavMeshCompile( void )
{
	tf_nav::Graph g;
	CompileReport r;
	Mesh m;

	AddArea( m, 0, 0, 64, 64, 10 );
	CheckT( Build( m, g, r ) && g.Count() == 1 && r.nodes == 1, "NavMeshCompile: one area -> one node" );
	CheckT( Near( g.At( 0 ).floor.x, 32 ) && Near( g.At( 0 ).floor.z, 10 ) && Near( g.At( 0 ).origin.z, 46 ) && g.At( 0 ).flags == 0
		&& Near( g.At( 0 ).radius, 32 ), "NavMeshCompile: node at the centre floor + 36, radius = half side" );
	CheckT( r.areaOfNode.size() == 1 && r.areaOfNode[0] == 0 && r.nodeOfArea.size() == 1 && r.nodeOfArea[0] == 0, "NavMeshCompile: report maps node and area" );

	m.Clear(); AddArea( m, 0, 0, 8, 8, 0 );
	Build( m, g, r );
	CheckT( Near( g.At( 0 ).radius, 16 ), "NavMeshCompile: radius clamped up to 16" );
	m.Clear(); AddArea( m, 0, 0, 400, 400, 0 );
	Build( m, g, r );
	CheckT( Near( g.At( 0 ).radius, 96 ), "NavMeshCompile: radius clamped down to 96" );

	m.Clear(); AddArea( m, 0, 0, 64, 64, 10, kAreaCrouch );
	Build( m, g, r );
	CheckT(( g.At( 0 ).flags & tf_nav::kNodeCrouch ) && Near( g.At( 0 ).origin.z, 28 ), "NavMeshCompile: crouch area -> kNodeCrouch, origin floor + 18" );

	// walk, jump-up, drop
	m.Clear();
	AddArea( m, 0, 0, 64, 64, 0 ); AddArea( m, 64, 0, 128, 64, 30 ); AddArea( m, 128, 0, 192, 64, 0 );
	Conn( m, 0, 1, ConnKind::JumpUp, 30 ); Conn( m, 1, 0, ConnKind::Drop, -30 ); Bi( m, 1, 2 );
	Build( m, g, r );
	const tf_nav::Link *up = FindLink( g, 0, 1 ), *down = FindLink( g, 1, 0 ), *wk = FindLink( g, 1, 2 );
	CheckT( up && ( up->flags & tf_nav::kLinkJump ) && !up->derived, "NavMeshCompile: JumpUp -> kLinkJump" );
	CheckT( down && ( down->derived & tf_nav::kLinkDerivedDrop ) && !( down->flags & tf_nav::kLinkJump ), "NavMeshCompile: Drop -> kLinkDerivedDrop" );
	CheckT( wk && wk->flags == 0 && wk->derived == 0 && FindLink( g, 2, 1 ), "NavMeshCompile: Walk is a plain link both ways" );
	CheckT( up && Near( up->distance, tf_nav::Dist3( g.At( 0 ).floor, g.At( 1 ).floor )), "NavMeshCompile: link distance is the 3D floor distance" );
	CheckT( !FindLink( g, 0, 2 ) && r.links == 4, "NavMeshCompile: no link without a connection, link count reported" );

	// a Ladder-kind connection adds nothing (ladders come from the ladder records)
	m.Clear(); AddArea( m, 0, 0, 64, 64, 0 ); AddArea( m, 200, 0, 264, 64, 0 );
	Conn( m, 0, 1, ConnKind::Ladder );
	Build( m, g, r );
	CheckT( g.At( 0 ).linkCount == 0 && g.At( 1 ).linkCount == 0, "NavMeshCompile: a Ladder-kind connection adds no link" );

	// ladder
	m.Clear(); AddArea( m, 0, 0, 64, 64, 0 ); AddArea( m, 200, 0, 264, 64, 100 );
	Ladder lad = { tf_nav::MakeVec3( 70, 30, 0 ), tf_nav::MakeVec3( 195, 30, 100 ), 0, 1 };
	m.ladders.push_back( lad );
	Build( m, g, r );
	CheckT( g.Count() == 4 && r.ladderNodes == 2 && ( g.At( 2 ).flags & tf_nav::kNodeLadder ) && ( g.At( 3 ).flags & tf_nav::kNodeLadder )
		&& r.areaOfNode[2] == -1 && r.areaOfNode[3] == -1, "NavMeshCompile: a ladder adds 2 kNodeLadder nodes" );
	CheckT( HasLink( g, 2, 3 ) && HasLink( g, 3, 2 ) && HasLink( g, 2, 0 ) && HasLink( g, 0, 2 ) && HasLink( g, 3, 1 ) && HasLink( g, 1, 3 ),
		"NavMeshCompile: ladder nodes linked both ways and to their area nodes" );
	CheckT( g.Analyse( tf_nav::kAbilityPlayerLike ).components == 1, "NavMeshCompile: the ladder joins the two areas" );

	// mission flags
	m.Clear();
	AddArea( m, 0, 0, 64, 64, 0, kAreaBombSite ); AddArea( m, 100, 0, 164, 64, 0, kAreaVipZone ); AddArea( m, 200, 0, 264, 64, 0, kAreaRescue );
	AddArea( m, 300, 0, 364, 64, 0, kAreaSpawnT ); AddArea( m, 400, 0, 464, 64, 0, kAreaSpawnCT ); AddArea( m, 500, 0, 564, 64, 0, kAreaWater );
	Build( m, g, r );
	CheckT( g.At( 0 ).flags == tf_nav::kNodeGoal && g.At( 1 ).flags == tf_nav::kNodeGoal && r.goalNodes == 2, "NavMeshCompile: bomb site and VIP zone -> kNodeGoal" );
	CheckT( g.At( 2 ).flags == tf_nav::kNodeRescue && r.rescueNodes == 1, "NavMeshCompile: rescue -> kNodeRescue" );
	CheckT( g.At( 3 ).flags == tf_nav::kNodeTerrorist && g.At( 4 ).flags == tf_nav::kNodeCounter && g.At( 5 ).flags == 0, "NavMeshCompile: spawn T / CT flags, water adds no node flag" );

	// spots
	m.Clear(); AddArea( m, 0, 0, 64, 64, 0 ); AddArea( m, 100, 0, 164, 64, 0 ); AddArea( m, 200, 0, 264, 64, 0 ); AddArea( m, 300, 0, 364, 64, 0 );
	AddSpot( m, 0, kSpotCover ); AddSpot( m, 1, kSpotSniper ); AddSpot( m, 2, kSpotIdealSniper ); AddSpot( m, 3, kSpotExposed );
	Build( m, g, r );
	CheckT( g.At( 0 ).flags == tf_nav::kNodeCamp && g.At( 1 ).flags == tf_nav::kNodeSniper && g.At( 2 ).flags == tf_nav::kNodeSniper && g.At( 3 ).flags == 0
		&& r.campNodes == 1 && r.sniperNodes == 2, "NavMeshCompile: cover -> camp, sniper and ideal sniper -> sniper, exposed adds none" );

	// 12 neighbours: the 8-link cap keeps one per occupied octant
	m.Clear();
	AddArea( m, -4, -4, 4, 4, 0 );
	for( int k = 0; k < 12; k++ )
	{
		const float ang = ( 7.0f + 30.0f * k ) * 3.14159265f / 180.0f;
		const float cx = 200.0f * cosf( ang ), cy = 200.0f * sinf( ang );
		AddArea( m, cx - 4, cy - 4, cx + 4, cy + 4, 0 );
		Conn( m, 0, k + 1 );
	}
	Build( m, g, r );
	bool octs[8] = {};
	for( int i = 0; i < g.At( 0 ).linkCount; i++ )
	{
		const tf_nav::Vec3 &t = g.At( g.At( 0 ).links[i].to ).floor;
		float deg = atan2f( t.y, t.x ) * 180.0f / 3.14159265f;
		if( deg < 0 ) deg += 360.0f;
		octs[(int)( deg / 45.0f ) & 7] = true;
	}
	bool all = true;
	for( int o = 0; o < 8; o++ ) all = all && octs[o];
	CheckT( g.At( 0 ).linkCount == 8 && all && r.droppedLinks == 4, "NavMeshCompile: 12 neighbours -> 8 links, one per octant, 4 dropped" );
	tf_nav::Graph g2;
	CompileReport r2;
	Build( m, g2, r2 );
	CheckT( GraphEq( g, g2 ) && r.nodes == r2.nodes && r.links == r2.links && r.droppedLinks == r2.droppedLinks && r.areaOfNode == r2.areaOfNode,
		"NavMeshCompile: the same mesh compiled twice gives identical graphs" );

	// portal
	m.Clear(); AddArea( m, 0, 0, 64, 64, 0 ); AddArea( m, 64, 0, 128, 64, 0 ); Bi( m, 0, 1 );
	FakeProbe reject( true ), accept( false );
	Build( m, g, r, &reject );
	CheckT( g.Count() == 3 && r.portals == 1 && r.areaOfNode[2] == -1 && Near( g.At( 2 ).floor.x, 64 ) && Near( g.At( 2 ).floor.y, 32 ),
		"NavMeshCompile: a rejected centre walk gets a portal node at the middle of the shared edge" );
	CheckT( HasLink( g, 0, 2 ) && HasLink( g, 1, 2 ) && HasLink( g, 2, 0 ) && HasLink( g, 2, 1 ) && !HasLink( g, 0, 1 ) && !HasLink( g, 1, 0 ),
		"NavMeshCompile: the portal is linked both ways and replaces the direct link" );
	Build( m, g, r, &accept );
	CheckT( g.Count() == 2 && r.portals == 0 && HasLink( g, 0, 1 ), "NavMeshCompile: an accepting probe inserts no portal" );
	Build( m, g, r, NULL );
	CheckT( g.Count() == 2 && r.portals == 0, "NavMeshCompile: no probe, no portal" );

	// spot with an invalid area, ladder with an invalid area: ignored
	m.Clear(); AddArea( m, 0, 0, 64, 64, 0 );
	Spot bs = { tf_nav::MakeVec3( 0, 0, 0 ), kSpotCover, 9 };
	m.spots.push_back( bs );
	Ladder bl = { tf_nav::MakeVec3( 0, 0, 0 ), tf_nav::MakeVec3( 0, 0, 50 ), 0, 9 };
	m.ladders.push_back( bl );
	CheckT( Build( m, g, r ) && g.Count() == 1 && r.campNodes == 0 && r.ladderNodes == 0, "NavMeshCompile: a spot or ladder naming a missing area is ignored" );
}

void TestNavMeshCompileBudget( void )
{
	tf_nav::Graph g;
	CompileReport r;
	Mesh m;
	CompileParams lim;
	lim.maxNodes = 1024;			// P15cb.7: the graph limit is 4 096 now; these cases keep testing the coarsening at 1 024
	MakeGrid( m, 40 );
	CheckT( Build( m, g, r, NULL, lim ) && g.Count() <= 1024 && r.nodes == g.Count(), "NavMeshCompileBudget: 1 600 areas fit 1 024 nodes" );
	CheckT( r.coarsened == 1600 - g.Count() && r.coarsened > 0, "NavMeshCompileBudget: coarsened is reported" );
	const tf_nav::Graph::Coverage cov = g.Analyse( tf_nav::kAbilityPlayerLike );
	CheckT( cov.components == 1 && cov.largest == g.Count(), "NavMeshCompileBudget: one strongly connected component" );
	bool mapped = r.nodeOfArea.size() == 1600;
	for( size_t i = 0; mapped && i < r.nodeOfArea.size(); i++ )
		mapped = r.nodeOfArea[i] >= 0 && r.nodeOfArea[i] < g.Count();
	CheckT( mapped, "NavMeshCompileBudget: every original area maps to a node" );
	bool linksOk = true;
	for( int i = 0; i < g.Count(); i++ ) linksOk = linksOk && g.At( i ).linkCount <= tf_nav::kMaxLinks;
	CheckT( linksOk, "NavMeshCompileBudget: at most 8 links per node" );

	MakeGrid( m, 40, 20 );
	Build( m, g, r, NULL, lim );
	bool attrs = r.coarsened > 0 && mapped;
	for( int j = 0; j < 40; j++ )
		for( int i = 0; i < 40; i++ )
		{
			const bool crouch = ( g.At( r.nodeOfArea[j * 40 + i] ).flags & tf_nav::kNodeCrouch ) != 0;
			if( crouch != ( i < 20 )) attrs = false;
		}
	CheckT( attrs, "NavMeshCompileBudget: areas of different attributes are never merged" );

	MakeGrid( m, 3 );
	Build( m, g, r );
	CheckT( g.Count() == 9 && r.coarsened == 0, "NavMeshCompileBudget: a mesh under the limit is not coarsened" );
	CompileParams cp;
	cp.maxNodes = 8;
	MakeGrid( m, 4 );
	Build( m, g, r, NULL, cp );
	CheckT( g.Count() <= 8 && r.coarsened == 16 - g.Count(), "NavMeshCompileBudget: a smaller maxNodes is honoured" );

	m.Clear(); AddArea( m, 0, 0, 32, 32, 0, kAreaCrouch ); AddArea( m, 32, 0, 64, 32, 0 ); Bi( m, 0, 1 );
	cp.maxNodes = 1;
	CheckT( Build( m, g, r, NULL, cp ) && g.Count() == 2 && r.coarsened == 0, "NavMeshCompileBudget: nothing to merge stops at the smallest reachable count" );

	m.Clear();
	g.Clear();
	CheckT( !Build( m, g, r ) && g.Count() == 0 && r.nodes == 0, "NavMeshCompileBudget: an empty mesh gives false and an empty graph" );
}

// ---- generator: a box world, the engine double of the self-tests ----
using namespace tf_navmesh_gen;

class BoxWorld : public IWorldQuery
{
public:
	struct SolidBox { float lo[3], hi[3]; };
	struct ContentsBox { Box box; Contents c; };
	struct Ramp { float x0, y0, x1, y1, nx, nz, d; };		// solid below the plane nx * x + nz * z = d inside the rectangle
	std::vector<SolidBox> solids;
	std::vector<ContentsBox> contents;
	std::vector<Box> hazards, ladders;
	std::vector<Zone> zones;
	std::vector<tf_nav::Vec3> seeds;
	std::vector<Ramp> ramps;

	void Solid( float x0, float y0, float z0, float x1, float y1, float z1 )
	{
		SolidBox b = { { x0, y0, z0 }, { x1, y1, z1 } };
		solids.push_back( b );
	}
	void Room( float x0, float y0, float x1, float y1, float h = 240.0f )
	{
		Solid( x0 - 32, y0 - 32, 0, x0, y1 + 32, h ); Solid( x1, y0 - 32, 0, x1 + 32, y1 + 32, h );
		Solid( x0, y0 - 32, 0, x1, y0, h ); Solid( x0, y1, 0, x1, y1 + 32, h );
		Solid( x0 - 32, y0 - 32, h, x1 + 32, y1 + 32, h + 32 );
	}
	void Seed( float x, float y, float z ) { seeds.push_back( tf_nav::MakeVec3( x, y, z )); }

	static void Half( Hull h, float out[3] ) { out[0] = out[1] = 16.0f; out[2] = h == Hull::Stand ? 36.0f : 18.0f; }

	static float RampF( const Ramp &r, const float p[3], const float half[3] )
	{
		return r.nx * p[0] + r.nz * p[2] - r.d - ( fabsf( r.nx ) * half[0] + fabsf( r.nz ) * half[2] );
	}
	static bool InRect( const Ramp &r, const float p[3], const float half[3] )
	{
		return p[0] > r.x0 - half[0] && p[0] < r.x1 + half[0] && p[1] > r.y0 - half[1] && p[1] < r.y1 + half[1];
	}

	bool InsideAt( const float p[3], const float half[3] ) const
	{
		const float eps = 1e-3f;
		for( const SolidBox &b : solids )
		{
			bool in = true;
			for( int i = 0; i < 3 && in; i++ )
				in = p[i] > b.lo[i] - half[i] + eps && p[i] < b.hi[i] + half[i] - eps;
			if( in ) return true;
		}
		for( const Ramp &r : ramps )
			if( RampF( r, p, half ) < -eps && InRect( r, p, half )) return true;
		return false;
	}

	HullTrace Trace( const tf_nav::Vec3 &start, const tf_nav::Vec3 &end, Hull h ) const override
	{
		float half[3], s[3] = { start.x, start.y, start.z }, e[3] = { end.x, end.y, end.z }, d[3];
		Half( h, half );
		for( int i = 0; i < 3; i++ ) d[i] = e[i] - s[i];
		HullTrace out = {};
		out.fraction = 1.0f;
		out.end = end;
		if( InsideAt( s, half ))
		{
			out.fraction = 0.0f;
			out.end = start;
			out.startSolid = true;
			out.allSolid = InsideAt( e, half );
			return out;
		}
		const float eps = 1e-3f;
		float best = 1.0f;
		float normal[3] = { 0, 0, 0 };
		for( const SolidBox &b : solids )
		{
			float tmin = -1e9f, tmax = 1e9f;
			bool miss = false;
			int axis = -1;
			for( int i = 0; i < 3 && !miss; i++ )
			{
				const float lo = b.lo[i] - half[i], hi = b.hi[i] + half[i];
				if( fabsf( d[i] ) < 1e-9f )
				{
					if( !( s[i] > lo + eps && s[i] < hi - eps )) miss = true;
					continue;
				}
				const float t1 = ( lo - s[i] ) / d[i], t2 = ( hi - s[i] ) / d[i];
				const float tn = std::min( t1, t2 ), tf = std::max( t1, t2 );
				if( tn > tmin ) { tmin = tn; axis = i; }
				if( tf < tmax ) tmax = tf;
			}
			if( miss || axis < 0 || tmin >= tmax || tmin < 0.0f || tmin >= best ) continue;
			best = tmin;
			normal[0] = normal[1] = normal[2] = 0.0f;
			normal[axis] = d[axis] > 0.0f ? -1.0f : 1.0f;
		}
		for( const Ramp &r : ramps )
		{
			const float f0 = RampF( r, s, half ), f1 = RampF( r, e, half );
			if( f0 < 0.0f || f1 >= 0.0f ) continue;
			const float t = f0 / ( f0 - f1 );
			const float p[3] = { s[0] + d[0] * t, s[1] + d[1] * t, s[2] + d[2] * t };
			if( t < best && InRect( r, p, half ))
			{
				best = t;
				normal[0] = r.nx; normal[1] = 0.0f; normal[2] = r.nz;
			}
		}
		out.fraction = best;
		out.end = tf_nav::MakeVec3( s[0] + d[0] * best, s[1] + d[1] * best, s[2] + d[2] * best );
		out.normal = tf_nav::MakeVec3( normal[0], normal[1], normal[2] );
		return out;
	}

	Contents PointContents( const tf_nav::Vec3 &p ) const override
	{
		for( const ContentsBox &c : contents )
			if( p.x >= c.box.mins.x && p.x <= c.box.maxs.x && p.y >= c.box.mins.y && p.y <= c.box.maxs.y && p.z >= c.box.mins.z && p.z <= c.box.maxs.z )
				return c.c;
		const float q[3] = { p.x, p.y, p.z }, zero[3] = { 0, 0, 0 };
		return InsideAt( q, zero ) ? Contents::Solid : Contents::Empty;
	}
	int Hazards( Box *out, int max ) const override { int n = std::min( max, (int)hazards.size()); for( int i = 0; i < n; i++ ) out[i] = hazards[i]; return n; }
	int Ladders( Box *out, int max ) const override { int n = std::min( max, (int)ladders.size()); for( int i = 0; i < n; i++ ) out[i] = ladders[i]; return n; }
	int Zones( Zone *out, int max ) const override { int n = std::min( max, (int)zones.size()); for( int i = 0; i < n; i++ ) out[i] = zones[i]; return n; }
	int Seeds( tf_nav::Vec3 *out, int max ) const override { int n = std::min( max, (int)seeds.size()); for( int i = 0; i < n; i++ ) out[i] = seeds[i]; return n; }

	// P15cb.3: a point trace (a ray against the solid boxes and ramps)
	float LineLength( const tf_nav::Vec3 &from, const tf_nav::Vec3 &dir, float maxLen ) const override
	{
		const float s[3] = { from.x, from.y, from.z }, d[3] = { dir.x * maxLen, dir.y * maxLen, dir.z * maxLen };
		float best = 1.0f;
		for( const SolidBox &b : solids )
		{
			float tmin = 0.0f, tmax = 1.0f;
			bool miss = false;
			for( int i = 0; i < 3 && !miss; i++ )
			{
				if( fabsf( d[i] ) < 1e-9f )
				{
					if( !( s[i] > b.lo[i] && s[i] < b.hi[i] )) miss = true;
					continue;
				}
				const float t1 = ( b.lo[i] - s[i] ) / d[i], t2 = ( b.hi[i] - s[i] ) / d[i];
				tmin = std::max( tmin, std::min( t1, t2 ));
				tmax = std::min( tmax, std::max( t1, t2 ));
			}
			if( !miss && tmin < tmax && tmin < best ) best = tmin;
		}
		const float zero[3] = { 0, 0, 0 };
		for( const Ramp &r : ramps )
		{
			const float e[3] = { s[0] + d[0], s[1] + d[1], s[2] + d[2] };
			const float f0 = RampF( r, s, zero ), f1 = RampF( r, e, zero );
			if( f0 < 0.0f ) { best = 0.0f; continue; }
			if( f1 >= 0.0f ) continue;
			const float t = f0 / ( f0 - f1 );
			const float p[3] = { s[0] + d[0] * t, s[1] + d[1] * t, s[2] + d[2] * t };
			if( t < best && InRect( r, p, zero )) best = t;
		}
		return best * maxLen;
	}
};

class FakeClock : public IClock
{
public:
	mutable double t;
	double advance;
	FakeClock( double adv = 0.0 ) : t( 0.0 ), advance( adv ) {}
	double Seconds( void ) const override { t += advance; return t; }
};

BoxWorld NewWorld( void )
{
	BoxWorld w;
	w.Solid( -4000, -4000, -100, 8000, 8000, 0 );		// the ground
	return w;
}

struct GenRun { Status st; FailWhy why; Mesh mesh; };

GenRun Generate( const BoxWorld &w, const tf_navmesh::Params &p )
{
	FakeClock clock;
	Job job;
	job.Begin( p, w, clock );
	GenRun r;
	r.st = job.Step( 1.0e9 );
	r.why = job.Why();
	r.mesh = job.Result();
	return r;
}

GenRun Generate( const BoxWorld &w ) { return Generate( w, ParamsFromMovevars( 18.0f, 800.0f )); }

int AreaAtZ( const Mesh &m, float x, float y, float z )
{
	for( size_t i = 0; i < m.areas.size(); i++ )
	{
		const Area &a = m.areas[i];
		if( x >= a.lo.x && x <= a.hi.x && y >= a.lo.y && y <= a.hi.y && fabsf( AreaFloorZ( a, x, y ) - z ) <= 9.0f ) return (int)i;
	}
	return -1;
}

int KindBetween( const Mesh &m, int a, int b )		// -1 none, else the ConnKind
{
	if( a < 0 || b < 0 ) return -1;
	for( const Connection &c : m.conns )
		if( (int)c.from == a && (int)c.to == b ) return (int)c.kind;
	return -1;
}

int CountAreas( const Mesh &m, float x0, float x1, float z, float tol = 9.0f )		// areas whose centre is in x0..x1 at height z
{
	int n = 0;
	for( const Area &a : m.areas )
	{
		const tf_nav::Vec3 c = AreaCentre( a );
		if( c.x >= x0 && c.x <= x1 && fabsf( c.z - z ) <= tol ) n++;
	}
	return n;
}

// a 600 x 300 room with a box of height h on its right half; seeds on both floors
BoxWorld StepWorld( float h )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 600, 300, h + 240.0f );
	w.Solid( 300, 0, 0, 600, 300, h );
	w.Seed( 100, 100, 36 );
	w.Seed( 450, 100, 36 + h );
	return w;
}

void TestNavMeshParams( void )
{
	Params p = ParamsFromMovevars( 18.0f, 800.0f );
	CheckT( Near( p.stepHeight, 18 ) && Near( p.jumpUp, 41 ) && Near( p.maxDrop, 200 ) && Near( p.sampleStep, 24 ) && p.maxAreaSamples == 16
		&& Near( p.minNormalZ, 0.7f ) && Near( p.standHeight, 72 ) && Near( p.crouchHeight, 36 ) && Near( p.halfWidth, 16 ), "NavMeshParams: gravity 800 -> 18 / 41 / 200" );
	CheckT( Near( p.crouchJumpUp, 59 ), "NavMeshParams: gravity 800 -> crouchJumpUp 59 (jumpUp + 18)" );
	p = ParamsFromMovevars( 18.0f, 400.0f );
	CheckT( Near( p.jumpUp, 86 ) && Near( p.maxDrop, 410 ) && Near( p.crouchJumpUp, 104 ), "NavMeshParams: gravity 400 -> jumpUp 86, maxDrop 410, crouchJumpUp 104" );
	p = ParamsFromMovevars( 16.0f, 800.0f );
	CheckT( Near( p.stepHeight, 16 ), "NavMeshParams: stepsize 16 -> step 16" );
	p = ParamsFromMovevars( 0.0f, 0.0f );
	CheckT( Near( p.stepHeight, 18 ) && Near( p.jumpUp, 41 ), "NavMeshParams: unusable values fall back to 18 / 800" );
	CheckT( !strcmp( PhaseName( Phase::Seed ), "seed" ) && !strcmp( PhaseName( Phase::Sample ), "sample" ) && !strcmp( PhaseName( Phase::Merge ), "merge" )
		&& !strcmp( PhaseName( Phase::Connect ), "connect" ) && !strcmp( PhaseName( Phase::Ladders ), "ladders" ) && !strcmp( PhaseName( Phase::Zones ), "zones" )
		&& !strcmp( PhaseName( Phase::Spots ), "spots" ) && !strcmp( PhaseName( Phase::Done ), "done" ) && !strcmp( PhaseName( Phase::Failed ), "failed" )
		&& !strcmp( PhaseName( (Phase)99 ), "?" ), "NavMeshParams: PhaseName" );
}

void TestNavMeshGenFlat( void )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 384, 384 );
	w.Seed( 192, 192, 36 );
	GenRun r = Generate( w );
	CheckT( r.st == Status::Done && r.mesh.areas.size() == 1 && r.mesh.conns.empty() && r.mesh.stats.samples == 225, "NavMeshGenFlat: a 384 x 384 room is one area of 15 x 15 samples" );
	const Area &a = r.mesh.areas[0];
	CheckT( Near( AreaCentre( a ).z, 0 ) && Near( a.hi.x - a.lo.x, 360 ) && a.attrs == 0, "NavMeshGenFlat: flat at floor level, 360 u wide, no attributes" );

	w = NewWorld();
	w.Room( 0, 0, 768, 384 );
	w.Seed( 192, 192, 36 );
	r = Generate( w );
	CheckT( r.st == Status::Done && r.mesh.areas.size() == 2, "NavMeshGenFlat: a 768 x 384 room is two areas" );
	CheckT( r.mesh.conns.size() == 2 && KindBetween( r.mesh, 0, 1 ) == (int)ConnKind::Walk && KindBetween( r.mesh, 1, 0 ) == (int)ConnKind::Walk, "NavMeshGenFlat: the two areas are linked both ways by Walk" );
	CheckT( r.mesh.areas[0].connCount == 1 && r.mesh.areas[1].connCount == 1 && r.mesh.areas[1].firstConn == 1, "NavMeshGenFlat: connection ranges" );
}

void TestNavMeshGenStep( void )
{
	const float heights[5] = { 18, 19, 41, 42, 201 };
	for( int i = 0; i < 5; i++ )
	{
		const float h = heights[i];
		GenRun r = Generate( StepWorld( h ));
		const int lo = AreaAtZ( r.mesh, 100, 100, 0 ), hi = AreaAtZ( r.mesh, 450, 100, h );
		const int up = KindBetween( r.mesh, lo, hi ), down = KindBetween( r.mesh, hi, lo );
		char name[128];
		bool ok;
		if( i == 0 ) ok = up == (int)ConnKind::Walk && down == (int)ConnKind::Walk;
		else if( i == 1 || i == 2 ) ok = up == (int)ConnKind::JumpUp && down == (int)ConnKind::Drop;
		else if( i == 3 ) ok = up == (int)ConnKind::CrouchJump && down == (int)ConnKind::Drop;
		else ok = up == -1 && down == -1;
		snprintf( name, sizeof( name ), "NavMeshGenStep: %.0f u step (areas %d / %d, up %d, down %d)", h, lo, hi, up, down );
		CheckT( lo >= 0 && hi >= 0 && ok, name );
	}
}

void TestNavMeshGenCrouch( void )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 600, 300 );
	w.Solid( 300, 0, 40, 500, 300, 240 );			// a ceiling bar: 40 u of headroom under it
	w.Seed( 100, 100, 36 );
	GenRun r = Generate( w );
	int crouch = 0, stand = 0;
	for( const Area &a : r.mesh.areas ) { if( a.attrs & kAreaCrouch ) crouch++; else stand++; }
	bool linked = false;
	for( const Connection &c : r.mesh.conns )
		if( c.kind == ConnKind::Walk && (( r.mesh.areas[c.from].attrs ^ r.mesh.areas[c.to].attrs ) & kAreaCrouch )) linked = true;
	CheckT( r.st == Status::Done && crouch > 0 && stand > 0 && linked, "NavMeshGenCrouch: a 40 u tunnel gives crouch areas linked to the standing ones" );
	CheckT( CountAreas( r.mesh, 330, 470, 0 ) > 0 && CountAreas( r.mesh, 530, 590, 0 ) > 0, "NavMeshGenCrouch: the way continues under the bar and out the other side" );

	w = NewWorld();
	w.Room( 0, 0, 600, 300 );
	w.Solid( 300, 0, 30, 500, 300, 240 );			// a 30 u gap: even the crouched hull does not fit
	w.Seed( 100, 100, 36 );
	r = Generate( w );
	CheckT( r.st == Status::Done && CountAreas( r.mesh, 320, 600, 0 ) == 0, "NavMeshGenCrouch: a 30 u gap is not walkable" );
}

void TestNavMeshGenSlope( void )
{
	for( int k = 0; k < 2; k++ )
	{
		const float nz = k == 0 ? 0.75f : 0.65f, nx = -sqrtf( 1.0f - nz * nz );
		BoxWorld w = NewWorld();
		w.Room( 0, 0, 500, 300 );
		BoxWorld::Ramp ramp = { 200, 0, 300, 300, nx, nz, nx * 200.0f };		// z = 0 at x = 200, rising to the right
		w.ramps.push_back( ramp );
		w.Seed( 100, 100, 36 );
		GenRun r = Generate( w );
		bool onRamp = false;
		for( const Area &a : r.mesh.areas )
		{
			const tf_nav::Vec3 c = AreaCentre( a );
			if( c.x > 215 && c.x < 290 && c.z > 15 ) onRamp = true;
		}
		char name[96];
		snprintf( name, sizeof( name ), "NavMeshGenSlope: normal z %.2f is %s", nz, k == 0 ? "walkable" : "not walkable" );
		CheckT( r.st == Status::Done && onRamp == ( k == 0 ), name );
	}
}

void TestNavMeshGenHazard( void )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 600, 300 );
	BoxWorld::ContentsBox lava = { { tf_nav::MakeVec3( 200, 0, -50 ), tf_nav::MakeVec3( 260, 300, 50 ) }, Contents::Lava };
	w.contents.push_back( lava );
	Box hurt = { tf_nav::MakeVec3( 340, 0, -10 ), tf_nav::MakeVec3( 400, 300, 100 ) };
	w.hazards.push_back( hurt );
	BoxWorld::ContentsBox water = { { tf_nav::MakeVec3( 440, 0, 0 ), tf_nav::MakeVec3( 600, 300, 30 ) }, Contents::Water };
	w.contents.push_back( water );
	w.Seed( 100, 100, 36 );
	w.Seed( 300, 100, 36 );
	w.Seed( 500, 100, 36 );
	GenRun r = Generate( w );
	bool inLava = false, inHurt = false, waterOk = false, dryOk = false;
	for( const Area &a : r.mesh.areas )
	{
		const tf_nav::Vec3 c = AreaCentre( a );
		if( c.x >= 200 && c.x <= 260 ) inLava = true;
		if( c.x >= 340 && c.x <= 400 ) inHurt = true;
		if( a.attrs & kAreaWater ) waterOk = true;
		if( !( a.attrs & kAreaWater ) && c.x < 200 ) dryOk = true;
	}
	CheckT( r.st == Status::Done && !inLava && !inHurt, "NavMeshGenHazard: no area in lava or in a damaging trigger_hurt box" );
	CheckT( waterOk && dryOk && r.mesh.stats.water > 0, "NavMeshGenHazard: water gives kAreaWater, dry floor does not" );
}

void TestNavMeshGenLadder( void )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 600, 300, 400.0f );
	w.Solid( 400, 0, 0, 600, 300, 250 );			// a 250 u platform: no jump, no drop
	Box lad = { tf_nav::MakeVec3( 380, 140, 0 ), tf_nav::MakeVec3( 396, 164, 250 ) };
	w.ladders.push_back( lad );
	w.Seed( 100, 100, 36 );
	w.Seed( 500, 100, 36 + 250 );
	GenRun r = Generate( w );
	bool ok = r.mesh.ladders.size() == 1;
	char det[200] = "";
	if( ok )
	{
		const Ladder &l = r.mesh.ladders[0];
		snprintf( det, sizeof( det ), " bottom z %.1f top z %.1f bottomArea %u (lo.x %.0f) topArea %u (lo.x %.0f) kinds %d %d", l.bottom.z, l.top.z, l.bottomArea, r.mesh.areas[l.bottomArea].lo.x,
			l.topArea, r.mesh.areas[l.topArea].lo.x, KindBetween( r.mesh, (int)l.bottomArea, (int)l.topArea ), KindBetween( r.mesh, (int)l.topArea, (int)l.bottomArea ));
		ok = Near( l.bottom.z, 0, 1.0f ) && Near( l.top.z, 250, 1.0f ) && r.mesh.areas[l.bottomArea].lo.x < 380 && r.mesh.areas[l.topArea].lo.x >= 360
			&& KindBetween( r.mesh, (int)l.bottomArea, (int)l.topArea ) == (int)ConnKind::Ladder && KindBetween( r.mesh, (int)l.topArea, (int)l.bottomArea ) == (int)ConnKind::Ladder;
	}
	{ char nm[360]; snprintf( nm, sizeof( nm ), "NavMeshGenLadder: one ladder between the floor and the platform, a Ladder connection pair (st %d ladders %d areas %d)%s", (int)r.st, (int)r.mesh.ladders.size(), (int)r.mesh.areas.size(), det ); CheckT( r.st == Status::Done && ok && r.mesh.stats.ladders == 1, nm ); }
	// the connections stay grouped by area after the ladder rows were added
	bool grouped = true;
	for( size_t i = 0; i < r.mesh.areas.size(); i++ )
		for( uint32_t k = 0; k < r.mesh.areas[i].connCount; k++ )
			if( r.mesh.conns[r.mesh.areas[i].firstConn + k].from != i ) grouped = false;
	CheckT( grouped, "NavMeshGenLadder: connection ranges still match their areas" );
}

void TestNavMeshGenZones( void )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 768, 384 );
	w.Seed( 192, 192, 36 );
	Zone vip = { { tf_nav::MakeVec3( 50, 50, -10 ), tf_nav::MakeVec3( 100, 100, 100 ) }, ZoneKind::VipZone };
	Zone bomb = { { tf_nav::MakeVec3( 500, 50, -10 ), tf_nav::MakeVec3( 600, 100, 100 ) }, ZoneKind::BombSite };
	Zone rescue = { { tf_nav::MakeVec3( 100, 100, 1000 ), tf_nav::MakeVec3( 200, 200, 1100 ) }, ZoneKind::Rescue };
	Zone spawnT = { { tf_nav::MakeVec3( 76, 76, -10 ), tf_nav::MakeVec3( 124, 124, 100 ) }, ZoneKind::SpawnT };
	Zone spawnCT = { { tf_nav::MakeVec3( 676, 276, -10 ), tf_nav::MakeVec3( 724, 324, 100 ) }, ZoneKind::SpawnCT };
	w.zones.push_back( vip ); w.zones.push_back( bomb ); w.zones.push_back( rescue ); w.zones.push_back( spawnT ); w.zones.push_back( spawnCT );
	GenRun r = Generate( w );
	CheckT( r.st == Status::Done && r.mesh.areas.size() == 2, "NavMeshGenZones: two areas" );
	CheckT( r.mesh.areas.size() == 2 && r.mesh.areas[0].attrs == ( kAreaVipZone | kAreaSpawnT ), "NavMeshGenZones: the first area gets the VIP zone and the T spawn only" );
	CheckT( r.mesh.areas.size() == 2 && r.mesh.areas[1].attrs == ( kAreaBombSite | kAreaSpawnCT ), "NavMeshGenZones: the second area gets the bomb site and the CT spawn only (the rescue box is far above)" );
}

void TestNavMeshGenSeeds( void )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 384, 384 );
	GenRun r = Generate( w );
	CheckT( r.st == Status::Failed && r.why == FailWhy::NoSeed && r.mesh.areas.empty(), "NavMeshGenSeeds: no seed -> Failed / NoSeed" );

	w.Seed( 192, 192, -20 );									// inside the ground: the hull cannot stand there
	r = Generate( w );
	CheckT( r.st == Status::Failed && r.why == FailWhy::NoSeed, "NavMeshGenSeeds: a seed that is not on a floor is skipped, no other seed -> NoSeed" );
	w.Seed( 100, 100, 1000 );									// too high above the floor to be dropped
	w.Seed( 192, 192, 136 );									// 100 u above the floor: dropped onto it
	r = Generate( w );
	CheckT( r.st == Status::Done && r.mesh.areas.size() == 1 && r.mesh.stats.seeds == 1, "NavMeshGenSeeds: a seed 100 u above the floor is dropped onto it, the others are skipped" );

	for( int k = 0; k < 2; k++ )
	{
		const float gap = k == 0 ? 32.0f : 31.0f;
		w = NewWorld();
		w.Room( 0, 0, 632, 300 );
		w.Solid( 300, 0, 0, 332, 150 - gap * 0.5f, 240 );		// the wall between the rooms with a doorway of `gap` u at y = 150
		w.Solid( 300, 150 + gap * 0.5f, 0, 332, 300, 240 );
		w.Seed( 100, 150, 36 );
		r = Generate( w );
		const bool reached = CountAreas( r.mesh, 350, 640, 0 ) > 0;
		char name[96];
		snprintf( name, sizeof( name ), "NavMeshGenSeeds: a %.0f u doorway is %s", gap, k == 0 ? "passed (one mesh)" : "not passed" );
		CheckT( r.st == Status::Done && reached == ( k == 0 ), name );
		if( k == 1 )
		{
			w.Seed( 500, 150, 36 );
			r = Generate( w );
			bool joined = false;
			for( const Connection &c : r.mesh.conns )
				if( r.mesh.areas[c.from].hi.x <= 300 && AreaCentre( r.mesh.areas[c.to] ).x > 332 ) joined = true;
			CheckT( CountAreas( r.mesh, 350, 640, 0 ) > 0 && !joined, "NavMeshGenSeeds: with both rooms seeded the 31 u doorway still has no link" );
		}
	}
}

void TestNavMeshGenBudget( void )
{
	const BoxWorld w = StepWorld( 30.0f );
	const GenRun whole = Generate( w );
	FakeClock clock( 0.001 );
	Job job;
	job.Begin( ParamsFromMovevars( 18.0f, 800.0f ), w, clock );
	float last = 0.0f;
	bool mono = true;
	int steps = 0;
	Status st = Status::Running;
	while( st == Status::Running && steps < 1000000 )
	{
		st = job.Step( 0.001 );
		steps++;
		if( job.Progress() < last ) mono = false;
		last = job.Progress();
	}
	CheckT( st == Status::Done && steps > 50, "NavMeshGenBudget: a 1 ms budget needs many steps and finishes" );
	CheckT( MeshEq( job.Result(), whole.mesh ) && job.Result().stats.samples == whole.mesh.stats.samples, "NavMeshGenBudget: the sliced build gives the same mesh as one big step" );
	CheckT( mono && Near( job.Progress(), 1.0f ), "NavMeshGenBudget: Progress never decreases and ends at 1" );
	CheckT( !whole.mesh.spots.empty() && whole.mesh.stats.spots == (int)whole.mesh.spots.size(), "NavMeshGenBudget: the Spots phase ran (spots found), and the sliced build above gives the same spots" );		// P15cb.3

	FakeClock c2( 0.001 );
	Job j2;
	j2.Begin( ParamsFromMovevars( 18.0f, 800.0f ), w, c2 );
	CheckT( j2.Step( 0.0 ) == Status::Running && j2.Progress() >= 0.0f, "NavMeshGenBudget: a zero budget still advances one unit" );
	for( int i = 0; i < 40; i++ ) j2.Step( 0.0 );
	j2.Abort();
	CheckT( j2.Result().areas.empty() && j2.Step( 1.0 ) == Status::Failed && j2.CurrentPhase() == Phase::Failed, "NavMeshGenBudget: Abort leaves an empty result and a failed job" );
	j2.Begin( ParamsFromMovevars( 18.0f, 800.0f ), w, c2 );
	CheckT( j2.Step( 1.0e9 ) == Status::Done && MeshEq( j2.Result(), whole.mesh ), "NavMeshGenBudget: Begin again resets the job" );

	BoxWorld big = NewWorld();
	big.Solid( -20000, -20000, -100, 20000, 20000, 0 );
	big.Seed( 0, 0, 36 );
	const GenRun r = Generate( big );
	{ char nm[160]; snprintf( nm, sizeof( nm ), "NavMeshGenBudget: a world larger than kMaxSamples is truncated and still Done (st %d samples %d truncated %d areas %d)", (int)r.st, r.mesh.stats.samples, r.mesh.stats.truncated, (int)r.mesh.areas.size()); CheckT( r.st == Status::Done && r.mesh.stats.truncated > 0 && r.mesh.stats.samples == kMaxSamples, nm ); }

	const GenRun again = Generate( w );
	CheckT( MeshEq( again.mesh, whole.mesh ), "NavMeshGenBudget: two runs give the same mesh (stable area order)" );
}

void TestNavMeshGenToGraph( void )
{
	const GenRun r = Generate( StepWorld( 41.0f ));
	tf_nav::Graph g;
	CompileReport rep;
	CheckT( r.st == Status::Done && tf_navmesh_compile::Compile( r.mesh, CompileParams(), NULL, g, rep ), "NavMeshGenToGraph: the 41 u ledge world compiles" );
	const int lo = rep.nodeOfArea[AreaAtZ( r.mesh, 100, 100, 0 )], hi = rep.nodeOfArea[AreaAtZ( r.mesh, 450, 100, 41 )];
	tf_nav::SearchScratch *sc = tf_nav::CreateScratch();
	tf_nav::Path *p = new tf_nav::Path();
	CheckT( tf_nav::FindPath( g, lo, hi, tf_nav::kAbilityPlayerLike, NULL, *sc, *p ) == tf_nav::SearchResult::Found, "NavMeshGenToGraph: a player-like agent finds the way up the ledge" );
	CheckT( tf_nav::FindPath( g, hi, lo, tf_nav::kAbilityPlayerLike, NULL, *sc, *p ) == tf_nav::SearchResult::Found, "NavMeshGenToGraph: and the way down" );
	CheckT( tf_nav::FindPath( g, lo, hi, tf_nav::kAbilityFootOnly, NULL, *sc, *p ) != tf_nav::SearchResult::Found, "NavMeshGenToGraph: a foot-only agent does not climb" );
	CheckT( tf_nav::FindPath( g, hi, lo, tf_nav::kAbilityFootOnly, NULL, *sc, *p ) != tf_nav::SearchResult::Found, "NavMeshGenToGraph: and does not take the drop" );
	delete p;
	tf_nav::DestroyScratch( sc );
}

void TestNavMeshCompileAnchors( void )
{
	tf_nav::Graph g;
	CompileReport r;
	Mesh m;
	auto setPos = [&]( const tf_nav::Vec3 &o, const tf_nav::Vec3 &i ) { m.conns.back().outPos = o; m.conns.back().inPos = i; m.conns.back().hasPos = 1; };

	AddArea( m, 0, 0, 200, 200, 0 ); AddArea( m, 200, 0, 400, 200, 30 );
	Conn( m, 0, 1, ConnKind::JumpUp, 30 );
	setPos( tf_nav::MakeVec3( 176, 100, 0 ), tf_nav::MakeVec3( 224, 100, 30 ));
	Build( m, g, r );
	CheckT( g.Count() == 3 && r.anchors == 1 && r.anchorsSkipped == 0 && r.areaOfNode.size() == 3 && r.areaOfNode[2] == -1, "NavMeshCompileAnchors: a jump with crossing points gets a take-off node" );
	CheckT( Near( g.At( 2 ).floor.x, 176 ) && Near( g.At( 2 ).floor.z, 0 ) && Near( g.At( 2 ).origin.z, 36 ), "NavMeshCompileAnchors: the node stands at the take-off point" );
	const tf_nav::Link *toT = FindLink( g, 0, 2 ), *jump = FindLink( g, 2, 1 );
	CheckT( toT && toT->flags == 0 && toT->derived == 0 && jump && ( jump->flags & tf_nav::kLinkJump ) && !HasLink( g, 0, 1 ), "NavMeshCompileAnchors: area -> take-off by a walk, take-off -> target by the jump, no direct link" );

	m.conns.back().hasPos = 0;
	Build( m, g, r );
	CheckT( g.Count() == 2 && r.anchors == 0 && FindLink( g, 0, 1 ) && ( FindLink( g, 0, 1 )->flags & tf_nav::kLinkJump ), "NavMeshCompileAnchors: without crossing points the jump stays a direct link" );

	m.Clear();
	AddArea( m, 0, 0, 200, 200, 30 ); AddArea( m, 200, 0, 400, 200, 0 );
	Conn( m, 0, 1, ConnKind::Drop, -30 );
	setPos( tf_nav::MakeVec3( 176, 100, 30 ), tf_nav::MakeVec3( 224, 100, 0 ));
	FakeProbe reject( true ), accept( false );
	Build( m, g, r, NULL );
	CheckT( g.Count() == 2 && r.anchors == 0, "NavMeshCompileAnchors: a drop without a probe stays direct" );
	Build( m, g, r, &accept );
	CheckT( g.Count() == 2 && r.anchors == 0 && FindLink( g, 0, 1 ) && ( FindLink( g, 0, 1 )->derived & tf_nav::kLinkDerivedDrop ), "NavMeshCompileAnchors: a drop the probe calls a straight walk stays direct" );
	Build( m, g, r, &reject );
	const tf_nav::Link *dl = g.Count() == 3 ? FindLink( g, 2, 1 ) : NULL;
	CheckT( g.Count() == 3 && r.anchors == 1 && dl && ( dl->derived & tf_nav::kLinkDerivedDrop ) && FindLink( g, 0, 2 ) && !HasLink( g, 0, 1 ), "NavMeshCompileAnchors: a drop the probe rejects goes through a take-off node" );

	CompileParams cp;
	cp.maxNodes = 2;
	Build( m, g, r, &reject, cp );
	CheckT( g.Count() == 2 && r.anchors == 0 && r.anchorsSkipped == 1 && HasLink( g, 0, 1 ), "NavMeshCompileAnchors: no room, no node: the direct link stays and the skip is counted" );
}

void TestNavMeshGenCrossing( void )
{
	GenRun r = Generate( StepWorld( 41.0f ));
	const int lo = AreaAtZ( r.mesh, 100, 100, 0 ), hi = AreaAtZ( r.mesh, 450, 100, 41 );
	const Connection *up = NULL, *down = NULL;
	for( const Connection &c : r.mesh.conns )
	{
		if( (int)c.from == lo && (int)c.to == hi ) up = &c;
		if( (int)c.from == hi && (int)c.to == lo ) down = &c;
	}
	CheckT( up && down && up->hasPos && down->hasPos, "NavMeshGenCrossing: jump and drop connections carry their crossing points" );
	CheckT( up && Near( up->outPos.z, 0 ) && Near( up->inPos.z, 41 ) && Near( tf_nav::Dist2( up->outPos, up->inPos ), 72.0f ), "NavMeshGenCrossing: the jump takes off at floor 0 two samples back and lands at 41, 72 u apart" );
	CheckT( down && Near( down->outPos.z, 41 ) && Near( down->inPos.z, 0 ), "NavMeshGenCrossing: the drop leaves the ledge top and lands on the floor" );
	CheckT( up && up->outPos.x >= 210 && up->outPos.x <= 262 && down && down->outPos.x >= 290, "NavMeshGenCrossing: the take-off is 48 u before the ledge (x 300), the drop leaves from its edge" );
}

// ledges between the standing jump (41) and the crouch-jump limit (59), a ceiling above the lower floor
BoxWorld CJumpWorld( float h, float ceiling )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 600, 300, ceiling );
	w.Solid( 300, 0, 0, 600, 300, h );
	w.Seed( 100, 100, 36 );
	w.Seed( 450, 100, 36 + h );
	return w;
}

void TestNavMeshGenCrouchJump( void )
{
	const float heights[7] = { 41, 42, 48, 59, 60, 62, 63 };
	for( int i = 0; i < 7; i++ )
	{
		const float h = heights[i];
		GenRun r = Generate( CJumpWorld( h, h + 240.0f ));
		const int lo = AreaAtZ( r.mesh, 100, 100, 0 ), hi = AreaAtZ( r.mesh, 450, 100, h );
		const int up = KindBetween( r.mesh, lo, hi ), down = KindBetween( r.mesh, hi, lo );
		bool ok;
		if( h <= 41 ) ok = up == (int)ConnKind::JumpUp && down == (int)ConnKind::Drop;
		else if( h <= 59 ) ok = up == (int)ConnKind::CrouchJump && down == (int)ConnKind::Drop;
		else ok = up == -1 && down == (int)ConnKind::Drop;
		char name[128];
		snprintf( name, sizeof( name ), "NavMeshGenCrouchJump: %.0f u ledge (up %d, down %d)", h, up, down );
		CheckT( lo >= 0 && hi >= 0 && ok, name );
	}
	// a low ceiling over the lower floor: the standing hull cannot rise (dz - 18) clear
	GenRun low = Generate( CJumpWorld( 48.0f, 100.0f ));
	CheckT( KindBetween( low.mesh, AreaAtZ( low.mesh, 100, 100, 0 ), AreaAtZ( low.mesh, 450, 100, 48 )) == -1, "NavMeshGenCrouchJump: a 48 u ledge under a 100 u ceiling has no up link" );
	GenRun high = Generate( CJumpWorld( 48.0f, 200.0f ));
	CheckT( KindBetween( high.mesh, AreaAtZ( high.mesh, 100, 100, 0 ), AreaAtZ( high.mesh, 450, 100, 48 )) == (int)ConnKind::CrouchJump, "NavMeshGenCrouchJump: under a 200 u ceiling it has" );
	// switched off (crouchJumpUp = jumpUp): the generator as before
	Params off = ParamsFromMovevars( 18.0f, 800.0f );
	off.crouchJumpUp = off.jumpUp;
	GenRun none = Generate( CJumpWorld( 48.0f, 288.0f ), off );
	CheckT( KindBetween( none.mesh, AreaAtZ( none.mesh, 100, 100, 0 ), AreaAtZ( none.mesh, 450, 100, 48 )) == -1 && none.mesh.stats.crouchJumps == 0, "NavMeshGenCrouchJump: crouchJumpUp = jumpUp turns the links off" );
	CheckT( high.mesh.stats.crouchJumps == 1, "NavMeshGenCrouchJump: the stats count the link" );
}

void TestNavMeshCompileCrouchJump( void )
{
	tf_nav::Graph g;
	CompileReport r;
	Mesh m;
	AddArea( m, 0, 0, 200, 200, 0 ); AddArea( m, 200, 0, 400, 200, 50 );
	Conn( m, 0, 1, ConnKind::CrouchJump, 50 );
	Build( m, g, r );
	const tf_nav::Link *l = FindLink( g, 0, 1 );
	CheckT( l && ( l->flags & tf_nav::kLinkJump ) && ( l->flags & tf_nav::kLinkCrouchJump ), "NavMeshCompileCrouchJump: CrouchJump -> kLinkJump | kLinkCrouchJump" );
	CheckT( tf_nav::StyleFor( g, 0, 0, tf_nav::kAbilityPlayerLike ) == tf_nav::MoveStyle::CrouchJump, "NavMeshCompileCrouchJump: StyleFor = CrouchJump" );
	CheckT( g.LinkAllowed( 0, 0, tf_nav::kAbilityPlayerLike ) && !g.LinkAllowed( 0, 0, tf_nav::kAbilityFootOnly ), "NavMeshCompileCrouchJump: a player-like agent may, a foot-only one may not" );
	CheckT( !g.LinkAllowed( 0, 0, tf_nav::kAbilityFootOnly | tf_nav::kAbilityJump ) && g.LinkAllowed( 0, 0, tf_nav::kAbilityFootOnly | tf_nav::kAbilityJump | tf_nav::kAbilityCrouchMove ), "NavMeshCompileCrouchJump: jump alone is not enough, it needs the crouch ability" );
	CheckT( g.Analyse( tf_nav::kAbilityPlayerLike ).components == 2 && g.Analyse( tf_nav::kAbilityFootOnly ).components == 2, "NavMeshCompileCrouchJump: a one-way climb is not a connection" );
	m.conns.back().outPos = tf_nav::MakeVec3( 176, 100, 0 ); m.conns.back().inPos = tf_nav::MakeVec3( 224, 100, 50 ); m.conns.back().hasPos = 1;
	Build( m, g, r );
	const tf_nav::Link *t = g.Count() == 3 ? FindLink( g, 2, 1 ) : NULL;
	CheckT( t && ( t->flags & tf_nav::kLinkCrouchJump ) && r.anchors == 1, "NavMeshCompileCrouchJump: the take-off node keeps the crouch-jump flag" );
}

void TestNavMeshGenCrouchJumpToGraph( void )
{
	const GenRun r = Generate( CJumpWorld( 48.0f, 288.0f ));
	tf_nav::Graph g;
	CompileReport rep;
	CheckT( r.st == Status::Done && tf_navmesh_compile::Compile( r.mesh, CompileParams(), NULL, g, rep ), "NavMeshGenCrouchJumpToGraph: the 48 u ledge world compiles" );
	const int lo = rep.nodeOfArea[AreaAtZ( r.mesh, 100, 100, 0 )], hi = rep.nodeOfArea[AreaAtZ( r.mesh, 450, 100, 48 )];
	tf_nav::SearchScratch *sc = tf_nav::CreateScratch();
	tf_nav::Path *p = new tf_nav::Path();
	CheckT( tf_nav::FindPath( g, lo, hi, tf_nav::kAbilityPlayerLike, NULL, *sc, *p ) == tf_nav::SearchResult::Found, "NavMeshGenCrouchJumpToGraph: a player-like agent finds the way up the 48 u ledge" );
	CheckT( tf_nav::FindPath( g, lo, hi, tf_nav::kAbilityFootOnly | tf_nav::kAbilityJump, NULL, *sc, *p ) != tf_nav::SearchResult::Found, "NavMeshGenCrouchJumpToGraph: an agent that cannot crouch does not" );
	CheckT( g.Analyse( tf_nav::kAbilityPlayerLike ).components == 1, "NavMeshGenCrouchJumpToGraph: climb and drop make one strongly connected part" );
	delete p;
	tf_nav::DestroyScratch( sc );
}

void TestNavMeshCompileLimit( void )
{
	tf_nav::Graph g;
	CompileReport r;
	Mesh m;
	MakeGrid( m, 60 );		// 3 600 areas: over the old limit of 1 024, under the graph limit
	CheckT( Build( m, g, r ) && g.Count() == 3600 && r.coarsened == 0 && r.nodesSkipped == 0 && r.wanted == 3600, "NavMeshCompileLimit: 3 600 areas fit the 4 096 graph limit with no coarsening" );
	const tf_nav::Graph::Coverage cov = g.Analyse( tf_nav::kAbilityPlayerLike );
	CheckT( cov.components == 1 && cov.largest == 3600, "NavMeshCompileLimit: and stay one strongly connected part" );

	// skipped counters: area nodes over the graph limit (65 x 65 = 4 225 areas, coarsening cannot help a mesh with a different attribute everywhere)
	m.Clear();
	for( int j = 0; j < 65; j++ )
		for( int i = 0; i < 65; i++ )
			AddArea( m, i * 32.0f, j * 32.0f, i * 32.0f + 32.0f, j * 32.0f + 32.0f, 0.0f, (uint16_t)(( i + j ) & 1 ? kAreaCrouch : 0 ));
	for( int j = 0; j < 65; j++ )
		for( int i = 0; i < 65; i++ )
		{
			if( i + 1 < 65 ) Bi( m, j * 65 + i, j * 65 + i + 1 );
			if( j + 1 < 65 ) Bi( m, j * 65 + i, ( j + 1 ) * 65 + i );
		}
	Build( m, g, r );
	CheckT( g.Count() == tf_nav::kMaxNodes && r.nodesSkipped == 4225 - tf_nav::kMaxNodes && r.wanted == 4225, "NavMeshCompileLimit: area nodes over the graph limit are counted, not silently lost" );

	// portals over the limit: two areas, the probe rejects the walk, no room for the portal node
	m.Clear(); AddArea( m, 0, 0, 64, 64, 0 ); AddArea( m, 64, 0, 128, 64, 0 ); Bi( m, 0, 1 );
	FakeProbe reject( true );
	CompileParams cp;
	cp.maxNodes = 2;
	Build( m, g, r, &reject, cp );
	CheckT( g.Count() == 2 && r.portals == 0 && r.portalsSkipped == 1 && r.wanted == 3, "NavMeshCompileLimit: a portal that does not fit is counted (portalsSkipped)" );
	cp.maxNodes = 3;
	Build( m, g, r, &reject, cp );
	CheckT( g.Count() == 3 && r.portals == 1 && r.portalsSkipped == 0 && r.wanted == 3, "NavMeshCompileLimit: the same portal fits when there is room" );

	// the take-off skip is counted as before and in wanted
	m.Clear(); AddArea( m, 0, 0, 200, 200, 0 ); AddArea( m, 200, 0, 400, 200, 30 );
	Conn( m, 0, 1, ConnKind::JumpUp, 30 );
	m.conns.back().outPos = tf_nav::MakeVec3( 176, 100, 0 ); m.conns.back().inPos = tf_nav::MakeVec3( 224, 100, 30 ); m.conns.back().hasPos = 1;
	cp.maxNodes = 2;
	Build( m, g, r, NULL, cp );
	CheckT( r.anchorsSkipped == 1 && r.wanted == 3, "NavMeshCompileLimit: a skipped take-off node is counted in wanted" );

	// the coarsening reserve counts the portals: a probe makes a tight map coarsen rather than lose its portals
	MakeGrid( m, 10 );
	cp.maxNodes = 110;
	Build( m, g, r, &reject, cp );
	CheckT( r.coarsened >= 10, "NavMeshCompileLimit: with a probe the reserve (one portal per five areas) makes a tight map coarsen first" );
}

// ---- P15cb.3: tactical spots ----
void FillView( float *v, float value ) { for( int i = 0; i < 8; i++ ) v[i] = value; }

float Dist2D( const tf_nav::Vec3 &a, const tf_nav::Vec3 &b ) { return sqrtf(( a.x - b.x ) * ( a.x - b.x ) + ( a.y - b.y ) * ( a.y - b.y )); }

void TestNavMeshSpotsCandidates( void )
{
	Mesh m;
	AddArea( m, 0, 0, 384, 384, 0 );
	tf_nav::Vec3 pts[tf_navmesh_spots::kMaxCandidates];
	int n = tf_navmesh_spots::Candidates( m.areas[0], pts, tf_navmesh_spots::kMaxCandidates );
	bool inside = true, centre = false, corner = false;
	for( int i = 0; i < n; i++ )
	{
		if( pts[i].x < 16.0f - 0.01f || pts[i].x > 368.0f + 0.01f || pts[i].y < 16.0f - 0.01f || pts[i].y > 368.0f + 0.01f ) inside = false;
		if( Near( pts[i].x, 192 ) && Near( pts[i].y, 192 )) centre = true;
		if( Near( pts[i].x, 16 ) && Near( pts[i].y, 16 )) corner = true;
	}
	CheckT( n == 9 && inside && centre && corner, "NavMeshSpotsCandidates: a 384 x 384 area gives 4 corners + 4 midpoints + the centre, each 16 u inside" );
	m.Clear();
	AddArea( m, 0, 0, 96, 96, 0 );
	n = tf_navmesh_spots::Candidates( m.areas[0], pts, tf_navmesh_spots::kMaxCandidates );
	centre = false;
	for( int i = 0; i < n; i++ ) if( Near( pts[i].x, 48 ) && Near( pts[i].y, 48 )) centre = true;
	CheckT( n == 8 && !centre, "NavMeshSpotsCandidates: a 96 x 96 area gives 8 and no centre" );
	m.Clear();
	AddArea( m, 0, 0, 24, 24, 0 );
	CheckT( tf_navmesh_spots::Candidates( m.areas[0], pts, tf_navmesh_spots::kMaxCandidates ) == 1, "NavMeshSpotsCandidates: a 24 x 24 area collapses to one point" );
	m.Clear();
	AddArea( m, 0, 0, 384, 384, 0 );
	m.areas[0].z[0] = m.areas[0].z[1] = 40.0f;		// the north edge 40 u higher
	n = tf_navmesh_spots::Candidates( m.areas[0], pts, 3 );
	CheckT( n == 3 && pts[0].z < 5.0f && pts[2].z > 30.0f, "NavMeshSpotsCandidates: the max argument limits the count and the floor follows the corners" );
	const tf_nav::Vec3 e = tf_navmesh_spots::Direction( 0 ), nn = tf_navmesh_spots::Direction( 2 ), d = tf_navmesh_spots::Direction( 5 );
	CheckT( Near( e.x, 1 ) && Near( e.y, 0 ) && Near( nn.x, 0 ) && Near( nn.y, 1 ) && Near( d.x * d.x + d.y * d.y, 1.0f ) && d.x < 0 && d.y < 0, "NavMeshSpotsCandidates: the 8 directions are unit vectors, counter-clockwise from +x" );
}

void TestNavMeshSpotsClassify( void )
{
	using namespace tf_navmesh_spots;
	float v[8];
	FillView( v, 300.0f );
	for( int i = 3; i <= 7; i++ ) v[i] = 30.0f;		// a corner: NW, W, SW, S, SE blocked
	Look l = Classify( v );
	CheckT( l.flags == kSpotCover && l.blocked == 5, "NavMeshSpotsClassify: a corner (5 adjacent blocked, short views) is cover only" );
	v[0] = 1500.0f;
	l = Classify( v );
	CheckT( l.flags == ( kSpotCover | kSpotSniper ) && Near( l.longest, 1500 ), "NavMeshSpotsClassify: a corner with one 1 500 u view is cover + sniper" );
	v[2] = 1100.0f;
	l = Classify( v );
	CheckT( l.flags == ( kSpotCover | kSpotSniper | kSpotIdealSniper ), "NavMeshSpotsClassify: two views over 1 024 u make an ideal sniper spot" );
	v[2] = 300.0f; v[0] = 2100.0f;
	l = Classify( v );
	CheckT( l.flags == ( kSpotCover | kSpotSniper | kSpotIdealSniper ), "NavMeshSpotsClassify: one 2 100 u view makes an ideal sniper spot" );
	v[0] = 1023.0f;
	CheckT( Classify( v ).flags == kSpotCover, "NavMeshSpotsClassify: a 1 023 u view is not a sniper view" );
	FillView( v, 300.0f );
	v[3] = v[4] = v[5] = 30.0f;
	CheckT( Classify( v ).flags == 0, "NavMeshSpotsClassify: a plain wall (3 blocked) is nothing" );
	FillView( v, 300.0f );
	v[0] = v[2] = v[4] = v[6] = 30.0f;
	CheckT( Classify( v ).flags == 0 && Classify( v ).blocked == 4, "NavMeshSpotsClassify: 4 blocked with none adjacent is not cover" );
	FillView( v, 300.0f );
	CheckT( Classify( v ).flags == 0, "NavMeshSpotsClassify: open floor with short views is nothing" );
	FillView( v, 1500.0f );
	CheckT( Classify( v ).flags == kSpotExposed, "NavMeshSpotsClassify: open floor with a long view is exposed" );
	v[3] = 30.0f;
	CheckT( Classify( v ).flags == kSpotExposed, "NavMeshSpotsClassify: one blocked direction is still exposed" );
	v[4] = 30.0f;
	CheckT( Classify( v ).flags == 0, "NavMeshSpotsClassify: two blocked directions that are not cover are nothing" );
	SpotParams p;
	p.minBlocked = 3;
	FillView( v, 300.0f );
	v[3] = v[4] = v[5] = 30.0f;
	CheckT( Classify( v, p ).flags == kSpotCover, "NavMeshSpotsClassify: the parameters are honoured (3 blocked)" );
}

void TestNavMeshSpotsWorld( void )
{
	using namespace tf_navmesh_spots;
	SpotParams p;
	// a long corridor: the corners at both ends see the whole length
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 2200, 200 );
	Mesh m;
	AddArea( m, 12, 12, 2188, 188, 0 );
	int n = SpotsForArea( m, 0, w, p );
	CheckT( n == 2 && m.areas[0].firstSpot == 0 && m.areas[0].spotCount == 2 && m.spots.size() == 2, "NavMeshSpotsWorld: a corridor area keeps 2 spots (the cap), and its range is set" );
	CheckT( ( m.spots[0].flags & kSpotIdealSniper ) && ( m.spots[1].flags & kSpotIdealSniper ) && ( m.spots[0].flags & kSpotCover ), "NavMeshSpotsWorld: the corridor ends are ideal sniper spots (a 2 172 u view)" );
	CheckT( Near( m.spots[0].pos.x, 28 ) && Near( m.spots[0].pos.y, 28 ) && Near( m.spots[1].pos.x, 2172 ) && Near( m.spots[1].pos.y, 28 ) && m.spots[0].area == 0, "NavMeshSpotsWorld: at the south corners, 16 u inside the area" );

	// a 384 room with a pillar: 4 corners are cover, the cap keeps 2, 64 u apart at least; the centre candidate lies inside the pillar and is dropped
	w = NewWorld();
	w.Room( 0, 0, 384, 384 );
	w.Solid( 160, 160, 0, 224, 224, 240 );
	m.Clear();
	AddArea( m, 12, 12, 372, 372, 0 );
	Scored sc;
	CheckT( !Evaluate( tf_nav::MakeVec3( 192, 192, 0 ), false, w, p, sc ), "NavMeshSpotsWorld: a candidate inside the pillar fails the hull test" );
	CheckT( Evaluate( tf_nav::MakeVec3( 28, 28, 0 ), false, w, p, sc ) && ( sc.look.flags & kSpotCover ) && sc.look.blocked == 5, "NavMeshSpotsWorld: the room corner is cover with 5 blocked directions" );
	n = SpotsForArea( m, 0, w, p );
	CheckT( n == 2 && Dist2D( m.spots[0].pos, m.spots[1].pos ) >= 64.0f && !( m.spots[0].flags & kSpotSniper ), "NavMeshSpotsWorld: 2 cover spots (the cap) at least 64 u apart, no sniper views in a small room" );

	// the standing hull does not fit under a low ceiling; the crouched hull does and the eye is lower
	w = NewWorld();
	w.Room( 0, 0, 384, 384, 50.0f );
	m.Clear();
	AddArea( m, 12, 12, 372, 372, 0 );
	CheckT( SpotsForArea( m, 0, w, p ) == 0, "NavMeshSpotsWorld: under a 50 u ceiling a standing area has no spots (the hull does not fit)" );
	m.Clear();
	AddArea( m, 12, 12, 372, 372, 0, kAreaCrouch );
	n = SpotsForArea( m, 0, w, p );
	CheckT( n == 2 && ( m.spots[0].flags & kSpotCover ), "NavMeshSpotsWorld: a crouch area uses the crouched hull and eye and finds its corners" );

	// water gets none; an open floor gets one exposed spot with the longest view
	const BoxWorld open = NewWorld();
	m.Clear();
	AddArea( m, 12, 12, 372, 372, 0, kAreaWater );
	CheckT( SpotsForArea( m, 0, open, p ) == 0, "NavMeshSpotsWorld: a water area gets no spots" );
	m.Clear();
	AddArea( m, 12, 12, 372, 372, 0 );
	n = SpotsForArea( m, 0, open, p );
	CheckT( n == 1 && m.spots[0].flags == kSpotExposed, "NavMeshSpotsWorld: an open floor gets one exposed spot and no cover" );

	// the spacing: a second area over the same corner gets no cover spot within 64 u of the first one's
	w = NewWorld();
	w.Room( 0, 0, 384, 384 );
	m.Clear();
	AddArea( m, 12, 12, 60, 60, 0 );
	AddArea( m, 12, 12, 70, 70, 0 );
	SpotsForArea( m, 0, w, p );
	const size_t first = m.spots.size();
	SpotsForArea( m, 1, w, p );
	Mesh alone;
	AddArea( alone, 12, 12, 70, 70, 0 );
	CheckT( first == 1 && m.areas[1].firstSpot == first && m.areas[1].spotCount == 0 && SpotsForArea( alone, 0, w, p ) == 1, "NavMeshSpotsWorld: a corner within 64 u of a taken spot is refused (the same area alone keeps it)" );
	Spacing sp;
	sp.Add( tf_nav::MakeVec3( 0, 0, 0 ));
	CheckT( sp.Near( tf_nav::MakeVec3( 40, 0, 0 ), 64.0f ) && !sp.Near( tf_nav::MakeVec3( 70, 0, 0 ), 64.0f ) && !sp.Near( tf_nav::MakeVec3( 40, 0, 200 ), 64.0f ) && sp.Near( tf_nav::MakeVec3( -40, -30, 10 ), 64.0f ), "NavMeshSpotsWorld: Spacing finds near points across cells and ignores another floor" );
	sp.Clear();
	CheckT( !sp.Near( tf_nav::MakeVec3( 0, 0, 0 ), 64.0f ), "NavMeshSpotsWorld: Spacing.Clear" );
}

// the generator runs the spots phase: a room with a pillar
void TestNavMeshGenSpots( void )
{
	BoxWorld w = NewWorld();
	w.Room( 0, 0, 768, 384 );
	w.Solid( 320, 160, 0, 384, 224, 240 );
	w.Seed( 100, 100, 36 );
	const GenRun r = Generate( w );
	const Mesh &m = r.mesh;
	bool ranges = true, inside = true, cap = true;
	size_t next = 0;
	for( size_t i = 0; i < m.areas.size(); i++ )
	{
		const Area &a = m.areas[i];
		if( a.spotCount > 3 ) cap = false;
		if( a.spotCount == 0 ) continue;
		if( a.firstSpot != next ) ranges = false;
		next = a.firstSpot + a.spotCount;
		for( uint32_t k = 0; k < a.spotCount; k++ )
		{
			const Spot &s = m.spots[a.firstSpot + k];
			if( s.area != i || s.pos.x < a.lo.x || s.pos.x > a.hi.x || s.pos.y < a.lo.y || s.pos.y > a.hi.y ) inside = false;
		}
	}
	int cover = 0;
	for( const Spot &s : m.spots ) if( s.flags & kSpotCover ) cover++;
	CheckT( r.st == Status::Done && !m.spots.empty() && cover >= 2 && (int)m.spots.size() == m.stats.spots, "NavMeshGenSpots: the generator finds cover spots in a room with a pillar and counts them in the stats" );
	CheckT( ranges && inside && cap && next == m.spots.size(), "NavMeshGenSpots: the spot ranges cover the list in area order, spots lie in their areas, at most 2 cover + 1 per area" );
	std::vector<uint8_t> bytes;
	const tf_navmesh_file::Key k = MakeKey( "fy_spots" );
	tf_navmesh_file::Serialize( m, k, bytes );
	Mesh back;
	Why why = Why::Magic;
	CheckT( tf_navmesh_file::Parse( bytes.data(), bytes.size(), k, back, &why ) == Check::Valid && MeshEq( m, back ), "NavMeshGenSpots: a generated mesh with spots round-trips through the cache file" );
	CheckT( tf_navmesh::kGeneratorVersion == 5, "NavMeshGenSpots: the generator version is 5 (older caches are rebuilt; P15cm.9: 5 = doors are walked through)" );
}

void TestNavMeshSpotsCompile( void )
{
	Mesh m;
	AddArea( m, 0, 0, 200, 200, 0 );
	AddArea( m, 200, 0, 400, 200, 0 );
	AddArea( m, 400, 0, 600, 200, 0, kAreaCrouch );
	Bi( m, 0, 1 ); Bi( m, 1, 2 );
	Spot s0 = { tf_nav::MakeVec3( 16, 16, 0 ), kSpotCover, 0 };
	Spot s1 = { tf_nav::MakeVec3( 384, 16, 0 ), kSpotCover | kSpotSniper, 1 };
	Spot s2 = { tf_nav::MakeVec3( 584, 184, 0 ), kSpotExposed, 2 };
	Spot s3 = { tf_nav::MakeVec3( 416, 16, 0 ), kSpotCover | kSpotSniper | kSpotIdealSniper, 2 };
	m.spots.push_back( s0 ); m.spots.push_back( s1 ); m.spots.push_back( s2 ); m.spots.push_back( s3 );
	tf_nav::Graph g, g0;
	CompileReport r, r0;
	Build( m, g0, r0 );
	CompileParams cp;
	cp.spotNodes = true;
	CheckT( Build( m, g, r, NULL, cp ) && g.Count() == 6 && r.spotNodes == 3 && r.spotNodesSkipped == 0 && r.nodes == 6, "NavMeshSpotsCompile: 3 areas + 3 spot nodes (cover, cover + sniper, ideal sniper; the exposed spot adds none)" );
	CheckT( g.At( 0 ).flags == 0 && g.At( 1 ).flags == 0 && g.At( 2 ).flags == tf_nav::kNodeCrouch, "NavMeshSpotsCompile: the area nodes carry no camp or sniper flag" );
	CheckT( g.At( 3 ).flags == tf_nav::kNodeCamp && g.At( 4 ).flags == ( tf_nav::kNodeCamp | tf_nav::kNodeSniper ) && g.At( 5 ).flags == ( tf_nav::kNodeCamp | tf_nav::kNodeSniper | tf_nav::kNodeCrouch ), "NavMeshSpotsCompile: camp, camp + sniper, and a crouch area's spot node is crouch" );
	CheckT( Near( g.At( 3 ).floor.x, 16 ) && Near( g.At( 3 ).floor.y, 16 ) && Near( g.At( 4 ).floor.x, 384 ) && r.campNodes == 3 && r.sniperNodes == 2, "NavMeshSpotsCompile: a spot node stands on the spot; the report counts camp 3 and sniper 2" );
	auto linked = [&]( int a, int b ) {
		for( int k = 0; k < g.At( a ).linkCount; k++ ) if( g.At( a ).links[k].to == b ) return true;
		return false;
	};
	CheckT( linked( 3, 0 ) && linked( 0, 3 ) && linked( 4, 1 ) && linked( 1, 4 ) && linked( 5, 2 ) && linked( 2, 5 ) && g.At( 3 ).linkCount == 1, "NavMeshSpotsCompile: a spot node is a leaf linked both ways to its area node" );
	CheckT( g.Analyse( tf_nav::kAbilityPlayerLike ).components == g0.Analyse( tf_nav::kAbilityPlayerLike ).components && r.areaOfNode.size() == 6 && r.areaOfNode[3] == -1, "NavMeshSpotsCompile: the strongly connected parts are unchanged, spot nodes have no area" );
	tf_nav::SearchScratch *sc = tf_nav::CreateScratch();
	tf_nav::Path *path = new tf_nav::Path();
	CheckT( tf_nav::FindPath( g, 3, 5, tf_nav::kAbilityPlayerLike, nullptr, *sc, *path ) == tf_nav::SearchResult::Found && path->count >= 4, "NavMeshSpotsCompile: a path runs from one spot node to another through the area nodes" );
	delete path;
	tf_nav::DestroyScratch( sc );

	CompileParams tight;
	tight.spotNodes = true;
	tight.maxNodes = 4;
	CheckT( Build( m, g, r, NULL, tight ) && g.Count() == 4 && r.spotNodes == 1 && r.spotNodesSkipped == 2 && r.wanted == 6, "NavMeshSpotsCompile: spot nodes over maxNodes are counted, not silently lost (wanted counts them)" );
	CompileParams off;
	Build( m, g, r, NULL, off );
	CheckT( g.Count() == 3 && r.spotNodes == 0 && g.At( 0 ).flags == tf_nav::kNodeCamp && g.At( 1 ).flags == ( tf_nav::kNodeCamp | tf_nav::kNodeSniper ), "NavMeshSpotsCompile: with spotNodes off the flags go on the area nodes as before" );

	// an area with 8 neighbours keeps a slot for its spot node
	m.Clear();
	AddArea( m, 100, 100, 200, 200, 0 );
	for( int i = 0; i < 8; i++ )
	{
		const float a2 = (float)i * 0.785398f;
		const float cx = 150.0f + 400.0f * cosf( a2 ), cy = 150.0f + 400.0f * sinf( a2 );
		AddArea( m, cx - 50, cy - 50, cx + 50, cy + 50, 0 );
		Bi( m, 0, i + 1 );
	}
	Spot sc0 = { tf_nav::MakeVec3( 116, 116, 0 ), kSpotCover, 0 };
	m.spots.push_back( sc0 );
	Build( m, g, r, NULL, off );
	CheckT( g.Count() == 9 && g.At( 0 ).linkCount == 8, "NavMeshSpotsCompile: (control) 8 neighbours fill the area node without spot nodes" );
	Build( m, g, r, NULL, cp );
	CheckT( g.Count() == 10 && g.At( 0 ).linkCount == 8 && linked( 0, 9 ) && r.droppedLinks == 1, "NavMeshSpotsCompile: with a spot node the area node still has 8 links, one for the spot; the surplus neighbour link is counted as dropped" );
}

void NavMeshSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNavSourcePriority();
	TestNavMeshFileRoundTrip();
	TestNavMeshFileRejects();
	TestNavMeshKey();
	TestNavMeshCompile();
	TestNavMeshCompileBudget();
	TestNavMeshParams();
	TestNavMeshGenFlat();
	TestNavMeshGenStep();
	TestNavMeshGenCrouch();
	TestNavMeshGenSlope();
	TestNavMeshGenHazard();
	TestNavMeshGenLadder();
	TestNavMeshGenZones();
	TestNavMeshGenSeeds();
	TestNavMeshGenBudget();
	TestNavMeshGenToGraph();
	TestNavMeshCompileAnchors();	// P15cb.4
	TestNavMeshGenCrossing();
	TestNavMeshGenCrouchJump();	// P15cb.6
	TestNavMeshCompileCrouchJump();
	TestNavMeshCompileLimit();	// P15cb.7
	TestNavMeshSpotsCandidates();	// P15cb.3
	TestNavMeshSpotsClassify();
	TestNavMeshSpotsWorld();
	TestNavMeshGenSpots();
	TestNavMeshSpotsCompile();
	TestNavMeshGenCrouchJumpToGraph();
	gEngfuncs.Con_Printf( "tf_navmesh_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_NavMesh_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_navmesh_selftest", NavMeshSelfTest_f );
}

#endif // TF_DEV_TESTS
