/*
hud_style.h - soft-white HUD colour and backing-box geometry (Tactical Force P12a)
Pure functions, no engine calls, so tf_hud_selftest can check them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef HUD_STYLE_H
#define HUD_STYLE_H

#define TF_HUD_DEFAULT_COLOR_STR "235"	// used by the three CVAR_REGISTER calls (string literal)

namespace hud_style
{
struct Rgb { int r, g, b; };
constexpr Rgb kDefaultColor = { 235, 235, 235 };	// soft white
constexpr Rgb kOldDefaultColor = { 255, 160, 0 };	// the HL yellow it replaces (documentation and tests)
constexpr int kColorRevision = 1;			// bump to force another one-time reset in a future task

bool NeedsColorReset( float savedRevision );		// !( savedRevision >= kColorRevision ): 0, -1, NaN -> true

// Backing box. All values are pixels of the HUD coordinate space (ScreenWidth x ScreenHeight).
constexpr int kTopGrey = 96;		// vertical gradient: lighter grey at the top ...
constexpr int kBottomGrey = 32;		// ... darker at the bottom
constexpr int kBoxAlpha = 153;		// 60 % of 255
constexpr float kRadiusAt1080 = 8.0f;	// corner radius at 1080 lines, scaled with ScreenHeight
constexpr float kPadAt1080 = 6.0f;	// gap between the read-out and the box edge at 1080 lines

struct Rect { int x, y, w, h; };	// w or h <= 0 = empty

int Pad( int screenH );
int CornerRadius( const Rect &box, int screenH );
Rect Union( const Rect &a, const Rect &b );
Rect BoxAround( const Rect &content, int screenW, int screenH );


// One row of the box, top row 0. inset = whole pixels cut from each side by the rounded corner;
// edgeAlpha = alpha (0..alpha) of the single anti-aliasing pixel just inside the inset on each side (0 = none).
struct RowSpan { int inset; int edgeAlpha; };
RowSpan Row( int row, int height, int radius, int alpha );
int RowGrey( int row, int height );

// P14s: the HUD gradient grey at t = 0 (top) .. 1 (bottom), clamped, unrounded: kTopGrey + ( kBottomGrey - kTopGrey ) * t.
// Shared by the HP/Ammo panels (RowGrey) and the radar border (MinimapMath::BorderGreyAt).
// P14u: the two end greys of a ramp (0..255 at t = 0 top and t = 1 bottom). The panels use kPanelRamp (the default).
struct GreyRamp { float top, bottom; };
constexpr GreyRamp kPanelRamp = { (float)kTopGrey, (float)kBottomGrey };
float GradientGrey( float t, const GreyRamp &ramp = kPanelRamp );
}


#endif // HUD_STYLE_H
