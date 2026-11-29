/*
hud_panels.cpp - HUD corner panels: layout, 5x7 code font, scale rules (Tactical Force P12f)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud_panels.h"
#include <math.h>
#include <stddef.h>

namespace hud_panels
{
static int RoundI( float v ) { return (int)floorf( v + 0.5f ); }
static int MaxI( int a, int b ) { return a > b ? a : b; }
static int MinI( int a, int b ) { return a < b ? a : b; }

// ---- font ----
// letters A-Z, then digits 0-9; width 5, bit 4 = leftmost column
static const Glyph kLetters[26] = {
	{ 5, { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },	// A
	{ 5, { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },	// B
	{ 5, { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },	// C
	{ 5, { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E } },	// D
	{ 5, { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },	// E
	{ 5, { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },	// F
	{ 5, { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },	// G
	{ 5, { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },	// H
	{ 5, { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },	// I
	{ 5, { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C } },	// J
	{ 5, { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },	// K
	{ 5, { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },	// L
	{ 5, { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } },	// M
	{ 5, { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 } },	// N
	{ 5, { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },	// O
	{ 5, { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },	// P
	{ 5, { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } },	// Q
	{ 5, { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },	// R
	{ 5, { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },	// S
	{ 5, { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },	// T
	{ 5, { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },	// U
	{ 5, { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } },	// V
	{ 5, { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A } },	// W
	{ 5, { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },	// X
	{ 5, { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } },	// Y
	{ 5, { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },	// Z
};
static const Glyph kDigitGlyphs[10] = {
	{ 5, { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },	// 0
	{ 5, { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },	// 1
	{ 5, { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } },	// 2
	{ 5, { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E } },	// 3
	{ 5, { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },	// 4
	{ 5, { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },	// 5
	{ 5, { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } },	// 6
	{ 5, { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },	// 7
	{ 5, { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },	// 8
	{ 5, { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },	// 9
};
static const Glyph kSpace = { 3, { 0, 0, 0, 0, 0, 0, 0 } };
static const Glyph kDash = { 5, { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } };
static const Glyph kDot = { 5, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C } };

const unsigned char kSlashRows[kSlashH] = { 0x1, 0x1, 0x2, 0x2, 0x4, 0x4, 0x8, 0x8 };

const Glyph *FindGlyph( char c )
{
	if( c >= 'a' && c <= 'z' ) c = (char)( c - 'a' + 'A' );
	if( c >= 'A' && c <= 'Z' ) return &kLetters[c - 'A'];
	if( c >= '0' && c <= '9' ) return &kDigitGlyphs[c - '0'];
	if( c == ' ' ) return &kSpace;
	if( c == '-' ) return &kDash;
	if( c == '.' ) return &kDot;
	return nullptr;
}

bool IsCovered( const char *s )
{
	if( !s || !*s ) return false;
	for( ; *s; s++ )
		if( !FindGlyph( *s )) return false;
	return true;
}

int TextWidth( const char *s, int scale )
{
	if( !s || !*s ) return 0;
	int w = 0, n = 0;
	for( ; *s; s++, n++ )
	{
		const Glyph *g = FindGlyph( *s );
		w += g ? g->width : kSpace.width;
	}
	return scale * ( w + n - 1 );
}

int RowRuns( unsigned mask, int width, Run *out, int maxRuns )
{
	int count = 0, start = -1;
	for( int col = 0; col <= width; col++ )
	{
		const bool on = col < width && ( mask & ( 1u << ( width - 1 - col ))) != 0;
		if( on && start < 0 ) start = col;
		else if( !on && start >= 0 )
		{
			if( count < maxRuns ) { out[count].x = start; out[count].w = col - start; }
			count++;
			start = -1;
		}
	}
	return count < maxRuns ? count : maxRuns;
}

// ---- scale rules ----
int Margin( int screenH )
{
	if( screenH <= 0 ) return 2;
	return MaxI( 2, RoundI( kMarginAt1080 * (float)screenH / 1080.0f ));
}

int RowPad( int screenH )
{
	if( screenH <= 0 ) return 2;
	return MaxI( 2, RoundI( kRowPadAt1080 * (float)screenH / 1080.0f ));
}

int LabelScale( int digitH ) { return MaxI( 1, ( digitH + 7 ) / 14 ); }
int SlashScale( int digitH ) { return MaxI( 1, digitH / kSlashH ); }

// A straight diagonal from the top right to the bottom left, about 1.8 px thick, with 4x4 supersampling per pixel.
// Replaces the 2 px stair steps of kSlashRows, which looked jagged (P12h human requirement).
int SlashCoverage( int px, int py, int scale )
{
	const int w = kSlashW * scale, h = kSlashH * scale;
	if( scale < 1 || px < 0 || py < 0 || px >= w || py >= h ) return 0;
	const float hw = 0.45f * scale;	// half the horizontal thickness
	int hit = 0;
	for( int j = 0; j < 4; j++ )
		for( int i = 0; i < 4; i++ )
		{
			const float sx = px + ( i + 0.5f ) / 4.0f, sy = py + ( j + 0.5f ) / 4.0f;
			const float xc = ( w - hw ) - ( w - 2.0f * hw ) * sy / (float)h;
			const float d = sx - xc;
			if( d >= -hw && d <= hw ) hit++;
		}
	return ( hit * 255 + 8 ) / 16;
}
int DisplayValue( int v ) { return v < 0 ? 0 : ( v > kMaxDisplay ? kMaxDisplay : v ); }

int Digits( int v )
{
	v = DisplayValue( v );
	return v >= 100 ? 3 : ( v >= 10 ? 2 : 1 );
}

bool DigitRatioOk( int smallH, int bigH )
{
	if( bigH <= 0 ) return false;
	const float r = (float)smallH / (float)bigH;
	return r >= kMinDigitRatio && r <= kMaxDigitRatio;
}

bool AmmoIsEmpty( bool hasClip, int clip, int reserve )
{
	return ( !hasClip || clip <= 0 ) && reserve <= 0;
}

int DigitX( const Rect &field, int digitW, int value, int index, bool rightAlign )
{
	if( rightAlign ) return field.x + field.w - ( Digits( value ) - index ) * digitW;
	return field.x + index * digitW;
}

// ---- layout ----
static Rect Centered( const Rect &strip, int x, int w, int h, int dy = 0 )
{
	return Rect{ x, strip.y + ( strip.h - h ) / 2 + dy, w, h };
}

HealthLayout LayoutHealth( const Metrics &m )
{
	const int P = hud_style::Pad( m.screenH ), M = Margin( m.screenH ), RP = RowPad( m.screenH );
	const int k = LabelScale( m.digitH ), Lh = kGlyphH * k;
	const int labelW = MaxI( TextWidth( "AC", k ), TextWidth( "HP", k ));
	const int numW = 3 * m.digitW;
	const int rowH = MaxI( m.digitH, Lh ) + 2 * RP;

	HealthLayout L;
	L.box = Rect{ M, m.screenH - M - 2 * rowH, P + labelW + P + numW + P, 2 * rowH };
	RowLayout *rows[2] = { &L.ac, &L.hp };
	const char *texts[2] = { "AC", "HP" };
	for( int i = 0; i < 2; i++ )
	{
		RowLayout &r = *rows[i];
		r.strip = Rect{ L.box.x, L.box.y + i * rowH, L.box.w, rowH };
		r.label = Centered( r.strip, L.box.x + P, TextWidth( texts[i], k ), Lh );
		r.field1 = Centered( r.strip, L.box.x + L.box.w - P - numW, numW, m.digitH, kSmallDigitInkDy );
		r.slash = Rect{ 0, 0, 0, 0 };
		r.field2 = Rect{ 0, 0, 0, 0 };
	}
	return L;
}

AmmoLayout LayoutAmmo( const Metrics &m, const AmmoInput &in )
{
	const int P = hud_style::Pad( m.screenH ), M = Margin( m.screenH ), RP = RowPad( m.screenH );
	const int k = LabelScale( m.digitH ), Lh = kGlyphH * k;
	const int ks = SlashScale( m.digitH ), Sw = kSlashW * ks, Sh = kSlashH * ks;
	const int sp = MaxI( 1, m.digitW / 3 );
	const bool hasIcon = in.iconW > 0 && in.iconH > 0;
	const int iconW = hasIcon ? in.iconW : 0, iconH = hasIcon ? in.iconH : 0;
	const int rowH = MaxI( MaxI( m.digitH, Lh ), iconH ) + 2 * RP;

	AmmoLayout L;
	L.clipCells = in.hasClip ? MaxI( kMinClipCells, Digits( in.clip )) : 0;
	L.reserveCells = MaxI( Digits( in.reserve ), Digits( in.maxReserve ));
	const int group = in.hasClip ? L.clipCells * m.digitW + sp + Sw + sp + L.reserveCells * m.digitW : L.reserveCells * m.digitW;
	const int rowW = P + ( hasIcon ? iconW + P : 0 ) + group + P;

	const bool hasName = kDrawWeaponStrip && in.nameW > 0;
	const bool hasSil = kDrawWeaponStrip && in.silW > 0 && in.silH > 0;
	const int nameH = hasName ? Lh + 2 * RP : 0;
	const int silH = hasSil ? in.silH + 2 * RP : 0;

	int w = rowW;
	if( hasName ) w = MaxI( w, P + in.nameW + P );
	if( hasSil ) w = MaxI( w, P + in.silW + P );
	const int h = nameH + silH + rowH;
	L.box = Rect{ m.screenW - M - w, m.screenH - M - h, w, h };

	L.nameStrip = Rect{ L.box.x, L.box.y, w, nameH };
	L.silStrip = Rect{ L.box.x, L.box.y + nameH, w, silH };
	L.ammo.strip = Rect{ L.box.x, L.box.y + nameH + silH, w, rowH };
	const int right = L.box.x + L.box.w - P;
	L.name = hasName ? Centered( L.nameStrip, right - in.nameW, in.nameW, Lh ) : Rect{ 0, 0, 0, 0 };
	L.silhouette = hasSil ? Centered( L.silStrip, right - in.silW, in.silW, in.silH ) : Rect{ 0, 0, 0, 0 };

	RowLayout &r = L.ammo;
	r.label = Rect{ 0, 0, 0, 0 };
	L.icon = hasIcon ? Centered( r.strip, L.box.x + P, iconW, iconH ) : Rect{ 0, 0, 0, 0 };
	const int gx = right - group;
	if( in.hasClip )
	{
		r.field1 = Centered( r.strip, gx, L.clipCells * m.digitW, m.digitH, kSmallDigitInkDy );
		r.slash = Centered( r.strip, gx + L.clipCells * m.digitW + sp, Sw, Sh );
		r.field2 = Centered( r.strip, r.slash.x + Sw + sp, L.reserveCells * m.digitW, m.digitH, kSmallDigitInkDy );
	}
	else
	{
		r.field1 = Rect{ 0, 0, 0, 0 };
		r.slash = Rect{ 0, 0, 0, 0 };
		r.field2 = Centered( r.strip, gx, L.reserveCells * m.digitW, m.digitH, kSmallDigitInkDy );
	}
	return L;
}

// ---- neighbours ----
int ReservedAmmoTop( const Metrics &m, int maxSilH, int maxIconH )
{
	const int M = Margin( m.screenH ), RP = RowPad( m.screenH );
	const int k = LabelScale( m.digitH ), Lh = kGlyphH * k;
	const int rowH = MaxI( MaxI( m.digitH, Lh ), maxIconH > 0 ? maxIconH : 0 ) + 2 * RP;
	int top = m.screenH - M - rowH;
	if( kDrawWeaponStrip )
	{
		top -= Lh + 2 * RP;
		if( maxSilH > 0 ) top -= maxSilH + 2 * RP;
	}
	return top;
}

int PickupHistoryBase( int screenH, int reservedTop, int pad, int gap )
{
	return MinI( screenH, reservedTop - pad + kHistoryLead + gap );
}

int SecondaryRowY( int reservedTop, int pad, int fontH ) { return reservedTop - pad - fontH; }
int AmmoSecondaryIconY( int reservedTop, int pad, int fontH ) { return SecondaryRowY( reservedTop, pad, fontH ) - fontH - fontH / 4; }
}
