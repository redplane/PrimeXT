/*
hud_style_selftest.cpp - tf_hud_selftest console command (Tactical Force P12a)
Compiled only when TF_DEV_TESTS is defined. Prints PASS or FAIL per case and a summary line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "hud_style.h"
#include <limits>
#include <stdlib.h>

using namespace hud_style;

static int g_passed, g_failed;

static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static bool Eq( const Rect &a, int x, int y, int w, int h ) { return a.x == x && a.y == y && a.w == w && a.h == h; }
static bool Inside( const Rect &in, const Rect &out ) { return in.x >= out.x && in.y >= out.y && in.x + in.w <= out.x + out.w && in.y + in.h <= out.y + out.h; }

static void TestDefaults( void )
{
	Check( kDefaultColor.r == 235 && kDefaultColor.g == 235 && kDefaultColor.b == 235, "default colour is 235/235/235" );
	const int v = atoi( TF_HUD_DEFAULT_COLOR_STR );
	Check( v == kDefaultColor.r && v == kDefaultColor.g && v == kDefaultColor.b, "TF_HUD_DEFAULT_COLOR_STR matches the default colour" );
	Check( kOldDefaultColor.r == 255 && kOldDefaultColor.g == 160 && kOldDefaultColor.b == 0, "old default is 255/160/0" );
	Check( kColorRevision == 1, "kColorRevision is 1" );
}

static void TestReset( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( NeedsColorReset( 0.0f ) && NeedsColorReset( -1.0f ) && NeedsColorReset( 0.5f ) && NeedsColorReset( nan ), "NeedsColorReset 0, -1, 0.5, NaN -> true" );
	Check( !NeedsColorReset( 1.0f ) && !NeedsColorReset( 2.0f ), "NeedsColorReset 1, 2 -> false" );
}

static void TestPad( void )
{
	Check( Pad( 720 ) == 4 && Pad( 1080 ) == 6 && Pad( 1440 ) == 8 && Pad( 240 ) == 2 && Pad( 0 ) == 2 && Pad( -5 ) == 2, "Pad 720/1080/1440/240/0/-5 -> 4/6/8/2/2/2" );
}

static void TestRadius( void )
{
	Check( CornerRadius( Rect{ 0, 0, 200, 40 }, 720 ) == 5 && CornerRadius( Rect{ 0, 0, 200, 40 }, 1080 ) == 8 && CornerRadius( Rect{ 0, 0, 200, 40 }, 1440 ) == 11,
		"CornerRadius 200x40 at 720/1080/1440 -> 5/8/11" );
	Check( CornerRadius( Rect{ 0, 0, 200, 6 }, 1080 ) == 3, "CornerRadius 200x6 clamped to h/2" );
	Check( CornerRadius( Rect{ 0, 0, 4, 40 }, 1080 ) == 2, "CornerRadius 4x40 clamped to w/2" );
	Check( CornerRadius( Rect{ 0, 0, 0, 0 }, 1080 ) == 0, "CornerRadius empty -> 0" );
}

static void TestUnion( void )
{
	Check( Eq( Union( Rect{ 0, 0, 10, 10 }, Rect{ 5, 5, 10, 10 } ), 0, 0, 15, 15 ), "Union overlapping" );
	Check( Eq( Union( Rect{ 0, 0, 2, 2 }, Rect{ 10, 10, 2, 2 } ), 0, 0, 12, 12 ), "Union disjoint" );
	Check( Eq( Union( Rect{ 0, 0, 0, 0 }, Rect{ 3, 4, 5, 6 } ), 3, 4, 5, 6 ) && Eq( Union( Rect{ 3, 4, 5, 6 }, Rect{ 1, 1, 0, 5 } ), 3, 4, 5, 6 ), "Union with an empty operand -> the other" );
}

static void TestBoxAround( void )
{
	Check( Eq( BoxAround( Rect{ 100, 100, 50, 20 }, 1920, 1080 ), 94, 94, 62, 32 ), "BoxAround grows by Pad on each side" );
	const Rect b = BoxAround( Rect{ 1900, 1060, 20, 20 }, 1920, 1080 );
	Check( b.x + b.w == 1920 && b.y + b.h == 1080 && b.w > 0 && b.h > 0, "BoxAround clipped to the screen" );
	Check( BoxAround( Rect{ 10, 10, 0, 5 }, 1920, 1080 ).w == 0, "BoxAround empty -> empty" );
}

static void TestHealth( void )
{
	const Rect r = HealthContent( 1080, 20, 24, 24, 24 );
	Check( Eq( r, 12, 1044, 94, 24 ), "HealthContent 1920x1080 synthetic sprites exact" );
	// digits start at crossW + digitW/2 = 34 and take 3 cells; the divider bar ends at x1
	Check( r.x <= 24 && r.x + r.w >= 34 + 60 + 10 + 2, "HealthContent contains cross, three digit cells and divider (same width for 1-3 digits)" );
}

static void TestAmmo( void )
{
	const int W[3] = { 1280, 1920, 2560 }, H[3] = { 720, 1080, 1440 };
	bool inside = true, clipOk = true;
	for( int i = 0; i < 3; i++ )
	{
		for( int c = 0; c < 2; c++ )
		{
			const Rect a = AmmoContent( W[i], H[i], 20, 24, 24, 24, c == 1 );
			const Rect box = BoxAround( a, W[i], H[i] );
			inside = inside && Inside( box, Rect{ 0, 0, W[i], H[i] } ) && Inside( a, box );
		}
		const Rect a = AmmoContent( W[i], H[i], 20, 24, 24, 24, true );
		clipOk = clipOk && a.x == W[i] - 8 * 20 - 24 && a.w == 60 + 10 + 2 + 10 + 60 + 24;
	}
	Check( inside, "AmmoContent boxes inside the screen and contain the read-out at 720/1080/1440, with and without clip" );
	Check( clipOk, "AmmoContent clip rect exact (clip cells, bar, reserve cells, icon)" );
	const Rect nc = AmmoContent( 1920, 1080, 20, 24, 24, 24, false );
	Check( Eq( nc, 1920 - 80 - 24, 1041, 60 + 24, 27 ), "AmmoContent without clip exact" );
	const Rect box = BoxAround( AmmoContent( 1920, 1080, 20, 24, 24, 24, true ), 1920, 1080 );
	Check( box.y > 1080 - 4 * 24 + 24, "AmmoContent box does not reach the secondary-ammo row" );
}

static void TestRow( void )
{
	Check( Row( 0, 40, 8, 153 ).inset > 0, "Row 0 of r8 has an inset" );
	bool mid = true, sym = true, mono = true, alpha = true;
	for( int r = 8; r < 32; r++ ) mid = mid && Row( r, 40, 8, 153 ).inset == 0 && Row( r, 40, 8, 153 ).edgeAlpha == 0;
	for( int r = 0; r < 40; r++ )
	{
		sym = sym && Row( r, 40, 8, 153 ).inset == Row( 39 - r, 40, 8, 153 ).inset && Row( r, 40, 8, 153 ).edgeAlpha == Row( 39 - r, 40, 8, 153 ).edgeAlpha;
		const int a = Row( r, 40, 8, 153 ).edgeAlpha;
		alpha = alpha && a >= 0 && a <= 153;
	}
	for( int r = 1; r < 8; r++ ) mono = mono && Row( r, 40, 8, 153 ).inset <= Row( r - 1, 40, 8, 153 ).inset;
	Check( mid, "Row middle rows -> { 0, 0 }" );
	Check( sym, "Row symmetric" );
	Check( mono, "Row insets non-increasing over the top corner" );
	Check( alpha, "Row edgeAlpha within [0, 153]" );
	bool zero = true;
	for( int r = 0; r < 40; r++ ) zero = zero && Row( r, 40, 0, 153 ).inset == 0 && Row( r, 40, 0, 153 ).edgeAlpha == 0;
	Check( zero, "Row radius 0 -> every row { 0, 0 }" );
	Check( Row( -1, 40, 8, 153 ).inset == 0 && Row( -1, 40, 8, 153 ).edgeAlpha == 0 && Row( 40, 40, 8, 153 ).inset == 0 && Row( 40, 40, 8, 153 ).edgeAlpha == 0, "Row outside the box -> { 0, 0 }" );
	bool valid = true;
	const Rect boxes[2] = { { 0, 0, 200, 40 }, { 0, 0, 10, 6 } };
	for( int b = 0; b < 2; b++ )
	{
		const int rad = CornerRadius( boxes[b], 1080 );
		for( int r = 0; r < boxes[b].h; r++ )
			valid = valid && 2 * Row( r, boxes[b].h, rad, 153 ).inset + 2 < boxes[b].w;
	}
	Check( valid, "Row never inverts the box (200x40 and 10x6)" );
}

static void TestGrey( void )
{
	bool mono = true, range = true;
	for( int r = 0; r < 40; r++ )
	{
		const int g = RowGrey( r, 40 );
		range = range && g >= kBottomGrey && g <= kTopGrey;
		if( r ) mono = mono && g <= RowGrey( r - 1, 40 );
	}
	Check( RowGrey( 0, 40 ) > RowGrey( 39, 40 ), "RowGrey lighter at the top" );
	Check( mono && range, "RowGrey monotonic and within [32, 96]" );
	const int g1 = RowGrey( 0, 1 );
	Check( g1 >= kBottomGrey && g1 <= kTopGrey, "RowGrey height 1 in range" );
}

static void HudSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestDefaults();
	TestReset();
	TestPad();
	TestRadius();
	TestUnion();
	TestBoxAround();
	TestHealth();
	TestAmmo();
	TestRow();
	TestGrey();
	gEngfuncs.Con_Printf( "tf_hud_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_HudStyle_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_hud_selftest", HudSelfTest_f );
}

#endif // TF_DEV_TESTS
