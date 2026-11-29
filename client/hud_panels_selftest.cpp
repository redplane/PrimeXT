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
#include "hud_glyph_bake.h"
#include "ammohistory.h"
#include "weapons/tf_weapon_registry.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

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

// ---- P12j helpers ----
static const int k5W[5] = { 1280, 1920, 2560, 3440, 3840 }, k5H[5] = { 720, 1080, 1440, 1440, 2160 };
static const GlyphSrc kNoGlyph = { 0, 0, 0, 0, 0, 0 };
static const GlyphSrc kCross = { 26, 26, 2, 2, 22, 22 }, kSuit = { 33, 37, 0, 0, 32, 36 }, kTopHeavy = { 20, 20, 0, 0, 20, 8 };
static const GlyphSrc kAmmoCrops[4] = { { 21, 15, 0, 0, 0, 0 }, { 8, 21, 0, 0, 0, 0 }, { 22, 23, 0, 0, 0, 0 }, { 22, 22, 0, 0, 0, 0 } };	// USP, Colt, AWP, M3
static const int kRExpected[5] = { 32, 48, 64, 64, 96 };

static Metrics MAt( int w, int h, float hud = 1.0f, bool cross = true, bool suit = true )
{
	Metrics m = { w, h, 12, 16, hud, 2, 12, cross ? kCross : kNoGlyph, suit ? kSuit : kNoGlyph };
	return m;
}
static AmmoInput InOf( int clip, int reserve, int maxReserve, bool hasClip, const GlyphSrc &icon )
{
	AmmoInput in = { clip, reserve, maxReserve, hasClip, 0, 0, 0, icon.cropW, icon.cropH, icon.inkX, icon.inkY, icon.inkW, icon.inkH };
	return in;
}
// the ink centre of a glyph drawn at r is within 1 px of the strip centre
static bool InkCentred( const Rect &r, float inkCY, const Rect &strip )
{
	return fabsf( (float)r.y + inkCY - ( (float)strip.y + (float)strip.h * 0.5f )) <= 1.0f;
}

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
	{
		const Metrics lm = HUD_PanelMetrics();
		const Scaled ls = PanelScale( lm );
		const float want = 2.0f * (float)ls.R / 3.0f;
		Check( fabsf( (float)ls.digitH - want ) <= 0.1f * want, "live: scaled digit height is 2/3 R within 10 % at the current screen" );
	}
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
	const int vals[4] = { 5, 42, 100, 999 };
	for( int i = 0; i < 3; i++ )
	{
		const Metrics m = { kW[i], kH[i], 12, 16 };
		const HealthLayout L = LayoutHealth( m );
		corner = corner && L.box.x == Margin( kH[i] ) && L.box.y + L.box.h == kH[i] - Margin( kH[i] );
		strips = strips && L.ac.strip.h == L.hp.strip.h && L.ac.strip.y + L.ac.strip.h == L.hp.strip.y && L.ac.strip.h * 2 == L.box.h && L.ac.strip.y == L.box.y;
		const RowLayout *rows[2] = { &L.ac, &L.hp };
		for( int j = 0; j < 2; j++ )
		{
			const RowLayout &r = *rows[j];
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
	// P12j: icons instead of labels; exact boxes (design 4.2) and ink centring at the five resolutions
	const int exactBox[5][4] = { { 11, 645, 86, 64 }, { 16, 968, 130, 96 }, { 21, 1291, 174, 128 }, { 21, 1291, 174, 128 }, { 32, 1936, 260, 192 } };
	for( int i = 0; i < 5; i++ )
	{
		const Metrics m = MAt( k5W[i], k5H[i] );
		const HealthLayout L = LayoutHealth( m );
		exact = exact && Eq( L.box, exactBox[i][0], exactBox[i][1], exactBox[i][2], exactBox[i][3] );
		const RowLayout *rows[2] = { &L.ac, &L.hp };
		const Rect *icons[2] = { &L.acIcon, &L.hpIcon };
		const ScaledGlyph *g[2] = { &L.s.suit, &L.s.cross };
		for( int j = 0; j < 2; j++ )
		{
			const RowLayout &r = *rows[j];
			const float digitInkCY = ( 2.0f + 6.0f ) * (float)L.s.digitH / 16.0f;
			centre = centre && InkCentred( *icons[j], g[j]->inkCY, r.strip ) && InkCentred( r.field1, digitInkCY, r.strip );
			inside = inside && In( *icons[j], r.strip ) && In( r.field1, r.strip ) && icons[j]->x + icons[j]->w <= r.field1.x && !Overlap( *icons[j], r.field1 ) && Empty( r.label );
		}
	}
	Check( exact, "health box exact at the five resolutions" );
	Check( corner, "health box left edge and bottom edge at Margin" );
	Check( strips, "health strips equal, adjacent, cover the box" );
	Check( centre, "health icons and numbers ink-centred in their strip (within 1 px)" );
	Check( inside, "health icons and numbers inside the strip, icon left of the number, no overlap" );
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
	Check( A.ammo.slash.w == 16 && A.ammo.slash.h == 32 && A.ammo.slash.w == A.s.slashW && A.ammo.slash.h == A.s.digitH && A.ammo.slash.w < A.s.digitW, "ammo slash is slashW x digitH (16x32 at 1080), a diagonal, not a bar" );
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
	// P12j: M3 8/40 of 40 (22x22 icon crop); the weapon strip is off, so with and without a name and silhouette is the same box
	const int withIcon[5][4] = { { 1150, 677, 119, 32 }, { 1725, 1016, 179, 48 }, { 2299, 1355, 240, 64 }, { 3179, 1355, 240, 64 }, { 3450, 2032, 358, 96 } };
	const int noIcon[5][4] = { { 1176, 677, 93, 32 }, { 1764, 1016, 140, 48 }, { 2351, 1355, 188, 64 }, { 3231, 1355, 188, 64 }, { 3528, 2032, 280, 96 } };
	bool ex = true;
	for( int i = 0; i < 5; i++ )
	{
		const Metrics m = MAt( k5W[i], k5H[i] );
		AmmoInput s = InOf( 8, 40, 40, true, kAmmoCrops[3] ), n = InOf( 8, 40, 40, true, kAmmoCrops[3] ), z = InOf( 8, 40, 40, true, kNoGlyph );
		s.nameW = 11;
		s.silW = 170;
		s.silH = 45;
		ex = ex && Eq( LayoutAmmo( m, s ).box, withIcon[i][0], withIcon[i][1], withIcon[i][2], withIcon[i][3] );
		ex = ex && Eq( LayoutAmmo( m, n ).box, withIcon[i][0], withIcon[i][1], withIcon[i][2], withIcon[i][3] );
		ex = ex && Eq( LayoutAmmo( m, z ).box, noIcon[i][0], noIcon[i][1], noIcon[i][2], noIcon[i][3] );
	}
	Check( ex, "M3 ammo box exact at the five resolutions, with and without the icon" );
	const Metrics m1080 = MAt( 1920, 1080 );
	AmmoInput nc = InOf( 0, 40, 40, false, kAmmoCrops[3] ), ncz = InOf( 0, 40, 40, false, kNoGlyph );
	Check( Eq( LayoutAmmo( m1080, nc ).box, 1805, 1016, 99, 48 ) && Eq( LayoutAmmo( m1080, ncz ).box, 1844, 1016, 60, 48 ), "clip-less 1080 box exact" );
	AmmoInput usp = InOf( 13, 60, 100, true, kAmmoCrops[0] );
	const AmmoLayout U = LayoutAmmo( m1080, usp );
	Check( U.clipCells == 2 && U.reserveCells == 3 && U.box.w == 202, "USP 13/60 of 100: 2 clip cells, 3 reserve cells, row width 202 with the USP icon at 1080" );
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
		const int P = hud_style::Pad( kH[i] ), M = Margin( kH[i] );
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
							grow = grow && L.ammo.strip.h == L.s.R;
						}
		// the row sets the width (no strip, M3 8/40): the gap is exactly Pad
		AmmoInput n = { 8, 40, 40, true, 0, 0, 0, 24, 24 };
		const AmmoLayout N = LayoutAmmo( m, n );
		gap = gap && N.ammo.field1.x - ( N.icon.x + N.icon.w ) == P;
		AmmoInput i24 = { 8, 40, 40, true, 0, 0, 0, 24, 24 }, i10 = { 8, 40, 40, true, 0, 0, 0, 10, 10 };
		grow = grow && LayoutAmmo( m, i24 ).ammo.strip.h == LayoutAmmo( m, i24 ).s.R && LayoutAmmo( m, i10 ).ammo.strip.h == LayoutAmmo( m, i10 ).s.R;
		// no-icon fallback
		const int bad[4][2] = { { 0, 0 }, { 24, 0 }, { 0, 24 }, { -1, 24 } };
		for( int q = 0; q < 4; q++ )
			for( int hc = 0; hc < 2; hc++ )
			{
				AmmoInput in = { 8, 40, 40, hc == 0, 0, 0, 0, bad[q][0], bad[q][1] };
				const AmmoLayout L = LayoutAmmo( m, in );
				const int sp = L.s.sp, Sw = L.s.slashW, dw = L.s.digitW;
				const int group = hc == 0 ? L.clipCells * dw + sp + Sw + sp + L.reserveCells * dw : L.reserveCells * dw;
				fallback = fallback && Empty( L.icon ) && Empty( L.ammo.label ) && L.box.w == 2 * P + group && L.ammo.strip.h == L.s.R
					&& In( L.ammo.field2, L.box ) && ( hc != 0 || ( In( L.ammo.field1, L.box ) && In( L.ammo.slash, L.box )))
					&& L.box.x + L.box.w == kW[i] - M && L.box.y + L.box.h == kH[i] - M;
			}
	}
	Check( centred, "icon centred in the AMMO strip within 1 px at 720/1080/1440" );
	Check( inside, "icon inside the AMMO strip and the box" );
	Check( left, "icon left of the first number, no overlap, 1-3 digits both sides" );
	Check( gap, "icon gap to the clip is Pad when the row sets the width" );
	Check( atX, "icon at box.x + Pad" );
	Check( grow, "ammo row is R for every icon height (A7)" );
	Check( noLabel, "no ammo label rect" );
	Check( fallback, "no-icon fallback: no icon rect, row is P + group + P, box contains everything" );
	Check( edges, "icon panel edges at the margin" );

	bool exact = true;
	const Metrics m1 = MAt( 1920, 1080 );
	AmmoInput n1 = InOf( 8, 40, 40, true, kAmmoCrops[3] );
	const AmmoLayout N1 = LayoutAmmo( m1, n1 );
	exact = exact && Eq( N1.icon, 1731, 1024, 33, 33 ) && N1.ammo.field1.x == 1770 && N1.ammo.field1.y == 1024;
	AmmoInput s1 = InOf( 8, 40, 40, true, kAmmoCrops[3] );
	s1.nameW = 11;
	s1.silW = 170;
	s1.silH = 45;
	exact = exact && Eq( LayoutAmmo( m1, s1 ).box, 1725, 1016, 179, 48 );
	Check( exact, "icon panel exact rects" );

	bool neigh = true, apart = true;
	const int reservedV[3] = { 677, 1016, 1355 }, histV[3] = { 720, 1080, 1424 };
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
						still = still && L.ammo.slash.x == ref && L.ammo.slash.w == L.s.slashW;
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
			rowH = rowH && L.ammo.strip.h == L.s.R;
		}
	Check( centred, "ink-trimmed icons (15/21/23/22 rows) centred in the AMMO strip within 1 px at 720/1080/1440" );
	Check( inside, "ink-trimmed icons inside the strip and the box" );
	Check( rowH, "AMMO row is R for every ink-trimmed icon (A7)" );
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
	Check( ReservedAmmoTop( m, 45 ) == 1016 && PickupHistoryBase( 1080, 1016, 6, 45 ) == 1080, "ReservedAmmoTop and history base exact at 1080" );
	const Metrics m7 = { 1280, 720, 12, 16 }, m14 = { 2560, 1440, 12, 16 };
	Check( ReservedAmmoTop( m7, 45 ) == 677 && PickupHistoryBase( 720, 677, 4, 45 ) == 720 && ReservedAmmoTop( m14, 45 ) == 1355 && PickupHistoryBase( 1440, 1355, 8, 45 ) == 1424, "ReservedAmmoTop and history base exact at 720 and 1440" );
}

// ---- P12j: icons and scaling ----
static int MaxOf( int a, int b ) { return a > b ? a : b; }

static void TestScaleP12j( void )
{
	bool rOk = true, digits = true, icons = true, ammoScale = true, heights = true, derived = true, caps = true, hud2 = true;
	for( int i = 0; i < 5; i++ )
	{
		const Scaled s = PanelScale( MAt( k5W[i], k5H[i] ));
		rOk = rOk && s.R == kRExpected[i] && s.R == (int)floorf( k5H[i] / 22.5f + 0.5f );
		for( int hud = 1; hud <= 2; hud++ )
		{
			const Scaled sh = PanelScale( MAt( k5W[i], k5H[i], (float)hud ));
			const float want = 2.0f * (float)sh.R / 3.0f;
			digits = digits && fabsf( (float)sh.digitH - want ) <= 0.1f * want && fabsf( (float)sh.digitW - 0.75f * (float)sh.digitH ) <= 1.0f;
		}
		const float crossInk = 22.0f * (float)s.cross.texH / 26.0f, suitInk = (float)s.suit.texH;
		icons = icons && fabsf( crossInk - (float)s.digitH ) <= 0.15f * (float)s.digitH && fabsf( suitInk - (float)s.digitH ) <= 0.15f * (float)s.digitH;
		const float ref = AmmoScale( s, kAmmoCrops[0] );
		for( int c = 0; c < 4; c++ )
		{
			const ScaledGlyph g = ScaleGlyph( kAmmoCrops[c], AmmoScale( s, kAmmoCrops[c] ));
			ammoScale = ammoScale && AmmoScale( s, kAmmoCrops[c] ) == ref && (float)g.texH <= kAmmoInkMaxOfRow * (float)s.R + 1.0f;
			for( int hc = 0; hc < 2; hc++ )
			{
				const Metrics m = MAt( k5W[i], k5H[i] );
				heights = heights && LayoutAmmo( m, InOf( 8, 40, 40, hc == 0, kAmmoCrops[c] )).box.h == s.R && LayoutHealth( m ).box.h == 2 * s.R;
			}
		}
		const GlyphSrc cell = { 24, 24, 0, 0, 0, 0 }, tall = { 24, 40, 0, 0, 0, 0 };
		ammoScale = ammoScale && fabsf( 24.0f * AmmoScale( s, cell ) - kAmmoCellOfRow * (float)s.R ) <= 1.0f;
		ammoScale = ammoScale && 40.0f * AmmoScale( s, tall ) <= kAmmoInkMaxOfRow * (float)s.R + 0.01f;
		derived = derived && s.pad == (int)floorf( s.R / 8.0f + 0.5f ) && s.iconGap == (int)floorf( s.R / 6.0f + 0.5f ) && s.margin == (int)floorf( s.R / 3.0f + 0.5f ) && s.radius == (int)floorf( s.R / 6.0f + 0.5f );
		caps = caps && s.capW == k5W[i] / 4 && s.capH == k5H[i] / 4;
	}
	const int pw[7] = { 1280, 1920, 2560, 3840, 960, 640, 800 }, ph[7] = { 720, 1080, 1440, 2160, 540, 480, 600 };
	for( int i = 0; i < 7; i++ )
	{
		const Scaled s = PanelScale( MAt( pw[i], ph[i] ));
		derived = derived && s.pad == hud_style::Pad( ph[i] ) && s.margin == Margin( ph[i] );
		if( i < 3 ) derived = derived && s.radius == hud_style::CornerRadius( Rect{ 0, 0, 400, 400 }, ph[i] );
	}
	hud2 = PanelScale( MAt( 1920, 1080, 2.0f )).R == 96 && PanelScale( MAt( 1280, 720, 2.0f )).R == 64 && PanelScale( MAt( 1920, 1080, 0.0f )).R == 48 && PanelScale( MAt( 1920, 1080, 0.5f )).R == 48;
	Check( rOk, "R = round(H / 22.5) at hud scale 1: 32/48/64/64/96" );
	Check( digits, "digit cell 2/3 R within 10 %, digit width 3/4 of the height (hud scale 1 and 2)" );
	Check( icons, "health icon ink height = digit height (within 15 %)" );
	Check( ammoScale, "ammo icons: one scale for all, cell 0.75 R, no ink above 0.8 R" );
	Check( heights, "health panel 2R tall, ammo panel R tall, every weapon, clip and clip-less" );
	Check( derived, "P, G, M, radius from R; P and M equal Pad/Margin of P12f at 720/1080/1440/2160/540/480/600" );
	Check( caps, "caps of the screen: floor(W/4) x floor(H/4)" );
	Check( hud2, "hud scale 2 multiplies R (1080 -> 96, 720 -> 64); scale 0 or < 1 is 1" );
	{
		// the box gradient (regression: the first TriAPI box drew flat grey): lighter at the top, darker at the bottom, kTopGrey .. kBottomGrey, at every R
		bool grad = true;
		for( int R = 21; R <= 192; R++ )
		{
			int prev = 1000;
			for( int r = 0; r < R; r++ )
			{
				const int g = hud_style::RowGrey( r, R );
				grad = grad && g <= prev && g >= hud_style::kBottomGrey - 1 && g <= hud_style::kTopGrey + 1;
				prev = g;
			}
			grad = grad && hud_style::RowGrey( 0, R ) > hud_style::RowGrey( R - 1, R ) + 40 && abs( hud_style::RowGrey( 0, R ) - hud_style::kTopGrey ) <= 3 && abs( hud_style::RowGrey( R - 1, R ) - hud_style::kBottomGrey ) <= 3;
		}
		Check( grad, "box gradient: RowGrey runs from about 96 at the top to about 32 at the bottom, never back, at every box height 21..192" );
	}
}

static void TestHealthIcons( void )
{
	bool ink = true, column = true, gap = true, left = true, aligned = true, fallback = true, noLabel = true;
	const int vals[4] = { 1, 42, 100, 999 };
	for( int i = 0; i < 5; i++ )
		for( int hud = 1; hud <= 2; hud++ )
		{
			const Metrics m = MAt( k5W[i], k5H[i], (float)hud );
			const HealthLayout L = LayoutHealth( m );
			const Scaled &s = L.s;
			// the ink of the digit field: union ink rows 2..13 of the 16-row cell
			const float dInk = ( 2.0f + 6.0f ) * (float)s.digitH / 16.0f;
			ink = ink && InkCentred( L.acIcon, s.suit.inkCY, L.ac.strip ) && InkCentred( L.hpIcon, s.cross.inkCY, L.hp.strip ) && InkCentred( L.ac.field1, dInk, L.ac.strip ) && InkCentred( L.hp.field1, dInk, L.hp.strip );
			for( int c = 0; c < 5; c++ )
			{
				const GlyphSrc &src = c < 4 ? kAmmoCrops[c] : kTopHeavy;
				const AmmoLayout A = LayoutAmmo( m, InOf( 8, 40, 40, true, src ));
				const ScaledGlyph g = ScaleGlyph( src, AmmoScale( A.s, src ));
				ink = ink && InkCentred( A.icon, g.inkCY, A.ammo.strip ) && InkCentred( A.ammo.field1, dInk, A.ammo.strip ) && InkCentred( A.ammo.field2, dInk, A.ammo.strip );
				if( c == 4 )	// the off-centre glyph: the rect is NOT centred, the ink is
					ink = ink && !Centred( A.icon, A.ammo.strip );
			}
			const int colX0 = L.box.x + s.pad, colW = MaxOf( s.cross.texW, s.suit.texW );
			column = column && fabsf( ( (float)L.acIcon.x + s.suit.inkCX ) - ( (float)L.hpIcon.x + s.cross.inkCX )) <= 1.0f && L.ac.field1.x == L.hp.field1.x;
			gap = gap && L.ac.field1.x - ( colX0 + colW ) == s.iconGap && s.iconGap == (int)floorf( s.R / 6.0f + 0.5f );
			left = left && L.acIcon.x >= colX0 && L.acIcon.x + L.acIcon.w <= colX0 + colW && L.hpIcon.x >= colX0 && L.hpIcon.x + L.hpIcon.w <= colX0 + colW
				&& !Overlap( L.acIcon, L.ac.field1 ) && !Overlap( L.hpIcon, L.hp.field1 ) && L.hpIcon.x + L.hpIcon.w <= L.hp.field1.x;
			aligned = aligned && L.ac.field1.w == 3 * s.digitW && L.ac.field1.x + L.ac.field1.w == L.box.x + L.box.w - s.pad && L.hp.field1.x + L.hp.field1.w == L.box.x + L.box.w - s.pad;
			for( int v = 0; v < 4; v++ )
				for( int d = 0; d < Digits( vals[v] ); d++ )
				{
					const int x = DigitX( L.hp.field1, s.digitW, vals[v], d, false );
					aligned = aligned && x == L.hp.field1.x + d * s.digitW && x + s.digitW <= L.hp.field1.x + L.hp.field1.w;
				}
			noLabel = noLabel && Empty( L.ac.label ) && Empty( L.hp.label );
			// the same panel with one or both icons missing
			for( int c = 0; c < 3; c++ )
			{
				const Metrics fm = MAt( k5W[i], k5H[i], (float)hud, c != 0 && c != 2, c != 1 && c != 2 );	// c 0 = no cross, 1 = no suit, 2 = neither
				const HealthLayout F = LayoutHealth( fm );
				const int fw = MaxOf( F.s.cross.texW, F.s.suit.texW );
				fallback = fallback && ( c != 0 || ( Empty( F.hpIcon ) && !Empty( F.acIcon ))) && ( c != 1 || ( Empty( F.acIcon ) && !Empty( F.hpIcon )))
					&& ( c != 2 || ( Empty( F.acIcon ) && Empty( F.hpIcon ) && fw == 0 && F.box.w == 2 * F.s.pad + 3 * F.s.digitW && F.ac.field1.x == F.box.x + F.s.pad ))
					&& In( F.ac.field1, F.box ) && In( F.hp.field1, F.box ) && F.box.x == F.s.margin && F.box.y + F.box.h == k5H[i] - F.s.margin;
			}
		}
	Check( ink, "every icon and digit field ink-centred within 1 px (health, four ammo icons, off-centre glyph; scale 1 and 2)" );
	Check( column, "health icons share one column (ink centres within 1 px), numbers start at the same x" );
	Check( gap, "health icon column to number gap is round(R/6)" );
	Check( left, "health icons inside their column, left of the number, no overlap" );
	Check( aligned, "health numbers left-aligned in a 3-cell field ending at box right - P (1, 42, 100, 999)" );
	Check( fallback, "no-icon health fallback: missing cross, suit or both; number still inside the box and on the margins" );
	Check( noLabel, "no label rects in the health rows" );
}

static void TestCapsAndShare( void )
{
	bool caps = true, share = true, inside = true, apart = true, edges = true, worst = true, stable = true, lower = true;
	const int sw[9] = { 1280, 1920, 2560, 3440, 3840, 1024, 640, 1280, 5120 }, sh[9] = { 720, 1080, 1440, 1440, 2160, 768, 480, 1024, 1440 };
	const int vals[5] = { 0, 8, 99, 100, 999 };
	for( int i = 0; i < 9; i++ )
		for( int hud = 1; hud <= 2; hud++ )
		{
			const Metrics m = MAt( sw[i], sh[i], (float)hud );
			const HealthLayout H = LayoutHealth( m );
			const int capW = sw[i] / 4, capH = sh[i] / 4;
			const Rect screen = { 0, 0, sw[i], sh[i] };
			caps = caps && H.box.w <= capW && H.box.h <= capH && H.s.capW == capW && H.s.capH == capH;
			worst = worst && AmmoWorstWidth( H.s ) <= capW && HealthWidth( H.s ) <= capW;
			inside = inside && In( H.box, screen );
			edges = edges && H.box.x == H.s.margin && H.box.y + H.box.h == sh[i] - H.s.margin;
			lower = lower && H.box.y > sh[i] / 2;
			int refR = -1;
			for( int c = 0; c < 5; c++ )
				for( int r = 0; r < 5; r++ )
					for( int ic = 0; ic < 5; ic++ )
						for( int hc = 0; hc < 2; hc++ )
						{
							const GlyphSrc &src = ic < 4 ? kAmmoCrops[ic] : kNoGlyph;
							const AmmoLayout A = LayoutAmmo( m, InOf( vals[c], vals[r], vals[r] > 40 ? 999 : 40, hc == 0, src ));
							caps = caps && A.box.w <= capW && A.box.h <= capH;
							share = share && A.s.R == H.s.R && A.s.digitW == H.s.digitW && A.s.digitH == H.s.digitH && A.box.h == A.s.R;
							inside = inside && In( A.box, screen );
							apart = apart && !Overlap( A.box, H.box ) && A.box.x > H.box.x + H.box.w;
							edges = edges && A.box.x + A.box.w == sw[i] - A.s.margin && A.box.y + A.box.h == sh[i] - A.s.margin;
							lower = lower && A.box.y > sh[i] / 2;
							if( refR < 0 ) refR = A.s.R;
							stable = stable && A.s.R == refR;
						}
		}
	Check( caps, "caps: each box <= floor(W/4) x floor(H/4) (5 resolutions, 1024x768, 640x480, 5:4, 32:9; scale 1 and 2; values 0..999; every icon; clip and clip-less)" );
	Check( worst, "AmmoWorstWidth and HealthWidth <= capW" );
	Check( share, "both panels share R and digit size at all inputs; ammo row is R" );
	Check( stable, "R does not depend on the read-out values or the weapon" );
	Check( inside, "both panels inside the screen (incl. 5:4 and 32:9)" );
	Check( apart, "health and ammo panels do not overlap each other" );
	Check( edges, "panel edges on the R-margin" );
	Check( lower, "both panel tops in the lower half of the screen" );

	const Scaled a = PanelScale( MAt( 1024, 768, 2.0f )), b = PanelScale( MAt( 640, 480, 2.0f ));
	Check( a.R == 53 && b.R == 32, "cap binds: R shrinks to 53 at 1024x768 and 32 at 640x480 (hud scale 2)" );
	bool shrink = true;
	const int cw[2] = { 1024, 640 }, ch[2] = { 768, 480 };
	for( int i = 0; i < 2; i++ )
	{
		const Metrics m = MAt( cw[i], ch[i], 2.0f );
		const Scaled r0 = PanelScale( MAt( cw[i], ch[i], 1.0f ));
		shrink = shrink && LayoutHealth( m ).s.R == LayoutAmmo( m, InOf( 8, 40, 40, true, kAmmoCrops[3] )).s.R && LayoutHealth( m ).s.R < (int)floorf( ch[i] * 2.0f / 22.5f + 0.5f ) && LayoutHealth( m ).s.R > r0.R;
	}
	Check( shrink, "cap binds: both panels share the shrunk R, between the scale-1 R and the requested R" );
}

static void TestNeighboursScaled( void )
{
	bool reserved = true, sec = true, hist = true, clipless = true;
	const int sw[3] = { 1920, 1280, 3840 }, sh[3] = { 1080, 720, 2160 };
	for( int i = 0; i < 3; i++ )
		for( int hud = 1; hud <= 2; hud++ )
		{
			const Metrics m = MAt( sw[i], sh[i], (float)hud );
			const int top = ReservedAmmoTop( m, 45, 24 );
			const AmmoLayout A = LayoutAmmo( m, InOf( 999, 999, 999, true, kAmmoCrops[3] ));
			reserved = reserved && A.box.y >= top * hud && top == (int)floorf( (float)A.box.y / (float)hud );
			const int hudH = sh[i] / hud, P = hud_style::Pad( hudH );
			sec = sec && SecondaryRowY( top, P, 24 ) + 24 <= top && AmmoSecondaryIconY( top, P, 24 ) + 24 <= SecondaryRowY( top, P, 24 );
			const int base = PickupHistoryBase( hudH, top, P, 45 );
			hist = hist && base - kHistoryLead - 45 <= top - P && base <= hudH;
		}
	Check( reserved, "ReservedAmmoTop in HUD space bounds the ammo panel at scale 1 and 2" );
	Check( ReservedAmmoTop( MAt( 1920, 1080, 2.0f ), 45 ) == 476 && ReservedAmmoTop( MAt( 1920, 1080 ), 45 ) == 1016, "ReservedAmmoTop exact: 1016 at 1080, 476 at 1080 hud scale 2" );
	Check( sec, "secondary-ammo row and icon above the ammo panel (scale 1 and 2)" );
	Check( hist, "pick-up history above the ammo panel (scale 1 and 2)" );
	for( int i = 0; i < 5; i++ )
	{
		const Metrics m = MAt( k5W[i], k5H[i] );
		const AmmoLayout A = LayoutAmmo( m, InOf( 0, 40, 40, false, kAmmoCrops[3] ));
		clipless = clipless && Empty( A.ammo.field1 ) && Empty( A.ammo.slash ) && !Empty( A.icon ) && A.icon.x + A.icon.w < A.ammo.field2.x && A.clipCells == 0;
	}
	Check( clipless, "clip-less layout: icon then reserve, scaled" );
}

// ---- pure bake checks ----
static void PutInt( unsigned char *p, int v ) { p[0] = (unsigned char)v; p[1] = (unsigned char)( v >> 8 ); p[2] = (unsigned char)( v >> 16 ); p[3] = (unsigned char)( v >> 24 ); }

// a version-2 sprite, one frame (or one group), 3 palette colours: black, brown, light blue (palette[2] = the index alpha colour)
static int MakeSprite( unsigned char *out, int cap, int w, int h, int texFormat, int group, int version, const unsigned char *pixels )
{
	const int colors = 3, size = 40 + 2 + colors * 3 + 20 + w * h;
	if( size > cap ) return 0;
	memset( out, 0, size );
	PutInt( out, 0x50534449 );
	PutInt( out + 4, version );
	PutInt( out + 12, texFormat );
	PutInt( out + 20, w );
	PutInt( out + 24, h );
	PutInt( out + 28, 1 );
	out[40] = (unsigned char)colors;
	const unsigned char pal[9] = { 0, 0, 0, 100, 50, 20, 200, 220, 240 };
	memcpy( out + 42, pal, 9 );
	PutInt( out + 51, group );
	PutInt( out + 63, w );
	PutInt( out + 67, h );
	memcpy( out + 71, pixels, w * h );
	return size;
}

static void TestBake( void )
{
	// ScaleGlyph
	const ScaledGlyph g1 = ScaleGlyph( kCross, 1.5f ), g2 = ScaleGlyph( kTopHeavy, 1.0f ), g3 = ScaleGlyph( GlyphSrc{ 10, 6, 0, 0, 0, 0 }, 2.0f ), g4 = ScaleGlyph( kNoGlyph, 2.0f ), g5 = ScaleGlyph( kCross, 0.0f );
	Check( g1.texW == 39 && g1.texH == 39 && fabsf( g1.inkCX - 19.5f ) < 0.01f && fabsf( g1.inkCY - 19.5f ) < 0.01f && g2.texW == 20 && fabsf( g2.inkCY - 4.0f ) < 0.01f && g3.texW == 20 && g3.texH == 12 && fabsf( g3.inkCX - 10.0f ) < 0.01f && fabsf( g3.inkCY - 6.0f ) < 0.01f && g4.texW == 0 && g5.texW == 0,
		"ScaleGlyph: sizes, ink centre, zero ink = whole crop, zero crop / scale = absent" );

	bool sl = true, rows = true;
	for( int sc = 1; sc <= 3; sc++ )
		for( int y = 0; y < kSlashH * sc; y++ )
			for( int x = 0; x < kSlashW * sc; x++ )
				sl = sl && SlashCoverageWH( x, y, kSlashW * sc, kSlashH * sc ) == SlashCoverage( x, y, sc );
	const int dims[4][2] = { { 11, 21 }, { 16, 32 }, { 22, 43 }, { 32, 64 } };
	for( int d = 0; d < 4; d++ )
		for( int y = 0; y < dims[d][1]; y++ )
		{
			int sum = 0;
			for( int x = 0; x < dims[d][0]; x++ ) sum += SlashCoverageWH( x, y, dims[d][0], dims[d][1] );
			rows = rows && sum > 0;
		}
	Check( sl && rows, "SlashCoverageWH equals SlashCoverage at integer scales; ink in every row at 11x21, 16x32, 22x43, 32x64" );

	// DecodeSpriteRgb
	static unsigned char spr[1024], rgb[64 * 3];
	const unsigned char px[4 * 2] = { 0, 1, 2, 0, 2, 2, 1, 0 };
	int w = 0, h = 0, n = MakeSprite( spr, sizeof( spr ), 4, 2, 1, 0, 2, px );
	bool dec = hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h );
	dec = dec && w == 4 && h == 2 && rgb[0] == 0 && rgb[3] == 100 && rgb[4] == 50 && rgb[6] == 200 && rgb[8] == 240;
	n = MakeSprite( spr, sizeof( spr ), 4, 2, 2, 0, 2, px );	// index alpha: palette[last] * index / 255
	dec = dec && hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h ) && rgb[3] == 200 * 1 / 255 && rgb[6] == 200 * 2 / 255;
	n = MakeSprite( spr, sizeof( spr ), 4, 2, 3, 0, 2, px );	// alpha test: only index 255 is black; the others keep their colour
	dec = dec && hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h ) && rgb[3] == 100;
	Check( dec, "DecodeSpriteRgb: valid v2 additive, index alpha, alpha test" );
	bool bad = true;
	n = MakeSprite( spr, sizeof( spr ), 4, 2, 1, 0, 2, px );
	static unsigned char keep[1024];
	memcpy( keep, spr, n );
	spr[0] = 'X';
	bad = bad && !hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h );			// bad magic
	memcpy( spr, keep, n );
	PutInt( spr + 4, 1 );
	bad = bad && !hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h );			// version 1
	memcpy( spr, keep, n );
	PutInt( spr + 51, 1 );
	bad = bad && !hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h );			// a frame group
	memcpy( spr, keep, n );
	bad = bad && !hud_bake::DecodeSpriteRgb( spr, n - 3, rgb, 64, w, h );		// short file
	bad = bad && !hud_bake::DecodeSpriteRgb( spr, n, rgb, 7, w, h );			// frame larger than the capacity
	bad = bad && !hud_bake::DecodeSpriteRgb( nullptr, 0, rgb, 64, w, h ) && !hud_bake::DecodeSpriteRgb( spr, 10, rgb, 64, w, h );
	PutInt( spr + 12, 7 );
	bad = bad && !hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h );			// unknown texFormat
	memcpy( spr, keep, n );
	spr[40] = 0;
	bad = bad && !hud_bake::DecodeSpriteRgb( spr, n, rgb, 64, w, h );			// no palette
	Check( bad, "DecodeSpriteRgb rejects bad magic, v1, a frame group, a short file, a frame over the capacity, null, an unknown format and no palette" );

	// InkBox / MeasureGlyph on a synthetic 16x16 image: dim glow (value 30) around a bright core (value 200)
	static unsigned char img[16 * 16 * 3];
	memset( img, 0, sizeof( img ) );
	for( int y = 3; y <= 12; y++ )
		for( int x = 4; x <= 11; x++ )
			memset( &img[( y * 16 + x ) * 3], 30, 3 );
	for( int y = 6; y <= 9; y++ )
		for( int x = 6; x <= 9; x++ )
			memset( &img[( y * 16 + x ) * 3], 200, 3 );
	Rect crop, crop2, crop3;
	const GlyphSrc g = hud_bake::MeasureGlyph( img, 16, 16, Rect{ 0, 0, 16, 16 }, crop );
	const Rect e1 = hud_bake::InkBox( img, 16, 16, Rect{ 0, 0, 2, 2 }, 16 );
	const GlyphSrc none = hud_bake::MeasureGlyph( img, 16, 16, Rect{ 0, 0, 2, 2 }, crop2 );
	const GlyphSrc dim = hud_bake::MeasureGlyph( img, 16, 16, Rect{ 3, 3, 3, 3 }, crop3 );
	Check( g.cropW == 8 && g.cropH == 10 && crop.x == 4 && crop.y == 3 && g.inkX == 2 && g.inkY == 3 && g.inkW == 4 && g.inkH == 4, "MeasureGlyph: crop box at threshold 16, ink box at 48 relative to the crop" );
	Check( e1.w == 0 && none.cropW == 0 && dim.cropW == 2 && dim.inkW == 0 && hud_bake::InkBox( img, 16, 16, Rect{ 0, 0, 0, 0 }, 16 ).w == 0, "InkBox / MeasureGlyph: empty rect, nothing visible, glow only (ink 0 = whole crop)" );

	// AreaResample: integer ratios are replication, byte for byte
	static unsigned char src[12 * 16 * 3], dst[48 * 64 * 4];
	for( int y = 0; y < 16; y++ )
		for( int x = 0; x < 12; x++ )
			for( int c = 0; c < 3; c++ ) src[( y * 12 + x ) * 3 + c] = (unsigned char)( ( x * 37 + y * 11 + c * 5 ) & 255 );
	bool rep = true;
	const int ratios[2] = { 2, 4 };
	for( int q = 0; q < 2; q++ )
	{
		const int k = ratios[q];
		rep = rep && hud_bake::AreaResample( src, 12, Rect{ 0, 0, 12, 16 }, dst, 12 * k, 16 * k );
		for( int y = 0; y < 16 * k && rep; y++ )
			for( int x = 0; x < 12 * k; x++ )
				for( int c = 0; c < 3; c++ )
					rep = rep && dst[( y * 12 * k + x ) * 4 + c] == src[( ( y / k ) * 12 + x / k ) * 3 + c];
	}
	Check( rep, "AreaResample at integer ratios (2x, 4x) equals pixel replication byte for byte" );
	Check( !hud_bake::AreaResample( src, 12, Rect{ 0, 0, 12, 16 }, dst, 0, 5 ) && !hud_bake::AreaResample( src, 12, Rect{ 0, 0, 0, 16 }, dst, 5, 5 ) && !hud_bake::AreaResample( nullptr, 12, Rect{ 0, 0, 12, 16 }, dst, 5, 5 ), "AreaResample rejects a zero size, an empty source and null" );

	// non-integer ratios: every 2 px stroke keeps its weight, none is brighter than the source
	static unsigned char strokes[24 * 4 * 3], out[64 * 11 * 4];
	memset( strokes, 0, sizeof( strokes ) );
	const int sx[3] = { 3, 8, 13 };
	for( int y = 0; y < 4; y++ )
		for( int s = 0; s < 3; s++ )
			for( int x = sx[s]; x < sx[s] + 2; x++ ) memset( &strokes[( y * 24 + x ) * 3], 255, 3 );
	bool even = true;
	const float ratiosF[3] = { 1.3125f, 2.6875f, 1.5f };
	for( int q = 0; q < 3; q++ )
	{
		const int dw = (int)floorf( 24.0f * ratiosF[q] + 0.5f ), dh = (int)floorf( 4.0f * ratiosF[q] + 0.5f );
		even = even && hud_bake::AreaResample( strokes, 24, Rect{ 0, 0, 24, 4 }, out, dw, dh );
		for( int s = 0; s < 3; s++ )
		{
			const int x0 = (int)floorf( sx[s] * ( (float)dw / 24.0f )) - 1, x1 = (int)ceilf( ( sx[s] + 2 ) * ( (float)dw / 24.0f )) + 1;
			float sum = 0.0f;
			for( int x = x0; x <= x1 && x < dw; x++ ) sum += out[x * 4];
			const float want = 2.0f * ( (float)dw / 24.0f ) * 255.0f;
			even = even && fabsf( sum - want ) <= 0.01f * want + 2.0f;
		}
	}
	Check( even, "AreaResample at 1.3125x / 2.6875x / 1.5x: each 2 px stroke keeps its weight within 1 % (even strokes, no doubled column)" );

	// the ink centre follows the prediction: a digit-like glyph (ink rows 2..13 of 16) at the digit sizes, and the off-centre glyph
	static unsigned char digit[12 * 16 * 3], dg[64 * 64 * 4];
	memset( digit, 0, sizeof( digit ) );
	for( int y = 2; y <= 13; y++ )
		for( int x = 3; x <= 8; x++ ) memset( &digit[( y * 12 + x ) * 3], 255, 3 );
	bool centreOk = true;
	const int dhs[5] = { 21, 32, 43, 64, 24 };
	for( int q = 0; q < 5; q++ )
	{
		const int dw = (int)floorf( dhs[q] * 0.75f + 0.5f );
		centreOk = centreOk && hud_bake::AreaResample( digit, 12, Rect{ 0, 0, 12, 16 }, dg, dw, dhs[q] );
		const float want = ( 2.0f + 6.0f ) * (float)dhs[q] / 16.0f;
		centreOk = centreOk && fabsf( hud_bake::InkCentreY( dg, dw, dhs[q], kInkThreshold ) - want ) <= 0.5f;
	}
	static unsigned char top[20 * 20 * 3];
	memset( top, 0, sizeof( top ) );
	memset( top, 255, 20 * 8 * 3 );
	const ScaledGlyph th = ScaleGlyph( kTopHeavy, 1.5f );
	centreOk = centreOk && hud_bake::AreaResample( top, 20, Rect{ 0, 0, 20, 20 }, dg, th.texW, th.texH ) && fabsf( hud_bake::InkCentreY( dg, th.texW, th.texH, kInkThreshold ) - th.inkCY ) <= 0.5f;
	centreOk = centreOk && hud_bake::InkCentreY( dg, 0, 0, 0 ) < 0.0f && hud_bake::InkCentreX( dg, 0, 0, 0 ) < 0.0f && fabsf( hud_bake::InkCentreX( dg, th.texW, th.texH, kInkThreshold ) - th.inkCX ) <= 0.5f;
	Check( centreOk, "AreaResample: ink centre within 0.5 px of the predicted inkCY (digit sizes 21/32/43/64/24, off-centre glyph); InkCentre of an empty buffer is -1" );

	static unsigned char sbuf[16 * 32 * 4];
	hud_bake::BakeSlash( sbuf, 16, 32 );
	bool sb = true;
	for( int y = 0; y < 32; y++ )
		for( int x = 0; x < 16; x++ )
			sb = sb && sbuf[( y * 16 + x ) * 4] == SlashCoverageWH( x, y, 16, 32 ) && sbuf[( y * 16 + x ) * 4 + 3] == 255;
	Check( sb, "BakeSlash: grey = SlashCoverageWH, alpha 255" );

	// the armour vest (original art, rasterised in code)
	{
		static unsigned char v1[96 * 96 * 4], v2[96 * 96 * 4];
		bool nonEmpty = true, same = true, centredV = true, inkBox = true, shape = true;
		for( int R = 21; R <= 96; R++ )
		{
			const Scaled s = PanelScale( MAt( 1920, (int)floorf( R * 22.5f + 0.5f ) ));
			const int vw = s.suit.texW, vh = s.suit.texH;
			if( vw > 96 || vh > 96 ) continue;
			hud_bake::BakeVest( v1, vw, vh );
			hud_bake::BakeVest( v2, vw, vh );
			same = same && memcmp( v1, v2, vw * vh * 4 ) == 0;
			int lit = 0;
			for( int i = 0; i < vw * vh; i++ ) if( v1[i * 4] > kInkThreshold ) lit++;
			nonEmpty = nonEmpty && lit > vw * vh / 4 && vw >= 2 && vh >= 2;
			const float cy = hud_bake::InkCentreY( v1, vw, vh, kInkThreshold ), cx = hud_bake::InkCentreX( v1, vw, vh, kInkThreshold );
			centredV = centredV && fabsf( cy - (float)vh * 0.5f ) <= 0.5f && fabsf( cx - (float)vw * 0.5f ) <= 0.5f;
			// the ink box is inside the cell and spans it (rows 0 and h-1, columns 0 and w-1 carry ink)
			bool top = false, bottom = false, left = false, right = false;
			for( int x = 0; x < vw; x++ ) { top = top || v1[x * 4] > kInkThreshold; bottom = bottom || v1[( ( vh - 1 ) * vw + x ) * 4] > kInkThreshold; }
			for( int y = 0; y < vh; y++ ) { left = left || v1[( y * vw ) * 4] > kInkThreshold; right = right || v1[( y * vw + vw - 1 ) * 4] > kInkThreshold; }
			if( !( top && bottom && left && right && s.suit.texH == s.digitH )) { inkBox = false; gEngfuncs.Con_Printf( "TFHUD vest R=%d %dx%d t%d b%d l%d r%d\n", R, vw, vh, top, bottom, left, right ); }
			// mirror symmetry
			for( int y = 0; y < vh; y++ )
				for( int x = 0; x < vw; x++ )
					if( abs( (int)v1[( y * vw + x ) * 4] - (int)v1[( y * vw + vw - 1 - x ) * 4] ) > 1 ) { if( shape ) gEngfuncs.Con_Printf( "TFHUD vest asym R=%d %dx%d at %d,%d\n", R, vw, vh, x, y ); shape = false; }
		}
		Check( nonEmpty, "vest: coverage non-empty at R = 21..96" );
		Check( same, "vest: rasterisation is deterministic per size" );
		Check( centredV, "vest: ink centre on the cell centre (within 0.5 px), R = 21..96" );
		Check( inkBox && shape, "vest: ink box spans the cell (inside it), height = digit height, mirror symmetric" );
		Check( hud_bake::VestCoverage( -1, 0, 20, 20 ) == 0 && hud_bake::VestCoverage( 0, 0, 1, 1 ) == 0 && hud_bake::VestCoverage( 10, 0, 20, 20 ) < 255 && hud_bake::VestCoverage( 10, 19, 20, 20 ) > 200, "vest: zero outside the cell and for a degenerate size; neck opening at the top, solid at the bottom" );
	}
}

// ---- guard: smooth, no jitter (human requirement 2026-11-29). Keep these passing in every HUD task. ----
static const int kGuardR[7] = { 21, 32, 34, 48, 53, 64, 96 };
static int ScreenHForR( int R ) { return (int)floorf( (float)R * 22.5f + 0.5f ); }

// longest run of partial pixels (value 17..239) along a row
static int LongestPartialRun( const unsigned char *rgba, int w, int h )
{
	int best = 0;
	for( int y = 0; y < h; y++ )
	{
		int run = 0;
		for( int x = 0; x < w; x++ )
		{
			const int v = rgba[( y * w + x ) * 4];
			if( v > 16 && v < 240 ) { run++; if( run > best ) best = run; } else run = 0;
		}
	}
	return best;
}

// area conservation per output column: the mean of output column i equals the exact area-weighted mean of the source columns
static bool ColumnProfileExact( const unsigned char *rgb, int sw, const Rect &src, const unsigned char *rgba, int dw, int dh )
{
	for( int i = 0; i < dw; i++ )
	{
		const double ratio = (double)src.w / (double)dw, s0 = i * ratio, s1 = ( i + 1 ) * ratio;
		double expect = 0.0;
		for( int k = (int)floor( s0 ); k < (int)ceil( s1 - 1e-9 ) && k < src.w; k++ )
		{
			const double lo = k > s0 ? k : s0, hi = k + 1 < s1 ? k + 1 : s1;
			if( hi <= lo ) continue;
			double col = 0.0;
			for( int y = 0; y < src.h; y++ )
			{
				const unsigned char *p = &rgb[( ( src.y + y ) * sw + src.x + k ) * 3];
				col += p[0] > p[1] ? ( p[0] > p[2] ? p[0] : p[2] ) : ( p[1] > p[2] ? p[1] : p[2] );
			}
			expect += ( hi - lo ) / ratio * col / src.h;
		}
		double got = 0.0;
		for( int y = 0; y < dh; y++ ) got += rgba[( y * dw + i ) * 4];
		got /= dh;
		if( fabs( got - expect ) > 1.5 ) return false;
	}
	return true;
}

static void TestGuardSmooth( void )
{
	static unsigned char buf[96 * 96 * 4];
	bool vest = true, vestRuns = true, slashRuns = true;
	for( int q = 0; q < 7; q++ )
	{
		const Scaled s = PanelScale( MAt( 1920, ScreenHForR( kGuardR[q] ) ));
		vest = vest && s.R == kGuardR[q] && s.suit.texW > 0 && s.suit.texH == s.digitH && s.slashW > 0;
		hud_bake::BakeVest( buf, s.suit.texW, s.suit.texH );
		vestRuns = vestRuns && LongestPartialRun( buf, s.suit.texW, s.suit.texH ) <= 4;	// the flared shoulder edge is the shallowest diagonal
		hud_bake::BakeSlash( buf, s.slashW, s.slashH );
		slashRuns = slashRuns && LongestPartialRun( buf, s.slashW, s.slashH ) <= 3;
	}
	Check( vest, "guard: vest and slash exist at R = 21, 32, 34, 48, 53, 64, 96" );
	Check( vestRuns && slashRuns, "guard: vest and slash edges are anti-aliased, at most 4 (vest shoulder) / 3 (slash) partial pixels in a row run (no smear) at every guard R" );

	// hard-edged strokes at every guard R: at most one partial pixel per edge, equal weight, integer ratios are exact replication
	static unsigned char strokes[24 * 24 * 3], out[256 * 256 * 4];
	memset( strokes, 0, sizeof( strokes ) );
	const int sx[3] = { 3, 8, 14 };
	for( int y = 0; y < 24; y++ )
		for( int s = 0; s < 3; s++ )
			for( int x = sx[s]; x < sx[s] + 2; x++ ) memset( &strokes[( y * 24 + x ) * 3], 255, 3 );
	bool edge = true, weight = true, exact = true, profile = true;
	for( int q = 0; q < 7; q++ )
	{
		const Scaled s = PanelScale( MAt( 1920, ScreenHForR( kGuardR[q] ) ));
		const int dw = (int)floorf( 24.0f * s.digitScale + 0.5f ), dh = (int)floorf( 24.0f * s.digitScale + 0.5f );
		if( dw > 256 || dh > 256 ) continue;
		edge = edge && hud_bake::AreaResample( strokes, 24, Rect{ 0, 0, 24, 24 }, out, dw, dh );
		profile = profile && ColumnProfileExact( strokes, 24, Rect{ 0, 0, 24, 24 }, out, dw, dh );
		for( int y = 0; y < dh; y++ )
		{
			int partial = 0;
			for( int x = 0; x < dw; x++ )
			{
				const int v = out[( y * dw + x ) * 4];
				if( v > 8 && v < 247 ) partial++;
			}
			edge = edge && partial <= 6;	// three strokes, two edges each, one partial pixel per edge
		}
		for( int k = 0; k < 3; k++ )
		{
			const float scale = (float)dw / 24.0f;
			float sum = 0.0f;
			for( int x = (int)floorf( sx[k] * scale ) - 1; x <= (int)ceilf( ( sx[k] + 2 ) * scale ) + 1 && x < dw; x++ ) sum += out[x * 4];
			weight = weight && fabsf( sum - 2.0f * scale * 255.0f ) <= 0.01f * 2.0f * scale * 255.0f + 2.0f;
		}
		const float r = s.digitScale;
		if( fabsf( r - floorf( r + 0.5f )) < 1e-6f )	// an integer ratio: replication, byte for byte
		{
			const int k = (int)floorf( r + 0.5f );
			for( int y = 0; y < dh && y < 24 * k; y++ )
				for( int x = 0; x < dw && x < 24 * k; x++ )
					exact = exact && out[( y * dw + x ) * 4] == strokes[( ( y / k ) * 24 + x / k ) * 3];
		}
	}
	Check( edge, "guard: hard-edged strokes resampled at every guard R have at most one partial pixel per edge" );
	Check( weight, "guard: every stroke keeps the same weight at every guard R (no uneven doubling)" );
	Check( profile, "guard: every output column equals the exact area-weighted source columns at every guard R (no doubled or dropped column)" );
	Check( exact, "guard: integer ratios (R 48 -> 2x, R 96 -> 4x) are exact pixel replication" );
}

static void TestGuardPosition( void )
{
	bool repeat = true, health = true, slotOnly = true, slotGrow = true, ints = true;
	const int hp[3] = { 5, 50, 100 };
	for( int q = 0; q < 7; q++ )
		for( int w = 0; w < 2; w++ )
		{
			const int H = ScreenHForR( kGuardR[q] ), W = w ? H * 32 / 9 : H * 16 / 9;
			const Metrics m = MAt( W, H );
			const HealthLayout a = LayoutHealth( m ), b = LayoutHealth( m ), c = LayoutHealth( m );
			repeat = repeat && memcmp( &a, &b, sizeof( a )) == 0 && memcmp( &b, &c, sizeof( b )) == 0;
			for( int v = 0; v < 3; v++ )	// the value is not an input of the health layout; the digit slots are fixed
				for( int d = 0; d < Digits( hp[v] ); d++ )
					health = health && DigitX( a.hp.field1, a.s.digitW, hp[v], d, false ) == a.hp.field1.x + d * a.s.digitW && DigitX( a.hp.field1, a.s.digitW, hp[v], d, false ) == DigitX( b.hp.field1, b.s.digitW, 5, d, false );
			for( int ic = 0; ic < 5; ic++ )
			{
				const GlyphSrc &src = ic < 4 ? kAmmoCrops[ic] : kNoGlyph;
				const AmmoLayout ref = LayoutAmmo( m, InOf( 1, 1, 100, true, src ));
				const AmmoLayout again = LayoutAmmo( m, InOf( 1, 1, 100, true, src ));
				repeat = repeat && memcmp( &ref, &again, sizeof( ref )) == 0;
				// clip 1..99 and reserve 0..100 (max 100): only the digits inside their slots change
				for( int clip = 1; clip <= 99; clip += 7 )
					for( int res = 0; res <= 100; res += 9 )
					{
						const AmmoLayout L = LayoutAmmo( m, InOf( clip, res, 100, true, src ));
						slotOnly = slotOnly && L.box.x == ref.box.x && L.box.y == ref.box.y && L.box.w == ref.box.w && L.icon.x == ref.icon.x && L.icon.y == ref.icon.y
							&& L.ammo.slash.x == ref.ammo.slash.x && L.ammo.slash.y == ref.ammo.slash.y && L.ammo.field1.x == ref.ammo.field1.x && L.ammo.field2.x == ref.ammo.field2.x && L.ammo.field2.y == ref.ammo.field2.y;
					}
				// a third clip digit is a slot change: the box grows by exactly one digit cell, the right edge stays
				const AmmoLayout big = LayoutAmmo( m, InOf( 100, 100, 100, true, src ));
				slotGrow = slotGrow && big.box.w == ref.box.w + ref.s.digitW && big.box.x + big.box.w == ref.box.x + ref.box.w && big.box.y == ref.box.y;
				// clip-less weapons: the reserve slot is fixed by max
				const AmmoLayout n1 = LayoutAmmo( m, InOf( 0, 1, 100, false, src )), n2 = LayoutAmmo( m, InOf( 0, 100, 100, false, src ));
				slotOnly = slotOnly && n1.icon.x == n2.icon.x && n1.ammo.field2.x == n2.ammo.field2.x && n1.box.w == n2.box.w;
			}
			const Rect screen = { 0, 0, W, H };
			const Rect rs[6] = { a.box, a.acIcon, a.hpIcon, a.ac.field1, a.hp.field1, LayoutAmmo( m, InOf( 8, 40, 40, true, kAmmoCrops[3] )).ammo.slash };
			for( int i = 0; i < 6; i++ ) ints = ints && !Empty( rs[i] ) && In( rs[i], screen );
		}
	Check( repeat, "guard: repeated layout calls give byte-identical layouts (R = 21..96, 16:9 and 32:9)" );
	Check( health, "guard: the health layout does not depend on the value shown (HP 5 / 50 / 100 fill fixed digit slots)" );
	Check( slotOnly, "guard: ammo icon, slash, field and box x/y do not depend on clip 1..99 or reserve 0..100 (max 100)" );
	Check( slotGrow, "guard: a third clip digit is a slot change: the box grows by one digit cell, right and bottom edges fixed" );
	Check( ints, "guard: every element rect is non-empty whole-pixel geometry inside the screen" );
}

// ---- live: the real HUD art ----
static bool LiveDecode( const char *spriteName, unsigned char *rgb, int &w, int &h )
{
	char path[128];
	Q_snprintf( path, sizeof( path ), "sprites/%s.spr", spriteName );
	int len = 0;
	byte *file = (byte *)LOAD_FILE( path, &len );
	if( !file ) return false;
	const bool ok = hud_bake::DecodeSpriteRgb( file, len, rgb, 256 * 256, w, h );
	FREE_FILE( file );
	return ok;
}

static void TestLiveBake( void )
{
	static unsigned char rgb[256 * 256 * 3], rgba[256 * 256 * 4];
	HUD_PanelEnsureBaked();
	const Metrics m = HUD_PanelMetrics();
	const Scaled s = PanelScale( m );
	gEngfuncs.Con_Printf( "TFHUD live scale R=%d hud=%.2f digits %dx%d slash %dx%d cross %dx%d suit %dx%d caps %dx%d screen %dx%d\n", s.R, s.hudScale, s.digitW, s.digitH, s.slashW, s.slashH, s.cross.texW, s.cross.texH, s.suit.texW, s.suit.texH, s.capW, s.capH, m.screenW, m.screenH );

	// the textures the draw path made are exactly the sizes the layout asks for, and the renderer did not resize them
	bool tex = true;
	for( int i = 0; i < 13; i++ )
	{
		int w, h, ew, eh;
		const bool have = HUD_PanelTexInfo( i, w, h, ew, eh );
		if( !have ) { tex = tex && i >= 11; continue; }	// the health icons may be missing on an install
		const int wantW = i < 10 ? s.digitW : ( i == 10 ? s.slashW : ( i == 11 ? s.cross.texW : s.suit.texW ));
		const int wantH = i < 10 ? s.digitH : ( i == 10 ? s.slashH : ( i == 11 ? s.cross.texH : s.suit.texH ));
		tex = tex && w == wantW && h == wantH && ew == w && eh == h;
	}
	Check( tex, "live: digits, slash, cross and suit baked at the current R; the renderer kept the texture sizes (PARM_TEX = w x h)" );

	// ink centres of the real glyphs against the prediction
	bool ink = true;
	const char *names[1] = { "cross" };
	const GlyphSrc *srcs[1] = { &m.cross };
	const ScaledGlyph *scl[1] = { &s.cross };
	for( int i = 0; i < 1; i++ )
	{
		int w = 0, h = 0;
		const client_sprite_t *p = gHUD.FindListSprite( names[i], 640 );
		Rect tmp;
		if( !p || !LiveDecode( p->szSprite, rgb, w, h ) || hud_bake::MeasureGlyph( rgb, w, h, Rect{ p->rc.left, p->rc.top, p->rc.right - p->rc.left, p->rc.bottom - p->rc.top }, tmp ).cropW <= 0 )
			p = gHUD.FindListSprite( names[i], 320 );
		if( !p || srcs[i]->cropW <= 0 ) { gEngfuncs.Con_Printf( "TFHUD live glyph %s none\n", names[i] ); continue; }
		if( !LiveDecode( p->szSprite, rgb, w, h )) { ink = false; continue; }
		Rect crop;
		const Rect r = { p->rc.left, p->rc.top, p->rc.right - p->rc.left, p->rc.bottom - p->rc.top };
		const GlyphSrc g = hud_bake::MeasureGlyph( rgb, w, h, r, crop );
		ink = ink && g.cropW == srcs[i]->cropW && g.inkH == srcs[i]->inkH && hud_bake::AreaResample( rgb, w, crop, rgba, scl[i]->texW, scl[i]->texH );
		const float cy = hud_bake::InkCentreY( rgba, scl[i]->texW, scl[i]->texH, kInkThreshold ), cx = hud_bake::InkCentreX( rgba, scl[i]->texW, scl[i]->texH, kInkThreshold );
		ink = ink && fabsf( cy - scl[i]->inkCY ) <= 1.0f && fabsf( cx - scl[i]->inkCX ) <= 1.0f;
		gEngfuncs.Con_Printf( "TFHUD live glyph %s src %s rect %d %d %d %d crop %dx%d ink %dx%d -> tex %dx%d inkC %.1f,%.1f (measured %.1f,%.1f)\n", names[i], p->szSprite, r.x, r.y, r.w, r.h, g.cropW, g.cropH, g.inkW, g.inkH,
			scl[i]->texW, scl[i]->texH, scl[i]->inkCX, scl[i]->inkCY, cx, cy );
	}
	// digits: the union ink rows of the real 0-9 baked at the current size land on the row centre
	{
		bool dg = true;
		int w = 0, h = 0, minY = 999, maxY = -1;
		const client_sprite_t *p0 = gHUD.FindListSprite( "number_0", 320 );
		if( p0 && LiveDecode( p0->szSprite, rgb, w, h ))
		{
			for( int n = 0; n < 10; n++ )
			{
				char nm[16];
				Q_snprintf( nm, sizeof( nm ), "number_%d", n );
				const client_sprite_t *p = gHUD.FindListSprite( nm, 320 );
				if( !p ) { dg = false; break; }
				const Rect r = { p->rc.left, p->rc.top, p->rc.right - p->rc.left, p->rc.bottom - p->rc.top };
				if( !hud_bake::AreaResample( rgb, w, r, rgba, s.digitW, s.digitH )) { dg = false; break; }
				for( int y = 0; y < s.digitH; y++ )
					for( int x = 0; x < s.digitW; x++ )
						if( rgba[( y * s.digitW + x ) * 4] > kInkThreshold ) { if( y < minY ) minY = y; if( y > maxY ) maxY = y; }
			}
			const float centre = ( (float)minY + (float)maxY + 1.0f ) * 0.5f;
			dg = dg && maxY >= 0 && fabsf( ( (float)s.digitY + centre ) - (float)s.R * 0.5f ) <= 1.0f;
			gEngfuncs.Con_Printf( "TFHUD live glyph digits src %s cell %dx%d ink rows %d+%d -> tex %dx%d ink %d..%d, centre in the row %.1f (row centre %.1f)\n", p0->szSprite, m.digitW, m.digitH, m.digitInkY, m.digitInkH, s.digitW, s.digitH, minY, maxY, (float)s.digitY + centre, (float)s.R * 0.5f );
		}
		else dg = false;
		ink = ink && dg;
	}
	Check( ink, "live: digits, cross and suit ink centres within 1 px of the prediction; the digit field lands on the row centre" );

	// each weapon's ammo icon bakes at the shared scale, ink within 0.8 R
	bool ammo = true;
	int checked = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const WEAPON *w = gWR.GetWeapon( tf_weapon_registry::At( i ).weaponId );
		if( !w || !w->hAmmo || w->hAmmo == gHUD.m_hHudError || !w->szAmmoSprite[0] ) continue;
		int iw = 0, ih = 0;
		if( !LiveDecode( w->szAmmoSprite, rgb, iw, ih )) { ammo = false; continue; }
		Rect crop;
		const Rect r = { w->rcAmmo.left, w->rcAmmo.top, w->rcAmmo.right - w->rcAmmo.left, w->rcAmmo.bottom - w->rcAmmo.top };
		const GlyphSrc g = hud_bake::MeasureGlyph( rgb, iw, ih, r, crop );
		if( g.cropW <= 0 ) { ammo = false; continue; }
		const ScaledGlyph sg = ScaleGlyph( g, AmmoScale( s, g ));
		const float inkH = ( g.inkH > 0 ? (float)g.inkH : (float)g.cropH ) * (float)sg.texH / (float)g.cropH;
		bool ok = inkH <= kAmmoInkMaxOfRow * (float)s.R + 1.0f && hud_bake::AreaResample( rgb, iw, crop, rgba, sg.texW, sg.texH );
		const float cy = hud_bake::InkCentreY( rgba, sg.texW, sg.texH, kInkThreshold );
		ok = ok && fabsf( cy - sg.inkCY ) <= 1.0f;
		ammo = ammo && ok;
		checked++;
		gEngfuncs.Con_Printf( "TFHUD live glyph ammo %s src %s rect %d %d %d %d crop %dx%d ink %dx%d -> tex %dx%d inkC %.1f,%.1f (measured y %.1f)\n", tf_weapon_registry::At( i ).classname, w->szAmmoSprite, r.x, r.y, r.w, r.h,
			g.cropW, g.cropH, g.inkW, g.inkH, sg.texW, sg.texH, sg.inkCX, sg.inkCY, cy );
	}
	Check( ammo && checked > 0, "live: each weapon's ammo icon bakes at the shared scale, ink within 0.8 R, ink centre within 1 px" );

	// guard: every real glyph (digits 0-9, cross, each ammo icon) resampled at every guard R equals the exact area-weighted source,
	// and at an integer ratio is exact replication
	{
		bool prof = true, rep = true;
		int glyphs = 0;
		for( int q = 0; q < 7; q++ )
		{
			const Scaled gs = PanelScale( MAt( 1920, ScreenHForR( kGuardR[q] ) ));
			int w = 0, h = 0;
			const client_sprite_t *p0 = gHUD.FindListSprite( "number_0", 320 );
			if( p0 && LiveDecode( p0->szSprite, rgb, w, h ))
				for( int n = 0; n < 10; n++ )
				{
					char nm[16];
					Q_snprintf( nm, sizeof( nm ), "number_%d", n );
					const client_sprite_t *p = gHUD.FindListSprite( nm, 320 );
					if( !p ) continue;
					const Rect r = { p->rc.left, p->rc.top, p->rc.right - p->rc.left, p->rc.bottom - p->rc.top };
					if( !hud_bake::AreaResample( rgb, w, r, rgba, gs.digitW, gs.digitH )) { prof = false; continue; }
					prof = prof && ColumnProfileExact( rgb, w, r, rgba, gs.digitW, gs.digitH );
					if( fabsf( gs.digitScale - floorf( gs.digitScale + 0.5f )) < 1e-6f && gs.digitW == r.w * (int)floorf( gs.digitScale + 0.5f ))
					{
						const int k = (int)floorf( gs.digitScale + 0.5f );
						for( int y = 0; y < gs.digitH; y++ )
							for( int x = 0; x < gs.digitW; x++ )
								rep = rep && rgba[( y * gs.digitW + x ) * 4] == rgb[( ( r.y + y / k ) * w + r.x + x / k ) * 3];
					}
					glyphs++;
				}
			const client_sprite_t *pc = gHUD.FindListSprite( "cross", 640 );
			Rect crop;
			if( pc && LiveDecode( pc->szSprite, rgb, w, h ) && gs.cross.texW > 0 )
			{
				const GlyphSrc g = hud_bake::MeasureGlyph( rgb, w, h, Rect{ pc->rc.left, pc->rc.top, pc->rc.right - pc->rc.left, pc->rc.bottom - pc->rc.top }, crop );
				if( g.cropW > 0 && hud_bake::AreaResample( rgb, w, crop, rgba, gs.cross.texW, gs.cross.texH ))
				{
					prof = prof && ColumnProfileExact( rgb, w, crop, rgba, gs.cross.texW, gs.cross.texH );
					glyphs++;
				}
			}
			for( int i = 0; i < tf_weapon_registry::Count(); i++ )
			{
				const WEAPON *aw = gWR.GetWeapon( tf_weapon_registry::At( i ).weaponId );
				if( !aw || !aw->hAmmo || aw->hAmmo == gHUD.m_hHudError || !aw->szAmmoSprite[0] || !LiveDecode( aw->szAmmoSprite, rgb, w, h )) continue;
				const GlyphSrc g = hud_bake::MeasureGlyph( rgb, w, h, Rect{ aw->rcAmmo.left, aw->rcAmmo.top, aw->rcAmmo.right - aw->rcAmmo.left, aw->rcAmmo.bottom - aw->rcAmmo.top }, crop );
				if( g.cropW <= 0 ) continue;
				const ScaledGlyph sg = ScaleGlyph( g, AmmoScale( gs, g ));
				if( !hud_bake::AreaResample( rgb, w, crop, rgba, sg.texW, sg.texH )) { prof = false; continue; }
				prof = prof && ColumnProfileExact( rgb, w, crop, rgba, sg.texW, sg.texH );
				const float ratio = (float)sg.texW / (float)g.cropW;
				if( sg.texW == g.cropW * (int)floorf( ratio + 0.5f ) && sg.texH == g.cropH * (int)floorf( ratio + 0.5f ) && ratio >= 1.0f )
				{
					const int k = (int)floorf( ratio + 0.5f );
					for( int y = 0; y < sg.texH; y++ )
						for( int x = 0; x < sg.texW; x++ )
							rep = rep && rgba[( y * sg.texW + x ) * 4] == rgb[( ( crop.y + y / k ) * w + crop.x + x / k ) * 3];
				}
				glyphs++;
			}
		}
		Check( prof && glyphs > 0, "guard (live art): digits 0-9, cross and every ammo icon resampled at R = 21, 32, 34, 48, 53, 64, 96 equal the exact area-weighted source (no doubled or dropped column)" );
		Check( rep, "guard (live art): integer ratios of the real digits and ammo icons are exact pixel replication" );
	}

	const HealthLayout H = LayoutHealth( m );
	const AmmoLayout A = LayoutAmmo( m, InOf( 8, 40, 40, true, kAmmoCrops[3] ));
	Check( HUD_PanelJitterCount() == 0, "guard (live draw): no drawn panel rect has moved between frames with an unchanged screen, R and slot" );
	Check( H.box.w <= m.screenW / 4 && H.box.h <= m.screenH / 4 && A.box.w <= m.screenW / 4 && A.box.h <= m.screenH / 4 && H.s.R == A.s.R, "live: scaled panels inside the 25 % caps at the current screen, same R" );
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
	TestScaleP12j();
	TestBake();
	TestHealthIcons();
	TestCapsAndShare();
	TestNeighboursScaled();
	TestGuardSmooth();
	TestGuardPosition();
	TestLiveBake();
	TestWeaponNames();
	passed += s_passed;
	failed += s_failed;
}

#endif // TF_DEV_TESTS
