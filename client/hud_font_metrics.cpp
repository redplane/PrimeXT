/*
hud_font_metrics.cpp - the engine HUD font real glyph ink boxes (Tactical Force P14t)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "hud_font_metrics.h"
#include "hud.h"
#include "utils.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace hud_font
{

CInkCache g_InkCache;

static const int kHeaderBytes = 4 * 4 + 256 * 4;	// width, height, rowcount, rowheight, fontinfo[256] = sizeof( qfont_t ) - 4
static const int kQCharWidth = 16;			// the 1.1.0.0 layout is 16 glyphs per row

static int ReadInt( const unsigned char *p ) { return p[0] | ( p[1] << 8 ) | ( p[2] << 16 ) | ( p[3] << 24 ); }
static int ReadU16( const unsigned char *p ) { return p[0] | ( p[1] << 8 ); }
static int ReadS16( const unsigned char *p ) { return (short)ReadU16( p ); }
static int RoundI( float v ) { return (int)floorf( v + 0.5f ); }

bool ParseQFont( const unsigned char *buf, int size, QFontView &out )
{
	memset( &out, 0, sizeof( out ));
	if( !buf || size < kHeaderBytes + 4 )
		return false;

	const int width = ReadInt( buf ), height = ReadInt( buf + 4 ), rowHeight = ReadInt( buf + 12 );
	if( width <= 0 || width > 1024 || height <= 0 || height > 4096 || rowHeight <= 0 )
		return false;

	// the engine: the 1.1.0.0 layout has an exact size (the last 64 bytes are unused), anything else is the old
	// 256 texel wide layout
	const long long exact = (long long)kHeaderBytes + (long long)height * width * kQCharWidth + 2 + 768 + 64;
	const int texW = ( exact == size ) ? width * kQCharWidth : 256;

	const long long pixelBytes = (long long)texW * height;
	if( (long long)kHeaderBytes + pixelBytes + 2 + 768 > size )
		return false;

	const unsigned char *pixels = buf + kHeaderBytes;
	const unsigned char *pal = pixels + pixelBytes;
	const int numColors = ReadU16( pal );
	if( numColors != 256 && numColors != 768 )
		return false;

	out.texW = texW;
	out.texH = height;
	out.rowHeight = rowHeight;
	out.pixels = pixels;
	out.palette = pal + 2;

	for( int i = 0; i < 256; i++ )
	{
		const unsigned char *ci = buf + 16 + i * 4;
		const int start = ReadU16( ci ), cw = ReadS16( ci + 2 );
		out.charWidth[i] = cw;
		out.cellLeft[i] = start % texW;
		out.cellTop[i] = start / texW;
		if( cw <= 0 )
			continue;
		if( out.cellLeft[i] + cw > texW || out.cellTop[i] + rowHeight > height )
		{
			memset( &out, 0, sizeof( out ));
			return false;
		}
	}
	return true;
}

InkBox GlyphInk( const QFontView &f, int ch, int minBright )
{
	InkBox box = { false, 0, 0, 0, 0 };
	if( !f.pixels || ch < 0 || ch > 255 || f.charWidth[ch] <= 0 )
		return box;

	int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
	for( int y = 0; y < f.rowHeight; y++ )
	{
		for( int x = 0; x < f.charWidth[ch]; x++ )
		{
			const int idx = f.pixels[( f.cellTop[ch] + y ) * f.texW + f.cellLeft[ch] + x];
			if( idx == kTransparentIndex )
				continue;
			const unsigned char *rgb = f.palette + idx * 3;
			int m = rgb[0] > rgb[1] ? rgb[0] : rgb[1];
			if( rgb[2] > m ) m = rgb[2];
			if( m < minBright )
				continue;
			if( x < x0 ) x0 = x;
			if( y < y0 ) y0 = y;
			if( x + 1 > x1 ) x1 = x + 1;
			if( y + 1 > y1 ) y1 = y + 1;
		}
	}
	if( x1 < 0 )
		return box;
	box.valid = true; box.x0 = x0; box.y0 = y0; box.x1 = x1; box.y1 = y1;
	return box;
}

bool MatchesEngine( const QFontView &f, float scale, const int engineWidths[256], int engineCharHeight )
{
	if( !f.pixels || RoundI( f.rowHeight * scale ) != engineCharHeight )
		return false;
	for( int i = 0; i < 256; i++ )
		if( RoundI( f.charWidth[i] * scale ) != engineWidths[i] )
			return false;
	return true;
}

GlyphPlacement CentreGlyph( float cx, float cy, const InkBox &ink, float scale, int cellAdvancePx, int cellHeightPx )
{
	GlyphPlacement p;
	float midX, midY;
	if( ink.valid )
	{
		midX = ( ink.x0 + ink.x1 ) * 0.5f * scale;
		midY = ( ink.y0 + ink.y1 ) * 0.5f * scale;
	}
	else
	{
		midX = cellAdvancePx * 0.5f;
		midY = cellHeightPx * 0.5f;
	}
	p.fromInk = ink.valid;
	p.drawX = RoundI( cx - midX );
	p.drawY = RoundI( cy - midY );
	p.inkCx = p.drawX + midX;
	p.inkCy = p.drawY + midY;
	return p;
}

void CInkCache::Reset()
{
	m_loaded = false;
	m_matched = false;
	strcpy( m_source, "none" );
	for( int i = 0; i < 256; i++ )
		m_ink[i].valid = false;
}

float CInkCache::Scale()
{
	if( !m_loaded )
		Load();
	return m_scale;
}

bool CInkCache::Matched()
{
	if( !m_loaded )
		Load();
	return m_matched;
}

const char *CInkCache::Source()
{
	if( !m_loaded )
		Load();
	return m_source;
}

const InkBox &CInkCache::Get( int ch )
{
	// a hud_fontscale change without a VidInit changes the engine row height: reload once
	if( m_loaded && m_charHeight != gHUD.m_scrinfo.iCharHeight )
		Reset();
	if( !m_loaded )
		Load();
	return m_ink[(unsigned char)ch];
}

void CInkCache::Load()
{
	Reset();
	m_loaded = true;
	m_charHeight = gHUD.m_scrinfo.iCharHeight;
	m_scale = CVAR_GET_FLOAT( "hud_fontscale" );
	if( m_scale <= 0.0f )
		m_scale = 1.0f;

	char candidates[2][96];
	const char *charset = CVAR_GET_STRING( "con_charset" );
	snprintf( candidates[0], sizeof( candidates[0] ), "creditsfont_%s.fnt", ( charset && charset[0] ) ? charset : "cp1251" );
	snprintf( candidates[1], sizeof( candidates[1] ), "gfx/creditsfont.fnt" );

	int widths[256];
	for( int i = 0; i < 256; i++ )
		widths[i] = gHUD.m_scrinfo.charWidths[i];

	for( int c = 0; c < 2 && !m_matched; c++ )
	{
		int len = 0;
		byte *file = LOAD_FILE( candidates[c], &len );
		if( !file )
			continue;

		QFontView view;
		if( ParseQFont( file, len, view ) && MatchesEngine( view, m_scale, widths, m_charHeight ))
		{
			for( int i = 0; i < 256; i++ )
				m_ink[i] = GlyphInk( view, i );
			m_matched = true;
			snprintf( m_source, sizeof( m_source ), "%s", candidates[c] );
		}
		FREE_FILE( file );
	}

	const InkBox &a = m_ink['A'], &b = m_ink['B'];
	gEngfuncs.Con_DPrintf( "TFMINIMAP badge font %s matched %d scale %.2f A ink %d,%d-%d,%d B ink %d,%d-%d,%d\n",
		m_source, m_matched ? 1 : 0, m_scale, a.x0, a.y0, a.x1, a.y1, b.x0, b.y0, b.x1, b.y1 );
	if( !m_matched )
		gEngfuncs.Con_DPrintf( "TFMINIMAP badge font unreadable or unmatched: letters are centred on their character cell\n" );
}

}
