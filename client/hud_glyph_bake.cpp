/*
hud_glyph_bake.cpp - decode HUD sprites and area-resample glyphs for the corner panels (Tactical Force P12j)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud_glyph_bake.h"
#include <math.h>

namespace hud_bake
{
using hud_style::Rect;

static int ReadInt( const unsigned char *p ) { return (int)( p[0] | ( p[1] << 8 ) | ( p[2] << 16 ) | ( (unsigned)p[3] << 24 )); }
static int MaxCh( const unsigned char *p ) { int m = p[0]; if( p[1] > m ) m = p[1]; if( p[2] > m ) m = p[2]; return m; }

bool DecodeSpriteRgb( const unsigned char *data, int size, unsigned char *rgb, int capacity, int &w, int &h )
{
	const int kHeader = 40;
	if( !data || !rgb || size < kHeader + 2 )
		return false;
	if( ReadInt( data ) != 0x50534449 || ReadInt( data + 4 ) != 2 )	// "IDSP", version 2
		return false;
	const int texFormat = ReadInt( data + 12 );
	if( texFormat < 0 || texFormat > 3 )
		return false;
	if( ReadInt( data + 28 ) < 1 )
		return false;
	const int colors = data[kHeader] | ( data[kHeader + 1] << 8 );
	if( colors < 1 || colors > 256 )
		return false;
	const unsigned char *pal = data + kHeader + 2;
	const int frameOfs = kHeader + 2 + colors * 3;
	if( size < frameOfs + 20 )
		return false;
	const unsigned char *frame = data + frameOfs;
	if( ReadInt( frame ) != 0 )	// a frame group, not a single frame
		return false;
	const int fw = ReadInt( frame + 12 ), fh = ReadInt( frame + 16 );
	if( fw <= 0 || fh <= 0 || fw > 4096 || fh > 4096 || fw * fh > capacity )
		return false;
	if( size < frameOfs + 20 + fw * fh )
		return false;
	const unsigned char *px = frame + 20;
	const unsigned char *last = pal + ( colors - 1 ) * 3;
	for( int i = 0; i < fw * fh; i++ )
	{
		const int idx = px[i];
		unsigned char *o = &rgb[i * 3];
		if( texFormat == 2 )	// SPR_INDEXALPHA: the colour is the last palette entry, the index is the alpha
		{
			for( int c = 0; c < 3; c++ ) o[c] = (unsigned char)( last[c] * idx / 255 );
		}
		else if( texFormat == 3 && idx == 255 )	// SPR_ALPHTEST: transparent
		{
			o[0] = o[1] = o[2] = 0;
		}
		else
		{
			const unsigned char *c = idx < colors ? pal + idx * 3 : last;
			o[0] = c[0];
			o[1] = c[1];
			o[2] = c[2];
		}
	}
	w = fw;
	h = fh;
	return true;
}

Rect InkBox( const unsigned char *rgb, int w, int h, const Rect &r, int threshold )
{
	const Rect none = { 0, 0, 0, 0 };
	if( !rgb || r.w <= 0 || r.h <= 0 )
		return none;
	int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
	int x1 = r.x + r.w > w ? w : r.x + r.w, y1 = r.y + r.h > h ? h : r.y + r.h;
	int minX = x1, minY = y1, maxX = -1, maxY = -1;
	for( int y = y0; y < y1; y++ )
		for( int x = x0; x < x1; x++ )
			if( MaxCh( &rgb[( y * w + x ) * 3] ) > threshold )
			{
				if( x < minX ) minX = x;
				if( x > maxX ) maxX = x;
				if( y < minY ) minY = y;
				if( y > maxY ) maxY = y;
			}
	if( maxX < 0 )
		return none;
	return Rect{ minX, minY, maxX - minX + 1, maxY - minY + 1 };
}

hud_panels::GlyphSrc MeasureGlyph( const unsigned char *rgb, int w, int h, const Rect &r, Rect &cropOut )
{
	hud_panels::GlyphSrc g = { 0, 0, 0, 0, 0, 0 };
	cropOut = InkBox( rgb, w, h, r, hud_panels::kCropThreshold );
	if( cropOut.w <= 0 )
		return g;
	g.cropW = cropOut.w;
	g.cropH = cropOut.h;
	const Rect ink = InkBox( rgb, w, h, cropOut, hud_panels::kInkThreshold );
	if( ink.w > 0 )
	{
		g.inkX = ink.x - cropOut.x;
		g.inkY = ink.y - cropOut.y;
		g.inkW = ink.w;
		g.inkH = ink.h;
	}
	return g;
}

// weights of the source pixels covered by output pixel i (of dn) over sn source pixels
static int Span( int i, int dn, int sn, int &first, double *wt, int maxWt )
{
	const double ratio = (double)sn / (double)dn;
	const double s0 = i * ratio, s1 = ( i + 1 ) * ratio;
	int k0 = (int)floor( s0 + 1e-9 ), k1 = (int)ceil( s1 - 1e-9 );
	if( k0 < 0 ) k0 = 0;
	if( k1 > sn ) k1 = sn;
	int n = 0;
	first = k0;
	double sum = 0.0;
	for( int k = k0; k < k1 && n < maxWt; k++, n++ )
	{
		const double lo = k > s0 ? k : s0, hi = k + 1 < s1 ? k + 1 : s1;
		wt[n] = hi > lo ? hi - lo : 0.0;
		sum += wt[n];
	}
	if( sum > 0.0 )
		for( int j = 0; j < n; j++ ) wt[j] /= sum;
	return n;
}

bool AreaResample( const unsigned char *rgb, int w, const Rect &src, unsigned char *rgba, int dw, int dh )
{
	static float tmp[256 * 256 * 3];	// horizontal pass: src.h rows of dw pixels (dw <= 256)
	if( !rgb || !rgba || dw <= 0 || dh <= 0 || src.w <= 0 || src.h <= 0 || src.w > 256 || src.h > 256 || dw > 256 || dh > 256 )
		return false;
	double wt[258];
	for( int y = 0; y < src.h; y++ )
		for( int i = 0; i < dw; i++ )
		{
			int first;
			const int n = Span( i, dw, src.w, first, wt, 258 );
			double acc[3] = { 0, 0, 0 };
			for( int j = 0; j < n; j++ )
			{
				const unsigned char *p = &rgb[( ( src.y + y ) * w + src.x + first + j ) * 3];
				for( int c = 0; c < 3; c++ ) acc[c] += wt[j] * p[c];
			}
			for( int c = 0; c < 3; c++ ) tmp[( y * dw + i ) * 3 + c] = (float)acc[c];
		}
	for( int j = 0; j < dh; j++ )
	{
		int first;
		const int n = Span( j, dh, src.h, first, wt, 258 );
		for( int i = 0; i < dw; i++ )
		{
			double acc[3] = { 0, 0, 0 };
			for( int k = 0; k < n; k++ )
				for( int c = 0; c < 3; c++ ) acc[c] += wt[k] * tmp[( ( first + k ) * dw + i ) * 3 + c];
			unsigned char *o = &rgba[( j * dw + i ) * 4];
			for( int c = 0; c < 3; c++ )
			{
				int v = (int)( acc[c] + 0.5 );
				o[c] = (unsigned char)( v < 0 ? 0 : ( v > 255 ? 255 : v ));
			}
			o[3] = 255;
		}
	}
	return true;
}

void BakeSlash( unsigned char *rgba, int w, int h )
{
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			unsigned char *o = &rgba[( y * w + x ) * 4];
			o[0] = o[1] = o[2] = (unsigned char)hud_panels::SlashCoverageWH( x, y, w, h );
			o[3] = 255;
		}
}

void BakeColon( unsigned char *rgba, int w, int h )
{
	const int dot = w < 2 ? 1 : ( w > h / 4 ? ( h / 4 < 2 ? 2 : h / 4 ) : w );
	const int x0 = ( w - dot ) / 2;
	const int y1 = h * 3 / 10 - dot / 2 + dot / 2, y2 = h * 7 / 10 - dot / 2;
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			const bool inX = x >= x0 && x < x0 + dot;
			const bool on = inX && ( ( y >= y1 && y < y1 + dot ) || ( y >= y2 && y < y2 + dot ) );
			unsigned char *o = &rgba[( y * w + x ) * 4];
			o[0] = o[1] = o[2] = on ? 255 : 0;
			o[3] = 255;
		}
}

float InkCentreY( const unsigned char *rgba, int w, int h, int threshold )
{
	int minY = h, maxY = -1;
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
			if( MaxCh( &rgba[( y * w + x ) * 4] ) > threshold )
			{
				if( y < minY ) minY = y;
				if( y > maxY ) maxY = y;
			}
	return maxY < 0 ? -1.0f : ( minY + maxY + 1 ) * 0.5f;
}

float InkCentreX( const unsigned char *rgba, int w, int h, int threshold )
{
	int minX = w, maxX = -1;
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
			if( MaxCh( &rgba[( y * w + x ) * 4] ) > threshold )
			{
				if( x < minX ) minX = x;
				if( x > maxX ) maxX = x;
			}
	return maxX < 0 ? -1.0f : ( minX + maxX + 1 ) * 0.5f;
}
}

namespace hud_bake
{
// the vest outline in unit coordinates (x right, y down), symmetric; cut-outs are boxes
static const float kVestOutline[][2] = {
	{ 0.22f, 0.00f }, { 0.38f, 0.00f }, { 0.50f, 0.18f }, { 0.62f, 0.00f }, { 0.78f, 0.00f }, { 0.82f, 0.18f }, { 1.00f, 0.28f },
	{ 1.00f, 1.00f }, { 0.00f, 1.00f }, { 0.00f, 0.28f }, { 0.18f, 0.18f } };
static const float kVestCuts[][4] = {	// x0, y0, x1, y1
	{ 0.470f, 0.30f, 0.530f, 0.90f } };	// zip

static bool InVest( float x, float y )
{
	const int n = (int)( sizeof( kVestOutline ) / sizeof( kVestOutline[0] ));
	bool in = false;
	for( int i = 0, j = n - 1; i < n; j = i++ )
	{
		const float xi = kVestOutline[i][0], yi = kVestOutline[i][1], xj = kVestOutline[j][0], yj = kVestOutline[j][1];
		if(( yi > y ) != ( yj > y ) && x < ( xj - xi ) * ( y - yi ) / ( yj - yi ) + xi ) in = !in;
	}
	if( !in ) return false;
	for( const auto &c : kVestCuts )
		if( x >= c[0] && x <= c[2] && y >= c[1] && y <= c[3] ) return false;
	return true;
}

int VestCoverage( int px, int py, int w, int h )
{
	if( w < 2 || h < 2 || px < 0 || py < 0 || px >= w || py >= h ) return 0;
	if( px > w - 1 - px ) px = w - 1 - px;	// the vest is mirror symmetric: the right half is the left half, exactly
	const int N = 6;
	int hit = 0;
	for( int j = 0; j < N; j++ )
		for( int i = 0; i < N; i++ )
			if( InVest(( px + ( i + 0.5f ) / N ) / (float)w, ( py + ( j + 0.5f ) / N ) / (float)h )) hit++;
	return ( hit * 255 + N * N / 2 ) / ( N * N );
}

void BakeVest( unsigned char *rgba, int w, int h )
{
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			unsigned char *o = &rgba[( y * w + x ) * 4];
			o[0] = o[1] = o[2] = (unsigned char)VestCoverage( x, y, w, h );
			o[3] = 255;
		}
}
}

// ---- P12k: digits and cross drawn in code ----
namespace hud_bake
{
struct Pt { float x, y; };
struct Path { Pt p[96]; int n; };

static void Add( Path &s, float x, float y ) { if( s.n < 96 ) { s.p[s.n].x = x; s.p[s.n].y = y; s.n++; } }
// ellipse arc, angles in degrees (0 = right, 90 = down, 270 = up), a0 -> a1 (either direction)
static void Arc( Path &s, float cx, float cy, float rx, float ry, float a0, float a1 )
{
	const int steps = (int)( fabsf( a1 - a0 ) / 6.0f ) + 2;
	for( int i = 0; i <= steps; i++ )
	{
		const float a = ( a0 + ( a1 - a0 ) * (float)i / (float)steps ) * 3.14159265f / 180.0f;
		Add( s, cx + rx * cosf( a ), cy + ry * sinf( a ));
	}
}

// the strokes of a digit in the unit square (centre lines, y down); returns the stroke count
static int BuildDigit( int d, Path *s )
{
	for( int i = 0; i < 3; i++ ) s[i].n = 0;
	switch( d )
	{
	case 0: Arc( s[0], 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 360.0f ); return 1;
	case 1: Add( s[0], 0.12f, 0.24f ); Add( s[0], 0.62f, 0.0f ); Add( s[0], 0.62f, 1.0f ); return 1;
	case 2: Arc( s[0], 0.5f, 0.27f, 0.5f, 0.27f, 190.0f, 400.0f ); Add( s[0], 0.0f, 1.0f ); Add( s[0], 1.0f, 1.0f ); return 1;
	case 3: Arc( s[0], 0.5f, 0.25f, 0.46f, 0.25f, 200.0f, 450.0f ); Arc( s[0], 0.5f, 0.75f, 0.5f, 0.25f, 270.0f, 520.0f ); return 1;
	case 4: Add( s[0], 0.74f, 1.0f ); Add( s[0], 0.74f, 0.0f ); Add( s[0], 0.0f, 0.70f ); Add( s[0], 1.0f, 0.70f ); return 1;
	case 5: Add( s[0], 0.92f, 0.0f ); Add( s[0], 0.12f, 0.0f ); Add( s[0], 0.08f, 0.46f ); Arc( s[0], 0.5f, 0.71f, 0.5f, 0.29f, 235.0f, 510.0f ); return 1;
	case 6: Arc( s[0], 0.5f, 0.32f, 0.5f, 0.32f, 330.0f, 180.0f ); Add( s[0], 0.0f, 0.68f ); Arc( s[1], 0.5f, 0.68f, 0.5f, 0.32f, 0.0f, 360.0f ); return 2;
	case 7: Add( s[0], 0.0f, 0.0f ); Add( s[0], 1.0f, 0.0f ); Add( s[0], 0.36f, 1.0f ); return 1;
	case 8: Arc( s[0], 0.5f, 0.26f, 0.42f, 0.26f, 0.0f, 360.0f ); Arc( s[1], 0.5f, 0.74f, 0.5f, 0.26f, 0.0f, 360.0f ); return 2;
	case 9: Arc( s[0], 0.5f, 0.68f, 0.5f, 0.32f, 150.0f, 0.0f ); Add( s[0], 1.0f, 0.32f ); Arc( s[1], 0.5f, 0.32f, 0.5f, 0.32f, 0.0f, 360.0f ); return 2;
	default: return 0;
	}
}

static float SegDist( float px, float py, const Pt &a, const Pt &b )
{
	const float vx = b.x - a.x, vy = b.y - a.y, wx = px - a.x, wy = py - a.y;
	const float l2 = vx * vx + vy * vy;
	float t = l2 > 0.0f ? ( wx * vx + wy * vy ) / l2 : 0.0f;
	t = t < 0.0f ? 0.0f : ( t > 1.0f ? 1.0f : t );
	const float dx = wx - t * vx, dy = wy - t * vy;
	return sqrtf( dx * dx + dy * dy );
}

namespace
{
struct DigitShape { Path s[3]; Pt pts[3][96]; int n; float t; };
void Shape( int digit, int w, int h, DigitShape &o )
{
	o.n = BuildDigit( digit, o.s );
	o.t = kDigitStroke * (float)h;
	if( o.t < 1.5f ) o.t = 1.5f;
	const float inset = 0.07f * (float)w;
	const float left = inset + o.t * 0.5f, right = (float)w - inset - o.t * 0.5f;
	const float top = o.t * 0.5f, bot = (float)h - o.t * 0.5f;
	for( int k = 0; k < o.n; k++ )
		for( int i = 0; i < o.s[k].n; i++ )
		{
			o.pts[k][i].x = left + o.s[k].p[i].x * ( right - left );
			o.pts[k][i].y = top + o.s[k].p[i].y * ( bot - top );
		}
}
int ShapeCoverage( const DigitShape &sh, int px, int py )
{
	const float cx = (float)px + 0.5f, cy = (float)py + 0.5f;
	float best = 1e9f;
	for( int k = 0; k < sh.n; k++ )
		for( int i = 0; i + 1 < sh.s[k].n; i++ )
		{
			const float d = SegDist( cx, cy, sh.pts[k][i], sh.pts[k][i + 1] );
			if( d < best ) best = d;
		}
	float c = 0.5f + sh.t * 0.5f - best;	// analytic coverage of a straight edge
	c = c < 0.0f ? 0.0f : ( c > 1.0f ? 1.0f : c );
	return (int)( c * 255.0f + 0.5f );
}
}

int DigitCoverage( int digit, int px, int py, int w, int h )
{
	if( digit < 0 || digit > 9 || w < 2 || h < 2 || px < 0 || py < 0 || px >= w || py >= h ) return 0;
	static DigitShape sh;
	Shape( digit, w, h, sh );
	return ShapeCoverage( sh, px, py );
}

void BakeDigit( unsigned char *rgba, int w, int h, int digit )
{
	if( w < 2 || h < 2 || digit < 0 || digit > 9 ) return;
	static DigitShape sh;
	Shape( digit, w, h, sh );
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			unsigned char *o = &rgba[( y * w + x ) * 4];
			o[0] = o[1] = o[2] = (unsigned char)ShapeCoverage( sh, x, y );
			o[3] = 255;
		}
}

// signed distance to a rounded box (negative inside)
static float RoundBox( float px, float py, float cx, float cy, float hx, float hy, float r )
{
	const float qx = fabsf( px - cx ) - ( hx - r ), qy = fabsf( py - cy ) - ( hy - r );
	const float mx = qx > 0.0f ? qx : 0.0f, my = qy > 0.0f ? qy : 0.0f;
	const float inner = qx > qy ? qx : qy;
	return sqrtf( mx * mx + my * my ) + ( inner < 0.0f ? inner : 0.0f ) - r;
}

int CrossCoverage( int px, int py, int s )
{
	if( s < 4 || px < 0 || py < 0 || px >= s || py >= s ) return 0;
	const float c = (float)s * 0.5f, arm = 0.36f * (float)s * 0.5f, r0 = 0.12f * (float)s, r = r0 < arm ? r0 : arm;
	const float x = (float)px + 0.5f, y = (float)py + 0.5f;
	const float d1 = RoundBox( x, y, c, c, c, arm, r );
	const float d2 = RoundBox( x, y, c, c, arm, c, r );
	const float d = d1 < d2 ? d1 : d2;
	float cov = 0.5f - d;
	cov = cov < 0.0f ? 0.0f : ( cov > 1.0f ? 1.0f : cov );
	return (int)( cov * 255.0f + 0.5f );
}

void BakeCross( unsigned char *rgba, int s )
{
	for( int y = 0; y < s; y++ )
		for( int x = 0; x < s; x++ )
		{
			unsigned char *o = &rgba[( y * s + x ) * 4];
			o[0] = o[1] = o[2] = (unsigned char)CrossCoverage( x, y, s );
			o[3] = 255;
		}
}

static float CatmullRom( float t )
{
	t = fabsf( t );
	if( t < 1.0f ) return 1.5f * t * t * t - 2.5f * t * t + 1.0f;
	if( t < 2.0f ) return -0.5f * t * t * t + 2.5f * t * t - 4.0f * t + 2.0f;
	return 0.0f;
}

bool ResampleSmooth( const unsigned char *rgb, int w, const Rect &src, unsigned char *rgba, int dw, int dh )
{
	if( !rgb || !rgba || dw <= 0 || dh <= 0 || src.w <= 0 || src.h <= 0 || src.w > 256 || src.h > 256 || dw > 256 || dh > 256 )
		return false;
	if( dw < src.w || dh < src.h )
		return AreaResample( rgb, w, src, rgba, dw, dh );
	static float tmp[256 * 256 * 3];
	for( int y = 0; y < src.h; y++ )
		for( int i = 0; i < dw; i++ )
		{
			const float sx = ( (float)i + 0.5f ) * (float)src.w / (float)dw - 0.5f;
			const int k0 = (int)floorf( sx );
			float acc[3] = { 0, 0, 0 }, ws = 0.0f;
			for( int k = k0 - 1; k <= k0 + 2; k++ )
			{
				const float wt = CatmullRom( sx - (float)k );
				const int kc = k < 0 ? 0 : ( k >= src.w ? src.w - 1 : k );
				const unsigned char *p = &rgb[( ( src.y + y ) * w + src.x + kc ) * 3];
				for( int c = 0; c < 3; c++ ) acc[c] += wt * p[c];
				ws += wt;
			}
			for( int c = 0; c < 3; c++ ) tmp[( y * dw + i ) * 3 + c] = acc[c] / ws;
		}
	for( int j = 0; j < dh; j++ )
	{
		const float sy = ( (float)j + 0.5f ) * (float)src.h / (float)dh - 0.5f;
		const int k0 = (int)floorf( sy );
		for( int i = 0; i < dw; i++ )
		{
			float acc[3] = { 0, 0, 0 }, ws = 0.0f;
			for( int k = k0 - 1; k <= k0 + 2; k++ )
			{
				const float wt = CatmullRom( sy - (float)k );
				const int kc = k < 0 ? 0 : ( k >= src.h ? src.h - 1 : k );
				for( int c = 0; c < 3; c++ ) acc[c] += wt * tmp[( kc * dw + i ) * 3 + c];
				ws += wt;
			}
			unsigned char *o = &rgba[( j * dw + i ) * 4];
			for( int c = 0; c < 3; c++ )
			{
				const int v = (int)( acc[c] / ws + 0.5f );
				o[c] = (unsigned char)( v < 0 ? 0 : ( v > 255 ? 255 : v ));
			}
			o[3] = 255;
		}
	}
	return true;
}
}

// ---- P12o: the fire-mode bullet, drawn in code (original art) ----
namespace hud_bake
{
// A cartridge lying horizontally, base on the right and tip on the left (toward the screen centre, the ammo panel is bottom right).
// In the unit square (u along the length, 0 = tip end; v across, 0 = top): the ogive tip is a half-ellipse over the first 38 % of the length
// (base half-width 0.40 of the thickness, so 80 % thick), a 6 %-long neck gap (nothing drawn), the case at full thickness,
// and a 7 %-long rim groove at 85 % of the length.
static bool InBullet( float u, float v )
{
	const float kTip = 0.38f, kNeckEnd = 0.44f, kGrooveStart = 0.85f, kGrooveEnd = 0.92f, kTipHalf = 0.40f;
	if( u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f ) return false;
	if( u < kTip )
	{
		const float t = ( kTip - u ) / kTip;	// 0 at the tip base, 1 at the very tip
		const float hw = kTipHalf * sqrtf( 1.0f - t * t );
		return fabsf( v - 0.5f ) <= hw;
	}
	if( u < kNeckEnd ) return false;
	if( u >= kGrooveStart && u < kGrooveEnd ) return false;
	return true;
}

// coverage 0..255 of pixel (px,py) of a w x h cell, w = the length, h = the thickness (top / bottom symmetric)
int BulletCoverage( int px, int py, int w, int h )
{
	if( w < 2 || h < 2 || px < 0 || py < 0 || px >= w || py >= h ) return 0;
	if( py > h - 1 - py ) py = h - 1 - py;	// mirror symmetric: the lower half is the upper half, exactly
	const int N = 6;
	int hit = 0;
	for( int j = 0; j < N; j++ )
		for( int i = 0; i < N; i++ )
			if( InBullet(( px + ( i + 0.5f ) / N ) / (float)w, ( py + ( j + 0.5f ) / N ) / (float)h )) hit++;
	return ( hit * 255 + N * N / 2 ) / ( N * N );
}

int ClockIconCoverage( int px, int py, int size )
{
	if( size < 1 || px < 0 || py < 0 || px >= size || py >= size )
		return 0;
	int sw = (int)floorf( (float)size * 0.12f + 0.5f );
	if( sw < 2 ) sw = 2;
	const float d = (float)size, c = d * 0.5f, s = (float)sw;
	const float rOut = d * 0.5f - s * 0.5f, rIn = rOut - s, dot = s * 0.7f;
	const int N = 4;
	int hit = 0;
	for( int sy = 0; sy < N; sy++ )
		for( int sx = 0; sx < N; sx++ )
		{
			const float x = (float)px + ( (float)sx + 0.5f ) / N, y = (float)py + ( (float)sy + 0.5f ) / N;
			const float dx = x - c, dy = y - c, r2 = dx * dx + dy * dy;
			bool on = r2 <= rOut * rOut && r2 >= rIn * rIn;	// the ring
			on = on || ( fabsf( dx ) <= s * 0.5f && dy <= 0.0f && dy >= -d * 0.30f );	// minute hand, up
			on = on || ( fabsf( dy ) <= s * 0.5f && dx >= 0.0f && dx <= d * 0.22f );	// hour hand, right
			on = on || r2 <= dot * dot;	// centre dot
			if( on ) hit++;
		}
	return ( hit * 255 + N * N / 2 ) / ( N * N );
}

void BakeClockIcon( unsigned char *rgba, int size )
{
	for( int y = 0; y < size; y++ )
		for( int x = 0; x < size; x++ )
		{
			unsigned char *o = &rgba[( y * size + x ) * 4];
			o[0] = o[1] = o[2] = (unsigned char)ClockIconCoverage( x, y, size );
			o[3] = 255;
		}
}

void BakeBullet( unsigned char *rgba, int w, int h )
{
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			unsigned char *o = &rgba[( y * w + x ) * 4];
			o[0] = o[1] = o[2] = (unsigned char)BulletCoverage( x, y, w, h );
			o[3] = 255;
		}
}
}
