/*
tf_nav_danger_selftest.cpp - tf_nav_danger_selftest console command (Tactical Force P15cb.5)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure danger store in game_shared/nav (events, decay, the link cost,
the file format and its refusals) and the favour-weighted camp pick.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "nav/tf_nav_danger.h"
#include "bot/tf_bot_goals.h"
#include <string.h>
#include <math.h>
#include <limits>
#include <vector>

using namespace tf_nav_danger;
using tf_nav::MakeVec3;

namespace
{
int g_passed, g_failed;

void CheckT( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

Store::Key MakeKey( const char *name = "fy_test", int size = 4242, uint64_t hash = 0x1122334455667788ull )
{
	Store::Key k;
	memset( &k, 0, sizeof( k ));
	strncpy( k.mapName, name, 31 );
	k.bspSize = size;
	k.bspHash = hash;
	return k;
}

// the checksum after a deliberate edit, so only the field under test is wrong
void Refix( std::vector<uint8_t> &b )
{
	const uint64_t h = Store::Fnv1a64( b.data(), b.size() - Store::kChecksumBytes );
	for( int i = 0; i < 8; i++ ) b[b.size() - 8 + i] = (uint8_t)( h >> ( 8 * i ));
}

void TestDangerCells( void )
{
	CheckT( KeyOf( MakeVec3( 0, 0, 0 )).x == 0 && KeyOf( MakeVec3( 127.9f, 0, 0 )).x == 0 && KeyOf( MakeVec3( 128, 0, 0 )).x == 1 && KeyOf( MakeVec3( -0.1f, 0, 0 )).x == -1
		&& KeyOf( MakeVec3( 0, 0, 95 )).z == 0 && KeyOf( MakeVec3( 0, 0, 96 )).z == 1, "Danger: cells are 128 x 128 x 96 u, negative coordinates floor" );
	const CellKey k = KeyOf( MakeVec3( 300, -200, 50 ));
	const tf_nav::Vec3 c = CentreOf( k );
	CheckT( KeyOf( c ).x == k.x && KeyOf( c ).y == k.y && KeyOf( c ).z == k.z, "Danger: the centre of a cell is in the cell" );
	CheckT( TeamIndex( 0 ) == 0 && TeamIndex( 1 ) == 1 && TeamIndex( 2 ) == 2 && TeamIndex( 3 ) == 0 && TeamIndex( -5 ) == 0, "Danger: a team outside 0..2 reads as 0" );
	const CellKey farK = KeyOf( MakeVec3( 1.0e9f, -1.0e9f, 1.0e9f ));
	CheckT( farK.x == 32000 && farK.y == -32000 && farK.z == 32000, "Danger: absurd coordinates clamp instead of wrapping" );
}

void TestDangerEvents( void )
{
	Store s;
	const tf_nav::Vec3 p = MakeVec3( 500, 500, 0 ), q = MakeVec3( 1500, 500, 0 );
	CheckT( s.Risk( p, 1 ) == 0.0f && s.CellCount() == 0 && s.Events() == 0, "Danger: an empty store reads 0" );
	s.AddDeath( p, 1, true, q, 2 );
	CheckT( Near( s.Risk( p, 1 ), 1.0f ) && Near( s.Risk( p, 2 ), 0.0f ) && Near( s.Risk( p, -1 ), 1.0f ), "Danger: a death heats the victim's cell for the victim's team only" );
	CheckT( Near( s.Win( q, 2 ), 0.5f ) && Near( s.Win( q, 1 ), 0.0f ) && Near( s.Risk( q, -1 ), 0.0f ), "Danger: the killer's cell gets win heat for the killer's team, no risk" );
	CheckT( s.CellCount() == 2 && s.Events() == 1, "Danger: two cells, one event" );
	CheckT( Near( s.Risk( MakeVec3( 500 + 128, 500, 0 ), 1 ), 0.3f ) && Near( s.Risk( MakeVec3( 500 + 128, 500 + 128, 0 ), 1 ), 0.3f ) && Near( s.Risk( MakeVec3( 500 + 256, 500, 0 ), 1 ), 0.0f ),
		"Danger: a point next to the cell reads 30 % of it, two cells away 0" );
	CheckT( Near( s.Risk( MakeVec3( 500, 500, 96 ), 1 ), 0.0f ), "Danger: the floor above does not read it" );
	for( int i = 0; i < 20; i++ ) s.AddDeath( p, 1, false, p, 0 );
	CheckT( Near( s.CellRisk( KeyOf( p ), 1 ), 6.0f ), "Danger: heat per channel caps at 6" );
	Store h;
	h.AddHurt( p, 2, 100.0f );
	CheckT( Near( h.CellRisk( KeyOf( p ), 2 ), 0.3f ), "Danger: 100 damage is 0.3 heat" );
	h.AddHurt( p, 2, 50.0f );
	h.AddHurt( p, 2, 1000.0f );
	CheckT( Near( h.CellRisk( KeyOf( p ), 2 ), 0.3f + 0.15f + 0.3f ), "Danger: 50 damage 0.15, one event counts 100 damage at most" );
	const uint32_t ev = h.Events();
	h.AddHurt( p, 2, 0.0f ); h.AddHurt( p, 2, -5.0f ); h.AddHurt( p, 2, NAN ); h.AddHurt( p, 2, std::numeric_limits<float>::infinity());
	CheckT( h.Events() == ev && Near( h.CellRisk( KeyOf( p ), 2 ), 0.75f ), "Danger: zero, negative, NaN and infinite damage change nothing" );
	Store fr;
	fr.AddDeath( p, 1, false, p, 0 );
	CheckT( fr.CellCount() == 1 && fr.Win( p, 0 ) == 0.0f, "Danger: no killer (the world) adds no win cell" );
	const uint32_t rev = fr.Revision();
	fr.AddDeath( p, 9, false, p, 0 );
	CheckT( fr.Revision() != rev && Near( fr.CellRisk( KeyOf( p ), 0 ), 1.0f ), "Danger: an unknown team lands in channel 0, the revision changes with every event" );
}

void TestDangerDecay( void )
{
	Store s;
	Params p = s.GetParams();
	p.halfLife = 100.0f;
	s.SetParams( p );
	const tf_nav::Vec3 a = MakeVec3( 0, 0, 0 ), b = MakeVec3( 1000, 0, 0 );
	s.AddDeath( a, 1, false, a, 0 );
	s.Advance( 100.0 );
	CheckT( Near( s.Risk( a, 1 ), 0.5f, 0.005f ), "Danger: after one half-life the heat is half" );
	s.Advance( 100.0 );
	CheckT( Near( s.Risk( a, 1 ), 0.25f, 0.005f ), "Danger: after two it is a quarter" );
	s.AddDeath( b, 1, false, b, 0 );
	CheckT( Near( s.Risk( b, 1 ), 1.0f ) && Near( s.Risk( a, 1 ), 0.25f, 0.005f ), "Danger: a new event is fresh, an old cell keeps its own age" );
	s.AddDeath( a, 1, false, a, 0 );
	CheckT( Near( s.Risk( a, 1 ), 1.25f, 0.005f ), "Danger: an event on a cooled cell adds to its decayed heat" );
	s.Advance( -50.0 ); s.Advance( NAN ); s.Advance( 0.0 ); s.Advance( 1.0e9 );
	CheckT( Near( s.Now(), 200.0 ), "Danger: negative, NaN, zero and absurd time steps are ignored" );
	Store z;
	Params zp = z.GetParams();
	zp.halfLife = 0.0f;
	z.SetParams( zp );
	z.AddDeath( a, 1, false, a, 0 );
	z.Advance( 1.0 );
	CheckT( z.Risk( a, 1 ) == 0.0f, "Danger: a zero half-life forgets at once (never divides by zero)" );
	s.Prune();
	const int before = s.CellCount();
	s.Advance( 100.0 * 20 );
	s.Prune();
	CheckT( before == 2 && s.CellCount() == 0, "Danger: Prune forgets cells under 0.02 heat" );
}

void TestDangerCost( void )
{
	Store s;
	const tf_nav::Vec3 a = MakeVec3( 0, 0, 0 );
	CheckT( s.LinkExtra( 100.0f, 0.0f ) == 0.0f && s.LinkExtra( 100.0f, 0.01f ) == 0.0f, "DangerCost: no heat, no extra cost" );
	CheckT( Near( s.LinkExtra( 100.0f, 1.0f ), 100.0f ) && Near( s.LinkExtra( 200.0f, 1.0f ), 200.0f ) && Near( s.LinkExtra( 100.0f, 0.5f ), 50.0f ), "DangerCost: length x heat" );
	CheckT( Near( s.LinkExtra( 100.0f, 50.0f ), 400.0f ), "DangerCost: capped at 4 x the length" );
	CheckT( s.LinkExtra( NAN, 1.0f ) == 0.0f && s.LinkExtra( 100.0f, NAN ) == 0.0f && s.LinkExtra( -5.0f, 1.0f ) == 0.0f && s.LinkExtra( 0.0f, 1.0f ) == 0.0f, "DangerCost: NaN and non-positive lengths cost nothing" );
	(void)a;
	// P15cb.9: the "no danger" team (NPCs) pays nothing even on a hot link; a real team or -1 pays as before
	CheckT( kNoDanger == -2 && s.LinkExtraForTeam( kNoDanger, 100.0f, 6.0f ) == 0.0f && s.LinkExtraForTeam( kNoDanger, 100.0f, 1.0f ) == 0.0f, "DangerCost: the no-danger team (-2, NPCs) pays no extra cost even on a hot link" );
	CheckT( Near( s.LinkExtraForTeam( 1, 100.0f, 1.0f ), 100.0f ) && Near( s.LinkExtraForTeam( -1, 100.0f, 1.0f ), 100.0f ) && Near( s.LinkExtraForTeam( 0, 100.0f, 50.0f ), 400.0f ), "DangerCost: teams 0, 1 and -1 still pay length x heat" );
}

void TestDangerHottest( void )
{
	Store s;
	for( int i = 0; i < 5; i++ ) s.AddDeath( MakeVec3( (float)( 1000 * i ), 0, 0 ), 1, false, MakeVec3( 0, 0, 0 ), 0 ), s.AddDeath( MakeVec3( (float)( 1000 * i ), 0, 0 ), 1, false, MakeVec3( 0, 0, 0 ), 0 );
	s.AddDeath( MakeVec3( 2000, 0, 0 ), 1, false, MakeVec3( 0, 0, 0 ), 0 );
	s.AddDeath( MakeVec3( 0, 5000, 0 ), 2, false, MakeVec3( 0, 0, 0 ), 0 );
	CellKey k[8];
	float h[8];
	int n = s.Hottest( 1, k, h, 8 );
	CheckT( n == 5 && Near( h[0], 3.0f ) && k[0].x == KeyOf( MakeVec3( 2000, 0, 0 )).x && h[1] <= h[0] && h[4] <= h[3], "DangerHottest: the team's cells strongest first (team 2's cell not in team 1's list)" );
	n = s.Hottest( -1, k, h, 3 );
	CheckT( n == 3, "DangerHottest: the max argument limits the list" );
	n = s.Hottest( 2, k, h, 8 );
	CheckT( n == 1 && Near( h[0], 1.0f ), "DangerHottest: another team sees its own cell" );
	Store e;
	CheckT( e.Hottest( 0, k, h, 8 ) == 0, "DangerHottest: an empty store has none" );
	std::vector<Store::Entry> snap;
	CheckT( s.Snapshot( snap ) >= 6, "DangerHottest: the snapshot lists every live cell" );
}

void TestDangerPrune( void )
{
	Store s;
	for( int i = 0; i < kMaxCells + 2100; i++ )
		s.AddDeath( MakeVec3( (float)( ( i % 200 ) * 128 ), (float)( ( i / 200 ) * 128 ), 0 ), 1, false, MakeVec3( 0, 0, 0 ), 0 );
	CheckT( s.CellCount() <= kMaxCells + kMaxCells / 4 && s.CellCount() > kMaxCells - 10, "DangerPrune: the store never grows past 1.25 x kMaxCells (the pruning runs by itself)" );
	s.Prune();
	CheckT( s.CellCount() == kMaxCells, "DangerPrune: Prune keeps exactly kMaxCells, the hottest" );
	Store t;
	for( int i = 0; i < 30; i++ ) t.AddDeath( MakeVec3( (float)( i * 128 ), 0, 0 ), 1, false, MakeVec3( 0, 0, 0 ), 0 );
	for( int i = 0; i < 3; i++ ) t.AddDeath( MakeVec3( 0, 0, 0 ), 1, false, MakeVec3( 0, 0, 0 ), 0 );
	Params p = t.GetParams();
	t.Prune();
	CheckT( t.CellCount() == 30 && Near( t.CellRisk( KeyOf( MakeVec3( 0, 0, 0 )), 1 ), 4.0f ), "DangerPrune: under the cap nothing is dropped" );
	(void)p;
}

void TestDangerFile( void )
{
	Store s;
	const tf_nav::Vec3 a = MakeVec3( 100, 100, 0 ), b = MakeVec3( -700, 900, 200 );
	s.AddDeath( a, 1, true, b, 2 );
	s.AddDeath( a, 1, false, a, 0 );
	s.AddHurt( b, 2, 60.0f );
	const Store::Key key = MakeKey();
	std::vector<uint8_t> bytes;
	s.Serialize( key, bytes );
	CheckT( bytes.size() == Store::kHeaderBytes + (size_t)s.CellCount() * Store::kCellBytes + Store::kChecksumBytes && s.CellCount() == 2, "DangerFile: size = header + cells + checksum" );
	CheckT( memcmp( bytes.data(), "TFDANGER", 8 ) == 0, "DangerFile: the magic" );
	Store r;
	Store::Why why = Store::Why::Magic;
	CheckT( r.Parse( bytes.data(), bytes.size(), key, &why ) == Store::Check::Valid && why == Store::Why::None, "DangerFile: a round trip is Valid" );
	CheckT( r.CellCount() == 2 && Near( r.Risk( a, 1 ), s.Risk( a, 1 ), 0.0001f ) && Near( r.Win( b, 2 ), s.Win( b, 2 ), 0.0001f ) && Near( r.Risk( b, 2 ), s.Risk( b, 2 ), 0.0001f ) && r.Now() == 0.0,
		"DangerFile: the heat reads the same after loading, play time restarts at 0" );
	std::vector<uint8_t> again;
	r.Serialize( key, again );
	CheckT( again == bytes, "DangerFile: saving what was loaded gives the same bytes" );
	CheckT( r.Parse( bytes.data(), bytes.size(), key, nullptr ) == Store::Check::Valid, "DangerFile: Parse accepts a null why" );

	// the decay is saved: a half-life of play halves what a later load sees
	Store d;
	Params p = d.GetParams();
	p.halfLife = 100.0f;
	d.SetParams( p );
	d.AddDeath( a, 1, false, a, 0 );
	d.Advance( 100.0 );
	d.Serialize( key, bytes );
	Store dl;
	dl.SetParams( p );
	dl.Parse( bytes.data(), bytes.size(), key, nullptr );
	CheckT( Near( dl.Risk( a, 1 ), 0.5f, 0.005f ), "DangerFile: the heat is saved as decayed to the moment of saving" );
	d.Advance( 100.0 * 12 );
	d.Serialize( key, bytes );
	CheckT( bytes.size() == Store::kHeaderBytes + Store::kChecksumBytes, "DangerFile: cold cells are not written" );

	s.Serialize( key, bytes );
	Store t;
	t.AddDeath( MakeVec3( 9000, 9000, 0 ), 1, false, a, 0 );
	CheckT( t.Parse( bytes.data(), bytes.size(), MakeKey( "de_other" ), &why ) == Store::Check::Stale && why == Store::Why::MapName && t.CellCount() == 1, "DangerFile: another map is Stale and the store is left alone" );
	CheckT( t.Parse( bytes.data(), bytes.size(), MakeKey( "fy_test", 4243 ), &why ) == Store::Check::Stale && why == Store::Why::BspSize, "DangerFile: another BSP size is Stale" );
	CheckT( t.Parse( bytes.data(), bytes.size(), MakeKey( "fy_test", 4242, 1 ), &why ) == Store::Check::Stale && why == Store::Why::BspHash, "DangerFile: another BSP hash is Stale (the map changed: the learning is dropped)" );
	std::vector<uint8_t> v = bytes;
	v[8] = 2;
	Refix( v );
	CheckT( t.Parse( v.data(), v.size(), key, &why ) == Store::Check::Stale && why == Store::Why::FileVersion && t.CellCount() == 1, "DangerFile: another file version is Stale" );
	v = bytes; v[0] ^= 1; Refix( v );
	CheckT( t.Parse( v.data(), v.size(), key, &why ) == Store::Check::Corrupt && why == Store::Why::Magic, "DangerFile: a wrong magic is Corrupt" );
	v = bytes; v[Store::kHeaderBytes + 7] ^= 0x10;
	CheckT( t.Parse( v.data(), v.size(), key, &why ) == Store::Check::Corrupt && why == Store::Why::Checksum && t.CellCount() == 1, "DangerFile: one flipped byte fails the checksum" );
	v = bytes; v[56] = 9; Refix( v );
	CheckT( t.Parse( v.data(), v.size(), key, &why ) == Store::Check::Corrupt && why == Store::Why::Counts, "DangerFile: a count that does not match the size is Corrupt" );
	v = bytes; v[56] = v[57] = v[58] = v[59] = 0xff; Refix( v );
	CheckT( t.Parse( v.data(), v.size(), key, &why ) == Store::Check::Corrupt && why == Store::Why::Counts, "DangerFile: a huge count is Corrupt (no allocation)" );
	v = bytes;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	memcpy( &v[Store::kHeaderBytes + 6], &nan, 4 );
	Refix( v );
	CheckT( t.Parse( v.data(), v.size(), key, &why ) == Store::Check::Corrupt && why == Store::Why::NonFinite, "DangerFile: a NaN heat is Corrupt" );
	v = bytes;
	const float neg = -1.0f;
	memcpy( &v[Store::kHeaderBytes + 6], &neg, 4 );
	Refix( v );
	CheckT( t.Parse( v.data(), v.size(), key, &why ) == Store::Check::Corrupt && why == Store::Why::NonFinite, "DangerFile: a negative heat is Corrupt" );
	v = bytes;
	const float huge = 1.0e9f;
	memcpy( &v[Store::kHeaderBytes + 6], &huge, 4 );
	Refix( v );
	Store capped;
	CheckT( capped.Parse( v.data(), v.size(), key, &why ) == Store::Check::Valid && capped.CellRisk( KeyOf( a ), 1 ) <= 6.0f + 0.001f && capped.CellRisk( KeyOf( b ), 1 ) <= 6.0f, "DangerFile: a huge heat is clamped to the cap" );
	CheckT( t.Parse( bytes.data(), 0, key, &why ) == Store::Check::Corrupt && why == Store::Why::Truncated && t.Parse( nullptr, 10, key, &why ) == Store::Check::Corrupt
		&& t.Parse( bytes.data(), kMaxFileBytes + 1, key, &why ) == Store::Check::Corrupt && why == Store::Why::TooBig, "DangerFile: empty, null and oversized input are Corrupt" );
	bool allBad = true;
	for( size_t cut = 0; cut < bytes.size(); cut++ )
		if( t.Parse( bytes.data(), cut, key, nullptr ) == Store::Check::Valid ) allBad = false;
	CheckT( allBad && t.CellCount() == 1, "DangerFile: every truncation of the file is refused, never a crash" );
	bool flips = true;
	for( size_t i = 0; i < bytes.size(); i++ )
	{
		v = bytes;
		v[i] ^= 0x01;
		if( t.Parse( v.data(), v.size(), key, nullptr ) == Store::Check::Valid ) flips = false;
	}
	CheckT( flips && t.CellCount() == 1, "DangerFile: any single flipped bit is refused" );
	CheckT( !strcmp( Store::WhyName( Store::Why::Checksum ), "checksum" ) && !strcmp( Store::WhyName( Store::Why::None ), "none" ) && !strcmp( Store::WhyName( (Store::Why)99 ), "?" ), "DangerFile: WhyName" );
	Store empty;
	empty.Serialize( key, bytes );
	Store e2;
	e2.AddDeath( a, 1, false, a, 0 );
	CheckT( bytes.size() == Store::kHeaderBytes + Store::kChecksumBytes && e2.Parse( bytes.data(), bytes.size(), key, nullptr ) == Store::Check::Valid && e2.CellCount() == 0, "DangerFile: an empty store round-trips and replaces what was there" );
}

void TestDangerCampFavour( void )
{
	using namespace tf_bot;
	Candidate c[3] = { { 10, 100, true, false, false, false, false, true }, { 11, 100, true, false, false, false, false, true }, { 12, 100, true, false, false, false, false, true } };
	int uniform[3] = {};
	for( int i = 0; i < 30; i++ ) uniform[PickCampNode( c, 3, Team::SpecialForce, false, i / 30.0f ) - 10]++;
	CheckT( uniform[0] == 10 && uniform[1] == 10 && uniform[2] == 10, "DangerCamp: with no favour the pick is the uniform one of before" );
	c[1].favour = 3.0f;
	int w[3] = {};
	for( int i = 0; i < 50; i++ ) w[PickCampNode( c, 3, Team::SpecialForce, false, i / 50.0f ) - 10]++;
	CheckT( w[1] == 33 && w[0] == 9 && w[2] == 8, "DangerCamp: a favour of 3 weighs a node 4 against 1 and 1 (33, 9 and 8 of 50)" );
	c[1].favour = 3.0f; c[1].used = true;
	int u = 0;
	for( int i = 0; i < 20; i++ ) if( PickCampNode( c, 3, Team::SpecialForce, false, i / 20.0f ) == 11 ) u++;
	CheckT( u == 0, "DangerCamp: a favoured node a teammate stands on is still never picked" );
	c[1].used = false; c[1].favour = -5.0f;
	int neg[3] = {};
	for( int i = 0; i < 30; i++ ) neg[PickCampNode( c, 3, Team::SpecialForce, false, i / 30.0f ) - 10]++;
	CheckT( neg[0] == 10 && neg[1] == 10 && neg[2] == 10, "DangerCamp: a negative favour counts as 0" );
	CheckT( PickCampNode( c, 3, Team::SpecialForce, false, 1.0f ) >= 10 && PickCampNode( c, 3, Team::SpecialForce, false, NAN ) == 10 && PickCampNode( c, 3, Team::SpecialForce, false, 7.0f ) == 12, "DangerCamp: a roll of 1, NaN or beyond is safe" );
}

void NavDangerSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestDangerCells();
	TestDangerEvents();
	TestDangerDecay();
	TestDangerCost();
	TestDangerHottest();
	TestDangerPrune();
	TestDangerFile();
	TestDangerCampFavour();
	gEngfuncs.Con_Printf( "tf_nav_danger_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_NavDanger_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_nav_danger_selftest", NavDangerSelfTest_f );
}

#endif // TF_DEV_TESTS
