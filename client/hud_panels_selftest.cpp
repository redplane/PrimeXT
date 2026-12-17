/*
hud_panels_selftest.cpp - panel checks of tf_hud_selftest (Tactical Force P12f, rewritten for P12k)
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
#include "hud_box_log.h"
#include "tf_debug_cvars.h"
#include "hud_glyph_bake.h"
#include "minimap_markers.h"
#include "ammohistory.h"
#include "weapons/tf_weapon_registry.h"
#include "weapon_context.h"
#include "weapons/hk_usp.h"
#include "weapons/aug_a1.h"
#include "weapons/ar10.h"
#include "weapons/xm1014.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/tf_dev_meter.h"
#include "tf_score_panel.h"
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
static bool Overlap( const Rect &a, const Rect &b )
{
	return !Empty( a ) && !Empty( b ) && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
// the centre of r is within 1 px of the centre of the strip (compared in half pixels)
static bool CentredY( const Rect &r, const Rect &strip )
{
	const int d = ( 2 * r.y + r.h ) - ( 2 * strip.y + strip.h );
	return d >= -2 && d <= 2;
}

// the resolutions of the human requirement (P12k) plus the human's own 1920x1200 and a few odd ones
struct Res { int w, h; };
static const Res kRes[] = { { 1280, 720 }, { 1920, 1080 }, { 1920, 1200 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 }, { 1366, 768 }, { 1024, 768 }, { 800, 600 }, { 1600, 900 } };
static const int kResN = (int)( sizeof( kRes ) / sizeof( kRes[0] ));
static const int kBoxExpect[6][4] = { { 1280, 720, 128, 72 }, { 1920, 1080, 192, 108 }, { 1920, 1200, 192, 120 }, { 2560, 1440, 256, 144 }, { 3440, 1440, 344, 144 }, { 3840, 2160, 384, 216 } };

static Metrics MAt( int w, int h, float hud = 1.0f ) { Metrics m = { w, h, hud }; return m; }
static const GlyphSrc kAmmoCrops[4] = { { 21, 15, 0, 0, 0, 0 }, { 8, 21, 0, 0, 0, 0 }, { 22, 23, 0, 0, 0, 0 }, { 22, 22, 0, 0, 0, 0 } };	// USP, Colt, AWP, M3
static AmmoInput InOf( int clip, int reserve, int maxReserve, bool hasClip, const GlyphSrc &icon )
{
	AmmoInput in = { clip, reserve, maxReserve, hasClip, icon.cropW, icon.cropH, icon.inkX, icon.inkY, icon.inkW, icon.inkH };
	return in;
}

static void TestScaleRules( void )
{
	Check( Margin( 720 ) == 11 && Margin( 1080 ) == 16 && Margin( 1440 ) == 21 && Margin( 0 ) == 2 && Margin( -5 ) == 2, "Margin 720/1080/1440/0/-5 -> 11/16/21/2/2" );
	Check( RowPad( 720 ) == 3 && RowPad( 1080 ) == 4 && RowPad( 1440 ) == 5 && RowPad( 0 ) == 2, "RowPad 720/1080/1440/0 -> 3/4/5/2" );
	Check( LabelScale( 12 ) == 1 && LabelScale( 16 ) == 1 && LabelScale( 24 ) == 2 && LabelScale( 0 ) == 1, "LabelScale 12/16/24/0 -> 1/1/2/1" );
	Check( DisplayValue( -5 ) == 0 && DisplayValue( 0 ) == 0 && DisplayValue( 999 ) == 999 && DisplayValue( 1000 ) == 1000 && DisplayValue( 1001 ) == 1000 && DisplayValue( 99999 ) == 1000, "DisplayValue -5/0/999/1000/1001/99999 -> 0/0/999/1000/1000/1000 (P12k: 1000 is shown, not clamped to 999)" );
	Check( DisplayClip( -1 ) == 0 && DisplayClip( 999 ) == 999 && DisplayClip( 1000 ) == 999, "DisplayClip -1/999/1000 -> 0/999/999" );
	Check( Digits( 0 ) == 1 && Digits( 9 ) == 1 && Digits( 10 ) == 2 && Digits( 99 ) == 2 && Digits( 100 ) == 3 && Digits( 999 ) == 3 && Digits( 1000 ) == 4 && Digits( 5000 ) == 4, "Digits 0/9/10/99/100/999/1000/5000 -> 1/1/2/2/3/3/4/4" );
	const Rect f = { 100, 0, 90, 30 };
	Check( DigitX( f, 30, 7, 0, false ) == 100 && DigitX( f, 30, 42, 1, false ) == 130 && DigitX( f, 30, 7, 0, true ) == 160 && DigitX( f, 30, 42, 0, true ) == 130, "DigitX left and right aligned" );
	Check( AmmoIsEmpty( true, 0, 0 ) && AmmoIsEmpty( false, 5, 0 ) && !AmmoIsEmpty( true, 0, 1 ) && !AmmoIsEmpty( true, 3, 0 ), "AmmoIsEmpty" );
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
			if( sc == 2 ) thick = thick && t >= 2.6f && t <= 3.2f;
		}
		range = range && SlashCoverage( -1, 0, sc ) == 0 && SlashCoverage( w, 0, sc ) == 0 && SlashCoverage( 0, h, sc ) == 0;
	}
	Check( range, "slash coverage 0..255, zero outside the cell" );
	Check( sym, "slash coverage is point-symmetric" );
	Check( rows, "slash has ink in every row (no gaps)" );
	Check( smooth, "slash centre moves less than half a cell scale per row, never back (old stairs jumped 2 px)" );
	Check( thick, "slash is 2.6 to 3.2 px thick at scale 2 (0.18 h, matches the bold digit stroke)" );
}

// ---- P12k: the boxes are 10 % x 10 % of the screen ----
static void TestBoxes( void )
{
	bool exact = true;
	for( int i = 0; i < 6; i++ )
	{
		const Metrics m = MAt( kBoxExpect[i][0], kBoxExpect[i][1] );
		const HealthLayout H = LayoutHealth( m );
		const AmmoLayout A = LayoutAmmo( m, InOf( 12, 60, 100, true, kAmmoCrops[0] ));
		exact = exact && H.box.w == kBoxExpect[i][2] && H.box.h == kBoxExpect[i][3] && A.box.w == kBoxExpect[i][2] && A.box.h == kBoxExpect[i][3] - kBoxExpect[i][3] / 2;
	}
	Check( exact, "boxes at 1280x720 / 1920x1080 / 1920x1200 / 2560x1440 / 3440x1440 / 3840x2160 are 128x72 / 192x108 / 192x120 / 256x144 / 344x144 / 384x216 wide, health that high and ammo one HP row (36 / 54 / 60 / 72 / 72 / 108) high" );

	bool rule = true, corners = true, inside = true, apart = true, health = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const HealthLayout H = LayoutHealth( m );
		const AmmoLayout A = LayoutAmmo( m, InOf( 12, 60, 100, true, kAmmoCrops[i % 4] ));
		const int bw = (int)floorf( 0.1f * kRes[i].w + 0.5f ), bh = (int)floorf( 0.1f * kRes[i].h + 0.5f ), M = Margin( kRes[i].h );
		rule = rule && H.box.w == bw && H.box.h == bh && A.box.w == bw && A.box.h == bh - bh / 2 && BoxW( kRes[i].w ) == bw && BoxH( kRes[i].h ) == bh;
		corners = corners && H.box.x == M && H.box.y + H.box.h == kRes[i].h - M && A.box.x + A.box.w == kRes[i].w - M && A.box.y + A.box.h == kRes[i].h - M;
		const Rect screen = { 0, 0, kRes[i].w, kRes[i].h };
		inside = inside && In( H.box, screen ) && In( A.box, screen );
		apart = apart && !Overlap( H.box, A.box );
		health = health && H.acStrip.h + H.hpStrip.h == H.box.h && H.acStrip.y == H.box.y && H.hpStrip.y == H.box.y + H.acStrip.h;
	}
	Check( rule, "every box is exactly round(0.10 W) x round(0.10 H) at all ten test resolutions" );
	Check( corners, "health box at the bottom-left corner margin, ammo box at the bottom-right, bottoms aligned" );
	Check( inside && apart, "both boxes inside the screen and apart from each other at every resolution" );
	Check( health, "the two health rows partition the box" );

	// the box does not depend on the hud scale, the content does not change with it either
	const HealthLayout a = LayoutHealth( MAt( 1920, 1080, 1.0f )), b = LayoutHealth( MAt( 1920, 1080, 2.0f ));
	Check( memcmp( &a, &b, sizeof( a )) == 0, "layout does not depend on hudScale (real pixels)" );
}

static void TestHealthLayout( void )
{
	bool inBox = true, centredY = true, sameCol = true, sameField = true, fillsRow = true, centredX = true, noOverlap = true, even = true, ints = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const HealthLayout L = LayoutHealth( m );
		const Rect *parts[4] = { &L.acIcon, &L.hpIcon, &L.acField, &L.hpField };
		for( int q = 0; q < 4; q++ ) inBox = inBox && In( *parts[q], L.box ) && !Empty( *parts[q] );
		noOverlap = noOverlap && !Overlap( L.acIcon, L.acField ) && !Overlap( L.hpIcon, L.hpField ) && !Overlap( L.acStrip, L.hpStrip );
		// icons and numbers are ink-centred in their row: the ink of every glyph fills its whole cell (checked by TestBakeDigits)
		centredY = centredY && CentredY( L.acIcon, L.acStrip ) && CentredY( L.hpIcon, L.hpStrip ) && CentredY( L.acField, L.acStrip ) && CentredY( L.hpField, L.hpStrip );
		const int cAc = 2 * L.acIcon.x + L.acIcon.w, cHp = 2 * L.hpIcon.x + L.hpIcon.w;
		sameCol = sameCol && abs( cAc - cHp ) <= 2;
		sameField = sameField && L.acField.x == L.hpField.x && L.acField.w == kHealthCells * L.digitW && L.acField.h == L.digitH;
		// digits fill the row well (at least 45 % of the row, at most 75 %) unless the width forces them smaller (never on a 16:9..21:9 screen)
		fillsRow = fillsRow && ( kRes[i].w * 100 < 150 * kRes[i].h || L.digitH * 100 >= 45 * L.acStrip.h ) && L.digitH * 100 <= 75 * L.acStrip.h;
		const int left = L.hpIcon.x - L.box.x, right = L.box.x + L.box.w - ( L.acField.x + L.acField.w );
		centredX = centredX && abs( left - right ) <= 2 && left >= 2;
		even = even && abs( L.acStrip.h - L.hpStrip.h ) <= 1;
		ints = ints && L.digitW >= 2 && L.digitH >= 6 && L.radius >= 2;
	}
	Check( inBox, "health: icons and number fields are inside the box" );
	Check( noOverlap, "health: icon and number of a row do not overlap, rows do not overlap" );
	Check( centredY, "health: vest, cross and both numbers are vertically centred in their row (within 1 px)" );
	Check( sameCol && sameField, "health: vest and cross share one column (within 1 px), both numbers start at the same x" );
	Check( fillsRow, "health: digit height is 45..75 % of the row height (screens 3:2 and wider)" );
	Check( centredX, "health: the content is centred horizontally in the box (left and right slack within 2 px)" );
	Check( even && ints, "health: rows differ by at most 1 px, sizes are positive integers" );

	// wide screens: the box grows, the digits are chosen from the HEIGHT, so 3440x1440 has the digits of 2560x1440 and more slack on the sides
	const HealthLayout a = LayoutHealth( MAt( 2560, 1440 )), b = LayoutHealth( MAt( 3440, 1440 ));
	Check( b.digitH >= a.digitH && b.box.w > a.box.w && b.acIcon.x - b.box.x > a.acIcon.x - a.box.x, "health: ultra-wide (3440x1440) has digits at least as big as 2560x1440 and centres the content in the wider box" );
}

static void TestAmmoLayout( void )
{
	bool inBox = true, centredY = true, centredX = true, apart = true, worst = true, shape = true, fills = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		for( int w = 0; w < 4; w++ )
		{
			const AmmoLayout L = LayoutAmmo( m, InOf( 12, 60, 100, true, kAmmoCrops[w] ));
			const Rect *parts[4] = { &L.icon, &L.clip, &L.slash, &L.reserve };
			for( int q = 0; q < 4; q++ ) inBox = inBox && In( *parts[q], L.box ) && !Empty( *parts[q] );
			apart = apart && !Overlap( L.icon, L.clip ) && !Overlap( L.clip, L.slash ) && !Overlap( L.slash, L.reserve ) && !Overlap( L.icon, L.reserve );
			centredY = centredY && CentredY( L.clip, L.box ) && CentredY( L.slash, L.box ) && CentredY( L.reserve, L.box );
			// icon: the ink centre of the scaled glyph sits within 1 px of the box centre
			const ScaledGlyph sg = ScaleGlyph( kAmmoCrops[w], (float)L.icon.h / (float)kAmmoCrops[w].cropH );
			centredY = centredY && fabsf( (float)L.icon.y + sg.inkCY - ( (float)L.box.y + (float)L.box.h * 0.5f )) <= 1.0f;
			const int left = L.iconSlot.x - L.box.x, right = L.box.x + L.box.w - ( L.reserve.x + L.reserve.w );
			centredY = centredY && In( L.icon, L.iconSlot ) && abs( ( 2 * L.icon.x + L.icon.w ) - ( 2 * L.iconSlot.x + L.iconSlot.w )) <= 2;
			centredX = centredX && abs( left - right ) <= 2;
			shape = shape && L.slash.h == L.digitH && L.clip.w == L.clipCells * L.digitW && L.reserve.w == L.reserveCells * L.digitW;
		}
		// worst case 3 digits / 3 digits with the widest icon fits with at least 2 px of padding on both sides
		const AmmoLayout W = LayoutAmmo( m, InOf( 999, 1000, 1000, true, kAmmoCrops[3] ));
		worst = worst && W.iconSlot.x - W.box.x >= 2 && W.box.x + W.box.w - ( W.reserve.x + W.reserve.w ) >= 2 && W.clipCells == kClipCells && W.reserveCells == kReserveCells;
		worst = worst && AmmoWorstWidth( W.digitH ) + 4 <= W.box.w;
		fills = fills && ( kRes[i].w * 100 < 150 * kRes[i].h || W.digitH * 100 >= 45 * W.box.h ) && W.digitH * 100 <= 75 * W.box.h;
	}
	Check( inBox, "ammo: icon, clip, slash and reserve are inside the box" );
	Check( apart, "ammo: icon, clip, slash and reserve do not overlap" );
	Check( centredY, "ammo: numbers, slash and the icon ink are vertically centred in the box (within 1 px)" );
	Check( centredX, "ammo: the row (icon + numbers) is centred horizontally in the box (within 2 px)" );
	Check( worst, "ammo: the worst case 100 / 999 with the widest icon fits the box width (the digit size shrinks to fit)" );
	Check( fills && shape, "ammo: digit height is 45..75 % of the row (box) height, field widths match the cell counts" );

	// no clip: only the reserve
	const AmmoLayout nc = LayoutAmmo( MAt( 1920, 1080 ), InOf( -1, 30, 30, false, kAmmoCrops[0] ));
	Check( Empty( nc.clip ) && Empty( nc.slash ) && !Empty( nc.reserve ) && nc.clipCells == 0, "ammo without a clip draws the reserve only" );
	// no icon
	const AmmoLayout ni = LayoutAmmo( MAt( 1920, 1080 ), InOf( 12, 60, 100, true, GlyphSrc{ 0, 0, 0, 0, 0, 0 } ));
	Check( Empty( ni.icon ) && !Empty( ni.clip ), "ammo without an icon: no icon rect, numbers still drawn" );
	// 1080: 192x108 box
	const AmmoLayout a1080 = LayoutAmmo( MAt( 1920, 1080 ), InOf( 12, 60, 100, true, kAmmoCrops[3] ));
	Check( Eq( a1080.box, 1712, 1010, 192, 54 ), "ammo box at 1920x1080 is {1712, 1010, 192, 54}: one health row high" );
	const HealthLayout h1080 = LayoutHealth( MAt( 1920, 1080 ));
	Check( Eq( h1080.box, 16, 956, 192, 108 ), "health box at 1920x1080 is {16, 956, 192, 108}" );
}


// human correction (P12k, 2026-11-29): the ammo row is exactly one HP row - same digits, icons, slash height and row metrics
static void TestAmmoEqualsHpRow( void )
{
	bool digits = true, icon = true, height = true, offsets = true, widths = true, bottoms = true, slash = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const HealthLayout H = LayoutHealth( m );
		for( int w = 0; w < 4; w++ )
		{
			const AmmoLayout A = LayoutAmmo( m, InOf( 12, 60, 100, true, kAmmoCrops[w] ));
			digits = digits && A.digitW == H.digitW && A.digitH == H.digitH && A.clip.h == H.hpField.h && A.reserve.h == H.hpField.h;
			icon = icon && A.icon.h <= H.hpIcon.h && A.icon.w <= (int)floorf( kAmmoIconMaxW * H.hpIcon.h + 0.5f ) && ( A.icon.h == H.hpIcon.h || A.icon.w == (int)floorf( kAmmoIconMaxW * H.hpIcon.h + 0.5f ));
			height = height && A.box.h == H.hpStrip.h;
			offsets = offsets && A.clip.y - A.box.y == H.hpField.y - H.hpStrip.y && A.slash.y - A.box.y == H.hpField.y - H.hpStrip.y;
			widths = widths && A.box.w == H.box.w;
			bottoms = bottoms && A.box.y + A.box.h == H.box.y + H.box.h && A.radius == H.radius;
			slash = slash && A.slash.h == H.digitH && A.slashH == H.digitH;
		}
	}
	Check( digits, "ammo digits are the same pixel size as the HP and AC digits at every resolution" );
	Check( icon, "ammo icon ink height is at most the HP cross height (icon height = digit height, wide icons bounded by 1.25 x)" );
	Check( height, "ammo box height equals the HP row height" );
	Check( offsets, "ammo digits and slash sit at the same offset inside the box as the HP digits inside the HP row (same padding)" );
	Check( widths && bottoms, "both panels are 10 % W wide, share the bottom edge and the corner radius" );
	Check( slash, "the slash is as tall as the digits" );
}
// the layout never depends on the value shown, only on the slot (weapon, cell counts, icon size)
static void TestGuardPosition( void )
{
	bool stable = true, valueFree = true, repeat = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const HealthLayout h0 = LayoutHealth( m );
		for( int k = 0; k < 4; k++ )
		{
			const HealthLayout h1 = LayoutHealth( m );
			repeat = repeat && memcmp( &h0, &h1, sizeof( h0 )) == 0;
		}
		const AmmoLayout ref = LayoutAmmo( m, InOf( 0, 0, 1000, true, kAmmoCrops[0] ));
		for( int clip = 0; clip <= 999; clip += 9 )
			for( int res = 0; res <= 1000; res += 25 )
			{
				const AmmoLayout L = LayoutAmmo( m, InOf( clip, res, 1000, true, kAmmoCrops[0] ));
				// 3 clip cells, 4 reserve cells, always: a fixed slot, so nothing may move
				valueFree = valueFree && memcmp( &L, &ref, sizeof( L )) == 0;
			}
		const AmmoLayout t = LayoutAmmo( m, InOf( 999, 1000, 1000, true, kAmmoCrops[3] )), u = LayoutAmmo( m, InOf( 1, 5, 30, true, kAmmoCrops[1] ));
		stable = stable && t.clipCells == kClipCells && t.digitW == ref.digitW && t.clip.x == u.clip.x && t.reserve.x == u.reserve.x && t.slash.x == u.slash.x && t.iconSlot.x == u.iconSlot.x;	// another weapon or icon moves nothing
	}
	Check( repeat, "health layout is byte-identical across repeated calls at every resolution" );
	Check( valueFree, "ammo layout is byte-identical for clip 0..999 and reserve 0..1000 (a fixed slot)" );
	Check( stable, "worst-case values and another weapon icon move no field (same x for clip, slash, reserve, icon slot)" );
}

// ---- smoothness: the digits and icons drawn in code ----
static unsigned char s_buf[256 * 256 * 4];
static bool Same( const unsigned char *a, const unsigned char *b, int n ) { return memcmp( a, b, n ) == 0; }
static int Cov( int x, int y, int w ) { return s_buf[( y * w + x ) * 4]; }

// the sum of the coverage of row y between x0 and x1 = the stroke width in px
static float RowSum( int y, int w, int x0, int x1 )
{
	float s = 0.0f;
	for( int x = x0; x < x1; x++ ) s += Cov( x, y, w ) / 255.0f;
	return s;
}

static void TestBakeDigits( void )
{
	// every digit size the layouts produce, at every test resolution (R = 53 at 1200 lines is the 1920x1200 case)
	bool ink = true, det = true, full = true, centre = true, symm = true, alpha = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const int dws[2] = { LayoutHealth( m ).digitW, LayoutAmmo( m, InOf( 1, 1, 1, true, kAmmoCrops[0] )).digitW };
		const int dhs[2] = { LayoutHealth( m ).digitH, LayoutAmmo( m, InOf( 1, 1, 1, true, kAmmoCrops[0] )).digitH };
		for( int s = 0; s < 2; s++ )
		{
			const int w = dws[s], h = dhs[s];
			static unsigned char again[256 * 256 * 4];
			for( int d = 0; d < 10; d++ )
			{
				hud_bake::BakeDigit( s_buf, w, h, d );
				hud_bake::BakeDigit( again, w, h, d );
				det = det && Same( s_buf, again, w * h * 4 );
				ink = ink && hud_bake::InkCentreY( s_buf, w, h, 48 ) > 0.0f;
				const float cy = hud_bake::InkCentreY( s_buf, w, h, 48 );
				centre = centre && fabsf( cy - (float)h * 0.5f ) <= 0.51f;
				// the ink fills the cell height (within 1.5 px at both ends)
				int top = -1, bot = -1;
				for( int y = 0; y < h; y++ )
					for( int x = 0; x < w; x++ )
						if( Cov( x, y, w ) > 48 ) { if( top < 0 ) top = y; bot = y; }
				full = full && top >= 0 && top <= 1 && bot >= h - 2;
				for( int y = 0; y < h; y++ ) for( int x = 0; x < w; x++ ) alpha = alpha && s_buf[( y * w + x ) * 4 + 3] == 255;
				if( d == 0 || d == 8 )	// mirror symmetric left-right
					for( int y = 0; y < h; y++ )
						for( int x = 0; x < w / 2; x++ )
							symm = symm && abs( Cov( x, y, w ) - Cov( w - 1 - x, y, w )) <= 2;
			}
		}
	}
	Check( ink && alpha, "digits 0-9 have ink and alpha 255 at every layout size" );
	Check( det, "baking a digit twice gives identical pixels (no run-to-run change)" );
	Check( full && centre, "every digit's ink fills the cell height and its vertical ink centre is the cell centre (within 0.5 px)" );
	Check( symm, "0 and 8 are left-right symmetric (no beat pattern between the glyph and the pixel grid)" );

	// stroke uniformity: the "1" stem has the same width in every row, every size (the beat that made P12j's resampled digits uneven)
	bool stem = true, bars = true, stroke = true;
	for( int h = 20; h <= 140; h += 3 )
	{
		const int w = (int)floorf( h * kDigitAspect + 0.5f );
		hud_bake::BakeDigit( s_buf, w, h, 1 );
		const float t = hud_bake::kDigitStroke * h > 1.5f ? hud_bake::kDigitStroke * h : 1.5f;
		float lo = 1e9f, hi = 0.0f;
		for( int y = (int)( h * 0.45f ); y < (int)( h * 0.92f ); y++ )
		{
			const float s = RowSum( y, w, 0, w );
			if( s < lo ) lo = s;
			if( s > hi ) hi = s;
		}
		stem = stem && hi - lo <= 0.12f && fabsf( hi - t ) <= 0.25f;
		hud_bake::BakeDigit( s_buf, w, h, 7 );	// the top bar of the 7: the column sums in the bar are equal
		float blo = 1e9f, bhi = 0.0f;
		for( int x = (int)( w * 0.3f ); x < (int)( w * 0.5f ); x++ )
		{
			float s = 0.0f;
			for( int y = 0; y < (int)( h * 0.25f ); y++ ) s += Cov( x, y, w ) / 255.0f;
			if( s < blo ) blo = s;
			if( s > bhi ) bhi = s;
		}
		bars = bars && bhi - blo <= 0.12f && fabsf( bhi - t ) <= 0.3f;
		hud_bake::BakeDigit( s_buf, w, h, 0 );	// the sides of the 0 at the middle row are equal strokes
		const int y = h / 2;
		const float l = RowSum( y, w, 0, w / 2 ), r = RowSum( y, w, w / 2, w );
		stroke = stroke && fabsf( l - r ) <= 0.1f && fabsf( l - t ) <= 0.4f;
	}
	Check( stem, "digit 1: the stem has the same width in every row (spread <= 0.12 px) and equals the stroke width, h 20..140" );
	Check( bars, "digit 7: the top bar has the same thickness in every column, h 20..140" );
	Check( stroke, "digit 0: left and right stroke at the middle row are equal (within 0.1 px) and match the stroke width" );
	Check( hud_bake::DigitCoverage( 10, 0, 0, 20, 30 ) == 0 && hud_bake::DigitCoverage( 3, -1, 0, 20, 30 ) == 0 && hud_bake::DigitCoverage( 3, 20, 0, 20, 30 ) == 0, "DigitCoverage is 0 for a bad digit or pixel outside the cell" );
	hud_bake::BakeDigit( s_buf, 20, 30, 8 );
	Check( hud_bake::DigitCoverage( 8, 10, 15, 20, 30 ) == s_buf[( 15 * 20 + 10 ) * 4], "DigitCoverage equals the baked pixel" );
}

static void TestBakeIcons( void )
{
	bool cross = true, vest = true, deterministic = true;
	for( int i = 0; i < kResN; i++ )
	{
		const HealthLayout L = LayoutHealth( MAt( kRes[i].w, kRes[i].h ));
		const int s = L.hpIcon.w;
		cross = cross && L.hpIcon.w == L.hpIcon.h;
		hud_bake::BakeCross( s_buf, s );
		static unsigned char again[256 * 256 * 4];
		hud_bake::BakeCross( again, s );
		deterministic = deterministic && Same( s_buf, again, s * s * 4 );
		for( int y = 0; y < s; y++ )
			for( int x = 0; x < s; x++ )
			{
				cross = cross && abs( Cov( x, y, s ) - Cov( s - 1 - x, y, s )) <= 1 && abs( Cov( x, y, s ) - Cov( x, s - 1 - y, s )) <= 1 && abs( Cov( x, y, s ) - Cov( y, x, s )) <= 1;
			}
		cross = cross && Cov( s / 2, s / 2, s ) == 255 && Cov( 0, 0, s ) == 0 && Cov( s / 2, 0, s ) > 0 && hud_bake::InkCentreY( s_buf, s, s, 48 ) == (float)s * 0.5f;
		hud_bake::BakeVest( s_buf, L.acIcon.w, L.acIcon.h );
		for( int y = 0; y < L.acIcon.h; y++ )
			for( int x = 0; x < L.acIcon.w / 2; x++ )
				vest = vest && Cov( x, y, L.acIcon.w ) == Cov( L.acIcon.w - 1 - x, y, L.acIcon.w );
		vest = vest && L.acIcon.h == L.digitH && L.hpIcon.h == L.digitH;
	}
	Check( cross, "cross: square, 8-fold symmetric (within 1), solid centre, ink centred, at every layout size" );
	Check( vest, "vest: left-right symmetric and digit-height tall at every layout size" );
	Check( deterministic, "baking the cross twice gives identical pixels" );
	Check( hud_bake::CrossCoverage( -1, 0, 20 ) == 0 && hud_bake::CrossCoverage( 0, 0, 3 ) == 0, "CrossCoverage is 0 outside the cell and for a size below 4" );

	// smooth resample of the ammo icons
	static unsigned char src[8 * 8 * 3], out[64 * 64 * 4], ref[64 * 64 * 4];
	for( int i = 0; i < 8 * 8 * 3; i++ ) src[i] = (unsigned char)( 40 + ( i * 37 ) % 160 );
	const Rect all = { 0, 0, 8, 8 };
	Check( hud_bake::ResampleSmooth( src, 8, all, out, 8, 8 ), "ResampleSmooth 8 -> 8 succeeds" );
	bool ident = true;
	for( int i = 0; i < 64; i++ ) for( int c = 0; c < 3; c++ ) ident = ident && out[i * 4 + c] == src[i * 3 + c];
	Check( ident, "ResampleSmooth at the same size reproduces the source exactly" );
	static unsigned char flat[8 * 8 * 3];
	memset( flat, 100, sizeof( flat ));
	hud_bake::ResampleSmooth( flat, 8, all, out, 27, 19 );
	bool constant = true, alpha = true;
	for( int i = 0; i < 27 * 19; i++ ) { constant = constant && out[i * 4] == 100 && out[i * 4 + 1] == 100 && out[i * 4 + 2] == 100; alpha = alpha && out[i * 4 + 3] == 255; }
	Check( constant && alpha, "ResampleSmooth of a flat image stays flat at 27x19 (no ringing, alpha 255)" );
	hud_bake::ResampleSmooth( src, 8, all, out, 30, 30 );
	hud_bake::ResampleSmooth( src, 8, all, ref, 30, 30 );
	Check( Same( out, ref, 30 * 30 * 4 ), "ResampleSmooth is deterministic" );
	bool down = hud_bake::ResampleSmooth( src, 8, all, out, 4, 4 ) && hud_bake::AreaResample( src, 8, all, ref, 4, 4 ) && Same( out, ref, 4 * 4 * 4 );
	Check( down, "ResampleSmooth shrinks with the area resample" );
	Check( !hud_bake::ResampleSmooth( src, 8, all, out, 0, 4 ) && !hud_bake::ResampleSmooth( src, 8, all, out, 300, 4 ), "ResampleSmooth rejects bad sizes" );
}

// the no-jitter sweep: R = 53 (1200 lines) and every other height, widths 4:3 .. 21:9
static void TestSweep( void )
{
	bool rule = true, ints = true, fitW = true, inside = true, centred = true, stable = true, stems = true;
	const float aspects[5] = { 4.0f / 3.0f, 16.0f / 10.0f, 16.0f / 9.0f, 21.0f / 9.0f, 32.0f / 9.0f };
	for( int h = 480; h <= 2400; h += 7 )
		for( int a = 0; a < 5; a++ )
		{
			const int w = (int)( h * aspects[a] + 0.5f );
			const Metrics m = MAt( w, h );
			const HealthLayout H = LayoutHealth( m );
			const AmmoLayout A = LayoutAmmo( m, InOf( 999, 1000, 1000, true, kAmmoCrops[3] ));
			const AmmoLayout A2 = LayoutAmmo( m, InOf( 999, 1000, 1000, true, kAmmoCrops[3] ));
			rule = rule && H.box.w == BoxW( w ) && H.box.h == BoxH( h ) && A.box.w == BoxW( w ) && A.box.h == BoxH( h ) - BoxH( h ) / 2;
			const Rect screen = { 0, 0, w, h };
			inside = inside && In( H.box, screen ) && In( A.box, screen ) && In( H.acField, H.box ) && In( A.reserve, A.box ) && In( A.icon, A.box );
			fitW = fitW && H.acField.x + H.acField.w <= H.box.x + H.box.w && A.reserve.x + A.reserve.w <= A.box.x + A.box.w && A.icon.x >= A.box.x;
			centred = centred && CentredY( H.acField, H.acStrip ) && CentredY( H.hpField, H.hpStrip ) && CentredY( A.clip, A.box ) && CentredY( A.reserve, A.box );
			stable = stable && memcmp( &A, &A2, sizeof( A )) == 0;
			ints = ints && H.digitH >= 6 && A.digitH >= 6 && H.digitW >= 2 && A.digitW >= 2;
		}
	Check( rule && inside, "sweep 480..2400 lines, 4:3..32:9: boxes are exactly 10 % x 10 % and everything is inside" );
	Check( fitW && ints, "sweep: the numbers and the icon always fit the box width (the digit size shrinks when needed)" );
	Check( centred && stable, "sweep: numbers are vertically centred in their row and layouts repeat byte-identically" );
	// the 1200-line case of the human's desktop: the box is 192x120 and the digits are a whole-pixel size with a uniform stem
	const HealthLayout h1200 = LayoutHealth( MAt( 1920, 1200 ));
	hud_bake::BakeDigit( s_buf, h1200.digitW, h1200.digitH, 1 );
	float lo = 1e9f, hi = 0.0f;
	for( int y = (int)( h1200.digitH * 0.45f ); y < (int)( h1200.digitH * 0.92f ); y++ ) { const float s = RowSum( y, h1200.digitW, 0, h1200.digitW ); if( s < lo ) lo = s; if( s > hi ) hi = s; }
	stems = hi - lo <= 0.12f;
	Check( Eq( h1200.box, Margin( 1200 ), 1200 - Margin( 1200 ) - 120, 192, 120 ), "1920x1200 (R = 53 in P12j): box 192x120 at the corner margin" );
	Check( stems, "1920x1200: the baked '1' stem has the same width in every row" );
}


// ---- P15ba.7: the AC row shows the received armour (replaces the P12f "AC always 0" placeholder) ----
static void TestArmourReadout( void )
{
	Check( DisplayValue( 0 ) == 0 && DisplayValue( 100 ) == 100 && DisplayValue( 200 ) == 200, "AC: the received armour 0 / 100 / 200 is the shown value (a VIP's 200 fits)" );
	Check( DisplayValue( -5 ) == 0 && DisplayValue( 1000 ) == 1000 && DisplayValue( 1001 ) == 1000 && DisplayValue( 32767 ) == 1000, "AC: clamp at 0 and 1000" );
	Check( Digits( 200 ) == 3, "AC: 200 is drawn with 3 digits in the 4-cell field" );
	CHudHealth &hh = gHUD.m_Health;
	const int saved = hh.m_iArmor;
	hh.m_iArmor = 200;
	hh.Reset();
	Check( hh.m_iArmor == 0, "AC: ResetHUD (respawn, map change) clears the armour to 0" );
	hh.m_iArmor = 150;
	hh.VidInit();
	Check( hh.m_iArmor == 0, "AC: VidInit clears the armour to 0" );
	hh.m_iArmor = saved;
}

// ---- human requirement (P12k): HP, AC and reserve ammo show 0..1000, the clip 0..999, in fixed fields ----
static void TestValueRanges( void )
{
	static const int vals[] = { 0, 1, 9, 10, 99, 100, 101, 500, 999, 1000 };
	static const int nVals = (int)( sizeof( vals ) / sizeof( vals[0] ));
	bool health = true, rightFixed = true, inside = true, ammo = true, leftFixed = true, clipOk = true, order = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const HealthLayout H = LayoutHealth( m );
		const AmmoLayout A = LayoutAmmo( m, InOf( 12, 60, 1000, true, kAmmoCrops[0] ));
		const int hpEnd = H.hpField.x + H.hpField.w;
		for( int v = 0; v < nVals; v++ )
		{
			const int val = vals[v], n = Digits( val );
			for( int d = 0; d < n; d++ )
			{
				// HP / AC (right aligned): the last digit always ends at the field end, every digit is inside the field and the box
				const int x = DigitX( H.hpField, H.digitW, DisplayValue( val ), d, true );
				health = health && x >= H.hpField.x && x + H.digitW <= hpEnd && x + H.digitW <= H.box.x + H.box.w - 2;
				rightFixed = rightFixed && DigitX( H.hpField, H.digitW, DisplayValue( val ), n - 1, true ) + H.digitW == hpEnd;
				inside = inside && x >= H.box.x + 2 && !( x < H.hpIcon.x + H.hpIcon.w && x + H.digitW > H.hpIcon.x );
				// reserve (left aligned): the first digit always starts at the field start, all inside the field
				const int rx = DigitX( A.reserve, A.digitW, DisplayValue( val ), d, false );
				ammo = ammo && rx >= A.reserve.x && rx + A.digitW <= A.reserve.x + A.reserve.w && rx + A.digitW <= A.box.x + A.box.w - 2;
				leftFixed = leftFixed && DigitX( A.reserve, A.digitW, DisplayValue( val ), 0, false ) == A.reserve.x;
			}
			// the clip (0..999, right aligned in 3 cells)
			const int cv = DisplayClip( val ), cn = Digits( cv );
			for( int d = 0; d < cn; d++ )
			{
				const int cx = DigitX( A.clip, A.digitW, cv, d, true );
				clipOk = clipOk && cx >= A.clip.x && cx + A.digitW <= A.clip.x + A.clip.w;
			}
			clipOk = clipOk && DigitX( A.clip, A.digitW, cv, cn - 1, true ) + A.digitW == A.clip.x + A.clip.w;
		}
		order = order && A.clip.x + A.clip.w < A.slash.x + 1 && A.slash.x + A.slash.w <= A.reserve.x && A.reserve.x + A.reserve.w <= A.box.x + A.box.w;
		order = order && A.iconSlot.x + A.iconSlot.w <= A.clip.x && H.hpIcon.x + H.hpIcon.w <= H.hpField.x && H.acIcon.x + H.acIcon.w <= H.acField.x;
		order = order && H.hpField.w == 4 * H.digitW && A.clip.w == 3 * A.digitW && A.reserve.w == 4 * A.digitW;
	}
	Check( health && inside, "HP / AC 0, 1, 9, 10, 99, 100, 101, 500, 999, 1000: every digit is inside its 4-cell field, inside the box and clear of the icon, at all ten resolutions" );
	Check( rightFixed, "HP / AC are right aligned: the last digit is at the same x for every value" );
	Check( ammo && leftFixed, "reserve 0..1000 fits its 4-cell field and the first digit is at the same x for every value" );
	Check( clipOk, "clip 0..999 (and 1000 clamped to 999) fits its 3-cell field and its last digit is at the same x for every value" );
	Check( order, "icon slot, clip, slash, reserve (and icon, HP / AC field) are in order, 4 / 3 / 4 cells wide, inside the box" );
	// the same digits for HP and ammo: both layouts use the shared size even for the worst case 999 / 1000 and HP 1000
	bool same = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		same = same && LayoutHealth( m ).digitH == LayoutAmmo( m, InOf( 999, 1000, 1000, true, kAmmoCrops[3] )).digitH && LayoutHealth( m ).digitW == LayoutAmmo( m, InOf( 999, 1000, 1000, true, kAmmoCrops[3] )).digitW;
	}
	Check( same, "HP, AC and ammo digits have the same pixel size when HP = 1000 and ammo = 999 / 1000" );
}
// ---- neighbours: pick-up history, secondary ammo, minimap, crosshair ----
static void TestNeighbours( void )
{
	bool above = true, order = true, minimap = true, crosshair = true, history = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const HealthLayout H = LayoutHealth( m );
		const AmmoLayout A = LayoutAmmo( m, InOf( 12, 60, 100, true, kAmmoCrops[0] ));
		const int top = ReservedAmmoTop( m, 0, 0 );
		above = above && top == A.box.y && A.box.y >= H.box.y;
		const int pad = hud_style::Pad( kRes[i].h ), fontH = 24;
		const int sec = SecondaryRowY( top, pad, fontH ), secIcon = AmmoSecondaryIconY( top, pad, fontH );
		order = order && sec + fontH <= top - pad + 1 && secIcon + fontH <= sec && sec + fontH <= A.box.y;
		const int base = PickupHistoryBase( kRes[i].h, top, pad, 20 );
		history = history && base <= kRes[i].h && base - 32 - 20 < A.box.y;	// the lowest entry starts above the box
		// the minimap: a square of 0.24 H at the top left with a margin of 2 x Margin
		const int mm = (int)( 0.24f * kRes[i].h ) + 2 * Margin( kRes[i].h );
		minimap = minimap && H.box.y >= mm;
		// the crosshair: 2 x 40 px (480-line units) around the screen centre at most
		const Rect ch = { kRes[i].w / 2 - (int)( 60.0f * kRes[i].h / 480.0f ), kRes[i].h / 2 - (int)( 60.0f * kRes[i].h / 480.0f ), 2 * (int)( 60.0f * kRes[i].h / 480.0f ), 2 * (int)( 60.0f * kRes[i].h / 480.0f ) };
		crosshair = crosshair && !Overlap( ch, H.box ) && !Overlap( ch, A.box );
	}
	Check( above, "ReservedAmmoTop is the top of the 10 % boxes (HUD space at hudScale 1)" );
	Check( order && history, "secondary ammo rows and the pick-up history sit above the box with the pad between" );
	Check( minimap, "the minimap (0.24 H square at the top left) does not reach the health box at any test resolution" );
	Check( crosshair, "the crosshair area around the screen centre does not overlap either box" );
	const Metrics m2 = MAt( 1920, 1080, 2.0f );
	Check( ReservedAmmoTop( m2, 0, 0 ) == ( 1080 - Margin( 1080 ) - ( BoxH( 1080 ) - BoxH( 1080 ) / 2 )) / 2, "ReservedAmmoTop converts to HUD space at hudScale 2" );
	Check( ReservedAmmoTop( MAt( 1920, 1080, 0.0f ), 0, 0 ) == 1080 - 16 - 54, "ReservedAmmoTop treats hudScale 0 as 1" );
}


// ---- P12o: the fire-mode indicator (horizontal bullets in one row, bullet length = 0.5 x the ammo panel height) ----
static void TestFireModeLayout( void )
{
	const int resW[5] = { 960, 1280, 1920, 2560, 3840 }, resH[5] = { 540, 720, 1080, 1440, 2160 };
	const float scales[2] = { 1.0f, 2.0f };
	const int modes[5] = { 0, 1, 2, 4, 3 };	// none, Semi, Full-Auto, Burst, an invalid combination
	const int expect[5] = { 0, 1, 2, 3, 0 };
	bool half = true, onScreen = true, horizontal = true, counts = true, fixedStrip = true, inside = true, inRow = true, noOverlap = true, bottom = true, rightAligned = true;
	bool minSize = true, reserved = true, history = true, clearOfBox = true;
	for( int r = 0; r < 5; r++ )
		for( int s = 0; s < 2; s++ )
		{
			const Metrics m = MAt( resW[r], resH[r], scales[s] );
			const AmmoLayout A = LayoutAmmo( m, InOf( 12, 60, 100, true, kAmmoCrops[0] ));
			const FireModeLayout ref = LayoutFireMode( m, A, 2 );
			for( int k = 0; k < 5; k++ )
			{
				const FireModeLayout F = LayoutFireMode( m, A, modes[k] );
				counts = counts && F.bullets == expect[k];
				fixedStrip = fixedStrip && F.strip.x == ref.strip.x && F.strip.y == ref.strip.y && F.strip.w == ref.strip.w && F.strip.h == ref.strip.h
					&& F.cell[0].x == ref.cell[0].x && F.cell[0].y == ref.cell[0].y;
				half = half && fabsf( (float)F.bulletW - 0.5f * (float)A.box.h ) <= 0.5f + 1e-3f;	// the LENGTH is 50 % of the ammo panel height
				horizontal = horizontal && F.bulletW > F.bulletH;
				minSize = minSize && F.bulletW >= kMinDigit && F.bulletH >= 2 && F.gap >= 1;
				bottom = bottom && F.strip.y + F.strip.h == A.box.y - RowPad( resH[r] ) && F.strip.h == F.bulletH;
				rightAligned = rightAligned && F.strip.x + F.strip.w == A.box.x + A.box.w - A.radius;
				clearOfBox = clearOfBox && F.strip.y + F.strip.h <= A.box.y;
				onScreen = onScreen && F.strip.x >= 0 && F.strip.y >= 0 && F.strip.x + F.strip.w <= resW[r] && F.strip.y + F.strip.h <= resH[r];
				for( int i = 0; i < kFireModeCells; i++ )
				{
					const Rect &c = F.cell[i];
					inside = inside && c.y == F.strip.y && c.h == F.strip.h && c.x >= F.strip.x && c.x + c.w <= F.strip.x + F.strip.w && c.w == F.bulletW && c.h == F.bulletH && c.x >= A.box.x;
					if( i > 0 )
					{
						inRow = inRow && c.x + c.w + F.gap == F.cell[i - 1].x;	// cell 0 is the rightmost, even gaps going left
						noOverlap = noOverlap && c.x + c.w <= F.cell[i - 1].x;
					}
				}
				inRow = inRow && F.cell[0].x + F.cell[0].w == F.strip.x + F.strip.w && F.cell[2].x == F.strip.x;
			}
			const int top = ReservedAboveAmmo( m );
			const int pad = hud_style::Pad( resH[r] );
			reserved = reserved && top < ReservedAmmoTop( m, 0, 0 ) && top * (int)scales[s] <= ref.strip.y;
			const int base = PickupHistoryBase( resH[r], top, pad, 20 );
			history = history && base - 32 - 20 < ref.strip.y;	// the lowest pick-up entry starts above the strip
			const int sec = SecondaryRowY( top, pad, 24 );
			history = history && sec + 24 <= ref.strip.y;	// the secondary-ammo row clears the strip
		}
	Check( counts, "fire-mode layout: 1 / 2 / 3 bullets for Semi / Full-Auto / Burst, 0 for mode 0 and an invalid mode (960x540 .. 3840x2160 x hudScale 1 / 2)" );
	Check( half, "fire-mode layout: the bullet LENGTH is 0.5 x the ammo panel height (+-0.5 px) at 960x540 .. 3840x2160 and hudScale 1 / 2" );
	Check( horizontal && minSize, "fire-mode layout: every bullet is horizontal (length > thickness), length >= kMinDigit, thickness >= 2, gap >= 1" );
	Check( fixedStrip, "fire-mode layout: the strip and the rightmost cell do not move with the mode (no jitter)" );
	Check( inside && inRow && noOverlap, "fire-mode layout: the cells are one horizontal row with even gaps, filled from the right, inside the strip and the ammo box width, no overlap" );
	Check( rightAligned && bottom && clearOfBox, "fire-mode layout: right aligned to the ammo box, the strip bottom is the box top minus RowPad, nothing overlaps the ammo box" );
	Check( onScreen, "fire-mode layout: the strip is on screen (960x540 included)" );
	Check( reserved, "ReservedAboveAmmo is above the ammo box top and not below the strip top" );
	Check( history, "the pick-up history and the secondary-ammo row built from ReservedAboveAmmo clear the indicator strip" );

	// the bullet glyph: horizontal, tip left, base right, a w x h cell with w = length
	const int w = 50, h = 10;
	bool symmetric = true, alpha = true;
	unsigned char rgba[50 * 10 * 4];
	hud_bake::BakeBullet( rgba, w, h );
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			symmetric = symmetric && hud_bake::BulletCoverage( x, y, w, h ) == hud_bake::BulletCoverage( x, h - 1 - y, w, h );
			alpha = alpha && rgba[( y * w + x ) * 4 + 3] == 255 && rgba[( y * w + x ) * 4] == hud_bake::BulletCoverage( x, y, w, h );
		}
	Check( symmetric, "bullet glyph: top / bottom symmetric" );
	Check( alpha, "bullet glyph: BakeBullet alpha is 255 everywhere and the grey equals BulletCoverage" );
	const int neckCol = 20;	// inside the 6 % neck gap (columns 19 .. 21 of 50)
	bool neckEmpty = true;
	for( int y = 0; y < h; y++ )
		neckEmpty = neckEmpty && hud_bake::BulletCoverage( neckCol, y, w, h ) == 0;
	Check( hud_bake::BulletCoverage( w * 3 / 4, h / 2, w, h ) == 255 && hud_bake::BulletCoverage( 2, h / 2, w, h ) > 0 && neckEmpty,
		"bullet glyph: ink in the middle of the case and in the tip, nothing in the neck gap" );
	// the tip is on the left: the left end is narrower than the case on the right
	int tipInk = 0, caseInk = 0;
	for( int y = 0; y < h; y++ ) { tipInk += hud_bake::BulletCoverage( 1, y, w, h ); caseInk += hud_bake::BulletCoverage( w - 4, y, w, h ); }
	Check( tipInk > 0 && tipInk < caseInk, "bullet glyph: horizontal, the tip (narrow) points left and the base (full thickness) is on the right" );
	Check( hud_bake::BulletCoverage( -1, 0, w, h ) == 0 && hud_bake::BulletCoverage( 0, 0, w, 1 ) == 0 && hud_bake::BulletCoverage( 0, 0, w, h ) == 0, "bullet glyph: out of range and the tip corner give 0" );
}

// ---- live: the textures the draw code uploaded match the layout, texel for texel ----
static void TestLive( void )
{
	HUD_PanelEnsureBaked();
	const Metrics m = HUD_PanelMetrics();
	const HealthLayout H = LayoutHealth( m );
	const AmmoLayout A = LayoutAmmo( m, InOf( 1, 1, 1, true, kAmmoCrops[0] ));
	Check( H.box.w == BoxW( m.screenW ) && H.box.h == BoxH( m.screenH ), "live: the health box is 10 % x 10 % of the real screen" );
	bool sizes = true, engine = true;
	int w, h, ew, eh;
	for( int d = 0; d < 10; d++ )
	{
		sizes = sizes && HUD_PanelTexInfo( d, w, h, ew, eh ) && w == H.digitW && h == H.digitH;
		engine = engine && ew == w && eh == h;
		sizes = sizes && HUD_PanelTexInfo( 20 + d, w, h, ew, eh ) && w == A.digitW && h == A.digitH;
		engine = engine && ew == w && eh == h;
	}
	sizes = sizes && HUD_PanelTexInfo( 10, w, h, ew, eh ) && w == A.slashW && h == A.slashH;
	engine = engine && ew == w && eh == h;
	sizes = sizes && HUD_PanelTexInfo( 11, w, h, ew, eh ) && w == H.hpIcon.w && h == H.hpIcon.h;
	engine = engine && ew == w && eh == h;
	sizes = sizes && HUD_PanelTexInfo( 12, w, h, ew, eh ) && w == H.acIcon.w && h == H.acIcon.h;
	engine = engine && ew == w && eh == h;
	Check( sizes, "live: every baked texture has exactly the size of its layout rect (digits, slash, cross, vest)" );
	Check( engine, "live: the engine texture size equals the baked size (no power-of-two padding: the quad shows texel 1:1)" );
	Check( HUD_PanelJitterCount() == 0, "live: the dev draw guard counted no panel rect moving without a screen or slot change" );
	{
		int hm = -1, am = -1;
		HUD_PanelExitModes( hm, am );
		Check(( hm < 0 || hm == kRenderNormal ) && ( am < 0 || am == kRenderNormal ), "live: both panel draws restore the TriAPI render mode to kRenderNormal (the crosshair and every later element start from a known state)" );
	}
	gEngfuncs.Con_Printf( "TFHUD live screen %dx%d health box %d,%d %dx%d digits %dx%d ammo digits %dx%d slash %dx%d\n", m.screenW, m.screenH, H.box.x, H.box.y, H.box.w, H.box.h, H.digitW, H.digitH, A.digitW, A.digitH, A.slashW, A.slashH );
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

// P12t: the HUD weapon table must hold every position a weapon uses. The AR-10 sits at position 5 of the primary slot (the sixth
// weapon); the table used to stop at position 4, so slot 1 never found it while a secondary was carried (it only deployed by itself
// once the secondary was dropped).
static WEAPON MakeHudWeapon( int id, int slot, int pos, const char *name )
{
	WEAPON w;
	memset( &w, 0, sizeof( w ));
	w.iId = id;
	w.iSlot = slot;
	w.iSlotPos = pos;
	w.iAmmoType = -1;	// HasAmmo: always selectable
	w.iMax1 = -1;
	Q_strncpy( w.szName, name, sizeof( w.szName ));
	return w;
}

static void TestWeaponSlotTable( void )
{
	Check( MAX_WEAPON_POSITIONS >= 8, "weapon table: room for more than the six primary weapons of P12s" );

	// save and restore the live table: this test runs on the real client
	static byte saved[sizeof( WeaponsResource )];
	memcpy( saved, &gWR, sizeof( gWR ));
	gWR.Reset();

	// the carried set of the bug report: a pistol (secondary, slot 1) and the new rifle (primary, slot 0 position 5)
	WEAPON usp = MakeHudWeapon( WEAPON_HKUSP, 1, 0, "weapon_hkusp" );
	WEAPON ar10 = MakeHudWeapon( WEAPON_AR10, 0, 5, "weapon_ar10" );
	WEAPON aug = MakeHudWeapon( WEAPON_AUGA1, 0, 4, "weapon_auga1" );
	gWR.PickupWeapon( &usp );
	gWR.PickupWeapon( &ar10 );
	Check( gWR.GetFirstPos( 0 ) == &ar10, "weapon table: pistol carried + AR-10 (slot 0, position 5): selecting the primary slot finds the AR-10" );
	Check( gWR.GetFirstPos( 1 ) == &usp, "weapon table: the pistol is still found in the secondary slot" );
	Check( gWR.GetWeaponSlot( 0, 5 ) == &ar10, "weapon table: the AR-10 stays registered at slot 0, position 5 (the HUD list draws it)" );

	gWR.PickupWeapon( &aug );
	Check( gWR.GetFirstPos( 0 ) == &aug, "weapon table: pistol + AUG A1 (position 4): the primary slot finds the AUG A1" );
	Check( gWR.GetNextActivePos( 0, 4 ) == &ar10, "weapon table: the next weapon after position 4 is the AR-10 (position 5)" );
	Check( gWR.GetNextActivePos( 0, 5 ) == NULL, "weapon table: nothing after the last position" );

	// every position of every slot is reachable
	bool reach = true;
	for( int s = 0; s < MAX_WEAPON_SLOTS; s++ )
	{
		for( int p = 0; p < MAX_WEAPON_POSITIONS; p++ )
		{
			gWR.Reset();
			WEAPON w = MakeHudWeapon( 1 + p, s, p, "weapon_x" );
			gWR.PickupWeapon( &w );
			reach = reach && gWR.GetFirstPos( s ) == &w;
		}
	}
	Check( reach, "weapon table: a lone weapon at any slot 0.. and any position 0..MAX_WEAPON_POSITIONS-1 is found by GetFirstPos" );

	// the real ItemInfo of every weapon the client knows fits the table
	bool fits = true;
	int known = 0;
	for( int i = 1; i < MAX_WEAPONS; i++ )
	{
		const ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[i];
		if( ii.iId != i )
			continue;
		known++;
		fits = fits && ii.iSlot >= 0 && ii.iSlot < MAX_WEAPON_SLOTS && ii.iPosition >= 0 && ii.iPosition < MAX_WEAPON_POSITIONS;
	}
	Check( fits, "weapon table: every known weapon's ItemInfo slot and position fit the HUD table" );
	gEngfuncs.Con_Printf( "TFHUD weapon table positions=%d slots=%d known weapons=%d\n", MAX_WEAPON_POSITIONS, MAX_WEAPON_SLOTS, known );

	memcpy( &gWR, saved, sizeof( gWR ));
}

// P14v: the AK-47 sits at Primary position 10, past the old 10-position table (MAX_WEAPON_POSITIONS is 16 now)
static void TestWeaponSlotTableAK47( void )
{
	Check( MAX_WEAPON_POSITIONS >= 12, "weapon table P14v: room for position 10 (the AK-47) and 11 (the MAC-10 of P14w)" );
	static byte saved[sizeof( WeaponsResource )];
	memcpy( saved, &gWR, sizeof( gWR ));
	gWR.Reset();
	WEAPON usp = MakeHudWeapon( WEAPON_HKUSP, 1, 0, "weapon_hkusp" );
	WEAPON xm = MakeHudWeapon( WEAPON_XM1014, 0, 9, "weapon_xm1014" );
	WEAPON ak = MakeHudWeapon( WEAPON_AK47, 0, 10, "weapon_ak47" );
	gWR.PickupWeapon( &usp );
	gWR.PickupWeapon( &ak );
	Check( gWR.GetFirstPos( 0 ) == &ak && gWR.GetWeaponSlot( 0, 10 ) == &ak, "weapon table: pistol + AK-47 (slot 0, position 10): the primary slot finds the AK-47, it stays registered at position 10" );
	gWR.PickupWeapon( &xm );
	Check( gWR.GetFirstPos( 0 ) == &xm && gWR.GetNextActivePos( 0, 9 ) == &ak && gWR.GetNextActivePos( 0, 10 ) == NULL, "weapon table: after the XM1014 (position 9) the next weapon is the AK-47 (position 10), nothing after it" );
	const ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_AK47];
	Check( ii.iId != WEAPON_AK47 || ( ii.iSlot == 0 && ii.iPosition == 10 && ii.iPosition < MAX_WEAPON_POSITIONS ), "weapon table: the AK-47's ItemInfo ( when the client knows it ) is slot 0, position 10 and fits the table" );
	memcpy( &gWR, saved, sizeof( gWR ));
}

// P14w: the MAC-10 sits at Primary position 11, after the AK-47 (10)
static void TestWeaponSlotTableMac10( void )
{
	Check( MAX_WEAPON_POSITIONS >= 12, "weapon table P14w: room for position 11 (the MAC-10)" );
	static byte saved[sizeof( WeaponsResource )];
	memcpy( saved, &gWR, sizeof( gWR ));
	gWR.Reset();
	WEAPON ak = MakeHudWeapon( WEAPON_AK47, 0, 10, "weapon_ak47" );
	WEAPON mac = MakeHudWeapon( WEAPON_MAC10, 0, 11, "weapon_mac10" );
	gWR.PickupWeapon( &ak );
	gWR.PickupWeapon( &mac );
	Check( gWR.GetWeaponSlot( 0, 10 ) == &ak && gWR.GetWeaponSlot( 0, 11 ) == &mac, "weapon table: AK-47 (10) and MAC-10 (11) are both registered in the primary slot" );
	Check( gWR.GetNextActivePos( 0, 10 ) == &mac && gWR.GetNextActivePos( 0, 11 ) == NULL, "weapon table: GetNextActivePos( 0, 10 ) is the MAC-10, nothing after it" );
	const ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_MAC10];
	Check( ii.iId != WEAPON_MAC10 || ( ii.iSlot == 0 && ii.iPosition == 11 && ii.iPosition < MAX_WEAPON_POSITIONS ), "weapon table: the MAC-10's ItemInfo ( when the client knows it ) is slot 0, position 11 and fits the table" );
	memcpy( &gWR, saved, sizeof( gWR ));
}

// P15ao: the M4A1 sits at Primary position 14; the test-build METER holds position 13, so the two never share a cell
static void TestWeaponSlotTableM4A1( void )
{
	Check( MAX_WEAPON_POSITIONS >= 15, "weapon table P15ao: room for position 14 (the M4A1)" );
	static byte saved[sizeof( WeaponsResource )];
	memcpy( saved, &gWR, sizeof( gWR ));
	gWR.Reset();
	WEAPON usp = MakeHudWeapon( WEAPON_HKUSP, 1, 0, "weapon_hkusp" );
	WEAPON meter = MakeHudWeapon( WEAPON_TF_METER, 0, 13, "weapon_meter" );
	WEAPON m4 = MakeHudWeapon( WEAPON_M4A1, 0, 14, "weapon_m4a1" );
	gWR.PickupWeapon( &usp );
	gWR.PickupWeapon( &m4 );
	Check( gWR.GetFirstPos( 0 ) == &m4 && gWR.GetWeaponSlot( 0, 14 ) == &m4, "weapon table: pistol + M4A1 (slot 0, position 14): the primary slot finds the M4A1" );
	gWR.PickupWeapon( &meter );
	Check( gWR.GetWeaponSlot( 0, 13 ) == &meter && gWR.GetWeaponSlot( 0, 14 ) == &m4 && gWR.GetNextActivePos( 0, 13 ) == &m4 && gWR.GetNextActivePos( 0, 14 ) == NULL,
		"weapon table: the METER (13) and the M4A1 (14) are different cells, the next weapon after the METER is the M4A1" );
	const ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_M4A1];
	Check( ii.iId != WEAPON_M4A1 || ( ii.iSlot == 0 && ii.iPosition == 14 && ii.iPosition < MAX_WEAPON_POSITIONS ), "weapon table: the M4A1's ItemInfo ( when the client knows it ) is slot 0, position 14 and fits the table" );
	memcpy( &gWR, saved, sizeof( gWR ));
}

// P15ap: the Scout sits at Primary position 15 (the last cell until P15au.2 raised the table to 32 positions); the METER (13) and the M4A1 (14) are separate cells
static void TestWeaponSlotTableScout( void )
{
	Check( MAX_WEAPON_POSITIONS >= 16, "weapon table P15ap: room for position 15 (the Scout, the last Primary cell)" );
	static byte saved[sizeof( WeaponsResource )];
	memcpy( saved, &gWR, sizeof( gWR ));
	gWR.Reset();
	WEAPON usp = MakeHudWeapon( WEAPON_HKUSP, 1, 0, "weapon_hkusp" );
	WEAPON meter = MakeHudWeapon( WEAPON_TF_METER, 0, 13, "weapon_meter" );
	WEAPON m4 = MakeHudWeapon( WEAPON_M4A1, 0, 14, "weapon_m4a1" );
	WEAPON sc = MakeHudWeapon( WEAPON_SCOUT, 0, 15, "weapon_scout" );
	gWR.PickupWeapon( &usp );
	gWR.PickupWeapon( &sc );
	Check( gWR.GetFirstPos( 0 ) == &sc && gWR.GetWeaponSlot( 0, 15 ) == &sc, "weapon table: pistol + Scout (slot 0, position 15): the primary slot finds the Scout" );
	gWR.PickupWeapon( &m4 );
	gWR.PickupWeapon( &meter );
	Check( gWR.GetWeaponSlot( 0, 13 ) == &meter && gWR.GetWeaponSlot( 0, 14 ) == &m4 && gWR.GetWeaponSlot( 0, 15 ) == &sc && gWR.GetNextActivePos( 0, 14 ) == &sc && gWR.GetNextActivePos( 0, 15 ) == NULL && gWR.GetNextActivePos( 0, 13 ) == &m4,
		"weapon table: the METER (13), the M4A1 (14) and the Scout (15) are different cells, next / previous reach all of them" );
	const ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_SCOUT];
	Check( ii.iId != WEAPON_SCOUT || ( ii.iSlot == 0 && ii.iPosition == 15 && ii.iPosition < MAX_WEAPON_POSITIONS ), "weapon table: the Scout's ItemInfo ( when the client knows it ) is slot 0, position 15, inside the table (P15au.2: the table has 32 positions now, the MP5 is 16)" );
	memcpy( &gWR, saved, sizeof( gWR ));
}

// P15s: the team deathmatch score frames: the clock frame's height and y, no overlap with the clock, mirror images about the screen centre, inside the screen, the limit label above the clock
static void TestTdmLayout( void )
{
	static const int res[4][2] = { { 640, 480 }, { 1600, 900 }, { 1920, 1080 }, { 3840, 2160 } };
	bool sameRow = true, apart = true, mirror = true, inside = true, above = true, fields = true;
	for( int i = 0; i < 4; i++ )
	{
		const Metrics m = MAt( res[i][0], res[i][1] );
		const ClockLayout c = LayoutClock( m );
		const int lw = TextWidth( "FIRST TO 150", LabelScale( c.digitH ));
		const TdmLayout t = LayoutTdm( m, c, lw );
		sameRow = sameRow && t.sf.h == c.box.h && t.rebel.h == c.box.h && t.sf.y == c.box.y && t.rebel.y == c.box.y && t.sf.w == t.rebel.w && t.sf.w > 0;
		apart = apart && t.sf.x + t.sf.w <= c.box.x && t.rebel.x >= c.box.x + c.box.w;
		const int dl = ( c.box.x - ( t.sf.x + t.sf.w )) - ( t.rebel.x - ( c.box.x + c.box.w ));
		mirror = mirror && dl >= -1 && dl <= 1 && ( t.sf.x + t.rebel.x + t.rebel.w ) >= res[i][0] - 2 && ( t.sf.x + t.rebel.x + t.rebel.w ) <= res[i][0] + 2;
		inside = inside && t.sf.x >= 0 && t.rebel.x + t.rebel.w <= res[i][0] && t.sf.y >= 0 && t.sf.y + t.sf.h <= res[i][1] && t.limitLabel.x >= 0 && t.limitLabel.x + t.limitLabel.w <= res[i][0];
		above = above && t.limitLabel.y + t.limitLabel.h <= c.box.y && t.limitLabel.y >= 0 && t.limitLabel.w == lw;
		fields = fields && t.sfField.x >= t.sf.x && t.sfField.x + t.sfField.w <= t.sf.x + t.sf.w && t.rebelField.x >= t.rebel.x && t.rebelField.x + t.rebelField.w <= t.rebel.x + t.rebel.w
			&& t.sfLabel.x + t.sfLabel.w <= t.sfField.x && t.rebelLabel.x + t.rebelLabel.w <= t.rebelField.x;
	}
	Check( sameRow, "tdm: both score frames have the clock frame's height and y, and one size" );
	Check( apart, "tdm: the score frames do not overlap the clock frame (640x480 to 3840x2160)" );
	Check( mirror, "tdm: the score frames are mirror images about the screen centre (within 2 px)" );
	Check( inside, "tdm: the frames and the limit label lie inside the screen" );
	Check( above, "tdm: the limit label is above the clock frame and as wide as asked" );
	Check( fields, "tdm: the label and the 3 digit cells fit inside each score frame, label left of the digits" );
}

// P15y (human 2026-12-04): the score display of the team deathmatch and the free-for-all at the top centre as three frames (left score, middle kill / frag limit, right score);
// the round clock stays at the bottom
static void TestScoreHudTop( void )
{
	static const int res[8][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 1024 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } };
	bool topRow = true, sameSize = true, side = true, centred = true, mirror = true, inside = true, radar = true, notices = true, clockFree = true, fits = true;
	for( int i = 0; i < 8; i++ )
	{
		const int W = res[i][0], H = res[i][1];
		const Metrics m = MAt( W, H );
		const ClockLayout bot = LayoutClock( m ), anchor = ScoreAnchor( m );
		const TdmLayout t = LayoutTdm( m, anchor, 0 );
		const Rect &mid = anchor.box;
		topRow = topRow && mid.y == Margin( H ) && t.sf.y == Margin( H ) && t.rebel.y == Margin( H );
		sameSize = sameSize && mid.h == bot.box.h && t.sf.h == bot.box.h && t.rebel.h == bot.box.h && t.sf.w == t.rebel.w && t.sf.w > 0 && anchor.digitH == bot.digitH && anchor.digitW == bot.digitW && anchor.pad == bot.pad;
		fits = fits && mid.w >= kTdmScoreCells * anchor.digitW + 2 * anchor.pad;
		side = side && t.sf.x + t.sf.w <= mid.x && mid.x + mid.w <= t.rebel.x && !Overlap( t.sf, mid ) && !Overlap( mid, t.rebel ) && !Overlap( t.sf, t.rebel );
		centred = centred && ( 2 * mid.x + mid.w - W ) >= -2 && ( 2 * mid.x + mid.w - W ) <= 2;
		const int dl = ( mid.x - ( t.sf.x + t.sf.w )) - ( t.rebel.x - ( mid.x + mid.w ));
		mirror = mirror && dl >= -1 && dl <= 1 && ( t.sf.x + t.rebel.x + t.rebel.w ) >= W - 2 && ( t.sf.x + t.rebel.x + t.rebel.w ) <= W + 2;
		const Rect screen = { 0, 0, W, H };
		inside = inside && In( t.sf, screen ) && In( t.rebel, screen ) && In( mid, screen );
		clockFree = clockFree && !Overlap( t.sf, bot.box ) && !Overlap( t.rebel, bot.box ) && !Overlap( mid, bot.box );
		const Rect hud = ScoreHudBounds( m );
		const MinimapMath::RadarLayout rl = MinimapMath::Layout( MinimapMath::Diameter( 0.0f, H ), MinimapMath::BorderWidth( H ));
		const int radarRight = (int)ceilf( rl.cx + rl.ringOuter ), radarBottom = (int)ceilf( rl.cy + rl.ringOuter );
		const bool vertical = hud.y < radarBottom;	// the radar is top left: only a HUD row that starts above its bottom can meet it
		radar = radar && ( !vertical || hud.x >= radarRight + Margin( H ));
		if( !( !vertical || hud.x >= radarRight + Margin( H )))
			gEngfuncs.Con_Printf( "NOTE scorehud %dx%d: hud x=%d radar right=%d margin=%d\n", W, H, hud.x, radarRight, Margin( H ));
		const Rect reserve = TopRightReserve( m );
		notices = notices && ( !Overlap( hud, reserve ) || DeathNoticeTop( m, hud ) >= hud.y + hud.h + Margin( H ));
	}
	Check( topRow, "score hud top: the three frames start at y == Margin( H ) (640x480 to 3840x2160)" );
	Check( sameSize, "score hud top: the frames have the bottom clock's row height and digits; the two score frames are one size" );
	Check( fits, "score hud top: the middle frame holds 3 digit cells and the clock's padding on both sides (the limit up to 150)" );
	Check( side, "score hud top: left score | limit | right score, side by side without overlap" );
	Check( centred, "score hud top: the middle frame is centred on the screen (within 1 px)" );
	Check( mirror, "score hud top: the two score frames are mirror images about the middle frame (within 1 px)" );
	Check( inside, "score hud top: all three frames lie inside the screen" );
	Check( clockFree, "score hud top: nothing of the score display meets the bottom clock frame" );
	Check( radar, "score hud top: the score display clears the default radar square by at least Margin( H )" );
	Check( notices, "score hud top: the death notices clear it (32, or below it by Margin( H ) when it meets the reserved corner)" );
}

// P15y: the round clock stays where it was in every mode (bomb defuse, team deathmatch, free-for-all): the bottom centre, Margin( H ) above the screen bottom
static void TestClockStaysBottom( void )
{
	bool atBottom = true, centred = true, label = true;
	for( int i = 0; i < kResN; i++ )
	{
		const Metrics m = MAt( kRes[i].w, kRes[i].h );
		const ClockLayout c = LayoutClock( m );
		atBottom = atBottom && c.box.y + c.box.h == kRes[i].h - Margin( kRes[i].h );
		centred = centred && ( 2 * c.box.x + c.box.w - kRes[i].w ) >= -2 && ( 2 * c.box.x + c.box.w - kRes[i].w ) <= 2;
		const TdmLayout t = LayoutTdm( m, c, 100 );
		label = label && t.limitLabel.y + t.limitLabel.h <= c.box.y;
	}
	Check( atBottom, "clock: the round clock ends Margin( H ) above the screen bottom at every resolution (unchanged in every mode)" );
	Check( centred, "clock: the round clock is centred" );
	Check( label, "clock: LayoutTdm around the bottom clock still puts the limit label above the frame" );
}

// P15y (human 2026-12-04): the Tab scoreboard of the team modes starts below the score display, never overlapping it; other modes keep HL's 15
static void TestScoreboardBelowScore( void )
{
	static const int res[8][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 1024 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } };
	bool below = true, margin = true, other = true, fits = true;
	for( int i = 0; i < 8; i++ )
	{
		const int W = res[i][0], H = res[i][1];
		const Metrics m = MAt( W, H );
		const Rect hud = ScoreHudBounds( m );
		const int top = ScoreboardTop( m, true );
		below = below && top >= hud.y + hud.h;
		margin = margin && top >= hud.y + hud.h + Margin( H );
		other = other && ScoreboardTop( m, false ) == 15 && kScoreboardTop == 15;
		fits = fits && top + 13 * 4 < H;	// room for the heading, the separator and a few rows (the list is the HL one, ROW_GAP 13)
		if( !( top >= hud.y + hud.h + Margin( H )))
			gEngfuncs.Con_Printf( "NOTE scoreboard %dx%d: top=%d hud bottom=%d\n", W, H, top, hud.y + hud.h );
	}
	Check( below, "scoreboard top: with the score display shown, the Tab scoreboard's first row is below the display's bottom edge (640x480 to 3840x2160)" );
	Check( margin, "scoreboard top: ... by at least Margin( H ), so the two never overlap" );
	Check( other, "scoreboard top: without the score display (every other mode) the scoreboard stays at HL's y = 15" );
	Check( fits, "scoreboard top: the scoreboard still fits on the screen" );
}

static void TestDeathNoticeTop( void )
{
	const Metrics m = MAt( 1600, 900 );
	const Rect reserve = TopRightReserve( m );
	Check( reserve.x + reserve.w == 1600 && reserve.y == 0 && reserve.w == 480 && reserve.h == 116, "death notices: the reserved corner is the right 30 % of the screen, 116 px high" );
	const Rect clear = { 600, 14, 400, 60 };
	Check( DeathNoticeTop( m, clear ) == 32, "death notices: a match HUD clear of the corner leaves them at 32" );
	const Rect meets = { 1200, 14, 400, 70 };
	Check( DeathNoticeTop( m, meets ) == 14 + 70 + Margin( 900 ), "death notices: a match HUD meeting the corner pushes them below it by Margin( H )" );
	const Rect none = { 0, 0, 0, 0 };
	Check( DeathNoticeTop( m, none ) == 32 && DeathNoticeTop( m, Rect{ 1200, 14, 0, 70 } ) == 32 && DeathNoticeTop( m, Rect{ 1200, 14, 400, 0 } ) == 32, "death notices: an empty match HUD rect leaves them at 32" );
	const Rect tiny = { 1500, 0, 90, 10 };
	Check( DeathNoticeTop( m, tiny ) == 32, "death notices: the push never goes above 32" );
	const Rect edge = { 1000, 14, 120, 40 };
	Check( DeathNoticeTop( m, edge ) == 32, "death notices: a match HUD that ends exactly at the corner's left edge does not meet it" );
}

// P15az.2: which top-centre score display is drawn (mode and phase wire values: classic 0, bomb defuse 1, team deathmatch 2, free-for-all 3; idle 0, freeze 1, live 2, ended 3)
static void TestScorePanel( void )
{
	using tf_score_panel::Panel;
	using tf_score_panel::PanelFor;
	Check( PanelFor( 0, 2, true, false ) == Panel::None && PanelFor( 0, 0, true, false ) == Panel::None, "score panel: plain (classic) deathmatch shows no team frames (the default game play is team rounds)" );
	Check( PanelFor( 0, 2, false, false ) == Panel::None, "score panel: classic single-player shows nothing" );
	Check( PanelFor( 1, 0, true, false ) == Panel::None, "score panel: bomb defuse idle (nobody on a team) shows nothing" );
	Check( PanelFor( 1, 1, true, false ) == Panel::Teams && PanelFor( 1, 2, true, false ) == Panel::Teams && PanelFor( 1, 3, true, false ) == Panel::Teams, "score panel: bomb defuse shows the team frames in freeze, live and ended" );
	Check( PanelFor( 1, 2, true, true ) == Panel::Teams, "score panel: bomb defuse keeps the last scores in the intermission" );
	Check( PanelFor( 1, 2, false, false ) == Panel::None, "score panel: bomb defuse in single-player (cannot happen) shows nothing" );
	Check( PanelFor( 2, 2, true, false ) == Panel::Teams && PanelFor( 2, 3, true, false ) == Panel::Teams && PanelFor( 2, 1, true, false ) == Panel::None && PanelFor( 2, 0, true, false ) == Panel::None, "score panel: team deathmatch unchanged (live and ended only)" );
	Check( PanelFor( 3, 2, true, false ) == Panel::FreeForAll && PanelFor( 3, 3, true, false ) == Panel::FreeForAll && PanelFor( 3, 0, true, false ) == Panel::None, "score panel: free-for-all unchanged (live and ended only)" );
	Check( PanelFor( 2, 2, false, false ) == Panel::None && PanelFor( 3, 2, false, false ) == Panel::None, "score panel: single-player shows nothing in any mode" );
	Check( PanelFor( 99, 2, true, false ) == Panel::None, "score panel: an unknown mode shows nothing" );
	Check( PanelFor( 4, 1, true, false ) == Panel::Teams && PanelFor( 4, 2, true, false ) == Panel::Teams && PanelFor( 4, 3, true, false ) == Panel::Teams && PanelFor( 4, 0, true, false ) == Panel::None,
		"score panel: team rounds (fy_ / aim_ / cs_, P15az.7) show the team frames in freeze, live and ended, nothing when idle" );
	Check( PanelFor( 4, 2, false, false ) == Panel::None && PanelFor( 4, 2, true, true ) == Panel::Teams, "score panel: team rounds in single-player show nothing; the intermission keeps the last scores" );
	Check( PanelFor( 5, 1, true, false ) == Panel::Teams && PanelFor( 5, 2, true, false ) == Panel::Teams && PanelFor( 5, 3, true, false ) == Panel::Teams && PanelFor( 5, 0, true, false ) == Panel::None && PanelFor( 5, 2, false, false ) == Panel::None,
		"score panel: VIP assassination (as_, P15ba.1) shows the team frames in freeze, live and ended, nothing when idle or in single-player" );
	Check( tf_score_panel::MiddleNumber( 5, 9 ) == 9 && tf_score_panel::MiddleNumber( 5, 0 ) == 0, "score panel: VIP assassination puts the round target in the middle frame" );
	Check( tf_score_panel::MiddleNumber( 4, 9 ) == 9 && tf_score_panel::MiddleNumber( 4, 0 ) == 0, "score panel: team rounds put the round target in the middle frame" );
	Check( tf_score_panel::MiddleNumber( 1, 9 ) == 9 && tf_score_panel::MiddleNumber( 2, 50 ) == 50, "score panel: the middle frame holds the round target (bomb defuse) or the kill limit (team deathmatch)" );
	Check( tf_score_panel::MiddleNumber( 0, 9 ) == 0 && tf_score_panel::MiddleNumber( 1, 0 ) == 0, "score panel: classic and a zero byte leave the middle frame empty" );
}

// P15bz.1: each HUD panel box is logged once per (name, rect) and screen size, not every frame
static void TestBoxLogOnce( void )
{
	using namespace hud_box_log;
	Reset();
	const Rect4 A = { 10, 10, 100, 40 }, B = { 120, 10, 100, 40 }, C = { 230, 10, 100, 40 }, H = { 20, 800, 200, 60 };
	bool first = ShouldLog( "tdm", A, 1600, 900 );
	bool again = ShouldLog( "tdm", A, 1600, 900 );
	Check( first && !again, "box log: the same (name, rect) is logged once" );
	Check( ShouldLog( "tdm", B, 1600, 900 ) && ShouldLog( "tdm", C, 1600, 900 ), "box log: three boxes under one name are logged once each" );
	bool extra = ShouldLog( "health", H, 1600, 900 );
	bool again2 = false;
	for( int round = 0; round < 10; round++ )
	{
		again2 |= ShouldLog( "health", H, 1600, 900 );
		again2 |= ShouldLog( "tdm", A, 1600, 900 );
		again2 |= ShouldLog( "tdm", B, 1600, 900 );
		again2 |= ShouldLog( "tdm", C, 1600, 900 );
	}
	Check( extra && !again2, "box log: alternating health and tdm boxes are never logged again (the per-frame flood)" );
	const Rect4 H2 = { 21, 800, 200, 60 };
	Check( ShouldLog( "health", H2, 1600, 900 ), "box log: a changed rect is logged" );
	Check( ShouldLog( "tdm", A, 1920, 1080 ) && !ShouldLog( "tdm", A, 1920, 1080 ), "box log: a new screen size logs the box again, once" );
	Reset();
	bool overflow = true;
	for( int i = 0; i < kMaxEntries; i++ ) overflow &= ShouldLog( "n", { i, 0, 1, 1 }, 800, 600 );
	bool seventeenth = ShouldLog( "n", { kMaxEntries, 0, 1, 1 }, 800, 600 );
	bool requery = ShouldLog( "n", { kMaxEntries, 0, 1, 1 }, 800, 600 );
	Check( overflow && seventeenth && !requery, "box log: the 17th entry replaces the oldest, no overflow, a re-query is not logged" );
	Check( ShouldLog( "n", { 0, 0, 1, 1 }, 800, 600 ), "box log: the replaced (oldest) entry is logged again" );
	Reset();
	Check( ShouldLog( "n", { 5, 0, 1, 1 }, 800, 600 ) && ShouldLog( "tdm", A, 1600, 900 ), "box log: after Reset any entry is logged" );
}

// P15bz.2: the real game forces the debug display cvars off; the player-facing ones are never in the list
static void TestDebugCvars( void )
{
	using namespace tf_debug_cvars;
	Check( IsForcedOff( "s_show" ) && IsForcedOff( "r_speeds" ) && IsForcedOff( "r_showtree" ) && IsForcedOff( "developer" ), "debug cvars: s_show, r_speeds, r_showtree and developer are forced off" );
	Check( IsForcedOff( "cl_showerror" ) && IsForcedOff( "cl_showevents" ) && IsForcedOff( "net_speeds" ) && IsForcedOff( "r_show_viewleaf" ) && IsForcedOff( "tf_spread_debug" ), "debug cvars: the other archived overlays, the renderer views and ours are forced off" );
	const char *kept[] = { "cl_showfps", "net_graph", "net_graphpos", "crosshair", "hud_draw", "dev_overview", "r_drawentities", "r_drawviewmodel", "volume", "gamma", NULL };
	bool keptOk = true;
	for( int i = 0; kept[i]; i++ ) keptOk &= !IsForcedOff( kept[i] );
	Check( keptOk, "debug cvars: the FPS counter, net_graph, the crosshair, the HUD and the player settings are not forced" );
	Check( !IsForcedOff( NULL ) && !IsForcedOff( "" ) && !IsForcedOff( "s_show2" ) && !IsForcedOff( "S_SHOW" ), "debug cvars: a null, empty or near name is not in the list" );
	bool unique = true, lower = true;
	for( int i = 0; i < kCount; i++ )
	{
		for( int j = i + 1; j < kCount; j++ ) unique &= strcmp( kForcedOff[i], kForcedOff[j] ) != 0;
		for( const char *c = kForcedOff[i]; *c; c++ ) lower &= !( *c >= 'A' && *c <= 'Z' );
	}
	Check( kCount >= 30 && unique && lower, "debug cvars: the list has no duplicate and only lower-case names" );
	Check( Applies( false ) && !Applies( true ), "debug cvars: forced in the real build, never in the test build" );
	Check( NeedsReset( 1.0f ) && NeedsReset( -2.0f ) && NeedsReset( 0.25f ) && !NeedsReset( 0.0f ), "debug cvars: only a nonzero value is reset" );
	double last = -1.0;
	bool first = Due( 10.0, last );
	bool tooSoon = Due( 10.2, last );
	bool later = Due( 10.0 + kRecheckSeconds, last );
	Check( first && !tooSoon && later, "debug cvars: the recheck runs at once, not within 0.5 s, then again after 0.5 s" );
	last = 50.0;
	Check( Due( 3.0, last ) && last == 3.0, "debug cvars: a clock that went back (new map) rechecks at once" );
}

void TF_HudPanelsSelfTest( int &passed, int &failed )
{
	s_passed = s_failed = 0;
	TestScaleRules();
	TestFont();
	TestSlash();
	TestBoxes();
	TestHealthLayout();
	TestAmmoLayout();
	TestAmmoEqualsHpRow();
	TestGuardPosition();
	TestBakeDigits();
	TestBakeIcons();
	TestValueRanges();
	TestArmourReadout();	// P15ba.7
	TestSweep();
	TestNeighbours();
	TestFireModeLayout();	// P12o
	TestLive();
	TestWeaponNames();
	TestWeaponSlotTable();	// P12t
	TestWeaponSlotTableAK47();	// P14v
	TestWeaponSlotTableMac10();	// P14w
	TestWeaponSlotTableM4A1();	// P15ao
	TestWeaponSlotTableScout();	// P15ap
	TestTdmLayout();	// P15s
	TestScoreHudTop();	// P15y
	TestClockStaysBottom();
	TestScoreboardBelowScore();
	TestDeathNoticeTop();
	TestScorePanel();	// P15az.2
	TestBoxLogOnce();	// P15bz.1
	TestDebugCvars();	// P15bz.2
	passed += s_passed;
	failed += s_failed;
}

#endif // TF_DEV_TESTS
