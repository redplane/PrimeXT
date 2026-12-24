/*
tf_scaled_text.h - Tactical Force P15ci.6: console-font text drawn bigger than the engine can draw it
The engine draws the console font at one fixed size (pfnDrawConsoleString has no scale argument and con_fontscale is a latched cvar for every
string). The Zombie countdown "Zombies appear in N" is 25 % bigger and white (human 2026-12-24), so this module bakes a string from the very font
file the engine draws with (qfont_t, hud_font::QFontView) into an RGBA bitmap (white, alpha = glyph coverage), sampled bilinearly at a larger size.
Pure functions, no engine calls, so tf_zombie_selftest can check them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "hud_font_metrics.h"

namespace tf_scaled_text
{
constexpr float kCountdownScale = 1.25f;		// the countdown is 25 % bigger than the engine console font draws it
constexpr unsigned char kCountdownR = 255, kCountdownG = 255, kCountdownB = 255;	// pure white
constexpr int kMaxBakeW = 2048, kMaxBakeH = 256;	// the largest bitmap Bake accepts

// the engine's advance of one glyph at its font scale (cl_font.c: Q_rint( charwidth * scale )), and of a whole string
int EngineAdvance( int charWidth, float fontScale );
int EngineWidth( const hud_font::QFontView &f, const char *text, float fontScale );
int EngineHeight( const hud_font::QFontView &f, float fontScale );	// Q_rint( rowheight * scale )

// the bitmap size of text drawn `mult` times the engine size (mult = 1.25 * hud scale for the countdown); false when the text is empty or the bitmap would exceed the limits
bool BakedSize( const hud_font::QFontView &f, const char *text, float fontScale, float mult, int &w, int &h );

// bake text into rgba (capacity capW x capH pixels, rows packed at w * 4): alpha 255 on a glyph texel (0 outside, smooth at the edge); colour = (r, g, b) times the texel grey over the font's brightest grey
// (the font's ink prints as exactly (r, g, b), its darker outline darker, as the engine tints the same texels); returns false as BakedSize does
bool Bake( const hud_font::QFontView &f, const char *text, float fontScale, float mult, unsigned char r, unsigned char g, unsigned char b, unsigned char *rgba, int capW, int capH, int &w, int &h );
}
