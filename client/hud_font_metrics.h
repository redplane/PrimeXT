/*
hud_font_metrics.h - the engine HUD font real glyph ink boxes (Tactical Force P14t)

The client API only reports a glyph advance and the font row height. Where the visible pixels sit inside the
character cell is stored only in the font file (a qfont_t lump), so this module reads the same file the engine draws
with and finds the ink box of a glyph, to centre a letter on its visible pixels (radar bomb-site badges).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/
#pragma once

namespace hud_font
{
	constexpr int kTransparentIndex = 255;	// LUMP_MASKED: palette index 255 is transparent
	constexpr int kInkMinBright = 64;	// a texel is ink when max( r, g, b ) >= this (additive font: darker is invisible)

	// a view into a qfont_t lump held in memory (no copy); valid only while the buffer lives
	struct QFontView
	{
		int texW, texH, rowHeight;
		int charWidth[256];			// fontinfo[i].charwidth (texels)
		int cellLeft[256], cellTop[256];	// from startoffset
		const unsigned char *pixels;		// texW * texH palette indices
		const unsigned char *palette;		// 256 * RGB
	};

	// validates sizes (header, 1.1.0.0 vs old 256-wide layout as in the engine Image_LoadFNT, numcolors 256 or 768,
	// every non-empty cell inside the texture); false on anything truncated or malformed, never reads out of bounds
	bool ParseQFont( const unsigned char *buf, int size, QFontView &out );

	// ink box of one glyph in cell texels, half-open [x0, x1) x [y0, y1); valid = false for an empty glyph
	struct InkBox { bool valid; int x0, y0, x1, y1; };
	InkBox GlyphInk( const QFontView &f, int ch, int minBright = kInkMinBright );

	// true when this file is the font the engine loaded: rint( charWidth[i] * scale ) == engineWidths[i] for all 256
	// and rint( rowHeight * scale ) == engineCharHeight
	bool MatchesEngine( const QFontView &f, float scale, const int engineWidths[256], int engineCharHeight );

	// where to draw glyph ch (integer HUD pixels, as pfnDrawCharacter takes) so that its ink centre lands as close as
	// possible to ( cx, cy ); also returns the exact ink centre that results (inkCx, inkCy). Without a valid ink box
	// the character cell ( advance x cell height ) is centred instead. Rounds to nearest, never truncates.
	struct GlyphPlacement { int drawX, drawY; float inkCx, inkCy; bool fromInk; };
	GlyphPlacement CentreGlyph( float cx, float cy, const InkBox &ink, float scale, int cellAdvancePx, int cellHeightPx );

	// runtime cache: the engine HUD font, loaded on demand and kept per video mode
	class CInkCache
	{
	public:
		void Reset();				// VidInit: drop everything, reload lazily
		const InkBox &Get( int ch );		// cached ink box (valid = false when the font could not be matched)
		float Scale();				// hud_fontscale (1 when unset or <= 0)
		bool Matched();				// the file matched the engine metrics
		const char *Source();			// file name used, or "none"
	private:
		void Load();
		bool m_loaded = false, m_matched = false;
		int m_charHeight = 0;
		float m_scale = 1.0f;
		char m_source[96] = "none";
		InkBox m_ink[256] = {};
	};
	extern CInkCache g_InkCache;
}
