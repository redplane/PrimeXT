/*
minimap_selftest.cpp - tf_minimap_selftest console command (Tactical Force P9)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case
and a summary line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "minimap_markers.h"
#include <math.h>
#include <string.h>
#include <vector>

static int g_passed, g_failed;

static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static bool Near( float a, float b, float eps = 0.001f ) { return fabsf( a - b ) <= eps; }
static bool NearV( const Vector2D &a, float x, float y, float eps = 0.01f ) { return Near( a.x, x, eps ) && Near( a.y, y, eps ); }

static void TestBearing( void )
{
	Check( Near( MinimapMath::BearingFromYaw( 0.0f ), 90.0f ), "BearingFromYaw 0 -> 90" );
	Check( Near( MinimapMath::BearingFromYaw( 90.0f ), 0.0f ), "BearingFromYaw 90 -> 0" );
	Check( Near( MinimapMath::BearingFromYaw( 180.0f ), 270.0f ), "BearingFromYaw 180 -> 270" );
	Check( Near( MinimapMath::BearingFromYaw( 270.0f ), 180.0f ), "BearingFromYaw 270 -> 180" );
	Check( Near( MinimapMath::BearingFromYaw( -90.0f ), 180.0f ), "BearingFromYaw -90 -> 180" );
	Check( Near( MinimapMath::BearingFromYaw( 450.0f ), 0.0f ), "BearingFromYaw 450 -> 0" );
}

static void TestCardinal( void )
{
	Check( !strcmp( MinimapMath::Cardinal8( 0.0f ), "N" ), "Cardinal8 0 = N" );
	Check( !strcmp( MinimapMath::Cardinal8( 22.4f ), "N" ), "Cardinal8 22.4 = N" );
	Check( !strcmp( MinimapMath::Cardinal8( 22.5f ), "NE" ), "Cardinal8 22.5 = NE" );
	Check( !strcmp( MinimapMath::Cardinal8( 45.0f ), "NE" ), "Cardinal8 45 = NE" );
	Check( !strcmp( MinimapMath::Cardinal8( 90.0f ), "E" ), "Cardinal8 90 = E" );
	Check( !strcmp( MinimapMath::Cardinal8( 135.0f ), "SE" ), "Cardinal8 135 = SE" );
	Check( !strcmp( MinimapMath::Cardinal8( 180.0f ), "S" ), "Cardinal8 180 = S" );
	Check( !strcmp( MinimapMath::Cardinal8( 225.0f ), "SW" ), "Cardinal8 225 = SW" );
	Check( !strcmp( MinimapMath::Cardinal8( 270.0f ), "W" ), "Cardinal8 270 = W" );
	Check( !strcmp( MinimapMath::Cardinal8( 315.0f ), "NW" ), "Cardinal8 315 = NW" );
	Check( !strcmp( MinimapMath::Cardinal8( 337.5f ), "N" ), "Cardinal8 337.5 = N" );
	Check( !strcmp( MinimapMath::Cardinal8( 359.9f ), "N" ), "Cardinal8 359.9 = N" );
	Check( !strcmp( MinimapMath::Cardinal8( -45.0f ), "NW" ), "Cardinal8 -45 = NW (wraps)" );
}

static void TestBands( void )
{
	Check( MinimapMath::BandIndex( -5000.0f, -2000.0f, 64.0f ) == 0, "BandIndex below the world clamps to 0" );
	Check( MinimapMath::BandIndex( -2000.0f, -2000.0f, 64.0f ) == 0, "BandIndex on the world floor = 0" );
	Check( MinimapMath::BandIndex( -1936.0f, -2000.0f, 64.0f ) == 1, "BandIndex exactly on a boundary" );
	Check( MinimapMath::BandIndex( -1937.0f, -2000.0f, 64.0f ) == 0, "BandIndex just below a boundary" );
	Check( MinimapMath::BandIndex( -1000.0f, -2000.0f, 64.0f ) == 15, "BandIndex mid world" );

	// band 3 spans -1808..-1744 (world min -2000, step 64)
	Check( MinimapMath::KeepBand( 3, -1780.0f, -2000.0f, 64.0f, 16.0f ), "KeepBand inside the band" );
	Check( MinimapMath::KeepBand( 3, -1740.0f, -2000.0f, 64.0f, 16.0f ), "KeepBand inside the upper hysteresis" );
	Check( MinimapMath::KeepBand( 3, -1812.0f, -2000.0f, 64.0f, 16.0f ), "KeepBand inside the lower hysteresis" );
	Check( !MinimapMath::KeepBand( 3, -1700.0f, -2000.0f, 64.0f, 16.0f ), "KeepBand outside going up switches" );
	Check( !MinimapMath::KeepBand( 3, -1830.0f, -2000.0f, 64.0f, 16.0f ), "KeepBand outside going down switches" );
	Check( MinimapMath::KeepBand( 0, -9000.0f, -2000.0f, 64.0f, 16.0f ), "KeepBand band 0 keeps everything below the world" );
}

static MinimapFrame TestFrame( void )
{
	MinimapFrame f;
	f.worldMins = Vector2D( -100.0f, -200.0f );
	f.worldSize = Vector2D( 400.0f, 800.0f );
	f.texelSize = 3.0f;
	f.width = 134; f.height = 267;
	return f;
}

static void TestUV( void )
{
	MinimapFrame f = TestFrame();
	Check( NearV( MinimapMath::WorldToUV( Vector2D( -100.0f, -200.0f ), f ), 0.0f, 0.0f ), "WorldToUV min corner = (0,0)" );
	Check( NearV( MinimapMath::WorldToUV( Vector2D( 300.0f, 600.0f ), f ), 1.0f, 1.0f ), "WorldToUV max corner = (1,1)" );
	Check( NearV( MinimapMath::WorldToUV( Vector2D( 100.0f, 200.0f ), f ), 0.5f, 0.5f ), "WorldToUV centre = (0.5,0.5)" );
	Vector2D out = MinimapMath::WorldToUV( Vector2D( -300.0f, 900.0f ), f );
	Check( out.x < 0.0f && out.y > 1.0f, "WorldToUV outside is not clamped" );
}

static void TestDisc( void )
{
	const Vector2D player( 100.0f, 100.0f );
	// theta 0: north-up, a point 500 units north (zoom 1000, radius 100) is 50 px up
	Check( NearV( MinimapMath::WorldToDisc( Vector2D( 100.0f, 600.0f ), player, 0.0f, 1000.0f, 100.0f ), 0.0f, 50.0f ), "WorldToDisc theta 0 north is up" );
	Check( NearV( MinimapMath::WorldToDisc( Vector2D( 600.0f, 100.0f ), player, 0.0f, 1000.0f, 100.0f ), 50.0f, 0.0f ), "WorldToDisc theta 0 east is right" );
	// theta 90 (yaw 180, facing west): west is up, north is to the right
	Check( NearV( MinimapMath::WorldToDisc( Vector2D( -400.0f, 100.0f ), player, 90.0f, 1000.0f, 100.0f ), 0.0f, 50.0f ), "WorldToDisc theta 90 west is up" );
	Check( NearV( MinimapMath::WorldToDisc( Vector2D( 100.0f, 600.0f ), player, 90.0f, 1000.0f, 100.0f ), 50.0f, 0.0f ), "WorldToDisc theta 90 north is right" );
	// zoom scaling: double zoom halves the distance
	Check( NearV( MinimapMath::WorldToDisc( Vector2D( 100.0f, 600.0f ), player, 0.0f, 2000.0f, 100.0f ), 0.0f, 25.0f ), "WorldToDisc zoom scaling" );
	Check( NearV( MinimapMath::WorldToDisc( player, player, 33.0f, 1000.0f, 100.0f ), 0.0f, 0.0f ), "WorldToDisc zero offset" );
	// DiscToWorld is the inverse
	Vector2D w( 321.0f, -77.0f );
	Vector2D back = MinimapMath::DiscToWorld( MinimapMath::WorldToDisc( w, player, 37.0f, 1500.0f, 120.0f ), player, 37.0f, 1500.0f, 120.0f );
	Check( NearV( back, w.x, w.y, 0.05f ), "DiscToWorld inverts WorldToDisc" );
}

static void TestPin( void )
{
	bool pinned = true;
	Vector2D p = MinimapMath::PinToRim( Vector2D( 10.0f, 10.0f ), 100.0f, 10.0f, &pinned );
	Check( !pinned && NearV( p, 10.0f, 10.0f ), "PinToRim inside is not pinned" );

	pinned = true;
	p = MinimapMath::PinToRim( Vector2D( 90.0f, 0.0f ), 100.0f, 10.0f, &pinned );
	Check( !pinned && NearV( p, 90.0f, 0.0f ), "PinToRim exactly on R-m is not pinned" );

	pinned = false;
	p = MinimapMath::PinToRim( Vector2D( 0.0f, -300.0f ), 100.0f, 10.0f, &pinned );
	Check( pinned && NearV( p, 0.0f, -90.0f ), "PinToRim outside is pinned, direction kept" );

	pinned = true;
	p = MinimapMath::PinToRim( Vector2D( 0.0f, 0.0f ), 100.0f, 10.0f, &pinned );
	Check( !pinned && NearV( p, 0.0f, 0.0f ), "PinToRim zero vector" );

	p = MinimapMath::PinToRim( Vector2D( 500.0f, 0.0f ), 100.0f, 10.0f, NULL );
	Check( NearV( p, 90.0f, 0.0f ), "PinToRim accepts a NULL flag pointer" );
}

static void TestSectors( void )
{
	const Vector2D mins( 0.0f, 0.0f ), maxs( 300.0f, 300.0f );
	static const char *expect[3][3] =
	{
		{ "North-West", "North", "North-East" },
		{ "West", "Middle", "East" },
		{ "South-West", "South", "South-East" },
	};

	for( int row = 0; row < 3; row++ )
	{
		for( int col = 0; col < 3; col++ )
		{
			Vector2D p( col * 100.0f + 50.0f, ( 2 - row ) * 100.0f + 50.0f );
			char name[64];
			Q_snprintf( name, sizeof( name ), "SectorName %s", expect[row][col] );
			Check( !strcmp( CMinimapZones::SectorName( p, mins, maxs ), expect[row][col] ), name );
		}
	}

	Check( !strcmp( CMinimapZones::SectorName( Vector2D( -50.0f, 999.0f ), mins, maxs ), "North-West" ), "SectorName outside clamps" );
	Check( !strcmp( CMinimapZones::SectorName( Vector2D( 10.0f, 10.0f ), mins, mins ), "Middle" ), "SectorName empty world" );
}

// builds a TFRadar payload: count byte, then entries; declaredCount lets a test lie about the count
static int BuildRadar( byte *buf, int declaredCount, int entries, int firstIndex, int flags )
{
	int n = 0;
	buf[n++] = (byte)declaredCount;
	for( int i = 0; i < entries; i++ )
	{
		int idx = firstIndex + i;
		buf[n++] = idx & 0xFF; buf[n++] = ( idx >> 8 ) & 0xFF;
		buf[n++] = (byte)flags;
		for( int c = 0; c < 3; c++ )
		{
			short v = (short)( 100 * ( i + 1 ) + c );
			buf[n++] = v & 0xFF; buf[n++] = ( v >> 8 ) & 0xFF;
		}
	}
	return n;
}

static void TestRadarParse( void )
{
	CMinimapMarkers mm;
	byte buf[1024];
	std::vector<MinimapMarker> out;

	int size = BuildRadar( buf, 0, 0, 50, 1 );
	mm.ParseRadar( buf, size );
	Check( mm.NumRadar() == 0, "ParseRadar 0 entries" );

	size = BuildRadar( buf, 64, 64, 50, 1 );
	mm.ParseRadar( buf, size );
	Check( mm.NumRadar() == 64, "ParseRadar 64 entries" );

	size = BuildRadar( buf, 100, 100, 50, 1 );
	mm.ParseRadar( buf, size );
	Check( mm.NumRadar() == 64, "ParseRadar more than 64 is capped" );

	size = BuildRadar( buf, 10, 2, 50, 1 ) + 3;	// declares 10, carries 2 whole entries and a stub
	mm.ParseRadar( buf, size );
	Check( mm.NumRadar() == 2, "ParseRadar count > payload reads whole entries only" );

	mm.ParseRadar( NULL, 0 );
	Check( mm.NumRadar() == 0, "ParseRadar empty payload" );

	size = BuildRadar( buf, 2, 2, 50, 0xF8 );	// none of the known flag bits
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( mm.NumRadar() == 2 && out.empty(), "ParseRadar unknown flag bits are ignored" );

	size = BuildRadar( buf, 3, 3, 50, 1 );
	mm.ParseRadar( buf, size );
	size = BuildRadar( buf, 1, 1, 60, 2 );
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::SpottedEnemy && out[0].entindex == 60, "ParseRadar complete list drops stale entries" );
}

static dmodel_t TestSubmodel( float x0, float y0, float z0, float x1, float y1, float z1 )
{
	dmodel_t m;
	memset( &m, 0, sizeof( m ));
	m.mins[0] = x0; m.mins[1] = y0; m.mins[2] = z0;
	m.maxs[0] = x1; m.maxs[1] = y1; m.maxs[2] = z1;
	return m;
}

static void TestEntityLump( void )
{
	dmodel_t sub[3];
	sub[0] = TestSubmodel( 0, 0, 0, 1, 1, 1 );
	sub[1] = TestSubmodel( 100, 200, 0, 300, 400, 64 );
	sub[2] = TestSubmodel( -50, -50, 0, 50, 50, 10 );

	CMinimapMarkers mm;
	mm.ParseWorldEntities( "{\n\"classname\" \"func_bomb_target\"\n\"model\" \"*1\"\n}\n", sub, 3 );
	Check( mm.NumObjectives() == 1 && NearV( Vector2D( mm.Objectives()[0].origin.x, mm.Objectives()[0].origin.y ), 200.0f, 300.0f ), "ParseWorldEntities func_bomb_target uses the centre of *N" );
	Check( !strcmp( mm.Objectives()[0].label, "A" ), "ParseWorldEntities first objective is A" );

	mm.ParseWorldEntities( "{ \"classname\" \"info_bomb_target\" \"origin\" \"10 20 30\" }", sub, 3 );
	Check( mm.NumObjectives() == 1 && Near( mm.Objectives()[0].origin.z, 30.0f ), "ParseWorldEntities info_bomb_target origin" );

	mm.ParseWorldEntities( "{ \"classname\" \"info_tf_objective\" \"origin\" \"1 2 3\" \"label\" \"X\" }", sub, 3 );
	Check( mm.NumObjectives() == 1 && !strcmp( mm.Objectives()[0].label, "X" ), "ParseWorldEntities info_tf_objective with a label" );

	mm.ParseWorldEntities( "{ \"classname\" \"info_tf_objective\" \"origin\" \"1 2 3\" } { \"classname\" \"info_tf_objective\" \"origin\" \"4 5 6\" \"label\" \"Q\" } { \"classname\" \"info_bomb_target\" \"origin\" \"7 8 9\" }", sub, 3 );
	Check( mm.NumObjectives() == 3 && !strcmp( mm.Objectives()[0].label, "A" ) && !strcmp( mm.Objectives()[1].label, "Q" ) && !strcmp( mm.Objectives()[2].label, "C" ), "ParseWorldEntities automatic lettering in lump order" );

	mm.ParseWorldEntities( "{ \"classname\" \"func_bomb_target\" \"model\" \"*9\" }", sub, 3 );
	Check( mm.NumObjectives() == 0, "ParseWorldEntities brush index out of range is skipped" );

	mm.ParseWorldEntities( "{ \"classname\" \"info_bomb_target\" \"origin\" \"1 2", sub, 3 );
	Check( mm.NumObjectives() == 0, "ParseWorldEntities malformed lump does not crash" );
	mm.ParseWorldEntities( "{{{ \"\"\" } }", sub, 3 );
	mm.ParseWorldEntities( "", sub, 3 );
	mm.ParseWorldEntities( NULL, sub, 3 );
	Check( mm.NumObjectives() == 0, "ParseWorldEntities garbage, empty and NULL text" );
}

static void TestZones( void )
{
	dmodel_t sub[3];
	sub[0] = TestSubmodel( 0, 0, 0, 1, 1, 1 );
	sub[1] = TestSubmodel( 0, 0, 0, 1000, 1000, 500 );	// big zone
	sub[2] = TestSubmodel( 100, 100, 0, 200, 200, 100 );	// nested small zone

	CMinimapZones z;
	z.ParseWorldEntities( "{ \"classname\" \"func_tf_zone\" \"model\" \"*1\" \"zonename\" \"Yard\" } { \"classname\" \"func_tf_zone\" \"model\" \"*2\" \"zonename\" \"Shed\" }", sub, 3, Vector2D( 0, 0 ), Vector2D( 3000, 3000 ));
	std::vector<MinimapMarker> objectives;

	Check( !strcmp( z.Resolve( Vector( 500, 500, 100 ), objectives ), "Yard" ), "Resolve inside a zone" );
	Check( !strcmp( z.Resolve( Vector( 150, 150, 50 ), objectives ), "Shed" ), "Resolve nested zones: the smallest wins" );

	MinimapMarker obj;
	memset( &obj, 0, sizeof( obj ));
	obj.type = MinimapMarkerType::Objective;
	obj.origin = Vector( 2500, 2500, 0 );
	obj.label[0] = 'B';
	objectives.push_back( obj );
	Check( !strcmp( z.Resolve( Vector( 2400, 2500, 0 ), objectives ), "Bombsite B" ), "Resolve near an objective" );
	Check( !strcmp( z.Resolve( Vector( 2500, 500, 0 ), objectives ), "South-East" ), "Resolve falls back to the compass sector" );

	CMinimapZones none;
	none.ParseWorldEntities( "", NULL, 0, Vector2D( 0, 0 ), Vector2D( 300, 300 ));
	Check( !strcmp( none.Resolve( Vector( 150, 150, 0 ), std::vector<MinimapMarker>() ), "Middle" ), "Resolve without zones or objectives" );
}

static void Minimap_SelfTest_f( void )
{
	g_passed = g_failed = 0;

	TestBearing();
	TestCardinal();
	TestBands();
	TestUV();
	TestDisc();
	TestPin();
	TestSectors();
	TestRadarParse();
	TestEntityLump();
	TestZones();

	gEngfuncs.Con_Printf( "tf_minimap_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void Minimap_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_minimap_selftest", Minimap_SelfTest_f );
}

#endif // TF_DEV_TESTS
