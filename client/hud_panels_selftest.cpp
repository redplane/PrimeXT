/*
hud_panels_selftest.cpp - panel checks of tf_hud_selftest (Tactical Force P12f)
Compiled only when TF_DEV_TESTS is defined. Called from HudSelfTest_f (hud_style_selftest.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "hud_panels.h"
#include "ammohistory.h"
#include "weapons/tf_weapon_registry.h"
#include <string.h>
#include <stdlib.h>

using namespace hud_panels;

static int s_passed, s_failed;

static void Check( bool ok, const char *name )
{
	if( ok ) { s_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { s_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static bool Empty( const Rect &r ) { return r.w <= 0 || r.h <= 0; }
static bool Eq( const Rect &a, int x, int y, int w, int h ) { return a.x == x && a.y == y && a.w == w && a.h == h; }
static bool In( const Rect &in, const Rect &out ) { return in.x >= out.x && in.y >= out.y && in.x + in.w <= out.x + out.w && in.y + in.h <= out.y + out.h; }
// centre of r within 1 px of the centre of strip (compared in half pixels)
static bool Centred( const Rect &r, const Rect &strip )
{
	const int d = ( 2 * r.y + r.h ) - ( 2 * strip.y + strip.h );
	return d >= -2 && d <= 2;
}
static bool Overlap( const Rect &a, const Rect &b )
{
	return !Empty( a ) && !Empty( b ) && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static const int kW[3] = { 1280, 1920, 2560 }, kH[3] = { 720, 1080, 1440 };

static void TestPanelScale( void )
{
	Check( Margin( 720 ) == 11 && Margin( 1080 ) == 16 && Margin( 1440 ) == 21 && Margin( 0 ) == 2 && Margin( -5 ) == 2, "Margin 720/1080/1440/0/-5 -> 11/16/21/2/2" );
	Check( RowPad( 720 ) == 3 && RowPad( 1080 ) == 4 && RowPad( 1440 ) == 5 && RowPad( 0 ) == 2, "RowPad 720/1080/1440/0 -> 3/4/5/2" );
	Check( LabelScale( 12 ) == 1 && LabelScale( 16 ) == 1 && LabelScale( 24 ) == 2 && LabelScale( 0 ) == 1, "LabelScale 12/16/24/0 -> 1/1/2/1" );
	Check( SlashScale( 16 ) == 2 && SlashScale( 8 ) == 1 && SlashScale( 0 ) == 1, "SlashScale 16/8/0 -> 2/1/1" );
	Check( DisplayValue( -5 ) == 0 && DisplayValue( 0 ) == 0 && DisplayValue( 999 ) == 999 && DisplayValue( 1000 ) == 999, "DisplayValue -5/0/999/1000 -> 0/0/999/999" );
	Check( Digits( 0 ) == 1 && Digits( 9 ) == 1 && Digits( 10 ) == 2 && Digits( 99 ) == 2 && Digits( 100 ) == 3 && Digits( 999 ) == 3 && Digits( 5000 ) == 3, "Digits 0/9/10/99/100/999/5000 -> 1/1/2/2/3/3/3" );
}

static void TestDigitRatio( void )
{
	Check( DigitRatioOk( 16, 24 ) && DigitRatioOk( 12, 24 ), "DigitRatioOk 16/24 and 12/24 true" );
	Check( !DigitRatioOk( 24, 24 ) && !DigitRatioOk( 11, 24 ) && !DigitRatioOk( 17, 24 ) && !DigitRatioOk( 16, 0 ), "DigitRatioOk 24/24, 11/24, 17/24, 16/0 false" );
	const Metrics m = HUD_PanelMetrics();
	Check( HUD_SmallDigitsLoaded(), "live: the 320 small digits are loaded" );
	Check( DigitRatioOk( m.digitH, gHUD.m_iFontHeight ), "live: small digit height is 50-70 % of the P12a digit height" );
	Check( kGlyphH * LabelScale( m.digitH ) < m.digitH, "live: label cap height is smaller than the small digit height" );
	gEngfuncs.Con_Printf( "TFHUD live digits small %dx%d, P12a font height %d\n", m.digitW, m.digitH, gHUD.m_iFontHeight );
}

static void TestFont( void )
{
	static const unsigned char A[7] = { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, C[7] = { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E };
	static const unsigned char H[7] = { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, M[7] = { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 };
	static const unsigned char O[7] = { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E }, P[7] = { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 };
	const char chars[6] = { 'A', 'C', 'H', 'M', 'O', 'P' };
	const unsigned char *rows[6] = { A, C, H, M, O, P };
	bool rowsOk = true;
	for( int i = 0; i < 6; i++ )
	{
		const Glyph *g = FindGlyph( chars[i] );
		rowsOk = rowsOk && g && memcmp( g->rows, rows[i], 7 ) == 0;
	}
	Check( rowsOk, "font rows of A C H M O P exact" );
	static const unsigned char slash[8] = { 0x1, 0x1, 0x2, 0x2, 0x4, 0x4, 0x8, 0x8 };
	Check( memcmp( kSlashRows, slash, 8 ) == 0, "kSlashRows exact" );
	bool all = true;
	for( int i = 0; i < 36; i++ )
	{
		const char c = i < 26 ? (char)( 'A' + i ) : (char)( '0' + i - 26 );
		const Glyph *g = FindGlyph( c );
		if( !g || g->width != 5 || ( g->rows[0] == 0 ) || ( g->rows[6] == 0 )) { all = false; continue; }
		for( int r = 0; r < 7; r++ )
			if( g->rows[r] >= ( 1 << g->width )) all = false;
	}
	Check( all, "every A-Z and 0-9 glyph: width 5, no bit past the width, ink in rows 0 and 6" );
	Check( FindGlyph( 'a' ) == FindGlyph( 'A' ) && FindGlyph( '#' ) == nullptr, "FindGlyph maps lower case, rejects '#'" );
	Check( IsCovered( "AMMO" ) && !IsCovered( "a#" ) && !IsCovered( "" ) && !IsCovered( nullptr ), "IsCovered AMMO true, a#, empty, null false" );
	Check( TextWidth( "AC", 1 ) == 11 && TextWidth( "AMMO", 1 ) == 23 && TextWidth( "AC", 2 ) == 22 && TextWidth( "COLT PYTHON", 1 ) == 63 && TextWidth( "", 1 ) == 0 && TextWidth( nullptr, 1 ) == 0,
		"TextWidth AC/AMMO/AC x2/COLT PYTHON/empty/null -> 11/23/22/63/0/0" );
	Run r[5];
	bool runs = RowRuns( 0x11, 5, r, 5 ) == 2 && r[0].x == 0 && r[0].w == 1 && r[1].x == 4 && r[1].w == 1;
	runs = runs && RowRuns( 0x1F, 5, r, 5 ) == 1 && r[0].x == 0 && r[0].w == 5;
	runs = runs && RowRuns( 0, 5, r, 5 ) == 0;
	runs = runs && RowRuns( 0x0A, 5, r, 5 ) == 2 && r[0].x == 1 && r[0].w == 1 && r[1].x == 3 && r[1].w == 1;
	Check( runs, "RowRuns 0x11, 0x1F, 0, 0x0A" );
}

static void TestHealthPanel( void )
{
	bool exact = true, corner = true, strips = true, centre = true, inside = true, cells = true, ac0 = true, onscreen = true;
	const int exactBox[3][4] = { { 11, 665, 59, 44 }, { 16, 1016, 65, 48 }, { 21, 1367, 71, 52 } };
	const int vals[4] = { 5, 42, 100, 999 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		const HealthLayout L = LayoutHealth( m );
		exact = exact && Eq( L.box, exactBox[i][0], exactBox[i][1], exactBox[i][2], exactBox[i][3] );
		corner = corner && L.box.x == Margin( kH[i] ) && L.box.y + L.box.h == kH[i] - Margin( kH[i] );
		strips = strips && L.ac.strip.h == L.hp.strip.h && L.ac.strip.y + L.ac.strip.h == L.hp.strip.y && L.ac.strip.h * 2 == L.box.h && L.ac.strip.y == L.box.y;
		const RowLayout *rows[2] = { &L.ac, &L.hp };
		for( int j = 0; j < 2; j++ )
		{
			const RowLayout &r = *rows[j];
			centre = centre && Centred( r.label, r.strip ) && Centred( r.field1, r.strip );
			inside = inside && In( r.label, r.strip ) && In( r.field1, r.strip ) && r.label.x + r.label.w < r.field1.x;
			for( int v = 0; v < 4; v++ )
				for( int d = 0; d < Digits( vals[v] ); d++ )
				{
					const int x = DigitX( r.field1, 12, vals[v], d, true );
					cells = cells && x >= r.field1.x && x + 12 <= r.field1.x + r.field1.w;
				}
		}
		ac0 = ac0 && kArmorPlaceholder == 0;
		onscreen = onscreen && In( L.box, Rect{ 0, 0, kW[i], kH[i] } );
	}
	Check( exact, "health box exact at 720/1080/1440" );
	Check( corner, "health box left edge and bottom edge at Margin" );
	Check( strips, "health strips equal, adjacent, cover the box" );
	Check( centre, "health label and number centred in their strip (within 1 px)" );
	Check( inside, "health label and number inside the strip, label left of the number" );
	Check( cells, "health digit cells (1-3 digits and 999) inside the number field" );
	Check( ac0, "AC placeholder is 0" );
	Check( onscreen, "health box inside the screen" );
	const int sw[2] = { 640, 800 }, sh[2] = { 480, 600 };
	bool small = true;
	for( int i = 0; i < 2; i++ )
	{
		const Metrics m = { sw[i], sh[i], 12, 16 };
		const HealthLayout L = LayoutHealth( m );
		small = small && L.box.w > 0 && L.box.h > 0 && In( L.box, Rect{ 0, 0, sw[i], sh[i] } );
		AmmoInput in = { 8, 40, 40, true, 11, 170, 45 };
		const AmmoLayout A = LayoutAmmo( m, in );
		small = small && A.box.w > 0 && A.box.h > 0 && In( A.box, Rect{ 0, 0, sw[i], sh[i] } );
	}
	Check( small, "640x480 and 800x600: both boxes positive and inside the screen" );
}

static void TestNoDivider( void )
{
	bool noBar = true, rightmost = true, nothingRight = true;
	const int vals[4] = { 5, 42, 100, 999 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		const HealthLayout L = LayoutHealth( m );
		const int P = hud_style::Pad( kH[i] );
		const RowLayout *rows[2] = { &L.ac, &L.hp };
		for( int v = 0; v < 4; v++ )
			for( int j = 0; j < 2; j++ )
			{
				const RowLayout &r = *rows[j];
				( void )vals[v];
				noBar = noBar && Empty( r.slash ) && Empty( r.field2 );
				rightmost = rightmost && r.field1.x + r.field1.w == L.box.x + L.box.w - P;
				const Rect *rs[4] = { &r.label, &r.slash, &r.field2, &r.field1 };
				for( int q = 0; q < 4; q++ )
					if( !Empty( *rs[q] ) && rs[q]->x > r.field1.x + r.field1.w ) nothingRight = false;
			}
		AmmoInput in = { 8, 40, 40, true, 11, 170, 45 };
		const AmmoLayout A = LayoutAmmo( m, in );
		( void )A;
	}
	Check( noBar, "HP and AC rows: slash and field2 empty at 720/1080/1440 for HP 5/42/100/999" );
	Check( rightmost, "HP number field ends at the box right pad" );
	Check( nothingRight, "nothing drawn right of the HP number" );
	const Metrics m = { 1920, 1080, 12, 16 };
	AmmoInput in = { 8, 40, 40, true, 0, 0, 0 };
	const AmmoLayout A = LayoutAmmo( m, in );
	Check( A.ammo.slash.w == 4 * SlashScale( 16 ) && A.ammo.slash.h == 16, "ammo slash is a 4x8 glyph at scale 2 (8x16), not a bar" );
	Check( kSlashRows[0] != kSlashRows[kSlashH - 1], "slash rows are a diagonal" );
}

static void TestAmmoPanel( void )
{
	bool corner = true, inside = true, centre = true, order = true, above = true, cells = true, stable = true, aOk = true;
	const bool clips[2] = { true, false };
	const int clipV[5] = { 0, 8, 13, 100, 999 }, resV[4] = { 0, 5, 40, 999 }, maxV[2] = { 40, 100 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		const Rect screen = { 0, 0, kW[i], kH[i] };
		for( int hc = 0; hc < 2; hc++ )
			for( int strip = 0; strip < 2; strip++ )
				for( int c = 0; c < 5; c++ )
					for( int r = 0; r < 4; r++ )
						for( int mx = 0; mx < 2; mx++ )
							for( int ic = 0; ic < 2; ic++ )
						{
							AmmoInput in = { clipV[c], resV[r], maxV[mx], clips[hc], strip ? 11 : 0, strip ? 170 : 0, strip ? 45 : 0, ic ? 24 : 0, ic ? 24 : 0 };
							const AmmoLayout L = LayoutAmmo( m, in );
							const int M = Margin( kH[i] );
							corner = corner && L.box.x + L.box.w == kW[i] - M && L.box.y + L.box.h == kH[i] - M;
							const Rect *items[6] = { &L.icon, &L.ammo.field1, &L.ammo.slash, &L.ammo.field2, &L.name, &L.silhouette };
							for( int q = 0; q < 6; q++ )
								if( !Empty( *items[q] )) inside = inside && In( *items[q], L.box ) && In( *items[q], screen );
							const Rect *rowItems[4] = { &L.icon, &L.ammo.field1, &L.ammo.slash, &L.ammo.field2 };
							for( int q = 0; q < 4; q++ )
								if( !Empty( *rowItems[q] )) centre = centre && Centred( *rowItems[q], L.ammo.strip ) && In( *rowItems[q], L.ammo.strip );
							if( !Empty( L.name )) above = above && L.name.y + L.name.h <= L.ammo.strip.y && In( L.name, L.nameStrip ) && Centred( L.name, L.nameStrip );
							if( !Empty( L.silhouette )) above = above && L.silhouette.y + L.silhouette.h <= L.ammo.strip.y && In( L.silhouette, L.silStrip ) && Centred( L.silhouette, L.silStrip );
							if( clips[hc] )
							{
								order = order && L.ammo.field1.x + L.ammo.field1.w <= L.ammo.slash.x && L.ammo.slash.x + L.ammo.slash.w <= L.ammo.field2.x
									&& ( Empty( L.icon ) || ( L.icon.x + L.icon.w < L.ammo.field1.x && !Overlap( L.icon, L.ammo.field1 )));
								for( int d = 0; d < Digits( clipV[c] ); d++ )
								{
									const int x = DigitX( L.ammo.field1, 12, clipV[c], d, true );
									cells = cells && x >= L.ammo.field1.x && x + 12 <= L.ammo.field1.x + L.ammo.field1.w;
								}
							}
							else
							{
								aOk = aOk && Empty( L.ammo.field1 ) && Empty( L.ammo.slash ) && L.clipCells == 0 && !Empty( L.ammo.field2 ) && ( Empty( L.icon ) || L.icon.x + L.icon.w < L.ammo.field2.x );
							}
							for( int d = 0; d < Digits( resV[r] ); d++ )
							{
								const int x = DigitX( L.ammo.field2, 12, resV[r], d, false );
								cells = cells && x >= L.ammo.field2.x && x + 12 <= L.ammo.field2.x + L.ammo.field2.w;
							}
							if( !Empty( L.nameStrip ) || !Empty( L.silStrip ) )
								above = above && !Overlap( L.name, L.ammo.field1 ) && !Overlap( L.silhouette, L.ammo.field2 );
						}
		// width stability: clip 13 -> 9 and reserve 60 -> 59 with max 100 do not change the box width
		AmmoInput a = { 13, 60, 100, true, 0, 0, 0 }, b = { 9, 59, 100, true, 0, 0, 0 };
		stable = stable && LayoutAmmo( m, a ).box.w == LayoutAmmo( m, b ).box.w;
	}
	Check( corner, "ammo box right and bottom edges at Margin (all inputs, 3 resolutions)" );
	Check( inside, "ammo items inside the box and the screen" );
	Check( centre, "ammo icon, clip, slash, reserve centred in the AMMO strip (within 1 px) and inside it" );
	Check( order, "ammo clip < slash < reserve, icon left of the numbers, no overlap" );
	Check( above, "name and silhouette above the AMMO row, centred in their strips, not over the numbers" );
	Check( cells, "ammo digit cells inside their fields" );
	Check( stable, "ammo width stable: clip 13 -> 9, reserve 60 -> 59" );
	Check( aOk, "A8: clip-less weapon shows (icon then) only the reserve" );

	// exact rects (design 4.1 table)
	const int withStrip[3][4] = { { 1169, 679, 100, 30 }, { 1798, 1032, 106, 32 }, { 2427, 1385, 112, 34 } };
	const int noStrip[3][4] = { { 1169, 679, 100, 30 }, { 1798, 1032, 106, 32 }, { 2427, 1385, 112, 34 } };
	const int noIcon[3][4] = { { 1197, 687, 72, 22 }, { 1828, 1040, 76, 24 }, { 2459, 1393, 80, 26 } };
	bool ex = true;
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		AmmoInput s = { 8, 40, 40, true, 11, 170, 45, 24, 24 }, n = { 8, 40, 40, true, 0, 0, 0, 24, 24 }, z = { 8, 40, 40, true, 0, 0, 0, 0, 0 };
		ex = ex && Eq( LayoutAmmo( m, s ).box, withStrip[i][0], withStrip[i][1], withStrip[i][2], withStrip[i][3] );
		ex = ex && Eq( LayoutAmmo( m, n ).box, noStrip[i][0], noStrip[i][1], noStrip[i][2], noStrip[i][3] );
		ex = ex && Eq( LayoutAmmo( m, z ).box, noIcon[i][0], noIcon[i][1], noIcon[i][2], noIcon[i][3] );
	}
	Check( ex, "M3 ammo box exact with and without the weapon strip at 720/1080/1440" );
	const Metrics m1080 = { 1920, 1080, 12, 16 };
	AmmoInput nc = { 0, 40, 40, false, 0, 0, 0, 24, 24 }, ncz = { 0, 40, 40, false, 0, 0, 0, 0, 0 };
	Check( Eq( LayoutAmmo( m1080, nc ).box, 1838, 1032, 66, 32 ) && Eq( LayoutAmmo( m1080, ncz ).box, 1868, 1040, 36, 24 ), "clip-less 1080 box exact" );
	AmmoInput usp = { 13, 60, 100, true, 0, 0, 0, 24, 24 };
	const AmmoLayout U = LayoutAmmo( m1080, usp );
	Check( U.clipCells == 2 && U.reserveCells == 3 && U.box.w == 118, "USP 13/60 of 100: 2 clip cells, 3 reserve cells, row width 118 with the icon" );
	Check( AmmoIsEmpty( true, 0, 0 ) && !AmmoIsEmpty( true, 0, 5 ) && !AmmoIsEmpty( true, 3, 0 ) && AmmoIsEmpty( false, -1, 0 ) && !AmmoIsEmpty( false, -1, 7 ), "AmmoIsEmpty cases" );
}

// P12h: the ammo icon replaces the text label of the ammo row
static void TestAmmoIcon( void )
{
	bool centred = true, inside = true, left = true, gap = true, atX = true, grow = true, noLabel = true, fallback = true, edges = true;
	const int clipV[5] = { 0, 8, 13, 100, 999 }, resV[4] = { 0, 5, 40, 999 };
	const int iconH[3] = { 24, 30, 40 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		const Rect screen = { 0, 0, kW[i], kH[i] };
		const int P = hud_style::Pad( kH[i] ), M = Margin( kH[i] ), RP = RowPad( kH[i] );
		for( int hc = 0; hc < 2; hc++ )
			for( int strip = 0; strip < 2; strip++ )
				for( int c = 0; c < 5; c++ )
					for( int r = 0; r < 4; r++ )
						for( int ih = 0; ih < 3; ih++ )
						{
							AmmoInput in = { clipV[c], resV[r], 100, hc == 0, strip ? 11 : 0, strip ? 170 : 0, strip ? 45 : 0, 24, iconH[ih] };
							const AmmoLayout L = LayoutAmmo( m, in );
							if( ih == 0 ) centred = centred && Centred( L.icon, L.ammo.strip );
							inside = inside && !Empty( L.icon ) && In( L.icon, L.ammo.strip ) && In( L.icon, L.box ) && In( L.icon, screen );
							const Rect &first = hc == 0 ? L.ammo.field1 : L.ammo.field2;
							left = left && L.icon.x + L.icon.w < first.x && !Overlap( L.icon, L.ammo.field1 ) && !Overlap( L.icon, L.ammo.slash ) && !Overlap( L.icon, L.ammo.field2 );
							if( ih == 0 )
							{
								const int g = first.x - ( L.icon.x + L.icon.w );
								gap = gap && g >= P;
							}
							atX = atX && L.icon.x == L.box.x + P;
							noLabel = noLabel && Empty( L.ammo.label );
							edges = edges && L.box.x + L.box.w == kW[i] - M && L.box.y + L.box.h == kH[i] - M;
							if( ih != 0 ) grow = grow && L.ammo.strip.h == iconH[ih] + 2 * RP;
						}
		// the row sets the width (no strip, M3 8/40): the gap is exactly Pad
		AmmoInput n = { 8, 40, 40, true, 0, 0, 0, 24, 24 };
		const AmmoLayout N = LayoutAmmo( m, n );
		gap = gap && N.ammo.field1.x - ( N.icon.x + N.icon.w ) == P;
		const int base[3] = { 22, 24, 26 };
		AmmoInput i24 = { 8, 40, 40, true, 0, 0, 0, 24, 24 }, i10 = { 8, 40, 40, true, 0, 0, 0, 10, 10 };
		grow = grow && LayoutAmmo( m, i24 ).ammo.strip.h == 30 + 2 * i && LayoutAmmo( m, i10 ).ammo.strip.h == base[i];
		// no-icon fallback
		const int bad[4][2] = { { 0, 0 }, { 24, 0 }, { 0, 24 }, { -1, 24 } };
		for( int q = 0; q < 4; q++ )
			for( int hc = 0; hc < 2; hc++ )
			{
				AmmoInput in = { 8, 40, 40, hc == 0, 0, 0, 0, bad[q][0], bad[q][1] };
				const AmmoLayout L = LayoutAmmo( m, in );
				const int sp = 4, Sw = kSlashW * SlashScale( 16 );
				const int group = hc == 0 ? L.clipCells * 12 + sp + Sw + sp + L.reserveCells * 12 : L.reserveCells * 12;
				fallback = fallback && Empty( L.icon ) && Empty( L.ammo.label ) && L.box.w == 2 * P + group && L.ammo.strip.h == base[i]
					&& In( L.ammo.field2, L.box ) && ( hc != 0 || ( In( L.ammo.field1, L.box ) && In( L.ammo.slash, L.box )))
					&& L.box.x + L.box.w == kW[i] - M && L.box.y + L.box.h == kH[i] - M;
			}
	}
	Check( centred, "icon centred in the AMMO strip within 1 px at 720/1080/1440" );
	Check( inside, "icon inside the AMMO strip and the box" );
	Check( left, "icon left of the first number, no overlap, 1-3 digits both sides" );
	Check( gap, "icon gap to the clip is Pad when the row sets the width" );
	Check( atX, "icon at box.x + Pad" );
	Check( grow, "row grows to the icon: rowH = max( digitH, iconH ) + 2 RowPad" );
	Check( noLabel, "no ammo label rect" );
	Check( fallback, "no-icon fallback: no icon rect, row is P + group + P, box contains everything" );
	Check( edges, "icon panel edges at the margin" );

	bool exact = true;
	const Metrics m1 = { 1920, 1080, 12, 16 };
	AmmoInput n1 = { 8, 40, 40, true, 0, 0, 0, 24, 24 };
	const AmmoLayout N1 = LayoutAmmo( m1, n1 );
	exact = exact && Eq( N1.icon, 1804, 1036, 24, 24 ) && N1.ammo.field1.x == 1834 && N1.ammo.field1.y == 1040;
	AmmoInput s1 = { 8, 40, 40, true, 11, 170, 45, 24, 24 };
	exact = exact && Eq( LayoutAmmo( m1, s1 ).box, 1798, 1032, 106, 32 );
	Check( exact, "icon panel exact rects" );

	bool neigh = true, apart = true;
	const int reservedV[3] = { 679, 1032, 1385 }, histV[3] = { 720, 1080, 1440 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		const int P = hud_style::Pad( kH[i] );
		const int top = ReservedAmmoTop( m, 45, 24 );
		neigh = neigh && top == reservedV[i] && PickupHistoryBase( kH[i], top, P, 45 ) == histV[i];
		const int clipV2[2] = { 8, 999 };
		for( int c = 0; c < 2; c++ )
		{
			AmmoInput in = { clipV2[c], clipV2[c] == 999 ? 999 : 40, 999, true, 11, 170, 45, 24, 24 };
			const AmmoLayout A = LayoutAmmo( m, in );
			AmmoInput small = { 8, 40, 40, true, 11, 170, 30, 24, 24 };
			neigh = neigh && A.box.y >= top && LayoutAmmo( m, small ).box.y >= top;
			apart = apart && !Overlap( A.box, LayoutHealth( m ).box );
		}
		neigh = neigh && SecondaryRowY( top, P, 24 ) + 24 <= top;
	}
	Check( neigh, "ReservedAmmoTop with icon 24 exact; every icon panel inside it" );
	Check( apart, "icon panel does not overlap the health box" );
	const Metrics m2 = { 1920, 1080, 12, 16 };
	Check( ReservedAmmoTop( m2, 45, 0 ) == ReservedAmmoTop( m2, 45 ) && ReservedAmmoTop( m2, 45, 10 ) == ReservedAmmoTop( m2, 45 ), "ReservedAmmoTop maxIconH 0 equals the two-argument form" );
	const Metrics ms = { 960, 540, 12, 16 };
	AmmoInput hs = { 8, 40, 40, true, 11, 170, 45, 24, 24 };
	const AmmoLayout S = LayoutAmmo( ms, hs );
	Check( In( S.box, Rect{ 0, 0, 960, 540 } ) && Centred( S.icon, S.ammo.strip ) && In( S.icon, S.ammo.strip ), "hud_scale 2 space 960x540: icon panel inside the screen, icon centred" );

	// live info (evidence, not a check): the ammo icon each weapon really loaded
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const WEAPON *w = gWR.GetWeapon( tf_weapon_registry::At( i ).weaponId );
		const bool has = w && w->hAmmo && w->hAmmo != gHUD.m_hHudError && w->rcAmmo.right > w->rcAmmo.left;
		if( has ) gEngfuncs.Con_Printf( "TFHUD live ammo icon %s %dx%d\n", tf_weapon_registry::At( i ).classname, w->rcAmmo.right - w->rcAmmo.left, w->rcAmmo.bottom - w->rcAmmo.top );
		else gEngfuncs.Con_Printf( "TFHUD live ammo icon %s none\n", tf_weapon_registry::At( i ).classname );
	}
}

// P12h human requirement: the slash is smooth (anti-aliased) and does not move with the values
static void TestSlash( void )
{
	bool range = true, sym = true, rows = true, smooth = true, thick = true;
	for( int sc = 1; sc <= 3; sc++ )
	{
		const int w = kSlashW * sc, h = kSlashH * sc;
		float prev = 0.0f;
		for( int y = 0; y < h; y++ )
		{
			int sum = 0;
			float mx = 0.0f;
			for( int x = 0; x < w; x++ )
			{
				const int c = SlashCoverage( x, y, sc );
				range = range && c >= 0 && c <= 255;
				sym = sym && c == SlashCoverage( w - 1 - x, h - 1 - y, sc );
				sum += c;
				mx += (float)x * c;
			}
			rows = rows && sum > 0;
			const float cen = sum > 0 ? mx / sum : 0.0f;
			if( y > 0 ) smooth = smooth && cen < prev && prev - cen <= 0.5f * sc;
			prev = cen;
			const float t = sum / 255.0f;
			if( sc == 2 ) thick = thick && t >= 1.5f && t <= 2.1f;
		}
		range = range && SlashCoverage( -1, 0, sc ) == 0 && SlashCoverage( w, 0, sc ) == 0 && SlashCoverage( 0, h, sc ) == 0;
	}
	Check( range, "slash coverage 0..255, zero outside the cell" );
	Check( sym, "slash coverage is point-symmetric" );
	Check( rows, "slash has ink in every row (no gaps)" );
	Check( smooth, "slash centre moves less than half a cell scale per row, never back (old stairs jumped 2 px)" );
	Check( thick, "slash is 1.5 to 2.1 px thick at scale 2 (matches the digit stroke)" );

	bool still = true;
	const int clipV[3] = { 0, 8, 99 }, resV[4] = { 0, 5, 40, 40 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		for( int icon = 0; icon < 2; icon++ )
			for( int strip = 0; strip < 2; strip++ )
			{
				int ref = -1;
				for( int c = 0; c < 3; c++ )
					for( int r = 0; r < 4; r++ )
					{
						AmmoInput in = { clipV[c], resV[r], 40, true, strip ? 11 : 0, strip ? 170 : 0, strip ? 45 : 0, icon ? 24 : 0, icon ? 24 : 0 };
						const AmmoLayout L = LayoutAmmo( m, in );
						if( ref < 0 ) ref = L.ammo.slash.x;
						still = still && L.ammo.slash.x == ref && L.ammo.slash.w == 4 * SlashScale( 16 );
					}
			}
	}
	Check( still, "slash x does not depend on clip (0-99) or reserve (0-40) value" );
}

// P12h human requirement: the visible ink of each ammo icon is centred in the row. The `ammo` rect in
// content/tactical-force/sprites/weapon_*.txt is trimmed to the ink rows measured in the .spr (non-black pixels).
static void TestAmmoIconInk( void )
{
	struct Ink { const char *cls; int y, h; };
	const Ink ink[4] = { { "weapon_hkusp", 80, 15 }, { "weapon_coltpython", 73, 21 }, { "weapon_awp", 97, 23 }, { "weapon_m3", 73, 22 } };
	bool centred = true, inside = true, rowH = true;
	for( int k = 0; k < 4; k++ )
		for( int i = 0; i < 3; i++ )
		{
			const Metrics m = { kW[i], kH[i], 12, 16 };
			AmmoInput in = { 8, 40, 40, true, 0, 0, 0, 24, ink[k].h };
			const AmmoLayout L = LayoutAmmo( m, in );
			// the drawn rect is the ink rect, so the ink centre is the rect centre: within 1 px of the strip centre
			centred = centred && Centred( L.icon, L.ammo.strip );
			inside = inside && In( L.icon, L.ammo.strip ) && In( L.icon, L.box );
			const int dh = ink[k].h > 16 ? ink[k].h : 16;
			rowH = rowH && L.ammo.strip.h == dh + 2 * RowPad( kH[i] );
		}
	Check( centred, "ink-trimmed icons (15/21/23/22 rows) centred in the AMMO strip within 1 px at 720/1080/1440" );
	Check( inside, "ink-trimmed icons inside the strip and the box" );
	Check( rowH, "AMMO row height follows the ink height (15 rows fit the 16 px digits)" );
	// live: the loaded HUD data must be the trimmed rects (skipped for a weapon that is not loaded)
	bool live = true;
	for( int k = 0; k < 4; k++ )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( ink[k].cls );
		const WEAPON *w = e ? gWR.GetWeapon( e->weaponId ) : nullptr;
		if( !w || !w->hAmmo ) continue;
		live = live && w->rcAmmo.bottom - w->rcAmmo.top == ink[k].h && w->rcAmmo.top == ink[k].y;
		gEngfuncs.Con_Printf( "TFHUD live ammo icon rect %s y=%d h=%d (expected y=%d h=%d)\n", ink[k].cls, w->rcAmmo.top, w->rcAmmo.bottom - w->rcAmmo.top, ink[k].y, ink[k].h );
	}
	Check( live, "live ammo rects of USP, Colt, AWP, M3 are the ink-trimmed rects" );
}

static void TestNeighbours( void )
{
	bool apart = true, upper = true, hist = true, sec = true, reserved = true;
	const int gaps[2] = { 45, 24 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		AmmoInput in = { 999, 999, 999, true, 11, 170, 45 };
		const AmmoLayout A = LayoutAmmo( m, in );
		const HealthLayout H = LayoutHealth( m );
		apart = apart && !Overlap( A.box, H.box ) && A.box.x > H.box.x + H.box.w;
		upper = upper && A.box.y > kH[i] / 2 && H.box.y > kH[i] / 2;
		const int P = hud_style::Pad( kH[i] );
		for( int g = 0; g < 2; g++ )
		{
			const int top = ReservedAmmoTop( m, 45 );
			const int base = PickupHistoryBase( kH[i], top, P, gaps[g] );
			hist = hist && base - kHistoryLead - gaps[g] <= top - P && base <= kH[i] && ( base - 100 ) - ( 32 + gaps[g] * 2 ) >= 0;
		}
		const int top = ReservedAmmoTop( m, 45 );
		const int secY = SecondaryRowY( top, P, 24 ), iconY = AmmoSecondaryIconY( top, P, 24 );
		sec = sec && secY + 24 <= top && iconY + 24 <= secY;
		reserved = reserved && A.box.y >= top;
		AmmoInput small = { 8, 40, 40, true, 11, 170, 30 };
		reserved = reserved && LayoutAmmo( m, small ).box.y >= top;
	}
	Check( apart, "health and ammo boxes do not overlap" );
	Check( upper, "both box tops in the lower half of the screen (clear of minimap and weapon selection)" );
	Check( hist, "pick-up history item 0 above the ammo panel, base <= screen height, last slot >= 0 (gap 45 and 24)" );
	Check( sec, "secondary-ammo row and icon above the ammo panel" );
	Check( reserved, "every ammo panel (silhouette <= 45) is inside ReservedAmmoTop" );
	const Metrics m = { 1920, 1080, 12, 16 };
	Check( ReservedAmmoTop( m, 45 ) == 1040 && PickupHistoryBase( 1080, 1040, 6, 45 ) == 1080, "ReservedAmmoTop and history base exact at 1080" );
	const Metrics m7 = { 1280, 720, 12, 16 }, m14 = { 2560, 1440, 12, 16 };
	Check( ReservedAmmoTop( m7, 45 ) == 687 && PickupHistoryBase( 720, 687, 4, 45 ) == 720 && ReservedAmmoTop( m14, 45 ) == 1393 && PickupHistoryBase( 1440, 1393, 8, 45 ) == 1440, "ReservedAmmoTop and history base exact at 720 and 1440" );
}

static void TestWeaponNames( void )
{
	bool ok = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const char *n = tf_weapon_registry::At( i ).hudName;
		ok = ok && n && IsCovered( n ) && strlen( n ) <= 12 && TextWidth( n, 1 ) <= 170;
	}
	Check( ok, "every registry row has a covered hudName of at most 12 chars" );
	const char *cls[4] = { "weapon_hkusp", "weapon_coltpython", "weapon_awp", "weapon_m3" };
	const char *nm[4] = { "USP", "COLT PYTHON", "AWP", "M3" };
	bool names = true;
	for( int i = 0; i < 4; i++ )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( cls[i] );
		names = names && e && strcmp( e->hudName, nm[i] ) == 0;
	}
	Check( names, "hudName of USP, Colt Python, AWP, M3" );
}

void TF_HudPanelsSelfTest( int &passed, int &failed )
{
	s_passed = s_failed = 0;
	TestPanelScale();
	TestDigitRatio();
	TestFont();
	TestHealthPanel();
	TestNoDivider();
	TestAmmoPanel();
	TestAmmoIcon();
	TestAmmoIconInk();
	TestSlash();
	TestNeighbours();
	TestWeaponNames();
	passed += s_passed;
	failed += s_failed;
}

#endif // TF_DEV_TESTS
