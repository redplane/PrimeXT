/*
hud_glyph_bake.h - decode HUD sprites and area-resample glyphs for the corner panels (Tactical Force P12j)
Pure functions, no engine calls, so tf_hud_selftest can check them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef HUD_GLYPH_BAKE_H
#define HUD_GLYPH_BAKE_H

#include "hud_panels.h"

namespace hud_bake
{
// HL sprite v2, frame 0 only. Palette count read from the file (<= 256). texFormat 0/1 (normal/additive): palette RGB;
// 2 (index alpha): palette[255] * index / 255; 3 (alpha test): index 255 -> black. Other formats, a frame group,
// a short file or a frame larger than capacity (in pixels) -> false. rgb holds w * h * 3 bytes.
bool DecodeSpriteRgb( const unsigned char *data, int size, unsigned char *rgb, int capacity, int &w, int &h );

// Bounding box of pixels with max(R,G,B) > threshold inside rect r of an RGB image (stride = w * 3); empty (w 0) if none.
hud_style::Rect InkBox( const unsigned char *rgb, int w, int h, const hud_style::Rect &r, int threshold );

// Crop box (kCropThreshold) of rect r, and the ink box (kInkThreshold) inside it. cropOut is in image pixels;
// the result has cropW 0 when nothing is visible, and ink 0 when nothing is above the ink threshold.
hud_panels::GlyphSrc MeasureGlyph( const unsigned char *rgb, int w, int h, const hud_style::Rect &r, hud_style::Rect &cropOut );

// Separable area (box) resample of src rect -> dst RGBA (alpha 255), dw x dh. Integer ratios = exact replication.
// false when a size is not positive or the source is larger than 256 x 256.
bool AreaResample( const unsigned char *rgb, int w, const hud_style::Rect &src, unsigned char *rgba, int dw, int dh );

// The slash cell as RGBA (grey = SlashCoverageWH, alpha 255).
void BakeSlash( unsigned char *rgba, int w, int h );

// The armour vest (P12j, original art): a flat silhouette with neck opening, armholes, and a zip cut-out, anti-aliased
// (6x6 supersampling) at exactly w x h. Grey = coverage, alpha 255. Its ink box is the whole cell.
int VestCoverage( int px, int py, int w, int h );
void BakeVest( unsigned char *rgba, int w, int h );

// P12k: digits and the health cross are drawn in code (no source art): uniform stroke, round caps, analytic anti-aliasing at
// exactly w x h (w x h is the advance cell; the ink fills the whole cell height and is centred in x). Grey = coverage, alpha 255.
constexpr float kDigitStroke = 0.17f;	// stroke width of the code-drawn digits, in digit heights (P12k: bold, human requirement)
int  DigitCoverage( int digit, int px, int py, int w, int h );
void BakeDigit( unsigned char *rgba, int w, int h, int digit );
int  CrossCoverage( int px, int py, int s );
void BakeCross( unsigned char *rgba, int s );

// P12o: the fire-mode indicator bullet, drawn in code, horizontal (w = length, tip left, base right; h = thickness): coverage 0..255 of pixel (px,py) (top / bottom symmetric), and the RGBA bake (alpha 255)
int  BulletCoverage( int px, int py, int w, int h );
void BakeBullet( unsigned char *rgba, int w, int h );

// P15k: the clock icon of the round-timer frame, drawn in code (outline clock: a ring, a minute hand up, an hour hand right, a centre dot; stroke 0.12 of the size, as the approved proposal):
// coverage 0..255 of pixel (px,py) of a size x size cell (4 x 4 supersampling), and the RGBA bake (grey = coverage, alpha 255)
int  ClockIconCoverage( int px, int py, int size );
void BakeClockIcon( unsigned char *rgba, int size );

// P15j: the colon of the round clock: two squares (w x h cell, grey = coverage, alpha 255)
void BakeColon( unsigned char *rgba, int w, int h );

// Smooth resample for icons: bicubic (Catmull-Rom, texel-centre aligned) when both sizes grow, else the area resample.
bool ResampleSmooth( const unsigned char *rgb, int w, const hud_style::Rect &src, unsigned char *rgba, int dw, int dh );

// Ink centre (rows / columns with max channel > threshold) of an RGBA buffer, -1 if empty: for the self-test.
float InkCentreY( const unsigned char *rgba, int w, int h, int threshold );
float InkCentreX( const unsigned char *rgba, int w, int h, int threshold );
}

#endif // HUD_GLYPH_BAKE_H
