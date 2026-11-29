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
