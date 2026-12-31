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
#include <string.h>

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
static const Glyph kSlashGlyph = { 5, { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } };	// P15cv.3: "/" of the hostage targets (RESCUED 1 / 2)
static const Glyph kInfinity = { 9, { 0x000, 0x0C6, 0x129, 0x111, 0x129, 0x0C6, 0x000 } };	// P15cr.4: "~" is the infinity mark of a survivor's reserve

const unsigned char kSlashRows[kSlashH] = { 0x1, 0x1, 0x2, 0x2, 0x4, 0x4, 0x8, 0x8 };

const Glyph *FindGlyph( char c )
{
	if( c >= 'a' && c <= 'z' ) c = (char)( c - 'a' + 'A' );
	if( c >= 'A' && c <= 'Z' ) return &kLetters[c - 'A'];
	if( c >= '0' && c <= '9' ) return &kDigitGlyphs[c - '0'];
	if( c == ' ' ) return &kSpace;
	if( c == '-' ) return &kDash;
	if( c == '.' ) return &kDot;
	if( c == '~' ) return &kInfinity;
	if( c == '/' ) return &kSlashGlyph;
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
	const float hw = 0.09f * (float)h;	// half the horizontal thickness: 0.18 h, the bold digit stroke (P12k)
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
int DisplayClip( int v ) { return v < 0 ? 0 : ( v > kMaxClip ? kMaxClip : v ); }

int Digits( int v )
{
	v = DisplayValue( v );
	return v >= 1000 ? 4 : ( v >= 100 ? 3 : ( v >= 10 ? 2 : 1 ));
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


// ---- P12k: boxes are 10 % x 10 % of the screen ----
int BoxW( int screenW ) { return MaxI( 1, RoundI( kBoxFraction * (float)screenW )); }
int BoxH( int screenH ) { return MaxI( 1, RoundI( kBoxFraction * (float)screenH )); }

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

static int DigitW( int digitH ) { return MaxI( 2, RoundI( (float)digitH * kDigitAspect )); }
static int PadOf( int boxH ) { return MaxI( 2, RoundI( (float)boxH * 0.08f )); }
static int GapOf( int digitH ) { return MaxI( 2, RoundI( (float)digitH * 0.30f )); }
static int SlashWOf( int digitH ) { return MaxI( 2, RoundI( (float)digitH * kSlashOfDigit )); }
static int SpOf( int digitW ) { return MaxI( 1, RoundI( (float)digitW * 0.25f )); }
static int IconMaxH( int digitH ) { return MaxI( 1, RoundI( kAmmoIconMaxH * (float)digitH )); }
static int IconMaxW( int digitH ) { return MaxI( 1, RoundI( kAmmoIconMaxW * (float)digitH )); }

int AmmoWorstWidth( int digitH )
{
	const int dw = DigitW( digitH ), sp = SpOf( dw );
	return IconMaxW( digitH ) + GapOf( digitH ) + kClipCells * dw + sp + SlashWOf( digitH ) + sp + kReserveCells * dw;
}

static int HealthContentWidth( int digitH )
{
	const int vestW = MaxI( 2, RoundI( (float)digitH * kVestAspect ));
	return MaxI( digitH, vestW ) + GapOf( digitH ) + kHealthCells * DigitW( digitH );
}

// the one digit height of both panels: from the health row, shrunk until the health content and the worst-case ammo row (3 / 3 digits) fit the box width
int CommonDigit( int screenW, int screenH )
{
	const int bw = BoxW( screenW ), bh = BoxH( screenH ), P = PadOf( bh );
	int D = MaxI( kMinDigit, RoundI( kHealthDigitOfRow * (float)( bh / 2 )));
	while( D > kMinDigit && ( HealthContentWidth( D ) + 2 * P > bw || AmmoWorstWidth( D ) + 2 * P > bw )) D--;
	return D;
}

int HealthCellsFor( int maxHealth )
{
	return maxHealth > 9999 ? kHealthCells + 1 : kHealthCells;
}

int DigitsWide( int value )
{
	const int v = value < 0 ? 0 : ( value > kMaxHealthDisplay ? kMaxHealthDisplay : value );
	return v >= 10000 ? 5 : ( v >= 1000 ? 4 : ( v >= 100 ? 3 : ( v >= 10 ? 2 : 1 )));
}

HealthLayout LayoutHealth( const Metrics &m, int cells )
{
	HealthLayout L;
	if( cells < kHealthCells )
		cells = kHealthCells;
	const int bw = BoxW( m.screenW ), bh = BoxH( m.screenH ), M = Margin( m.screenH );
	L.box = Rect{ M, m.screenH - M - bh, bw, bh };
	const int h1 = bh / 2;
	L.acStrip = Rect{ L.box.x, L.box.y, bw, h1 };
	L.hpStrip = Rect{ L.box.x, L.box.y + h1, bw, bh - h1 };
	const int D = CommonDigit( m.screenW, m.screenH );
	L.digitH = D;
	L.digitW = DigitW( D );
	L.radius = MaxI( 2, RoundI( (float)bh / 12.0f ));

	const int vestW = MaxI( 2, RoundI( (float)D * kVestAspect ));
	const int colW = MaxI( D, vestW );
	if( cells > kHealthCells )	// P15cs.1: five cells: the digits get narrower (the height stays the common one) until the content fits the box
	{
		const int avail = bw - 2 * PadOf( bh ) - colW - GapOf( D );
		if( cells * L.digitW > avail )
			L.digitW = MaxI( 2, avail / cells );
	}
	const int content = colW + GapOf( D ) + cells * L.digitW;
	const int x0 = L.box.x + ( bw - content ) / 2;
	const Rect *strips[2] = { &L.acStrip, &L.hpStrip };
	Rect *icons[2] = { &L.acIcon, &L.hpIcon };
	Rect *fields[2] = { &L.acField, &L.hpField };
	const int iw[2] = { vestW, D };
	for( int i = 0; i < 2; i++ )
	{
		const Rect &s = *strips[i];
		*icons[i] = Rect{ x0 + ( colW - iw[i] ) / 2, s.y + ( s.h - D ) / 2, iw[i], D };
		*fields[i] = Rect{ x0 + colW + GapOf( D ), s.y + ( s.h - D ) / 2, cells * L.digitW, D };
	}
	return L;
}

AmmoLayout LayoutAmmo( const Metrics &m, const AmmoInput &in )
{
	AmmoLayout L;
	const Rect none = { 0, 0, 0, 0 };
	const int bw = BoxW( m.screenW ), bh = BoxH( m.screenH ), M = Margin( m.screenH );
	const int rowH = bh - bh / 2;	// P12k human correction: the ammo box is one health row high (the HP row)
	L.box = Rect{ m.screenW - M - bw, m.screenH - M - rowH, bw, rowH };
	L.strip = L.box;
	const int D = CommonDigit( m.screenW, m.screenH );
	L.digitH = D;
	L.digitW = DigitW( D );
	L.radius = MaxI( 2, RoundI( (float)bh / 12.0f ));
	const int dw = L.digitW, sp = SpOf( dw ), Sw = SlashWOf( D );
	L.slashW = Sw;
	L.slashH = D;

	ScaledGlyph ic = { 0, 0, 0.0f, 0.0f };
	if( in.iconW > 0 && in.iconH > 0 )
	{
		const GlyphSrc src = { in.iconW, in.iconH, in.iconInkX, in.iconInkY, in.iconInkW, in.iconInkH };
		float sc = (float)IconMaxH( D ) / (float)in.iconH;
		const float sw = (float)IconMaxW( D ) / (float)in.iconW;
		if( sw < sc ) sc = sw;
		ic = ScaleGlyph( src, sc );
	}
	const bool hasIcon = ic.texW > 0;

	// fixed slots (P12k): clip 3 cells right aligned, reserve 4 cells left aligned, the icon centred in a fixed slot: nothing moves with a value or a weapon
	L.clipCells = in.hasClip ? kClipCells : 0;
	L.reserveCells = kReserveCells;
	const int slotW = IconMaxW( D );
	const int group = in.hasClip ? L.clipCells * dw + sp + Sw + sp + L.reserveCells * dw : L.reserveCells * dw;
	const int rowW = ( hasIcon ? slotW + GapOf( D ) : 0 ) + group;
	const int x0 = L.box.x + ( bw - rowW ) / 2;
	const int fy = L.box.y + ( rowH - D ) / 2;
	L.iconSlot = hasIcon ? Rect{ x0, L.box.y, slotW, rowH } : none;
	L.icon = hasIcon ? Rect{ x0 + ( slotW - ic.texW ) / 2, L.box.y + RoundI( (float)rowH * 0.5f - ic.inkCY ), ic.texW, ic.texH } : none;
	const int gx = x0 + ( hasIcon ? slotW + GapOf( D ) : 0 );
	if( in.hasClip )
	{
		L.clip = Rect{ gx, fy, L.clipCells * dw, D };
		L.slash = Rect{ gx + L.clipCells * dw + sp, fy, Sw, D };
		L.reserve = Rect{ L.slash.x + Sw + sp, fy, L.reserveCells * dw, D };
	}
	else
	{
		L.clip = none;
		L.slash = none;
		L.reserve = Rect{ gx, fy, L.reserveCells * dw, D };
	}
	return L;
}

// ---- P15j: the round clock frame ----
ClockLayout LayoutClock( const Metrics &m )
{
	ClockLayout L;
	const int bh = BoxH( m.screenH ), M = Margin( m.screenH );
	const int rowH = bh - bh / 2;	// the ammo box height
	const int D = CommonDigit( m.screenW, m.screenH );
	L.digitH = D;
	L.digitW = DigitW( D );
	L.colonW = MaxI( 2, RoundI( (float)L.digitW * 0.5f ));
	L.radius = MaxI( 2, RoundI( (float)bh / 12.0f ));
	const int textW = 4 * L.digitW + L.colonW;
	const float s = (float)rowH / kClockRefH;
	L.pad = MaxI( 2, RoundI( kClockPadAtRef * s ));
	L.iconGap = MaxI( 1, RoundI( kClockIconGapAtRef * s ));
	const int isz = MaxI( 4, RoundI( kClockIconOfH * (float)rowH ));
	const int w = L.pad + isz + L.iconGap + textW + L.pad;
	L.box = Rect{ ( m.screenW - w ) / 2, m.screenH - M - rowH, w, rowH };
	L.icon = Rect{ L.box.x + L.pad, L.box.y + ( rowH - isz ) / 2, isz, isz };
	const int cd = MaxI( 2, RoundI( kCircleOfH * (float)rowH ));
	L.circle = Rect{ L.box.x - MaxI( 1, RoundI( kCircleGapOfH * (float)rowH )) - cd, L.box.y + ( rowH - cd ) / 2, cd, cd };
	const int y = L.box.y + ( rowH - D ) / 2;
	int x = L.icon.x + isz + L.iconGap;
	for( int i = 0; i < kClockChars; i++ )
	{
		const int cw = i == 2 ? L.colonW : L.digitW;
		L.cell[i] = Rect{ x, y, cw, D };
		x += cw;
	}
	return L;
}

// P15s: the frames are as high as the clock frame, share its y, and sit one clock padding away on each side; the label sits one pad above the clock frame
TdmLayout LayoutTdm( const Metrics &m, const ClockLayout &clock, int limitLabelW )
{
	TdmLayout T;
	const int scale = LabelScale( clock.digitH );
	T.labelScale = scale;
	T.gap = clock.pad;
	const int labelW = TextWidth( "REB", scale );	// the widest of "SF" / "REB"
	const int cells = kTdmScoreCells * clock.digitW;
	const int w = clock.pad + labelW + clock.iconGap + cells + clock.pad;
	const Rect &c = clock.box;
	T.sf = Rect{ c.x - T.gap - w, c.y, w, c.h };
	T.rebel = Rect{ c.x + c.w + T.gap, c.y, w, c.h };
	const int labelH = kGlyphH * scale;
	const int ly = c.y + ( c.h - labelH ) / 2;
	const int fy = c.y + ( c.h - clock.digitH ) / 2;
	T.sfLabel = Rect{ T.sf.x + clock.pad, ly, TextWidth( "SF", scale ), labelH };
	T.rebelLabel = Rect{ T.rebel.x + clock.pad, ly, labelW, labelH };
	T.sfField = Rect{ T.sf.x + clock.pad + labelW + clock.iconGap, fy, cells, clock.digitH };
	T.rebelField = Rect{ T.rebel.x + clock.pad + labelW + clock.iconGap, fy, cells, clock.digitH };
	const int lw = limitLabelW > 0 ? limitLabelW : 0;
	const bool upperHalf = c.y + c.h / 2 < m.screenH / 2;	// P15y: the top clock puts the label below the frame, toward the screen centre
	T.limitLabel = Rect{ c.x + ( c.w - lw ) / 2, upperHalf ? c.y + c.h + clock.pad : c.y - clock.pad / 2 - labelH, lw, labelH };
	return T;
}

// P15cm.5: the three hostage frames sit centred on the bottom clock's x, one margin above it; each is as high as the clock frame and as wide as pad + label + gap + 2 digit cells + pad (the label width of the widest word)
HostageLayout LayoutHostage( const Metrics &m )
{
	const ClockLayout clock = LayoutClock( m );
	HostageLayout H;
	const int scale = LabelScale( clock.digitH );
	H.labelScale = scale;
	H.gap = clock.pad;
	const int labelW = TextWidth( "RESCUED", scale );
	const int cells = kHostageCells * clock.digitW;
	const int suffixW = TextWidth( "/ 99", scale );	// P15cv.3: the target
	const int w = clock.pad + labelW + clock.iconGap + cells + clock.iconGap + suffixW + clock.pad;
	const int total = 3 * w + 2 * H.gap;
	const int x0 = ( m.screenW - total ) / 2;
	const int y = clock.box.y - Margin( m.screenH ) - clock.box.h;
	const int labelH = kGlyphH * scale;
	const char *words[3] = { "ALIVE", "RESCUED", "DEAD" };
	for( int i = 0; i < 3; i++ )
	{
		const int x = x0 + i * ( w + H.gap );
		H.frame[i] = Rect{ x, y, w, clock.box.h };
		H.label[i] = Rect{ x + clock.pad, y + ( clock.box.h - labelH ) / 2, TextWidth( words[i], scale ), labelH };
		H.field[i] = Rect{ x + clock.pad + labelW + clock.iconGap, y + ( clock.box.h - clock.digitH ) / 2, cells, clock.digitH };
		H.suffix[i] = Rect{ H.field[i].x + cells + clock.iconGap, H.label[i].y, suffixW, labelH };
	}
	return H;
}

int SpectateTextTop( const Metrics &m, int lineH, bool hostageCounts )
{
	int y = m.screenH - lineH * 5;
	if( hostageCounts )
	{
		const HostageLayout H = LayoutHostage( m );
		const int above = H.frame[0].y - Margin( m.screenH ) - ( lineH * 2 + 4 );
		if( above < y )
			y = above;
	}
	return y;
}

static Rect UnionOf( const Rect &a, const Rect &b )
{
	if( a.w <= 0 || a.h <= 0 ) return b;
	if( b.w <= 0 || b.h <= 0 ) return a;
	const int x0 = MinI( a.x, b.x ), y0 = MinI( a.y, b.y );
	const int x1 = MaxI( a.x + a.w, b.x + b.w ), y1 = MaxI( a.y + a.h, b.y + b.h );
	return Rect{ x0, y0, x1 - x0, y1 - y0 };
}

ClockLayout ScoreAnchor( const Metrics &m )
{
	ClockLayout L = LayoutClock( m );	// the sizes of the bottom clock
	const int w = 2 * L.pad + kTdmScoreCells * L.digitW;	// the middle frame: the kill limit, 3 digit cells
	L.box = Rect{ ( m.screenW - w ) / 2, Margin( m.screenH ), w, L.box.h };
	return L;
}

Rect ScoreHudBounds( const Metrics &m )
{
	const ClockLayout a = ScoreAnchor( m );
	const TdmLayout t = LayoutTdm( m, a, 0 );
	return UnionOf( UnionOf( t.sf, a.box ), t.rebel );
}

int ScoreboardTop( const Metrics &m, bool scoreHudShown )
{
	if( !scoreHudShown )
		return kScoreboardTop;
	const Rect r = ScoreHudBounds( m );
	const int below = r.y + r.h + Margin( m.screenH );
	return below > kScoreboardTop ? below : kScoreboardTop;
}

// ---- P15ch.1: the player marks ----
int MarkCoverage( int px, int py, int side, MarkShape s )
{
	if( side <= 0 || px < 0 || py < 0 || px >= side || py >= side ) return 0;
	if( s == MarkShape::Square )
	{
		const bool edge = px == 0 || py == 0 || px == side - 1 || py == side - 1;
		return edge && side > 2 ? 170 : 255;	// a 1 px soft edge
	}
	const int inset = side >= 12 ? RoundI( 0.20f * (float)side ) : ( side >= 8 ? 1 : 0 );	// a small mark (human 2026-12-24: 25 % squares) keeps its X readable: no inset under 8 px
	if( px < inset || py < inset || px >= side - inset || py >= side - inset ) return 0;
	const float t = 0.16f * (float)side > 1.6f ? (float)MaxI( 1, RoundI( 0.16f * (float)side )) : 1.6f;	// arm thickness: at least 1.6 px so the arms stay solid on a small mark
	const float d1 = fabsf( (float)( px - py )) * 0.70710678f, d2 = fabsf( (float)( px + py - ( side - 1 ))) * 0.70710678f;
	const float d = d1 < d2 ? d1 : d2;
	const float c = ( t * 0.5f + 0.5f - d ) * 255.0f;
	return c <= 0.0f ? 0 : ( c >= 255.0f ? 255 : (int)c );
}

MarksLayout LayoutMarks( const Metrics &m, int sfCount, int rebelCount, const MarkSize &size )
{
	MarksLayout L;
	memset( &L, 0, sizeof( L ));
	sfCount = sfCount < 0 ? 0 : ( sfCount > tf_player_marks::kMaxSubjects ? tf_player_marks::kMaxSubjects : sfCount );
	rebelCount = rebelCount < 0 ? 0 : ( rebelCount > tf_player_marks::kMaxSubjects ? tf_player_marks::kMaxSubjects : rebelCount );
	L.sfCount = sfCount;
	L.rebelCount = rebelCount;
	const ClockLayout a = ScoreAnchor( m );
	const TdmLayout t = LayoutTdm( m, a, 0 );
	L.side = MaxI( 2, RoundI( size.sideOfFrame * (float)t.sf.h ));
	L.gap = MaxI( 2, RoundI( size.gapOfSide * (float)L.side ));
	const int pitch = L.side + L.gap;
	const int top = t.sf.y + t.sf.h + RowPad( m.screenH );
	Rect b = Rect{ 0, 0, 0, 0 };
	for( int k = 0; k < sfCount; k++ )
	{
		const int row = k / tf_player_marks::kPerRow, col = k % tf_player_marks::kPerRow;
		L.sf[k] = Rect{ t.sf.x + t.sf.w - L.side - col * pitch, top + row * pitch, L.side, L.side };
		b = UnionOf( b, L.sf[k] );
	}
	for( int k = 0; k < rebelCount; k++ )
	{
		const int row = k / tf_player_marks::kPerRow, col = k % tf_player_marks::kPerRow;
		L.rebel[k] = Rect{ t.rebel.x + col * pitch, top + row * pitch, L.side, L.side };
		b = UnionOf( b, L.rebel[k] );
	}
	L.bounds = b;
	return L;
}

Rect MatchHudBounds( const Metrics &m, const MarksLayout &marks )
{
	return UnionOf( ScoreHudBounds( m ), marks.bounds );
}

int ScoreboardTopFor( const Metrics &m, const Rect &matchHud )
{
	if( matchHud.w <= 0 || matchHud.h <= 0 ) return kScoreboardTop;
	const int below = matchHud.y + matchHud.h + Margin( m.screenH );
	return below > kScoreboardTop ? below : kScoreboardTop;
}

Rect TopRightReserve( const Metrics &m )
{
	const int w = RoundI( 0.30f * (float)m.screenW );
	return Rect{ m.screenW - w, 0, w, 32 + 4 * 20 + 4 };
}

int DeathNoticeTop( const Metrics &m, const Rect &matchHud )
{
	constexpr int kHlTop = 32;
	if( matchHud.w <= 0 || matchHud.h <= 0 )
		return kHlTop;
	const Rect r = TopRightReserve( m );
	const bool meets = matchHud.x < r.x + r.w && matchHud.x + matchHud.w > r.x && matchHud.y < r.y + r.h && matchHud.y + matchHud.h > r.y;
	if( !meets )
		return kHlTop;
	const int below = matchHud.y + matchHud.h + Margin( m.screenH );
	return below > kHlTop ? below : kHlTop;
}

// ---- neighbours ----
int ReservedAmmoTop( const Metrics &m, int maxSilH, int maxIconH )
{
	( void )maxSilH;
	( void )maxIconH;
	const int top = m.screenH - Margin( m.screenH ) - ( BoxH( m.screenH ) - BoxH( m.screenH ) / 2 );
	const float hs = m.hudScale < 1.0f ? 1.0f : m.hudScale;
	return (int)floorf( (float)top / hs );	// HUD space: the neighbours are drawn by engine calls
}

// ---- P12o: fire-mode indicator (human amendments: length = 50 % of the ammo panel height, horizontal bullets in one row) ----
// bw = the bullet LENGTH (its long axis, horizontal, base right, tip left toward the screen centre), bh = its thickness, gap = horizontal spacing
static void BulletSize( int ammoBoxH, int &bw, int &bh, int &gap )
{
	bw = MaxI( kMinDigit, RoundI( kBulletOfPanel * (float)ammoBoxH ));	// length = 50 % of the ammo panel height
	bh = MaxI( 2, RoundI( kBulletAspect * (float)bw ));
	gap = MaxI( 2, RoundI( kBulletGap * (float)bw ));
}

FireModeLayout LayoutFireMode( const Metrics &m, const AmmoLayout &a, int mode )
{
	FireModeLayout L;
	BulletSize( a.box.h, L.bulletW, L.bulletH, L.gap );
	L.bullets = tf_trigger::BulletCount( mode );
	const int stripW = kFireModeCells * L.bulletW + ( kFireModeCells - 1 ) * L.gap;
	const int right = a.box.x + a.box.w - a.radius;
	const int y = a.box.y - RowPad( m.screenH ) - L.bulletH;
	L.strip = Rect{ right - stripW, y, stripW, L.bulletH };
	for( int i = 0; i < kFireModeCells; i++ )	// cell 0 is the rightmost
		L.cell[i] = Rect{ right - ( i + 1 ) * L.bulletW - i * L.gap, y, L.bulletW, L.bulletH };
	return L;
}

int ReservedAboveAmmo( const Metrics &m )
{
	int bw, bh, gap;
	BulletSize( BoxH( m.screenH ) - BoxH( m.screenH ) / 2, bw, bh, gap );
	const int boxTop = m.screenH - Margin( m.screenH ) - ( BoxH( m.screenH ) - BoxH( m.screenH ) / 2 );
	const int top = boxTop - RowPad( m.screenH ) - bh - RowPad( m.screenH );
	const float hs = m.hudScale < 1.0f ? 1.0f : m.hudScale;
	return (int)floorf( (float)top / hs );
}

int PickupHistoryBase( int screenH, int reservedTop, int pad, int gap )
{
	return MinI( screenH, reservedTop - pad + kHistoryLead + gap );
}

int SecondaryRowY( int reservedTop, int pad, int fontH ) { return reservedTop - pad - fontH; }
int AmmoSecondaryIconY( int reservedTop, int pad, int fontH ) { return SecondaryRowY( reservedTop, pad, fontH ) - fontH - fontH / 4; }
}
