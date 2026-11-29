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

// A straight diagonal from the top right to the bottom left, about 0.9 * h / 8 px thick, with 4x4 supersampling per pixel.
// Replaces the 2 px stair steps of kSlashRows, which looked jagged (P12h human requirement). P12j: any cell size w x h.
int SlashCoverageWH( int px, int py, int w, int h )
{
	if( w < 2 || h < 2 || px < 0 || py < 0 || px >= w || py >= h ) return 0;
	const float hw = 0.45f * ( (float)h / 8.0f );	// half the horizontal thickness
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

int SlashCoverage( int px, int py, int scale )
{
	if( scale < 1 ) return 0;
	return SlashCoverageWH( px, py, kSlashW * scale, kSlashH * scale );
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


// ---- P12j: scale ----
ScaledGlyph ScaleGlyph( const GlyphSrc &g, float scale )
{
	ScaledGlyph o = { 0, 0, 0.0f, 0.0f };
	if( g.cropW <= 0 || g.cropH <= 0 || !( scale > 0.0f )) return o;
	o.texW = MaxI( 1, RoundI( g.cropW * scale ));
	o.texH = MaxI( 1, RoundI( g.cropH * scale ));
	const bool ink = g.inkW > 0 && g.inkH > 0;
	const float ix = ink ? (float)g.inkX : 0.0f, iy = ink ? (float)g.inkY : 0.0f;
	const float iw = ink ? (float)g.inkW : (float)g.cropW, ih = ink ? (float)g.inkH : (float)g.cropH;
	o.inkCX = ( ix + iw * 0.5f ) * (float)o.texW / (float)g.cropW;
	o.inkCY = ( iy + ih * 0.5f ) * (float)o.texH / (float)g.cropH;
	return o;
}

float AmmoScale( const Scaled &s, const GlyphSrc &icon )
{
	if( icon.cropW <= 0 || icon.cropH <= 0 ) return 0.0f;
	const float inkH = (float)( icon.inkH > 0 ? icon.inkH : icon.cropH );
	float a = kAmmoCellOfRow * (float)s.R / (float)kAmmoCell;
	const float b = kAmmoInkMaxOfRow * (float)s.R / inkH;
	const float c = (float)RoundI( kAmmoCellOfRow * (float)s.R ) / (float)icon.cropW;
	if( b < a ) a = b;
	if( c < a ) a = c;
	return a;
}

int HealthWidth( const Scaled &s )
{
	const int colW = MaxI( s.cross.texW, s.suit.texW );
	return s.pad + colW + ( colW > 0 ? s.iconGap : 0 ) + 3 * s.digitW + s.pad;
}

int AmmoWorstWidth( const Scaled &s )
{
	const GlyphSrc cell = { kAmmoCell, kAmmoCell, 0, 0, 0, 0 };
	const ScaledGlyph ic = ScaleGlyph( cell, AmmoScale( s, cell ));
	const int group = 3 * s.digitW + s.sp + s.slashW + s.sp + 3 * s.digitW;
	return s.pad + ic.texW + s.pad + group + s.pad;
}

static Scaled Derive( const Metrics &m, int R, float sh )
{
	Scaled s;
	const int srcW = m.digitW > 0 ? m.digitW : 12, srcH = m.digitH > 0 ? m.digitH : 16;
	s.R = R;
	s.hudScale = sh;
	s.digitH = MaxI( 1, RoundI( 2.0f * (float)R / 3.0f ));
	s.digitW = MaxI( 1, RoundI( (float)s.digitH * (float)srcW / (float)srcH ));
	s.digitScale = (float)s.digitH / (float)srcH;
	s.slashH = s.digitH;
	s.slashW = MaxI( 2, RoundI( (float)s.digitH * 0.5f ));
	s.sp = MaxI( 1, RoundI( (float)s.digitW / 3.0f ));
	s.pad = MaxI( 2, RoundI( (float)R / 8.0f ));
	s.iconGap = MaxI( 2, RoundI( (float)R / 6.0f ));
	s.margin = MaxI( 2, RoundI( (float)R / 3.0f ));
	s.radius = MaxI( 2, RoundI( (float)R / 6.0f ));
	{
		const float inkH = (float)( m.cross.inkH > 0 ? m.cross.inkH : m.cross.cropH );
		s.cross = inkH > 0.0f ? ScaleGlyph( m.cross, (float)s.digitH / inkH ) : ScaleGlyph( m.cross, 0.0f );
		// the armour vest has no source art: it is rasterised at digit height, ink = the whole cell
		s.suit = ScaledGlyph{ 0, 0, 0.0f, 0.0f };
		if( m.suit.cropW > 0 )
		{
			s.suit.texH = s.digitH;
			s.suit.texW = MaxI( 2, RoundI( (float)s.digitH * kVestAspect ));
			s.suit.inkCX = (float)s.suit.texW * 0.5f;
			s.suit.inkCY = (float)s.suit.texH * 0.5f;
		}
	}
	const float inkCY = m.digitInkH > 0 ? ( (float)m.digitInkY + (float)m.digitInkH * 0.5f ) * (float)s.digitH / (float)srcH : (float)s.digitH * 0.5f;
	s.digitY = RoundI( (float)R * 0.5f - inkCY );
	s.capW = m.screenW / 4;
	s.capH = m.screenH / 4;
	return s;
}

Scaled PanelScale( const Metrics &m )
{
	const float sh = m.hudScale < 1.0f ? 1.0f : m.hudScale;
	const int R0 = MaxI( kMinRow, RoundI( (float)m.screenH * sh / kRowDivisor ));
	for( int R = R0; R >= kMinRow; R-- )
	{
		const Scaled s = Derive( m, R, sh );
		if( HealthWidth( s ) <= s.capW && 2 * R <= s.capH && AmmoWorstWidth( s ) <= s.capW && R <= s.capH )
			return s;
	}
	return Derive( m, kMinRow, sh );
}

// ---- layout ----
static const Rect kNoRect = { 0, 0, 0, 0 };
static Rect Centered( const Rect &strip, int x, int w, int h, int dy = 0 )
{
	return Rect{ x, strip.y + ( strip.h - h ) / 2 + dy, w, h };
}

HealthLayout LayoutHealth( const Metrics &m )
{
	HealthLayout L;
	const Scaled s = PanelScale( m );
	L.s = s;
	const int R = s.R, P = s.pad, M = s.margin;
	const int colW = MaxI( s.cross.texW, s.suit.texW );
	const int gapH = colW > 0 ? s.iconGap : 0;
	const int numW = 3 * s.digitW;

	L.box = Rect{ M, m.screenH - M - 2 * R, P + colW + gapH + numW + P, 2 * R };
	RowLayout *rows[2] = { &L.ac, &L.hp };
	for( int i = 0; i < 2; i++ )
	{
		RowLayout &r = *rows[i];
		r.strip = Rect{ L.box.x, L.box.y + i * R, L.box.w, R };
		r.label = kNoRect;
		r.field1 = Rect{ L.box.x + P + colW + gapH, r.strip.y + s.digitY, numW, s.digitH };
		r.slash = kNoRect;
		r.field2 = kNoRect;
	}
	const ScaledGlyph *g[2] = { &s.suit, &s.cross };
	Rect *out[2] = { &L.acIcon, &L.hpIcon };
	const Rect *strips[2] = { &L.ac.strip, &L.hp.strip };
	for( int i = 0; i < 2; i++ )
	{
		if( g[i]->texW <= 0 ) { *out[i] = kNoRect; continue; }
		*out[i] = Rect{ L.box.x + P + RoundI( (float)colW * 0.5f - g[i]->inkCX ), strips[i]->y + RoundI( (float)R * 0.5f - g[i]->inkCY ), g[i]->texW, g[i]->texH };
	}
	return L;
}

AmmoLayout LayoutAmmo( const Metrics &m, const AmmoInput &in )
{
	AmmoLayout L;
	const Scaled s = PanelScale( m );
	L.s = s;
	const int R = s.R, P = s.pad, M = s.margin, RP = RowPad( m.screenH );
	const int k = LabelScale( m.digitH ), Lh = kGlyphH * k;
	const int sp = s.sp, Sw = s.slashW, Sh = s.slashH;
	ScaledGlyph ic = { 0, 0, 0.0f, 0.0f };
	if( in.iconW > 0 && in.iconH > 0 )
	{
		const GlyphSrc src = { in.iconW, in.iconH, in.iconInkX, in.iconInkY, in.iconInkW, in.iconInkH };
		ic = ScaleGlyph( src, AmmoScale( s, src ));
	}
	const bool hasIcon = ic.texW > 0;

	L.clipCells = in.hasClip ? MaxI( kMinClipCells, Digits( in.clip )) : 0;
	L.reserveCells = MaxI( Digits( in.reserve ), Digits( in.maxReserve ));
	const int group = in.hasClip ? L.clipCells * s.digitW + sp + Sw + sp + L.reserveCells * s.digitW : L.reserveCells * s.digitW;
	const int rowW = P + ( hasIcon ? ic.texW + P : 0 ) + group + P;

	const bool hasName = kDrawWeaponStrip && in.nameW > 0;
	const bool hasSil = kDrawWeaponStrip && in.silW > 0 && in.silH > 0;
	const int nameH = hasName ? Lh + 2 * RP : 0;
	const int silH = hasSil ? in.silH + 2 * RP : 0;

	int w = rowW;
	if( hasName ) w = MaxI( w, P + in.nameW + P );
	if( hasSil ) w = MaxI( w, P + in.silW + P );
	const int h = nameH + silH + R;
	L.box = Rect{ m.screenW - M - w, m.screenH - M - h, w, h };

	L.nameStrip = Rect{ L.box.x, L.box.y, w, nameH };
	L.silStrip = Rect{ L.box.x, L.box.y + nameH, w, silH };
	L.ammo.strip = Rect{ L.box.x, L.box.y + nameH + silH, w, R };
	const int right = L.box.x + L.box.w - P;
	L.name = hasName ? Centered( L.nameStrip, right - in.nameW, in.nameW, Lh ) : kNoRect;
	L.silhouette = hasSil ? Centered( L.silStrip, right - in.silW, in.silW, in.silH ) : kNoRect;

	RowLayout &r = L.ammo;
	r.label = kNoRect;
	L.icon = hasIcon ? Rect{ L.box.x + P, r.strip.y + RoundI( (float)R * 0.5f - ic.inkCY ), ic.texW, ic.texH } : kNoRect;
	const int gx = right - group;
	const int fy = r.strip.y + s.digitY;
	if( in.hasClip )
	{
		r.field1 = Rect{ gx, fy, L.clipCells * s.digitW, s.digitH };
		r.slash = Rect{ gx + L.clipCells * s.digitW + sp, r.strip.y + ( R - Sh ) / 2, Sw, Sh };
		r.field2 = Rect{ r.slash.x + Sw + sp, fy, L.reserveCells * s.digitW, s.digitH };
	}
	else
	{
		r.field1 = kNoRect;
		r.slash = kNoRect;
		r.field2 = Rect{ gx, fy, L.reserveCells * s.digitW, s.digitH };
	}
	return L;
}

// ---- neighbours ----
int ReservedAmmoTop( const Metrics &m, int maxSilH, int maxIconH )
{
	( void )maxIconH;
	const Scaled s = PanelScale( m );
	int top = m.screenH - s.margin - s.R;
	if( kDrawWeaponStrip )
	{
		const int Lh = kGlyphH * LabelScale( m.digitH ), RP = RowPad( m.screenH );
		top -= Lh + 2 * RP;
		if( maxSilH > 0 ) top -= maxSilH + 2 * RP;
	}
	return (int)floorf( (float)top / s.hudScale );	// HUD space: the neighbours are drawn by engine calls
}

int PickupHistoryBase( int screenH, int reservedTop, int pad, int gap )
{
	return MinI( screenH, reservedTop - pad + kHistoryLead + gap );
}

int SecondaryRowY( int reservedTop, int pad, int fontH ) { return reservedTop - pad - fontH; }
int AmmoSecondaryIconY( int reservedTop, int pad, int fontH ) { return SecondaryRowY( reservedTop, pad, fontH ) - fontH - fontH / 4; }
}
