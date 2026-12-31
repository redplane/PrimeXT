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
#include "hud_style.h"
#include "hud_font_metrics.h"
#include "tf_radar_order.h"
#include "tf_radar_rules.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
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

// P15i: the bomb bits of a radar message. flags = the byte of one entry; kind bits at kRadarBombKindShift
static int BombFlags( int base, int kind ) { return base | 8 | ( kind << 4 ); }

static void TestParseRadarBomb( void )
{
	CMinimapMarkers mm;
	byte buf[1024];
	std::vector<MinimapMarker> out;

	int size = BuildRadar( buf, 1, 1, 50, BombFlags( 1, 1 ));	// a teammate carrying it
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::Teammate, "TestParseRadarBomb: before bomb defuse is known the teammate stays and no Bomb marker is made" );

	mm.SetBombSiteMode( 0 );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::Teammate, "TestParseRadarBomb: classic mode drops the bomb bits (no Bomb marker), the teammate stays" );

	mm.SetBombSiteMode( 1 );
	mm.Collect( out );
	Check( out.size() == 2 && out[0].type == MinimapMarkerType::Teammate && out[1].type == MinimapMarkerType::Bomb && out[1].bombKind == 1
		&& out[1].entindex == 50 && !out[1].onEnemy && !out[1].isLocal, "TestParseRadarBomb: a teammate entry with a carried flag -> Teammate + Bomb(carried), the bomb after it" );

	size = BuildRadar( buf, 1, 1, 51, BombFlags( 2, 1 ));	// a spotted carrier
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 2 && out[0].type == MinimapMarkerType::SpottedEnemy && out[1].type == MinimapMarkerType::Bomb && out[1].bombKind == 1 && out[1].onEnemy, "TestParseRadarBomb: a spotted carrier -> SpottedEnemy + Bomb(carried, onEnemy)" );

	size = BuildRadar( buf, 1, 1, 52, BombFlags( 0, 3 ));	// the planted bomb: an entry of its own
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::Bomb && out[0].bombKind == 3 && out[0].entindex == 52, "TestParseRadarBomb: a planted entry -> Bomb(planted) only" );

	size = BuildRadar( buf, 1, 1, 53, BombFlags( 0, 2 ));
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::Bomb && out[0].bombKind == 2, "TestParseRadarBomb: a dropped entry -> Bomb(dropped)" );

	size = BuildRadar( buf, 1, 1, 54, BombFlags( 0, 0 ));	// the bomb bit with kind 0
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.empty(), "TestParseRadarBomb: kind 0 with the bomb bit is ignored" );

	size = BuildRadar( buf, 1, 1, 55, BombFlags( 0, 3 ) | 0xC0 );	// unknown high bits
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].bombKind == 3, "TestParseRadarBomb: unknown high bits are ignored" );

	size = BuildRadar( buf, 1, 1, 56, 0x30 );	// kind bits without the BOMB bit
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.empty(), "TestParseRadarBomb: kind bits without the bomb bit make no marker" );

	size = BuildRadar( buf, 3, 3, 60, BombFlags( 0, 3 ));	// no linger: the next message without it clears it
	mm.ParseRadar( buf, size );
	size = BuildRadar( buf, 1, 1, 70, 1 );
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::Teammate, "TestParseRadarBomb: the next message without a bomb entry removes the marker (no linger)" );

	// the 64 entry cap, server rule R5: 64 normal + 1 bomb entry; the server's pure order keeps the bomb, the client reads 64
	std::vector<tf_radar_order::Item> items;
	for( int i = 0; i < 64; i++ )
		items.push_back( tf_radar_order::Item{ 100.0f + (float)i, false, i } );
	items.push_back( tf_radar_order::Item{ 5000.0f, true, 64 } );
	const int kept = tf_radar_order::Order( items, MINIMAP_MAX_RADAR_ENTRIES );
	int n = 0;
	buf[n++] = (byte)kept;
	for( int i = 0; i < kept; i++ )
	{
		const int idx = 80 + items[i].id, flags = items[i].bomb ? BombFlags( 0, 3 ) : 1;
		buf[n++] = idx & 0xFF; buf[n++] = ( idx >> 8 ) & 0xFF; buf[n++] = (byte)flags;
		for( int c = 0; c < 6; c++ ) buf[n++] = 0;
	}
	mm.ParseRadar( buf, n );
	mm.Collect( out );
	bool hasBomb = false;
	for( size_t i = 0; i < out.size(); i++ )
		hasBomb = hasBomb || ( out[i].type == MinimapMarkerType::Bomb && out[i].entindex == 144 );
	Check( kept == 64 && mm.NumRadar() == 64 && hasBomb, "TestParseRadarBomb: 64 normal + 1 bomb entry from the server keeps the bomb (the farthest normal one is cut)" );

	mm.SetBombSiteMode( 0 );
	mm.Collect( out );
	bool noBomb = true;
	for( size_t i = 0; i < out.size(); i++ )
		noBomb = noBomb && out[i].type != MinimapMarkerType::Bomb;
	Check( noBomb, "TestParseRadarBomb: back in classic mode no Bomb marker is made" );
}

static dmodel_t TestSubmodel( float x0, float y0, float z0, float x1, float y1, float z1 )
{
	dmodel_t m;
	memset( &m, 0, sizeof( m ));
	m.mins[0] = x0; m.mins[1] = y0; m.mins[2] = z0;
	m.maxs[0] = x1; m.maxs[1] = y1; m.maxs[2] = z1;
	return m;
}

// P15b (design 3.5): bomb sites are returned only in bomb defuse; the filter is applied at read time
static void TestObjectivesByMode( void )
{
	dmodel_t sub[3];
	sub[0] = TestSubmodel( 0, 0, 0, 1, 1, 1 );
	sub[1] = TestSubmodel( 100, 200, 0, 300, 400, 64 );
	sub[2] = TestSubmodel( -50, -50, 0, 50, 50, 10 );

	CMinimapMarkers mm;
	mm.ParseWorldEntities( "{ \"classname\" \"func_bomb_target\" \"model\" \"*1\" } { \"classname\" \"func_bomb_target\" \"model\" \"*2\" } "
		"{ \"classname\" \"info_bomb_target\" \"origin\" \"7 8 9\" } { \"classname\" \"info_tf_objective\" \"origin\" \"1 2 3\" \"label\" \"Q\" }", sub, 3 );
	Check( mm.NumObjectives() == 4, "TestObjectivesByMode: a fresh object returns all 4 objectives" );

	mm.SetBombSiteMode( 0 );
	Check( mm.NumObjectives() == 1 && !strcmp( mm.Objectives()[0].label, "Q" ) && !mm.Objectives()[0].isBombSite, "TestObjectivesByMode: mode 0 (unset / classic) keeps only the info_tf_objective badge" );
	std::vector<MinimapMarker> collected;
	mm.Collect( collected );
	Check( collected.size() == 1, "TestObjectivesByMode: Collect (the draw list) is filtered the same way" );

	mm.SetBombSiteMode( 1 );
	Check( mm.NumObjectives() == 4 && !strcmp( mm.Objectives()[0].label, "A" ) && !strcmp( mm.Objectives()[1].label, "B" )
		&& !strcmp( mm.Objectives()[2].label, "C" ) && !strcmp( mm.Objectives()[3].label, "Q" ), "TestObjectivesByMode: bomb defuse returns all 4, letters unchanged" );

	mm.SetBombSiteMode( 0 );
	Check( mm.NumObjectives() == 1, "TestObjectivesByMode: bomb defuse -> classic without re-parsing hides them again" );

	mm.SetBombSiteMode( 7 );
	Check( mm.NumObjectives() == 1, "TestObjectivesByMode: an unknown wire value is not bomb defuse" );

	mm.SetBombSiteMode( 0 );
	mm.ParseWorldEntities( "{ \"classname\" \"info_bomb_target\" \"origin\" \"7 8 9\" }", sub, 3 );
	Check( mm.NumObjectives() == 0, "TestObjectivesByMode: a re-parse keeps the current mode (hidden)" );
	mm.SetBombSiteMode( 1 );
	Check( mm.NumObjectives() == 1, "TestObjectivesByMode: and shows it again in bomb defuse" );
	mm.Reset();
	Check( mm.NumObjectives() == 0, "TestObjectivesByMode: Reset empties the visible list" );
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

// P14s: radar layout, border width and border gradient
static void TestRadarStyle( void )
{
	using namespace MinimapMath;
	// P14u (2026-12-02, thickness change, second): 4.8 px at 1080 lines = 4 px at 900, minimum 2 px (P14s: 10 px at 1080)
	Check( BorderWidth( 720 ) == 3 && BorderWidth( 900 ) == 4 && BorderWidth( 1080 ) == 5 && BorderWidth( 1440 ) == 6, "BorderWidth 720/900/1080/1440 -> 3/4/5/6" );
	Check( BorderWidth( 200 ) == 2 && BorderWidth( 0 ) == 2 && kMinBorderPx == 2, "BorderWidth never below the 2 px minimum" );
	Check( BorderWidth( 900 ) == 4 && BorderWidth( 900 ) * 2 <= 8, "BorderWidth at 900 is 4, half of P14s's 8" );

	Check( Near( Diameter( 0.0f, 900 ), 216.0f ), "Diameter cvar 0 at 900 -> 0.24 * 900 = 216" );
	Check( Near( Diameter( 50.0f, 900 ), 128.0f ) && Near( Diameter( 999.0f, 900 ), 480.0f ) && Near( Diameter( 300.0f, 900 ), 300.0f ), "Diameter bounded 128..480, passes 300" );

	const int heights[4] = { 720, 900, 1080, 1440 };
	bool layoutOk = true, pinOk = true;
	for( int h = 0; h < 4; h++ )
	{
		const float diams[3] = { 128.0f, Diameter( 0.0f, heights[h] ), 480.0f };
		for( int d = 0; d < 3; d++ )
		{
			const RadarLayout L = Layout( diams[d], BorderWidth( heights[h] ));
			layoutOk = layoutOk && L.ringInner == L.R && Near( L.ringOuter - L.ringInner, (float)L.borderPx )
				&& L.cx == L.cy && Near( L.cx - L.ringOuter, kMarginPx ) && L.cx + L.ringOuter <= heights[h] * 16.0f / 9.0f;
			pinOk = pinOk && L.R - ( 8.0f + kPinGapPx ) + 9.0f <= L.ringInner;
		}
	}
	Check( layoutOk, "Layout: ringInner == R (no overlap), ring radii, cx == cy, outer edge on the 16 px margin, on screen (720/900/1080/1440 x 128/default/480)" );
	Check( pinOk, "Layout: the largest pinned marker (objective) ends inside the ring" );

	const RadarLayout L = Layout( 216.0f, 4 );
	Check( Near( BorderGreyAt( L, L.cy - L.ringOuter ), 200.0f ) && Near( BorderGreyAt( L, L.cy + L.ringOuter ), 128.0f ) && Near( BorderGreyAt( L, L.cy ), 164.0f, 0.5f ), "BorderGreyAt 200 at the ring top, 164 middle, 128 bottom" );
	Check( kRingRamp.top > hud_style::kPanelRamp.top && kRingRamp.bottom > hud_style::kPanelRamp.bottom && kRingRamp.top > kRingRamp.bottom
		&& kRingRamp.top <= 255.0f && kRingRamp.bottom >= 0.0f, "Ring ramp is lighter than the panel ramp, lighter at the top, within 0..255" );
	{
		const hud_style::GreyRamp custom = { 10.0f, 250.0f };
		Check( Near( BorderGreyAt( L, L.cy - L.ringOuter, custom ), 10.0f ) && Near( BorderGreyAt( L, L.cy + L.ringOuter, custom ), 250.0f ), "BorderGreyAt honours an explicit ramp" );
	}
	bool mono = true, shared = true;
	float prev = 1000.0f;
	for( int i = 0; i <= 100; i++ )
	{
		const float y = L.cy - L.ringOuter + 2.0f * L.ringOuter * i / 100.0f;
		const float g = BorderGreyAt( L, y );
		mono = mono && g <= prev;
		prev = g;
		shared = shared && Near( g, hud_style::GradientGrey( i / 100.0f, kRingRamp ), 0.01f );
	}
	Check( mono, "BorderGreyAt monotonic down the ring" );
	Check( shared, "BorderGreyAt equals hud_style::GradientGrey( t, kRingRamp ) (shared code)" );
	Check( Near( RingProfileAlpha( 3.0f, 6, 0.45f ), 0.45f ) && Near( RingProfileAlpha( 6.0f, 6, 0.45f ), 0.45f ), "RingProfileAlpha: body and inner edge at full opacity (no inner feather)" );
	Check( Near( RingProfileAlpha( 0.6f, 6, 0.45f ), 0.225f ) && Near( RingProfileAlpha( 1.2f, 6, 0.45f ), 0.45f ), "RingProfileAlpha: outer feather ramps 0 -> opacity over 1.2 px" );
	Check( Near( RingProfileAlpha( 0.6f, 4, 0.45f ), 0.225f ) && Near( RingProfileAlpha( 1.2f, 4, 0.45f ), 0.45f ), "RingProfileAlpha: 4 px ring keeps the 1.2 px feather (2.8 px body)" );
	Check( Near( RingProfileAlpha( 0.6f, 3, 0.45f ), 0.225f ) && Near( RingProfileAlpha( 1.2f, 3, 0.45f ), 0.45f ), "RingProfileAlpha: 3 px ring keeps the 1.2 px feather (1.8 px body)" );
	Check( Near( RingProfileAlpha( 0.4f, 2, 0.45f ), 0.225f ) && Near( RingProfileAlpha( 0.8f, 2, 0.45f ), 0.45f ), "RingProfileAlpha: 2 px ring feather shrinks to 0.8 px (40 %)" );
	Check( RingProfileAlpha( 0.0f, 6, 0.45f ) == 0.0f && RingProfileAlpha( -1.0f, 6, 0.45f ) == 0.0f && RingProfileAlpha( 6.5f, 6, 0.45f ) == 0.0f, "RingProfileAlpha: 0 outside the ring" );
	Check( Near( RingProfileAlpha( 3.0f, 6, 1.5f ), 1.0f ) && RingProfileAlpha( 3.0f, 6, -1.0f ) == 0.0f, "RingProfileAlpha: opacity clamped to [0, 1]" );
	Check( kRingOpacity == 0.45f && (int)floorf( 255.0f * kRingOpacity + 0.5f ) == 115, "kRingOpacity 45 % -> alpha byte 115" );
	Check( kRadarBgAlpha == 255 && kRadarBgR == 10 && kRadarBgG == 15 && kRadarBgB == 23, "Radar background opaque, RGB 10/15/23" );
}

// ---- P14t: badge letter centred on its visible pixels ----------------------------------------------------------

// a synthetic qfont_t: glyph A (cell 0) and B (cell 1) of 8 x rowHeight texels, palette 1 = bright ink, 2 = dark (not ink)
struct TestFont
{
	std::vector<unsigned char> buf;
	int texW, texH, rowHeight;

	TestFont( bool newStyle, int width, int height, int rowH )
	{
		texW = newStyle ? width * 16 : 256;
		texH = height;
		rowHeight = rowH;
		const int exact = 1040 + height * width * 16 + 2 + 768 + 64;
		const int total = newStyle ? exact : 1040 + texW * texH + 2 + 768;
		buf.assign( total, 0 );
		SetInt( 0, width ); SetInt( 4, height ); SetInt( 8, 1 ); SetInt( 12, rowH );
		SetGlyph( 'A', 0, 8 );
		SetGlyph( 'B', 8, 8 );
		memset( &buf[1040], 255, texW * texH );
		const int pal = 1040 + texW * texH;
		buf[pal] = 0; buf[pal + 1] = 1;	// numcolors 256
		unsigned char *p = &buf[pal + 2];
		p[1 * 3] = p[1 * 3 + 1] = p[1 * 3 + 2] = 200;
		p[2 * 3] = p[2 * 3 + 1] = p[2 * 3 + 2] = 30;
	}
	void SetInt( int o, int v ) { buf[o] = v & 255; buf[o + 1] = ( v >> 8 ) & 255; buf[o + 2] = ( v >> 16 ) & 255; buf[o + 3] = ( v >> 24 ) & 255; }
	void Set16( int o, int v ) { buf[o] = v & 255; buf[o + 1] = ( v >> 8 ) & 255; }
	void SetGlyph( int ch, int start, int cw ) { Set16( 16 + ch * 4, start ); Set16( 18 + ch * 4, cw ); }
	void Px( int x, int y, int idx ) { buf[1040 + y * texW + x] = (unsigned char)idx; }
	const unsigned char *Data() const { return &buf[0]; }
	int Size() const { return (int)buf.size(); }
};

static void TestGlyphCentre( void )
{
	using namespace hud_font;
	QFontView v;

	// ParseQFont
	{
		TestFont f( true, 2, 16, 16 );
		Check( ParseQFont( f.Data(), f.Size(), v ) && v.texW == 32 && v.texH == 16 && v.rowHeight == 16, "ParseQFont 1.1.0.0 layout: texW = width * 16" );
	}
	{
		TestFont f( false, 2, 16, 16 );
		Check( ParseQFont( f.Data(), f.Size(), v ) && v.texW == 256, "ParseQFont old style layout: texW 256" );
	}
	{
		TestFont f( true, 2, 16, 16 );
		const unsigned char *d = f.Data();
		Check( !ParseQFont( NULL, 100, v ) && !ParseQFont( d, 0, v ), "ParseQFont NULL and size 0 -> false" );
		Check( !ParseQFont( d, 500, v ), "ParseQFont truncated header -> false" );
		Check( !ParseQFont( d, 1040 + 100, v ), "ParseQFont truncated pixels -> false" );
		Check( !ParseQFont( d, 1040 + f.texW * f.texH + 2 + 700, v ), "ParseQFont missing palette -> false" );
	}
	{
		TestFont f( true, 2, 16, 16 );
		const int pal = 1040 + f.texW * f.texH;
		f.buf[pal] = 0; f.buf[pal + 1] = 2;	// 512
		Check( !ParseQFont( f.Data(), f.Size(), v ), "ParseQFont numcolors 512 -> false" );
		f.buf[pal] = 0; f.buf[pal + 1] = 3;	// 768
		Check( ParseQFont( f.Data(), f.Size(), v ), "ParseQFont numcolors 768 accepted" );
	}
	{
		TestFont f( true, 2, 16, 16 );
		f.SetGlyph( 'C', 28, 8 );	// 28 + 8 > texW 32
		Check( !ParseQFont( f.Data(), f.Size(), v ), "ParseQFont a cell outside the texture -> false" );
		TestFont g( true, 2, 16, 16 );
		g.SetGlyph( 'C', 32 * 8, 8 );	// top 8 + rowHeight 16 > texH 16
		Check( !ParseQFont( g.Data(), g.Size(), v ), "ParseQFont a cell below the texture -> false" );
	}

	// GlyphInk
	{
		TestFont f( true, 2, 16, 16 );
		for( int y = 3; y <= 12; y++ ) for( int x = 1; x <= 5; x++ ) f.Px( x, y, 1 );
		f.Px( 6, 2, 2 );		// dark: not ink
		f.Px( 8, 4, 1 );		// belongs to the B cell, not to A
		ParseQFont( f.Data(), f.Size(), v );
		InkBox a = GlyphInk( v, 'A' );
		Check( a.valid && a.x0 == 1 && a.y0 == 3 && a.x1 == 6 && a.y1 == 13, "GlyphInk box [1,6) x [3,13), dark texel and neighbour cell ignored" );
		InkBox b = GlyphInk( v, 'B' );
		Check( b.valid && b.x0 == 0 && b.y0 == 4 && b.x1 == 1 && b.y1 == 5, "GlyphInk reads the B cell only" );
		Check( !GlyphInk( v, 'C' ).valid && !GlyphInk( v, -1 ).valid && !GlyphInk( v, 256 ).valid, "GlyphInk empty glyph and bad index -> invalid" );
		Check( !GlyphInk( v, 'A', 201 ).valid, "GlyphInk threshold above the brightness -> no ink" );
		Check( GlyphInk( v, 'A', 200 ).valid, "GlyphInk threshold equal to the brightness is ink" );
	}

	// CentreGlyph
	{
		InkBox sym = { true, 2, 4, 6, 12 };	// 4 x 8 ink in the cell: mid ( 4, 8 )
		const float fr[4] = { 0.0f, 0.25f, 0.5f, 0.75f };
		bool ok = true, snap = true;
		for( int i = 0; i < 4; i++ ) for( int j = 0; j < 4; j++ )
		{
			GlyphPlacement p = CentreGlyph( 100.0f + fr[i], 50.0f + fr[j], sym, 1.0f, 8, 16 );
			ok = ok && fabsf( p.inkCx - ( 100.0f + fr[i] )) <= 0.5f && fabsf( p.inkCy - ( 50.0f + fr[j] )) <= 0.5f && p.fromInk;
			snap = snap && Near( p.inkCx, p.drawX + 4.0f ) && Near( p.inkCy, p.drawY + 8.0f );
		}
		Check( ok, "CentreGlyph ink centre within 0.5 px at fractional centres" );
		Check( snap, "CentreGlyph inkC == draw + ink mid (circle snap invariant)" );
		GlyphPlacement e = CentreGlyph( 100.0f, 50.0f, sym, 1.0f, 8, 16 );
		Check( e.drawX == 96 && e.drawY == 42 && Near( e.inkCx, 100.0f ) && Near( e.inkCy, 50.0f ), "CentreGlyph integer centre is exact" );
		GlyphPlacement r = CentreGlyph( 10.5f, 10.5f, sym, 1.0f, 8, 16 );
		Check( r.drawX == 7 && r.drawY == 3, "CentreGlyph rounds to nearest (10.5 - 4 = 6.5 -> 7, not truncated to 6)" );
		InkBox asym = { true, 1, 3, 6, 13 };	// right and top padding
		bool a2 = true;
		const float scales[3] = { 1.0f, 1.5f, 2.0f };
		for( int s = 0; s < 3; s++ ) for( int i = 0; i < 4; i++ )
		{
			GlyphPlacement p = CentreGlyph( 200.0f + fr[i], 90.0f + fr[3 - i], asym, scales[s], 8, 16 );
			a2 = a2 && fabsf( p.inkCx - ( 200.0f + fr[i] )) <= 0.5f && fabsf( p.inkCy - ( 90.0f + fr[3 - i] )) <= 0.5f;
		}
		Check( a2, "CentreGlyph asymmetric ink at scale 1, 1.5, 2 within 0.5 px" );
		InkBox none = { false, 0, 0, 0, 0 };
		GlyphPlacement c = CentreGlyph( 100.0f, 50.0f, none, 1.0f, 9, 17 );
		Check( !c.fromInk && c.drawX == 96 && c.drawY == 42 && Near( c.inkCx, 100.5f ) && Near( c.inkCy, 50.5f ), "CentreGlyph invalid ink centres the character cell" );
	}

	// MatchesEngine
	{
		TestFont f( true, 2, 16, 16 );
		ParseQFont( f.Data(), f.Size(), v );
		int w1[256], w2[256];
		for( int i = 0; i < 256; i++ ) { w1[i] = v.charWidth[i]; w2[i] = v.charWidth[i] * 2; }
		Check( MatchesEngine( v, 1.0f, w1, 16 ), "MatchesEngine scale 1" );
		Check( MatchesEngine( v, 2.0f, w2, 32 ), "MatchesEngine scale 2" );
		w1['B'] += 1;
		Check( !MatchesEngine( v, 1.0f, w1, 16 ), "MatchesEngine one width differs -> false" );
		w1['B'] -= 1;
		Check( !MatchesEngine( v, 1.0f, w1, 17 ), "MatchesEngine row height differs -> false" );
	}

	// a pinned objective moved onto its ink centre (<= 0.5 px) still ends inside the ring; the chevron keeps its offset
	{
		using namespace MinimapMath;
		bool inside = true, chev = true;
		for( int h = 720; h <= 1440; h += 360 )
		{
			RadarLayout L = Layout( Diameter( 0.0f, h ), BorderWidth( h ));
			Vector2D p = PinToRim( Vector2D( 9999.0f, 0.0f ), L.R, 8.0f + kPinGapPx, NULL );
			InkBox ink = { true, 1, 3, 6, 13 };
			GlyphPlacement g = CentreGlyph( L.cx + p.x, L.cy, ink, 1.0f, 8, 16 );
			inside = inside && ( g.inkCx - L.cx ) + 9.0f <= L.ringInner;
			const float chevX = g.inkCx + 8.0f + 4.0f, chevY = g.inkCy;	// as the draw code anchors it
			chev = chev && Near( chevX - g.inkCx, 12.0f ) && Near( chevY - g.inkCy, 0.0f );
		}
		Check( inside, "pinned objective snapped by <= 0.5 px stays inside the ring" );
		Check( chev, "chevron stays radius + 4 right of the drawn circle centre, level with it" );
	}
}

// the font the running engine loaded (stock install: creditsfont from extras.pk3 or gfx.wad)
static void TestBadgeLiveFont( void )
{
	using namespace hud_font;
	char name[160];
	snprintf( name, sizeof( name ), "badge font matched the engine HUD font (source %s)", g_InkCache.Source());
	Check( g_InkCache.Matched(), name );

	const char letters[2] = { 'A', 'B' };
	for( int i = 0; i < 2; i++ )
	{
		const InkBox &b = g_InkCache.Get( letters[i] );
		const int adv = gHUD.m_scrinfo.charWidths[(int)letters[i]];
		const float s = g_InkCache.Scale();
		snprintf( name, sizeof( name ), "live glyph %c: ink valid, inside its cell, height in (0, iCharHeight]", letters[i] );
		Check( b.valid && b.x0 >= 0 && b.y0 >= 0 && b.x1 <= (int)ceilf( adv / s ) + 1 && b.y1 > b.y0 && b.y1 - b.y0 <= (int)ceilf( gHUD.m_scrinfo.iCharHeight / s ), name );

		bool ok = true;
		const float fr[3] = { 0.0f, 0.25f, 0.5f };
		for( int a = 0; a < 3; a++ ) for( int c = 0; c < 3; c++ )
		{
			GlyphPlacement p = CentreGlyph( 100.0f + fr[a], 100.0f + fr[c], b, s, adv, gHUD.m_scrinfo.iCharHeight );
			ok = ok && fabsf( p.inkCx - ( 100.0f + fr[a] )) <= 0.5f && fabsf( p.inkCy - ( 100.0f + fr[c] )) <= 0.5f;
		}
		snprintf( name, sizeof( name ), "live glyph %c: placement ink centre within 0.5 px of the requested centre", letters[i] );
		Check( ok, name );
	}
}

// ---- P15by.1: the radar rules ----
using namespace tf_radar_rules;

static void TestRadarPolicy( void )
{
	Policy p = PolicyFor( true, true, false );
	Check( p.teammates && p.heardEnemies && !p.monsters && !p.everyoneEnemy, "TestRadarPolicy: MP with teams -> teammates and heard enemies, no monsters, not everyone-enemy" );
	p = PolicyFor( true, false, false );
	Check( !p.teammates && p.heardEnemies && !p.monsters && p.everyoneEnemy, "TestRadarPolicy: MP without teams (FFA, classic) -> heard enemies and everyone-enemy, no teammates, no monsters (P15cd.4)" );
	p = PolicyFor( false, false, false );
	Check( !p.teammates && !p.heardEnemies && p.monsters && !p.everyoneEnemy, "TestRadarPolicy: SP -> monsters only" );
	p = PolicyFor( true, false, true );
	Check( !p.teammates && !p.heardEnemies && p.monsters && !p.everyoneEnemy, "TestRadarPolicy: coop without teams -> monsters only, not everyone-enemy" );
	p = PolicyFor( true, true, true );
	Check( p.teammates && p.heardEnemies && p.monsters && !p.everyoneEnemy, "TestRadarPolicy: coop with teams -> all three, not everyone-enemy" );
}

// P15cd.4: the relation under the everyone-enemy policy and the team policy
static void TestRelationIn( void )
{
	const Policy ffa = PolicyFor( true, false, false ), team = PolicyFor( true, true, false );
	Check( RelationIn( ffa, 1, 0, 2, 0 ) == Relation::Enemy && RelationIn( ffa, 2, 0, 1, 0 ) == Relation::Enemy, "TestRelationIn: everyone-enemy: two unassigned players are enemies" );
	Check( RelationIn( ffa, 1, 0, 1, 0 ) == Relation::None, "TestRelationIn: everyone-enemy: the same player is nobody's enemy" );
	Check( RelationIn( ffa, 0, 0, 1, 0 ) == Relation::None && RelationIn( ffa, 1, 0, 33, 0 ) == Relation::None && RelationIn( ffa, -1, 0, 2, 0 ) == Relation::None, "TestRelationIn: everyone-enemy: index 0, 33 or negative is None" );
	Check( RelationIn( ffa, 1, 1, 2, 1 ) == Relation::Enemy, "TestRelationIn: everyone-enemy ignores the teams" );
	Check( RelationIn( team, 1, 1, 2, 1 ) == Relation::Teammate && RelationIn( team, 1, 1, 2, 2 ) == Relation::Enemy && RelationIn( team, 1, 0, 2, 1 ) == Relation::None, "TestRelationIn: the team policy falls back to RelationOf (1/1 teammate, 1/2 enemy, 0/1 none)" );
}

static void TestRadarRelation( void )
{
	Check( RelationOf( 1, 1 ) == Relation::Teammate && RelationOf( 2, 2 ) == Relation::Teammate, "TestRadarRelation: same team -> Teammate" );
	Check( RelationOf( 1, 2 ) == Relation::Enemy && RelationOf( 2, 1 ) == Relation::Enemy, "TestRadarRelation: different teams -> Enemy" );
	Check( RelationOf( 0, 1 ) == Relation::None && RelationOf( 1, 0 ) == Relation::None && RelationOf( 0, 0 ) == Relation::None, "TestRadarRelation: Unassigned on either or both sides -> None" );
	Check( RelationOf( 3, 1 ) == Relation::None && RelationOf( -1, 2 ) == Relation::None && RelationOf( 2, 99 ) == Relation::None, "TestRadarRelation: out-of-range values -> None" );
}

static void TestHearRange( void )
{
	Check( Near( HearRangeUnits( 25.0f ), 984.25f, 0.01f ), "TestHearRange: 25 m = 984.25 u" );
	Check( HearRangeUnits( 0.0f ) == 0.0f && HearRangeUnits( -5.0f ) == 0.0f, "TestHearRange: 0 and negative -> 0" );
}

static Member Mk( int index, int team, float x, float y, float z, bool alive = true, bool flashed = false )
{
	Member m;
	m.index = index;
	m.team = team;
	m.alive = alive;
	m.flashed = flashed;
	m.pos[0] = x;
	m.pos[1] = y;
	m.pos[2] = z;
	return m;
}

static void TestHears( void )
{
	const float origin[3] = { 0, 0, 0 };
	const float range = HearRangeUnits( 25.0f );
	const float m20 = 20.0f * kInchesPerMeter, m30 = 30.0f * kInchesPerMeter;
	Check( Hears( Mk( 2, 2, m20, 0, 0 ), 1, 1, origin, range, false ) == HearResult::Heard, "TestHears: an enemy at 20 m hears" );
	Check( Hears( Mk( 2, 2, range, 0, 0 ), 1, 1, origin, range, false ) == HearResult::Heard, "TestHears: exactly 984.25 u hears (inclusive)" );
	Check( Hears( Mk( 2, 2, m30, 0, 0 ), 1, 1, origin, range, false ) == HearResult::Far, "TestHears: 30 m is Far" );
	Check( Hears( Mk( 2, 2, m20, 0, 0, false ), 1, 1, origin, range, false ) == HearResult::Dead, "TestHears: a dead enemy hears nothing" );
	Check( Hears( Mk( 2, 2, m20, 0, 0, true, true ), 1, 1, origin, range, false ) == HearResult::Flashed, "TestHears: a flashed enemy hears nothing" );
	Check( Hears( Mk( 3, 1, 100, 0, 0 ), 1, 1, origin, range, false ) == HearResult::Teammate, "TestHears: the shooter's teammate" );
	Check( Hears( Mk( 3, 0, 100, 0, 0 ), 1, 1, origin, range, false ) == HearResult::Unassigned, "TestHears: an Unassigned hearer" );
	Check( Hears( Mk( 3, 2, 100, 0, 0 ), 1, 0, origin, range, false ) == HearResult::Unassigned, "TestHears: an Unassigned shooter" );
	Check( Hears( Mk( 1, 1, 0, 0, 0 ), 1, 1, origin, range, false ) == HearResult::Self, "TestHears: the shooter himself" );
	Check( Hears( Mk( 2, 2, 100, 0, 0 ), 1, 1, origin, range, true ) == HearResult::Suppressed, "TestHears: a suppressed shot is not heard" );
	Check( Hears( Mk( 2, 2, 1, 0, 0 ), 1, 1, origin, 0.0f, false ) == HearResult::Far, "TestHears: range 0 -> Far at 1 u" );
	Check( Hears( Mk( 2, 2, m20, 0, m20 ), 1, 1, origin, range, false ) == HearResult::Far, "TestHears: the distance is 3D (28.3 m)" );
	Check( ShotIsHeard( false ) && !ShotIsHeard( true ), "TestHears: ShotIsHeard" );
	Check( !FlashBlocksHearing( false, false ) && FlashBlocksHearing( true, false ) && FlashBlocksHearing( false, true ) && FlashBlocksHearing( true, true ), "TestHears: FlashBlocksHearing" );
	Check( !strcmp( HearResultName( HearResult::Heard ), "heard" ) && !strcmp( HearResultName( HearResult::Far ), "far" ) && !strcmp( HearResultName( HearResult::Flashed ), "flashed" )
		&& !strcmp( HearResultName( HearResult::Dead ), "dead" ) && !strcmp( HearResultName( HearResult::Teammate ), "teammate" ) && !strcmp( HearResultName( HearResult::Unassigned ), "unassigned" )
		&& !strcmp( HearResultName( HearResult::Suppressed ), "suppressed" ) && !strcmp( HearResultName( HearResult::Self ), "self" ), "TestHears: result names" );
	Check( !strcmp( StateName( EnemyState::Hidden ), "hidden" ) && !strcmp( StateName( EnemyState::Heard ), "heard" ), "TestHears: state names" );
}

// the scenario of the design: S (team 1) fires at the origin
static int Scenario( Member *m, bool bots )
{
	( void )bots;
	const float k = kInchesPerMeter;
	m[0] = Mk( 2, 2, 20 * k, 0, 0 );		// A: 20 m
	m[1] = Mk( 3, 2, 30 * k, 0, 0 );		// B: A's teammate, 30 m
	m[2] = Mk( 4, 2, 5 * k, 0, 0, true, true );	// C: 5 m, flashed
	m[3] = Mk( 5, 2, 10 * k, 0, 0, false );	// D: 10 m, dead
	m[4] = Mk( 6, 1, 5 * k, 0, 0 );		// E: S's teammate, 5 m
	return 5;
}

static void TestRevealBookShot( void )
{
	Member m[5];
	const int n = Scenario( m, false );
	HearResult res[5];
	RevealBook book;
	const float pos[3] = { 0, 0, 0 };
	const int heard = book.NoteShot( 1, 1, pos, 10.0f, m, n, HearRangeUnits( 25.0f ), false, res );
	float p[3] = { 9, 9, 9 };
	Check( heard == 1, "TestRevealBookShot: one hearer" );
	Check( book.Classify( 2, 1, 10.0f, 3.0f, p ) == EnemyState::Heard && p[0] == 0 && p[1] == 0 && p[2] == 0, "TestRevealBookShot: A hears, at the firing position" );
	Check( book.Classify( 3, 1, 10.0f, 3.0f, p ) == EnemyState::Hidden && book.Classify( 4, 1, 10.0f, 3.0f, p ) == EnemyState::Hidden
		&& book.Classify( 5, 1, 10.0f, 3.0f, p ) == EnemyState::Hidden && book.Classify( 6, 1, 10.0f, 3.0f, p ) == EnemyState::Hidden, "TestRevealBookShot: B (far), C (flashed), D (dead), E (teammate) get nothing" );
	Check( res[0] == HearResult::Heard && res[1] == HearResult::Far && res[2] == HearResult::Flashed && res[3] == HearResult::Dead && res[4] == HearResult::Teammate, "TestRevealBookShot: the results array" );
	Check( book.NoteShot( 1, 1, pos, 11.0f, m, n, HearRangeUnits( 25.0f ), false, nullptr ) == 1, "TestRevealBookShot: a null results array is allowed" );
}

static void TestRevealBookHold( void )
{
	RevealBook book;
	Member a[1] = { Mk( 2, 2, 100, 0, 0 ) };
	const float p1[3] = { 0, 0, 0 }, p2[3] = { 50, 60, 70 };
	const float range = HearRangeUnits( 25.0f );
	float out[3] = { 0, 0, 0 };
	book.NoteShot( 1, 1, p1, 10.0f, a, 1, range, false, nullptr );
	Check( book.Classify( 2, 1, 10.0f, 3.0f, out ) == EnemyState::Heard, "TestRevealBookHold: heard at +0 s" );
	Check( book.Classify( 2, 1, 13.0f, 3.0f, out ) == EnemyState::Heard, "TestRevealBookHold: heard at +3.0 s" );
	Check( book.Classify( 2, 1, 13.01f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: hidden at +3.01 s" );
	book.NoteShot( 1, 1, p2, 12.0f, a, 1, range, false, nullptr );
	Check( book.Classify( 2, 1, 14.9f, 3.0f, out ) == EnemyState::Heard && out[0] == 50 && out[1] == 60 && out[2] == 70, "TestRevealBookHold: a second shot restarts the hold at the new position" );
	Check( book.Classify( 2, 1, 15.01f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: ... until +3 s after it" );
	Member farOne[1] = { Mk( 2, 2, 5000, 0, 0 ) };
	book.NoteShot( 1, 1, p1, 14.0f, farOne, 1, range, false, nullptr );
	Check( book.Classify( 2, 1, 15.0f, 3.0f, out ) == EnemyState::Heard && out[0] == 50, "TestRevealBookHold: a shot he does not hear does not refresh the record" );
	Check( book.Classify( 2, 1, 15.0f, 0.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: hold 0 -> Hidden" );
	Check( book.Classify( 2, 1, 11.0f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: a record in the future -> Hidden" );
	book.Forget( 1 );
	Check( book.Classify( 2, 1, 15.0f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: Forget( shooter ) clears it" );
	book.NoteShot( 1, 1, p1, 20.0f, a, 1, range, false, nullptr );
	book.Forget( 2 );
	Check( book.Classify( 2, 1, 20.0f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: Forget( hearer ) clears it" );
	book.NoteShot( 1, 1, p1, 20.0f, a, 1, range, false, nullptr );
	book.Reset();
	Check( book.Classify( 2, 1, 20.0f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: Reset clears all" );
	Check( book.Classify( 0, 1, 20.0f, 3.0f, out ) == EnemyState::Hidden && book.Classify( 33, 1, 20.0f, 3.0f, out ) == EnemyState::Hidden
		&& book.Classify( 2, -1, 20.0f, 3.0f, out ) == EnemyState::Hidden && book.Classify( 2, 33, 20.0f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: out-of-range indices -> Hidden" );
	Member bad[2] = { Mk( 0, 2, 100, 0, 0 ), Mk( 33, 2, 100, 0, 0 ) };
	book.NoteShot( 1, 1, p1, 20.0f, bad, 2, range, false, nullptr );
	book.NoteShot( 0, 1, p1, 20.0f, a, 1, range, false, nullptr );
	book.NoteShot( 33, 1, p1, 20.0f, a, 1, range, false, nullptr );
	book.Forget( 0 );
	book.Forget( 99 );
	Check( book.Classify( 2, 1, 20.0f, 3.0f, out ) == EnemyState::Hidden, "TestRevealBookHold: out-of-range members and shooters are ignored without a write" );
}

static void TestParseRadarLastKnown( void )
{
	CMinimapMarkers mm;
	byte buf[256];
	std::vector<MinimapMarker> out;
	int size = BuildRadar( buf, 1, 1, 60, 2 | 64 );
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::SpottedEnemy && out[0].lastKnown && Near( out[0].origin.x, 100.0f ) && Near( out[0].origin.y, 101.0f ) && Near( out[0].origin.z, 102.0f ),
		"TestParseRadarLastKnown: SPOTTED|LASTKNOWN -> a SpottedEnemy, lastKnown, at the message origin" );
	size = BuildRadar( buf, 1, 1, 60, 2 );
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::SpottedEnemy && !out[0].lastKnown, "TestParseRadarLastKnown: SPOTTED alone -> lastKnown false" );
	size = BuildRadar( buf, 1, 1, 60, 1 | 64 );
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::Teammate && !out[0].lastKnown, "TestParseRadarLastKnown: TEAMMATE|LASTKNOWN stays a plain Teammate" );
	size = BuildRadar( buf, 1, 1, 60, 2 | 128 );
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::SpottedEnemy && !out[0].lastKnown, "TestParseRadarLastKnown: bit 7 is ignored" );
}

static void TestMarkerColours( void )
{
	const float *t = MinimapMath::kTeammateRgb, *e = MinimapMath::kEnemyRgb;
	Check( t[2] > t[0] && t[2] > t[1], "TestMarkerColours: the teammate colour is blue-dominant" );
	Check( e[0] > 0.8f && e[1] < 0.3f && e[2] < 0.3f, "TestMarkerColours: the enemy colour is red-dominant" );
}

// the bot news: every member a bot
static void TestBotShotNews( void )
{
	Member m[5];
	const int n = Scenario( m, true );
	HearResult res[5];
	RevealBook book;
	const float pos[3] = { 0, 0, 0 };
	book.NoteShot( 1, 1, pos, 10.0f, m, n, HearRangeUnits( 25.0f ), false, res );
	const Policy team = PolicyFor( true, true, false ), ffa = PolicyFor( true, false, false ), sp = PolicyFor( false, false, false );
	Check( BotGetsShotNews( team, res[0] ) && !BotGetsShotNews( team, res[1] ) && !BotGetsShotNews( team, res[2] ) && !BotGetsShotNews( team, res[3] ) && !BotGetsShotNews( team, res[4] ),
		"TestBotShotNews: only the bot at 20 m gets the news (30 m far, flashed, dead, the shooter's teammate)" );
	Check( BotGetsShotNews( ffa, HearResult::Heard ) && !BotGetsShotNews( ffa, HearResult::Far ) && !BotGetsShotNews( ffa, HearResult::Flashed ) && !BotGetsShotNews( sp, HearResult::Heard ), "TestBotShotNews: news under the FFA / classic policy when heard (P15cd.4, Q4.2), none under SP" );
}

// P15cd.4: unassigned members, shooter 1 at the origin
static void TestHearsEveryoneEnemy( void )
{
	const float k = kInchesPerMeter, range = HearRangeUnits( 25.0f );
	const float origin[3] = { 0, 0, 0 };
	Check( Hears( Mk( 2, 0, 20 * k, 0, 0 ), 1, 0, origin, range, false, true ) == HearResult::Heard, "TestHearsEveryoneEnemy: an unassigned hearer at 20 m hears" );
	Check( Hears( Mk( 2, 0, 30 * k, 0, 0 ), 1, 0, origin, range, false, true ) == HearResult::Far, "TestHearsEveryoneEnemy: 30 m is Far" );
	Check( Hears( Mk( 2, 0, 20 * k, 0, 0, true, true ), 1, 0, origin, range, false, true ) == HearResult::Flashed, "TestHearsEveryoneEnemy: a flashed hearer hears nothing" );
	Check( Hears( Mk( 2, 0, 20 * k, 0, 0, false ), 1, 0, origin, range, false, true ) == HearResult::Dead, "TestHearsEveryoneEnemy: a dead hearer hears nothing" );
	Check( Hears( Mk( 1, 0, 0, 0, 0 ), 1, 0, origin, range, false, true ) == HearResult::Self, "TestHearsEveryoneEnemy: the shooter never hears himself" );
	Check( Hears( Mk( 2, 0, 20 * k, 0, 0 ), 1, 0, origin, range, true, true ) == HearResult::Suppressed, "TestHearsEveryoneEnemy: a suppressed shot is not heard" );
	Check( Hears( Mk( 2, 1, 20 * k, 0, 0 ), 1, 1, origin, range, false, true ) == HearResult::Heard, "TestHearsEveryoneEnemy: the teams are ignored (same team still hears)" );
	Check( Hears( Mk( 2, 0, 20 * k, 0, 0 ), 1, 0, origin, range, false ) == HearResult::Unassigned && Hears( Mk( 2, 0, 20 * k, 0, 0 ), 1, 0, origin, range, false, false ) == HearResult::Unassigned, "TestHearsEveryoneEnemy: without the flag the same members are Unassigned (team policies keep today's behaviour)" );
	Check( Hears( Mk( 2, 1, 20 * k, 0, 0 ), 1, 1, origin, range, false ) == HearResult::Teammate, "TestHearsEveryoneEnemy: without the flag a teammate is still Teammate" );
}

// P15cd.4: the reveal book with the flag
static void TestRevealBookFfa( void )
{
	const float k = kInchesPerMeter, range = HearRangeUnits( 25.0f );
	const float pos[3] = { 100, 200, 0 };
	Member m[3] = { Mk( 1, 0, 100, 200, 0 ), Mk( 2, 0, 100 + 20 * k, 200, 0 ), Mk( 3, 0, 100 + 30 * k, 200, 0 ) };
	HearResult res[3];
	RevealBook b;
	const int heard = b.NoteShot( 1, 0, pos, 10.0f, m, 3, range, false, res, true );
	Check( heard == 1 && res[0] == HearResult::Self && res[1] == HearResult::Heard && res[2] == HearResult::Far, "TestRevealBookFfa: the 20 m hearer is recorded, the 30 m one is not" );
	float p[3] = { 0, 0, 0 };
	Check( b.Classify( 2, 1, 12.0f, 3.0f, p ) == EnemyState::Heard && p[0] == 100 && p[1] == 200, "TestRevealBookFfa: Heard within 3 s at the firing position" );
	Check( b.Classify( 2, 1, 14.0f, 3.0f, p ) == EnemyState::Hidden && b.Classify( 3, 1, 11.0f, 3.0f, p ) == EnemyState::Hidden, "TestRevealBookFfa: Hidden after the hold, and for the 30 m hearer" );
	RevealBook b2;
	Check( b2.NoteShot( 1, 0, pos, 10.0f, m, 3, range, false, res ) == 0, "TestRevealBookFfa: without the flag nothing is recorded for unassigned members" );
}

static void TestShareShotNews( void )
{
	const float k = kInchesPerMeter;
	Member m[8];
	HearResult res[8];
	bool bots[8], told[8];
	const float pos[3] = { 0, 0, 0 };
	const float range = HearRangeUnits( 25.0f );
	auto run = [&]( int n ) { RevealBook b; b.NoteShot( 1, 1, pos, 1.0f, m, n, range, false, res ); return ShareShotNews( m, n, res, bots, told ); };

	// S (team 1) is member 0; H hearer bot at 20 m, T teammate bot at 40 m
	m[0] = Mk( 1, 1, 0, 0, 0 );  bots[0] = true;
	m[1] = Mk( 2, 2, 20 * k, 0, 0 ); bots[1] = true;
	m[2] = Mk( 3, 2, 40 * k, 0, 0 ); bots[2] = true;
	Check( run( 3 ) == 2 && told[1] && told[2] && !told[0], "TestShareShotNews: the hearing bot and its far teammate are both told (2)" );

	m[2] = Mk( 3, 2, 40 * k, 0, 0, true, true );
	Check( run( 3 ) == 1 && told[1] && !told[2], "TestShareShotNews: a flashed bot teammate is not told" );

	m[2] = Mk( 3, 2, 40 * k, 0, 0, false );
	Check( run( 3 ) == 1 && told[1] && !told[2], "TestShareShotNews: a dead bot teammate is not told" );

	m[1] = Mk( 2, 2, 20 * k, 0, 0 ); m[2] = Mk( 3, 1, 10 * k, 0, 0 ); m[3] = Mk( 4, 1, 90 * k, 0, 0 ); bots[3] = true;
	Check( run( 4 ) == 1 && told[1] && !told[2] && !told[3] && !told[0], "TestShareShotNews: the shooter's team (near or far) is never told" );

	m[1] = Mk( 2, 2, 40 * k, 0, 0 ); m[2] = Mk( 3, 2, 50 * k, 0, 0 );
	Check( run( 3 ) == 0 && !told[1] && !told[2], "TestShareShotNews: nobody hears -> nobody told" );

	m[1] = Mk( 2, 2, 20 * k, 0, 0 ); bots[1] = false;	// a human hearer
	m[2] = Mk( 3, 2, 40 * k, 0, 0 ); bots[2] = true;
	Check( run( 3 ) == 0 && !told[1] && !told[2], "TestShareShotNews: a human hearer tells nobody and is never told" );

	bots[1] = true;
	m[2] = Mk( 3, 2, 10 * k, 0, 0 );
	m[3] = Mk( 4, 2, 60 * k, 0, 0 ); bots[3] = true;
	Check( run( 4 ) == 3 && told[1] && told[2] && told[3], "TestShareShotNews: two hearing bots: each team 2 bot is told once (3)" );

	m[1] = Mk( 2, 0, 20 * k, 0, 0 ); m[2] = Mk( 3, 2, 10 * k, 0, 0 ); m[3] = Mk( 4, 0, 60 * k, 0, 0 );
	Check( run( 4 ) == 1 && !told[1] && told[2] && !told[3], "TestShareShotNews: an Unassigned bot is never told" );

	// P15cd.4: Free For All: nobody is a teammate, so only the bots that hear the shot are told, nobody else
	for( int i = 0; i < 4; i++ )
		m[i].team = 0;
	m[0] = Mk( 1, 0, 0, 0, 0 ); m[1] = Mk( 2, 0, 20 * k, 0, 0 ); m[2] = Mk( 3, 0, 40 * k, 0, 0 ); m[3] = Mk( 4, 0, 60 * k, 0, 0 );
	bots[0] = bots[1] = bots[2] = bots[3] = true;
	{
		RevealBook b;
		b.NoteShot( 1, 0, pos, 1.0f, m, 4, range, false, res, true );
		const int n = ShareShotNews( m, 4, res, bots, told );
		Check( n == 1 && told[1] && !told[0] && !told[2] && !told[3], "TestShareShotNews: FFA: only the bot that hears is told, the far bots are not (no teammates)" );
	}
}

// P15cv.4 (H128, replaces P15cq.7's H75): every client team x hostage round: Special Force and a team-less spectator in a hostage round, never a Rebel
static void TestHostageShownTo( void )
{
	using namespace tf_radar_rules;
	int wrong = 0, shown = 0, combos = 0;
	for( int ct = -1; ct <= 3; ct++ )
		for( int round = 0; round < 2; round++ )
		{
			const bool want = round && ( ct == 2 || ct == 0 );
			const bool got = HostageShownTo( ct, round != 0 );
			combos++;
			if( got != want )
				wrong++;
			if( got )
				shown++;
		}
	Check( wrong == 0 && combos == 10 && shown == 2, "TestHostageShownTo: of 10 combinations only Special Force and a team-less spectator, in a hostage round" );
	Check( HostageShownTo( 2, true ), "TestHostageShownTo: Special Force (alive, dead or spectating: the life state is not an argument) is shown every hostage" );
	Check( HostageShownTo( 0, true ), "TestHostageShownTo: a team-less spectator is shown every hostage" );
	Check( !HostageShownTo( 1, true ), "TestHostageShownTo: a Rebel (a ghost too, alive or dead) is never shown one" );
	Check( !HostageShownTo( 3, true ) && !HostageShownTo( -1, true ), "TestHostageShownTo: an unknown team is shown none" );
	Check( !HostageShownTo( 2, false ) && !HostageShownTo( 0, false ) && !HostageShownTo( 1, false ), "TestHostageShownTo: outside a hostage round: none" );
}

// P15cv.4 (C3, D2): the client builds the rescue zones from the entity lump with the server's own rule
static void TestRescueZoneParse( void )
{
	dmodel_t sub[3];
	sub[0] = TestSubmodel( 0, 0, 0, 1, 1, 1 );
	sub[1] = TestSubmodel( 100, 200, 0, 300, 400, 64 );
	sub[2] = TestSubmodel( -50, -50, 0, 50, 50, 10 );
	using tf_hostage_rules::ZoneKind;

	CMinimapMarkers mm;
	mm.ParseWorldEntities( "{ \"classname\" \"func_hostage_rescue\" \"model\" \"*1\" } { \"classname\" \"info_hostage_rescue\" \"origin\" \"1000 2000 30\" } "
		"{ \"classname\" \"info_player_start\" \"origin\" \"5 6 7\" } { \"classname\" \"info_player_start\" \"origin\" \"8 9 10\" }", sub, 3 );
	mm.SetModeObjectives( 7 );
	Check( mm.NumRescueZones() == 2 && mm.RescueZones()[0].kind == ZoneKind::Brush && mm.RescueZones()[1].kind == ZoneKind::Point, "TestRescueZoneParse: a brush and a point zone, no fallback while there is a real zone" );
	Check( Near( mm.RescueZones()[0].mins[0], 100.0f ) && Near( mm.RescueZones()[0].maxs[1], 400.0f ), "TestRescueZoneParse: the brush zone is the bounds of submodel *1" );
	Check( Near( mm.RescueZones()[1].mins[0], 1000.0f - tf_hostage_rules::kInfoRescueHalfWidth ) && Near( mm.RescueZones()[1].maxs[2], 30.0f + tf_hostage_rules::kInfoRescueHalfHeight ), "TestRescueZoneParse: the point zone is the box round the origin" );
	for( int m = 0; m <= 9; m++ )
	{
		mm.SetModeObjectives( m );
		const int want = m == 7 ? 2 : 0;
		if( mm.NumRescueZones() != want || (int)mm.RescueZones().size() != want )
			Check( false, "TestRescueZoneParse: zones are shown in mode 7 only" );
	}
	mm.SetModeObjectives( 7 );
	Check( mm.NumRescueZones() == 2, "TestRescueZoneParse: back to mode 7 shows them again without a re-parse" );

	mm.ParseWorldEntities( "{ \"classname\" \"info_player_start\" \"origin\" \"5 6 7\" } { \"classname\" \"info_player_start\" \"origin\" \"800 900 10\" }", sub, 3 );
	Check( mm.NumRescueZones() == 2 && mm.RescueZones()[0].kind == ZoneKind::SpawnFallback && mm.RescueZones()[1].kind == ZoneKind::SpawnFallback, "TestRescueZoneParse: only info_player_start points: a 4 m fallback zone round each" );
	Check( Near( ( mm.RescueZones()[1].mins[0] + mm.RescueZones()[1].maxs[0] ) * 0.5f, 800.0f ), "TestRescueZoneParse: the fallback zone is centred on its point" );

	mm.ParseWorldEntities( "{ \"classname\" \"func_hostage_rescue\" \"model\" \"*9\" } { \"classname\" \"info_hostage_rescue\" \"origin\" \"1 2\" }", sub, 3 );
	Check( mm.NumRescueZones() == 0, "TestRescueZoneParse: a brush index out of range and a malformed origin build no zone" );
	mm.ParseWorldEntities( "{ \"classname\" \"info_hostage_rescue\" \"origin\" \"1 2", sub, 3 );
	mm.ParseWorldEntities( NULL, sub, 3 );
	Check( mm.NumRescueZones() == 0, "TestRescueZoneParse: garbage and NULL text build no zone" );
	mm.Reset();
	Check( mm.NumRescueZones() == 0, "TestRescueZoneParse: Reset forgets them" );
}

// P15cv.4: the drawn footprint of each zone kind
static void TestRescueZoneShape( void )
{
	using namespace tf_hostage_rules;
	Vector2D v[MinimapMath::kMaxZonePolyVerts];
	const float mn[3] = { 100, 200, 0 }, mx[3] = { 300, 400, 64 };
	int n = MinimapMath::ZonePolygon( BrushZone( mn, mx ), v, MinimapMath::kMaxZonePolyVerts );
	Check( n == 4 && Near( v[0].x, 100.0f ) && Near( v[0].y, 200.0f ) && Near( v[2].x, 300.0f ) && Near( v[2].y, 400.0f ), "TestRescueZoneShape: a brush zone is the 4 corners of its box" );
	const float o[3] = { 1000, 2000, 30 };
	n = MinimapMath::ZonePolygon( PointZone( o ), v, MinimapMath::kMaxZonePolyVerts );
	Check( n == 4 && Near( v[0].x, 1000.0f - 64.0f ) && Near( v[2].y, 2000.0f + 64.0f ) && Near( v[2].x - v[0].x, 128.0f ), "TestRescueZoneShape: a point zone is the 128 u square round the point" );
	n = MinimapMath::ZonePolygon( SpawnZone( o ), v, MinimapMath::kMaxZonePolyVerts );
	bool round = n == MinimapMath::kRescueCircleSegments;
	for( int i = 0; i < n && round; i++ )
		if( fabsf( sqrtf(( v[i].x - 1000.0f ) * ( v[i].x - 1000.0f ) + ( v[i].y - 2000.0f ) * ( v[i].y - 2000.0f )) - kSpawnRescueRadius ) > 0.01f )
			round = false;
	Check( round, "TestRescueZoneShape: a fallback zone is a 24-point circle of 4 m (157.5 u) round its point" );
	Check( MinimapMath::ZonePolygon( SpawnZone( o ), v, 10 ) == 0 && MinimapMath::ZonePolygon( BrushZone( mn, mx ), v, 3 ) == 0 && MinimapMath::ZonePolygon( BrushZone( mn, mx ), nullptr, 8 ) == 0, "TestRescueZoneShape: a buffer too small or none writes nothing" );
}

// P15cs.3: who a living nemesis tracks: a living human other than himself, in a Zombie match, for a living nemesis only
static void TestNemesisTracking( void )
{
	using namespace tf_radar_rules;
	int wrong = 0, shown = 0, combos = 0;
	for( int zm = 0; zm < 2; zm++ )
		for( int rn = 0; rn < 2; rn++ )
			for( int th = 0; th < 2; th++ )
				for( int self = 0; self < 2; self++ )
				{
					const bool want = zm && rn && th && !self;
					const bool got = TracksLivingHumans( zm != 0, rn != 0, th != 0, self != 0 );
					combos++;
					wrong += got != want ? 1 : 0;
					shown += got ? 1 : 0;
				}
	Check( wrong == 0 && combos == 16 && shown == 1, "TestNemesisTracking: of 16 combinations only (Zombie match, living nemesis receiver, living human target, not himself) tracks" );
	Check( !TracksLivingHumans( false, true, true, false ), "TestNemesisTracking: outside a Zombie match nobody is tracked (Classic, Survivor and every other game play)" );
	Check( !TracksLivingHumans( true, false, true, false ), "TestNemesisTracking: a human, a dead nemesis, a spectator or a bot receiver tracks nobody" );
	Check( !TracksLivingHumans( true, true, false, false ), "TestNemesisTracking: a dead human, a spectator or a zombie is never tracked" );
	Check( !TracksLivingHumans( true, true, true, true ), "TestNemesisTracking: the nemesis himself is not in his own list" );
}

// P15cs.3: only an entry with SPOTTED and no other bit is a tracked marker (drawn at any distance); a heard shooter, a monster, the bomb carrier and a stray bit stay as before
static void TestTrackedMarker( void )
{
	using namespace tf_radar_rules;
	CMinimapMarkers mm;
	byte buf[256];
	std::vector<MinimapMarker> out;
	const int flagsList[] = { kFlagSpotted, kFlagSpotted | kFlagLastKnown, kFlagSpotted | kFlagMonster, kFlagSpotted | kFlagBomb | ( 1 << 4 ), kFlagSpotted | kFlagHostage, kFlagTeammate };
	const bool wantTracked[] = { true, false, false, false, false, false };
	bool all = true;
	for( int i = 0; i < 6; i++ )
	{
		int size = BuildRadar( buf, 1, 1, 60, flagsList[i] );
		mm.ParseRadar( buf, size );
		mm.SetBombSiteMode( 1 );
		mm.Collect( out );
		bool got = false;
		for( size_t k = 0; k < out.size(); k++ )
			got = got || out[k].tracked;
		all = all && got == wantTracked[i];
	}
	Check( all, "TestTrackedMarker: only SPOTTED alone is a tracked marker (not LASTKNOWN, MONSTER, a bomb carrier, a stray bit 7 or a teammate)" );
}

// P15cs.3 (human 2026-12-29: "Only nemesis knows human position on map, human cannot know nemesis's"): a living nemesis's position is in nobody's message but a living nemesis's
static void TestNemesisHidden( void )
{
	using namespace tf_radar_rules;
	Check( MayHoldNemesisPosition( true, true ), "TestNemesisHidden: a living nemesis may hold another living nemesis" );
	Check( !MayHoldNemesisPosition( true, false ), "TestNemesisHidden: a human, a dead nemesis, a spectator or any other client never holds a living nemesis" );
	Check( MayHoldNemesisPosition( false, false ) && MayHoldNemesisPosition( false, true ), "TestNemesisHidden: every other target is unaffected (humans, teammates, monsters, the bomb)" );
	int forbidden = 0;
	for( int t = 0; t < 2; t++ )
		for( int r = 0; r < 2; r++ )
			forbidden += MayHoldNemesisPosition( t != 0, r != 0 ) ? 0 : 1;
	Check( forbidden == 1, "TestNemesisHidden: of 4 combinations exactly one is forbidden (living nemesis target, receiver not a living nemesis)" );
}

// P15cq.7: an entry with kFlagHostage is a hostage marker, never a teammate, enemy, monster or bomb; the flag collides with no other
static void TestHostageMarkerParse( void )
{
	using namespace tf_radar_rules;
	const int others[] = { kFlagTeammate, kFlagSpotted, kFlagMonster, kFlagBomb, kFlagLastKnown, 3 << 4 };
	bool distinct = true;
	for( size_t i = 0; i < sizeof( others ) / sizeof( others[0] ); i++ )
		if( others[i] & kFlagHostage )
			distinct = false;
	Check( distinct && kFlagHostage == 128 && ( kFlagHostage & kHostageEntryOtherBits ) == 0, "TestHostageMarkerParse: kFlagHostage (bit 7) collides with no other flag" );
	Check( IsHostageEntry( kFlagHostage ) && !IsHostageEntry( 0 ) && !IsHostageEntry( kFlagSpotted | kFlagHostage ) && !IsHostageEntry( kFlagTeammate | kFlagHostage ) && !IsHostageEntry( kFlagBomb | kFlagHostage ),
		"TestHostageMarkerParse: bit 7 alone is a hostage entry, bit 7 with another bit is not" );

	CMinimapMarkers mm;
	byte buf[256];
	std::vector<MinimapMarker> out;
	int size = BuildRadar( buf, 2, 2, 150, kFlagHostage );
	mm.ParseRadar( buf, size );
	mm.SetBombSiteMode( 1 );
	mm.Collect( out );
	bool allHostage = out.size() == 2;
	for( size_t i = 0; i < out.size(); i++ )
		allHostage = allHostage && out[i].type == MinimapMarkerType::Hostage && out[i].entindex == 150 + (int)i && !out[i].lastKnown && !out[i].isLocal && !out[i].onEnemy && out[i].bombKind == 0;
	Check( allHostage && Near( out[0].origin.x, 100.0f ) && Near( out[1].origin.y, 201.0f ), "TestHostageMarkerParse: two bit-7 entries -> two Hostage markers at the message origin (no teammate, enemy, monster or bomb)" );

	size = BuildRadar( buf, 1, 1, 150, kFlagHostage | kFlagBomb | ( 3 << 4 ));
	mm.ParseRadar( buf, size );
	mm.Collect( out );
	Check( out.size() == 1 && out[0].type == MinimapMarkerType::Bomb, "TestHostageMarkerParse: a bomb entry carrying a stray bit 7 stays a Bomb marker" );

	// the hostage markers sit between the players and the bomb: players after them
	byte two[64];
	int n = 0;
	two[n++] = 2;
	for( int k = 0; k < 2; k++ )
	{
		const int idx = k ? 5 : 151, fl = k ? kFlagTeammate : kFlagHostage;
		two[n++] = (byte)idx; two[n++] = 0; two[n++] = (byte)fl;
		for( int c = 0; c < 6; c++ ) two[n++] = 0;
	}
	mm.ParseRadar( two, n );
	mm.Collect( out );
	Check( out.size() == 2 && out[0].type == MinimapMarkerType::Hostage && out[1].type == MinimapMarkerType::Teammate, "TestHostageMarkerParse: hostage markers are listed before the player markers (drawn under them)" );
	const float *hy = MinimapMath::kHostageRgb, *t = MinimapMath::kTeammateRgb, *e = MinimapMath::kEnemyRgb;
	Check( hy[0] > 0.8f && hy[1] > 0.8f && hy[2] < 0.6f && hy[0] + hy[1] > t[0] + t[1] + 1.0f && hy[1] > e[1] + 0.5f, "TestHostageMarkerParse: the hostage colour is light yellow, told from the blue teammate and the red enemy colour" );
}

static void Minimap_SelfTest_f( void )
{
	g_passed = g_failed = 0;

	TestBearing();
	TestBands();
	TestUV();
	TestDisc();
	TestPin();
	TestRadarParse();
	TestEntityLump();
	TestObjectivesByMode();	// P15b
	TestParseRadarBomb();	// P15i
	TestRadarStyle();
	TestGlyphCentre();
	TestBadgeLiveFont();
	TestRadarPolicy();	// P15by.1
	TestRelationIn();	// P15cd.4
	TestRadarRelation();
	TestHearRange();
	TestHears();
	TestHearsEveryoneEnemy();	// P15cd.4
	TestRevealBookShot();
	TestRevealBookFfa();	// P15cd.4
	TestRevealBookHold();
	TestParseRadarLastKnown();
	TestMarkerColours();
	TestBotShotNews();
	TestShareShotNews();
	TestNemesisTracking();	// P15cs.3
	TestNemesisHidden();	// P15cs.3
	TestTrackedMarker();	// P15cs.3
	TestHostageShownTo();	// P15cq.7, P15cv.4
	TestRescueZoneParse();	// P15cv.4
	TestRescueZoneShape();	// P15cv.4
	TestHostageMarkerParse();	// P15cq.7

	gEngfuncs.Con_Printf( "tf_minimap_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void Minimap_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_minimap_selftest", Minimap_SelfTest_f );
}

#endif // TF_DEV_TESTS
