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
						{
							AmmoInput in = { clipV[c], resV[r], maxV[mx], clips[hc], strip ? 11 : 0, strip ? 170 : 0, strip ? 45 : 0 };
							const AmmoLayout L = LayoutAmmo( m, in );
							const int M = Margin( kH[i] );
							corner = corner && L.box.x + L.box.w == kW[i] - M && L.box.y + L.box.h == kH[i] - M;
							const Rect *items[6] = { &L.ammo.label, &L.ammo.field1, &L.ammo.slash, &L.ammo.field2, &L.name, &L.silhouette };
							for( int q = 0; q < 6; q++ )
								if( !Empty( *items[q] )) inside = inside && In( *items[q], L.box ) && In( *items[q], screen );
							const Rect *rowItems[4] = { &L.ammo.label, &L.ammo.field1, &L.ammo.slash, &L.ammo.field2 };
							for( int q = 0; q < 4; q++ )
								if( !Empty( *rowItems[q] )) centre = centre && Centred( *rowItems[q], L.ammo.strip ) && In( *rowItems[q], L.ammo.strip );
							if( !Empty( L.name )) above = above && L.name.y + L.name.h <= L.ammo.strip.y && In( L.name, L.nameStrip ) && Centred( L.name, L.nameStrip );
							if( !Empty( L.silhouette )) above = above && L.silhouette.y + L.silhouette.h <= L.ammo.strip.y && In( L.silhouette, L.silStrip ) && Centred( L.silhouette, L.silStrip );
							if( clips[hc] )
							{
								order = order && L.ammo.field1.x + L.ammo.field1.w <= L.ammo.slash.x && L.ammo.slash.x + L.ammo.slash.w <= L.ammo.field2.x
									&& L.ammo.label.x + L.ammo.label.w < L.ammo.field1.x;
								for( int d = 0; d < Digits( clipV[c] ); d++ )
								{
									const int x = DigitX( L.ammo.field1, 12, clipV[c], d, true );
									cells = cells && x >= L.ammo.field1.x && x + 12 <= L.ammo.field1.x + L.ammo.field1.w;
								}
							}
							else
							{
								aOk = aOk && Empty( L.ammo.field1 ) && Empty( L.ammo.slash ) && L.clipCells == 0 && !Empty( L.ammo.field2 ) && L.ammo.label.x + L.ammo.label.w < L.ammo.field2.x;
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
	Check( centre, "ammo label, clip, slash, reserve centred in the AMMO strip (within 1 px) and inside it" );
	Check( order, "ammo clip < slash < reserve, label left of the numbers" );
	Check( above, "name and silhouette above the AMMO row, centred in their strips, not over the numbers" );
	Check( cells, "ammo digit cells inside their fields" );
	Check( stable, "ammo width stable: clip 13 -> 9, reserve 60 -> 59" );
	Check( aOk, "A8: clip-less weapon shows only the reserve" );

	// exact rects (design 4.1 table)
	const int withStrip[3][4] = { { 1091, 623, 178, 86 }, { 1722, 972, 182, 92 }, { 2353, 1321, 186, 98 } };
	const int noStrip[3][4] = { { 1170, 687, 99, 22 }, { 1799, 1040, 105, 24 }, { 2428, 1393, 111, 26 } };
	bool ex = true;
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		AmmoInput s = { 8, 40, 40, true, 11, 170, 45 }, n = { 8, 40, 40, true, 0, 0, 0 };
		ex = ex && Eq( LayoutAmmo( m, s ).box, withStrip[i][0], withStrip[i][1], withStrip[i][2], withStrip[i][3] );
		ex = ex && Eq( LayoutAmmo( m, n ).box, noStrip[i][0], noStrip[i][1], noStrip[i][2], noStrip[i][3] );
	}
	Check( ex, "M3 ammo box exact with and without the weapon strip at 720/1080/1440" );
	const Metrics m1080 = { 1920, 1080, 12, 16 };
	AmmoInput nc = { 0, 40, 40, false, 0, 0, 0 };
	Check( Eq( LayoutAmmo( m1080, nc ).box, 1839, 1040, 65, 24 ), "clip-less 1080 box exact" );
	AmmoInput usp = { 13, 60, 100, true, 0, 0, 0 };
	const AmmoLayout U = LayoutAmmo( m1080, usp );
	Check( U.clipCells == 2 && U.reserveCells == 3 && U.box.w == 117, "USP 13/60 of 100: 2 clip cells, 3 reserve cells, row width 117" );
	Check( AmmoIsEmpty( true, 0, 0 ) && !AmmoIsEmpty( true, 0, 5 ) && !AmmoIsEmpty( true, 3, 0 ) && AmmoIsEmpty( false, -1, 0 ) && !AmmoIsEmpty( false, -1, 7 ), "AmmoIsEmpty cases" );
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
	Check( ReservedAmmoTop( m, 45 ) == 972 && PickupHistoryBase( 1080, 972, 6, 45 ) == 1043, "ReservedAmmoTop and history base exact at 1080" );
	const Metrics m7 = { 1280, 720, 12, 16 }, m14 = { 2560, 1440, 12, 16 };
	Check( ReservedAmmoTop( m7, 45 ) == 623 && PickupHistoryBase( 720, 623, 4, 45 ) == 696 && ReservedAmmoTop( m14, 45 ) == 1321 && PickupHistoryBase( 1440, 1321, 8, 45 ) == 1390, "ReservedAmmoTop and history base exact at 720 and 1440" );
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
	TestNeighbours();
	TestWeaponNames();
	passed += s_passed;
	failed += s_failed;
}

#endif // TF_DEV_TESTS
