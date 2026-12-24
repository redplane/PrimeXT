/*
tf_scaled_text.cpp - Tactical Force P15ci.6: see tf_scaled_text.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_scaled_text.h"
#include <math.h>
#include <string.h>

namespace tf_scaled_text
{
namespace
{
int RoundI( float v ) { return (int)floorf( v + 0.5f ); }

bool Printable( int c ) { return c >= 32; }	// the engine draws nothing for a control character and does not advance for it (except tab, which the countdown never holds)

// one font texel: palette index 255 is transparent (alpha 0), else opaque with the brightest palette channel as its grey
struct Texel { float a, grey; };

Texel TexelAt( const hud_font::QFontView &f, int ch, int x, int y )
{
	const int idx = f.pixels[( f.cellTop[ch] + y ) * f.texW + f.cellLeft[ch] + x];
	if( idx == hud_font::kTransparentIndex )
		return Texel{ 0.0f, 0.0f };
	const unsigned char *rgb = f.palette + idx * 3;
	int m = rgb[0] > rgb[1] ? rgb[0] : rgb[1];
	return Texel{ 1.0f, (float)( rgb[2] > m ? rgb[2] : m ) };
}

// the brightest grey any opaque texel of the font has: the engine draws it as the text colour times grey / 255, so a font whose ink is 192 prints 75 % of the asked colour; the bake scales the ink up to the asked colour
int InkLevel( const hud_font::QFontView &f )
{
	int best = 1;
	for( int i = 0; i < f.texW * f.texH; i++ )
	{
		const int idx = f.pixels[i];
		if( idx == hud_font::kTransparentIndex )
			continue;
		const unsigned char *rgb = f.palette + idx * 3;
		for( int c = 0; c < 3; c++ )
			if( rgb[c] > best )
				best = rgb[c];
	}
	return best;
}

// bilinear sample of glyph ch at cell coordinates (u, v) in texel centres, clamped to the cell (no bleed from the neighbour glyph): the alpha, and the grey weighted by alpha (premultiplied, so the transparent texels do not darken the edge)
Texel Sample( const hud_font::QFontView &f, int ch, float u, float v )
{
	const int cw = f.charWidth[ch], rh = f.rowHeight;
	if( u < 0.0f ) u = 0.0f;
	if( v < 0.0f ) v = 0.0f;
	if( u > (float)( cw - 1 )) u = (float)( cw - 1 );
	if( v > (float)( rh - 1 )) v = (float)( rh - 1 );
	const int x0 = (int)u, y0 = (int)v;
	const int x1 = x0 + 1 < cw ? x0 + 1 : x0, y1 = y0 + 1 < rh ? y0 + 1 : y0;
	const float fx = u - (float)x0, fy = v - (float)y0;
	const Texel t[4] = { TexelAt( f, ch, x0, y0 ), TexelAt( f, ch, x1, y0 ), TexelAt( f, ch, x0, y1 ), TexelAt( f, ch, x1, y1 ) };
	const float w[4] = { ( 1.0f - fx ) * ( 1.0f - fy ), fx * ( 1.0f - fy ), ( 1.0f - fx ) * fy, fx * fy };
	float a = 0.0f, g = 0.0f;
	for( int i = 0; i < 4; i++ )
	{
		a += t[i].a * w[i];
		g += t[i].a * t[i].grey * w[i];
	}
	return Texel{ a, a > 0.0f ? g / a : 0.0f };
}
}

int EngineAdvance( int charWidth, float fontScale )
{
	return charWidth > 0 ? RoundI( (float)charWidth * fontScale ) : 0;
}

int EngineWidth( const hud_font::QFontView &f, const char *text, float fontScale )
{
	if( !f.pixels || !text )
		return 0;
	int w = 0;
	for( const unsigned char *s = (const unsigned char *)text; *s; s++ )
		if( Printable( *s ))
			w += EngineAdvance( f.charWidth[*s], fontScale );
	return w;
}

int EngineHeight( const hud_font::QFontView &f, float fontScale )
{
	return f.pixels ? RoundI( (float)f.rowHeight * fontScale ) : 0;
}

bool BakedSize( const hud_font::QFontView &f, const char *text, float fontScale, float mult, int &w, int &h )
{
	w = h = 0;
	if( !f.pixels || !text || !text[0] || fontScale <= 0.0f || mult <= 0.0f )
		return false;
	const int ew = EngineWidth( f, text, fontScale ), eh = EngineHeight( f, fontScale );
	if( ew <= 0 || eh <= 0 )
		return false;
	const int bw = RoundI( (float)ew * mult ), bh = RoundI( (float)eh * mult );
	if( bw <= 0 || bh <= 0 || bw > kMaxBakeW || bh > kMaxBakeH )
		return false;
	w = bw;
	h = bh;
	return true;
}

bool Bake( const hud_font::QFontView &f, const char *text, float fontScale, float mult, unsigned char r, unsigned char g, unsigned char b, unsigned char *rgba, int capW, int capH, int &w, int &h )
{
	if( !BakedSize( f, text, fontScale, mult, w, h ) || !rgba || w > capW || h > capH )
	{
		w = h = 0;
		return false;
	}
	memset( rgba, 0, (size_t)w * (size_t)h * 4 );
	const float inkScale = 1.0f / (float)InkLevel( f );	// the font's brightest ink prints as the full asked colour, its darker outline proportionally darker
	int pen = 0;	// the engine pen, in engine pixels
	for( const unsigned char *s = (const unsigned char *)text; *s; s++ )
	{
		const int ch = *s;
		if( !Printable( ch ))
			continue;
		const int adv = EngineAdvance( f.charWidth[ch], fontScale );
		const int x0 = RoundI( (float)pen * mult ), x1 = RoundI( (float)( pen + adv ) * mult );
		pen += adv;
		const int cw = f.charWidth[ch], gw = x1 - x0;
		if( ch == ' ' || cw <= 0 || gw <= 0 )
			continue;
		for( int dy = 0; dy < h; dy++ )
		{
			const float v = ( (float)dy + 0.5f ) * (float)f.rowHeight / (float)h - 0.5f;
			for( int dx = 0; dx < gw && x0 + dx < w; dx++ )
			{
				const float u = ( (float)dx + 0.5f ) * (float)cw / (float)gw - 0.5f;
				const Texel t = Sample( f, ch, u, v );
				if( t.a <= 0.0f )
					continue;
				unsigned char *px = rgba + ( dy * w + x0 + dx ) * 4;
				const float k = t.grey * inkScale > 1.0f ? 1.0f : t.grey * inkScale;
				px[0] = (unsigned char)RoundI( (float)r * k );
				px[1] = (unsigned char)RoundI( (float)g * k );
				px[2] = (unsigned char)RoundI( (float)b * k );
				px[3] = (unsigned char)RoundI( t.a * 255.0f );
			}
		}
	}
	return true;
}
}
