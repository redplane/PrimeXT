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
#include <string.h>
#include <math.h>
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
		if( a.conns[i].from != b.conns[i].from || a.conns[i].to != b.conns[i].to || a.conns[i].kind != b.conns[i].kind || a.conns[i].dz != b.conns[i].dz )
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
	b = good; PutU32At( b, 8, 2 ); Refix( b );
	Expect( b, k, Check::Corrupt, Why::FileVersion, "NavMeshFile reject: file version 2" );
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
	for( int f = 0; f < 9; f++ )
	{
		q = p;
		float *fl = &q.sampleStep;
		if( f < 8 ) fl[f] += 1.0f; else q.maxAreaSamples += 1;
		if( tf_navmesh_file::ParamsHash( q ) != tf_navmesh_file::ParamsHash( p )) changed++;
	}
	CheckT( changed == 9, "NavMeshKey: each of the 9 params fields changes the hash" );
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
	MakeGrid( m, 40 );
	CheckT( Build( m, g, r ) && g.Count() <= tf_nav::kMaxNodes && r.nodes == g.Count(), "NavMeshCompileBudget: 1 600 areas fit 1 024 nodes" );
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
	Build( m, g, r );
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

void NavMeshSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNavSourcePriority();
	TestNavMeshFileRoundTrip();
	TestNavMeshFileRejects();
	TestNavMeshKey();
	TestNavMeshCompile();
	TestNavMeshCompileBudget();
	gEngfuncs.Con_Printf( "tf_navmesh_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_NavMesh_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_navmesh_selftest", NavMeshSelfTest_f );
}

#endif // TF_DEV_TESTS
