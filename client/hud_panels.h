/*
hud_panels.h - HUD corner panels: AC/HP bottom-left, AMMO bottom-right (Tactical Force P12f)
Pure functions and tables, no engine calls, so tf_hud_selftest can check them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef HUD_PANELS_H
#define HUD_PANELS_H

#include "hud_style.h"

namespace hud_panels
{
using hud_style::Rect;

// ---- fixed values ----
constexpr int   kArmorPlaceholder = 0;	// AC always shows 0 (not wired to armour)
constexpr float kMarginAt1080 = 16.0f;	// panel distance from the screen edges at 1080 lines
constexpr float kRowPadAt1080 = 4.0f;	// space above and below the tallest item of a strip at 1080 lines
constexpr int   kMaxDisplay = 999;	// shown values are clamped to 0..999
constexpr int   kMinClipCells = 2;	// clip field is at least 2 digit cells (no width jump 10 -> 9)
constexpr int   kSmallDigitRes = 320;	// hud.txt resolution whose number_0..9 are the small digits (12x16)
constexpr int   kSmallDigitInkDy = 0;	// vertical ink correction of the small digits, px
constexpr float kMinDigitRatio = 0.5f, kMaxDigitRatio = 0.7f;
constexpr int   kLabelAlpha = 160;	// labels and weapon name: normal blend, soft white
constexpr int   kSilhouetteAlpha = 160;	// silhouette: additive, soft white scaled by this
constexpr bool  kDrawWeaponStrip = false;	// weapon name and silhouette above the AMMO row; off since P12h (human: the ammo panel is too big). Set true to bring it back
constexpr int   kHistoryLead = 32;	// the "32" of AMMO_PICKUP_PICK_HEIGHT (ammohistory.cpp)

// ---- 5x7 code font (labels, weapon name) ----
constexpr int kGlyphH = 7;
struct Glyph { unsigned char width; unsigned char rows[kGlyphH]; };	// rows[0] = top; bit (width-1) = leftmost column
const Glyph *FindGlyph( char c );	// 'A'-'Z' ('a'-'z' mapped to upper), '0'-'9', ' ', '-', '.'; anything else -> nullptr
bool IsCovered( const char *s );	// every char has a glyph; nullptr or "" -> false
int  TextWidth( const char *s, int scale );	// scale * ( sum of glyph widths + ( n - 1 ) ); uncovered count as ' '; nullptr/"" -> 0
struct Run { int x, w; };
int  RowRuns( unsigned mask, int width, Run *out, int maxRuns );	// left-to-right runs of set bits of one glyph row

// ---- the slash between clip and reserve (drawn at digit height) ----
constexpr int kSlashW = 4, kSlashH = 8;
extern const unsigned char kSlashRows[kSlashH];	// bit 3 = leftmost // legacy stair-step shape; the drawn slash uses SlashCoverage (P12h)

// ---- scale rules (HUD pixels, ScreenWidth x ScreenHeight) ----
int  Margin( int screenH );
int  RowPad( int screenH );
int  LabelScale( int digitH );
int  SlashScale( int digitH );
int  SlashCoverage( int px, int py, int scale );	// P12h: anti-aliased slash, coverage 0..255 of pixel (px,py) of the kSlashW*scale x kSlashH*scale cell
int  DisplayValue( int v );
int  Digits( int v );
bool DigitRatioOk( int smallH, int bigH );
bool AmmoIsEmpty( bool hasClip, int clip, int reserve );
int  DigitX( const Rect &field, int digitW, int value, int index, bool rightAlign );

// ---- P12j scale constants ----
constexpr float kRowDivisor = 22.5f;	// R = round( screenH * hudScale / 22.5 )
constexpr int   kMinRow = 8;
constexpr float kCapFraction = 0.25f;	// each panel <= floor( W / 4 ) x floor( H / 4 )
constexpr int   kAmmoCell = 24;		// HL ammo icon cell; drawn at 0.75 R
constexpr float kAmmoCellOfRow = 0.75f, kAmmoInkMaxOfRow = 0.8f;
constexpr int   kCropThreshold = 16, kInkThreshold = 48;	// max(R,G,B) above this = crop / ink
constexpr float kVestAspect = 0.9f;	// P12j: the armour vest is drawn in code, width = 0.9 x height, ink fills the whole cell

struct GlyphSrc { int cropW, cropH, inkX, inkY, inkW, inkH; };	// source px; crop 0 = absent; ink 0 = whole crop
struct ScaledGlyph { int texW, texH; float inkCX, inkCY; };	// texW/H 0 = absent
ScaledGlyph ScaleGlyph( const GlyphSrc &g, float scale );

// ---- layout (REAL screen pixels since P12j) ----
struct Metrics
{
	int screenW, screenH, digitW, digitH;	// real screen size; digitW/H = SOURCE digit cell (12x16)
	float hudScale;				// effective hud scale (real / HUD height); 0 or < 1 = 1
	int digitInkY, digitInkH;		// union ink rows of 0-9 in the source cell; 0/0 = whole cell
	GlyphSrc cross, suit;			// health icons; zero = not loaded
};
struct Scaled
{
	int R, digitW, digitH, slashW, slashH, sp, pad, iconGap, margin, radius;
	float digitScale, hudScale;
	ScaledGlyph cross, suit;
	int digitY;				// round( R/2 - digit inkCY ): digit field offset inside a strip
	int capW, capH;
};
Scaled PanelScale( const Metrics &m );			// R, cap shrink, all derived sizes
int HealthWidth( const Scaled &s );			// P + colW + gap + 3 digitW + P
int AmmoWorstWidth( const Scaled &s );			// 24 px cell icon, 3 + 3 cells, slash
float AmmoScale( const Scaled &s, const GlyphSrc &icon );	// min( 0.75R/24, 0.8R/inkH, round(0.75R)/cropW )
int SlashCoverageWH( int px, int py, int w, int h );	// coverage 0..255 of a w x h slash cell, thickness 0.9*h/8

struct RowLayout { Rect strip, label, field1, slash, field2; };	// an empty Rect (w or h <= 0) = not drawn
struct HealthLayout { Rect box; RowLayout ac, hp; Rect acIcon, hpIcon; Scaled s; };
HealthLayout LayoutHealth( const Metrics &m );

struct AmmoInput
{
	int clip, reserve, maxReserve;
	bool hasClip;
	int nameW;			// TextWidth( hudName, LabelScale ) or 0 = no name
	int silW, silH;			// silhouette sprite rect size or 0/0 = none
	int iconW, iconH;		// ammo icon CROP size in source px, 0/0 = no icon (P12h)
	int iconInkX, iconInkY, iconInkW, iconInkH;	// P12j: ink box inside the crop; 0 = whole crop
};
struct AmmoLayout { Rect box, nameStrip, name, silStrip, silhouette, icon; RowLayout ammo; int clipCells, reserveCells; Scaled s; };
AmmoLayout LayoutAmmo( const Metrics &m, const AmmoInput &in );

// ---- neighbours ----
int ReservedAmmoTop( const Metrics &m, int maxSilH, int maxIconH = 0 );	// HUD space; maxIconH ignored since P12j
int PickupHistoryBase( int screenH, int reservedTop, int pad, int gap );
int SecondaryRowY( int reservedTop, int pad, int fontH );
int AmmoSecondaryIconY( int reservedTop, int pad, int fontH );
}

// ---- drawing (hud_panels_draw.cpp) ----
struct WEAPON;
void HUD_PanelsVidInit( void );
hud_panels::Metrics HUD_PanelMetrics( void );
bool HUD_SmallDigitsLoaded( void );
void HUD_PanelEnsureBaked( void );	// bake the glyphs for the current screen now (self-test)
bool HUD_PanelTexInfo( int which, int &w, int &h, int &engineW, int &engineH );	// 0-9 digits, 10 slash, 11 cross, 12 suit (self-test)
int HUD_PanelJitterCount( void );	// dev builds: number of frames in which a drawn rect moved without a screen, R or slot change
void HUD_DrawPanelBox( const hud_style::Rect &box, const char *name, int radius = -1 );
void HUD_DrawHealthPanel( int health, int hpR, int hpG, int hpB );
void HUD_DrawAmmoPanel( const WEAPON *pw, int reserve, int r, int g, int b, int a );

#endif // HUD_PANELS_H
